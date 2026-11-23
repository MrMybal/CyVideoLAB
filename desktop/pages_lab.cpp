#include "app.hpp"
#include "image_io.hpp"

#include <json.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>

namespace desktop {

namespace fs = std::filesystem;

namespace {

int resize_callback(ImGuiInputTextCallbackData* data) {
    if (data->EventFlag == ImGuiInputTextFlags_CallbackResize) {
        auto* text = static_cast<std::string*>(data->UserData);
        text->resize(static_cast<std::size_t>(data->BufTextLen));
        data->Buf = text->data();
    }
    return 0;
}

// An ImGui text field bound to a std::string.
bool input_string(const char* id, std::string& value, bool multiline = false, ImVec2 size = {-1, 0}) {
    const auto flags = ImGuiInputTextFlags_CallbackResize;
    if (multiline)
        return ImGui::InputTextMultiline(id, value.data(), value.capacity() + 1, size, flags, resize_callback, &value);
    ImGui::SetNextItemWidth(size.x);
    return ImGui::InputText(id, value.data(), value.capacity() + 1, flags, resize_callback, &value);
}

void paragraph(const std::string& text) {
    ImGui::PushTextWrapPos(0);
    cyui::textDim("%s", text.c_str());
    ImGui::PopTextWrapPos();
}

void header(const std::string& title, const std::string& subtitle) {
    cyui::heading(title.c_str(), 1);
    paragraph(subtitle);
    cyui::space(6);
}

struct ViewEntry {
    FrameView view;
    const char* name;
    const char* help;
    bool gain;
};

constexpr std::array<ViewEntry, 10> view_entries{{
    {FrameView::original, "Original", "The decoded frame, pixel for pixel.", false},
    {FrameView::previous_difference, "Difference with previous frame",
        "Bright areas changed since the previous frame. A pasted or regenerated region often changes alone, or never.", true},
    {FrameView::noise, "Noise residual",
        "The frame minus its local average. Camera noise covers the whole picture evenly; smooth patches or a different "
        "grain point to retouching, inpainting or generated content.", true},
    {FrameView::edges, "Edges", "Gradient magnitude. Double contours and halos reveal compositing and resampling.", true},
    {FrameView::luma, "Luma", "Brightness only, to compare lighting without colour.", true},
    {FrameView::red, "Red channel", "One colour channel. Channel misalignment reveals compositing.", true},
    {FrameView::green, "Green channel", "One colour channel.", true},
    {FrameView::blue, "Blue channel", "One colour channel. The blue channel carries the most sensor noise.", true},
    {FrameView::reference_difference, "Difference with reference",
        "Bright areas differ from the pinned reference frame: compare two takes, or a frame before and after a suspected edit.", true},
    {FrameView::side_by_side, "Side by side with reference", "The frame next to the pinned reference.", false},
}};

} // namespace

// ---- Shared helpers -------------------------------------------------------------------

void save_png(const RgbImage& image, const fs::path& file) {
    save_rgb_image(image.width, image.height, static_cast<std::size_t>(image.width) * 3, image.pixels.data(), file);
}

std::string App::source_sha256() const {
    if (const auto& hash = inspection_.hash.result()) return hash->sha256;
    return document_ ? document_->report->base.sha256 : std::string{};
}

void App::bind_case() {
    if (case_.bound() || player_.file().empty()) return;
    const auto sha = source_sha256();
    if (sha.size() != 64) return;
    case_.bind(sha);
    if (case_.bound()) case_.log(tr("SHA-256 of the video") + ": " + sha);
}

void App::log(std::string event) { case_.log(std::move(event)); }

void App::load_reliability() {
    try {
        std::ifstream input(executable_.parent_path() / "reliability.json", std::ios::binary);
        if (!input) return;
        const auto root = nlohmann::json::parse(input);
        reliability_corpus_ = root.value("corpus", std::string{});
        reliability_date_ = root.value("generated", std::string{});
        reliability_videos_ = root.value("videos", std::size_t{});
        for (const auto& [tool, data] : root.at("detectors").items()) {
            Reliability entry;
            entry.negative_measured = data.value("negative_measured", std::size_t{});
            entry.negative_with_alert = data.value("negative_with_alert", std::size_t{});
            entry.negative_alerts = data.value("negative_alerts", std::size_t{});
            entry.negative_seconds = data.value("negative_seconds", 0.0);
            entry.positive_measured = data.value("positive_measured", std::size_t{});
            entry.positive_detected = data.value("positive_detected", std::size_t{});
            if (entry.negative_measured || entry.positive_measured) reliability_.emplace(tool, entry);
        }
    } catch (const std::exception&) {
        reliability_.clear();
    }
}

const Reliability* App::reliability(std::string_view tool) const {
    const auto found = reliability_.find(tool);
    return found == reliability_.end() ? nullptr : &found->second;
}

std::string App::reliability_text(std::string_view tool) const {
    const auto* entry = reliability(tool);
    if (!entry) return {};
    char buffer[512]{};
    std::snprintf(buffer, sizeof(buffer), tr("Test corpus: alerts on %zu of %zu videos without this manipulation; "
        "%zu of %zu known cases detected.").c_str(), entry->negative_with_alert, entry->negative_measured,
        entry->positive_detected, entry->positive_measured);
    std::string text = buffer;
    if (tool == "object_removal" && entry->negative_with_alert)
        text += " " + tr("All of them were AI-generated videos, where objects really appear and vanish: on such footage an alert "
            "is a sign of generation rather than of an edit.");
    if (entry->negative_measured + entry->positive_measured < 10)
        text += " " + tr("Small sample: confirm with your own control videos.");
    return text;
}

// ---- Bookmarks ------------------------------------------------------------------------

void App::add_bookmark() {
    const auto frame = player_.frame_presentation();
    if (!frame || player_.file().empty()) return;
    Bookmark bookmark;
    bookmark.id = case_.data.next_bookmark++;
    bookmark.presentation = *frame;
    bookmark.title = tr("Bookmark") + " " + std::to_string(bookmark.id);
    bookmark.created = utc_now();
    if (case_.bound()) {
        const auto name = "bookmark-" + std::to_string(bookmark.id) + ".png";
        try {
            player_.save_frame(case_.folder() / name);
            bookmark.snapshot = name;
        } catch (const std::exception& error) {
            problem_ = error.what();
        }
    }
    case_.data.bookmarks.push_back(bookmark);
    std::ranges::stable_sort(case_.data.bookmarks, {}, &Bookmark::presentation);
    log(tr("Bookmark added") + " " + lab::format_timecode(*frame - player_.origin()));
    editing_bookmark_ = bookmark.id;
    bookmark_title_ = bookmark.title;
    bookmark_note_.clear();
    bookmark_modal_ = true;
}

void App::bookmark_modal() {
    if (!cyui::beginModal((tr("Bookmark") + "###bookmark").c_str(), &bookmark_modal_, 520)) return;
    auto found = std::ranges::find(case_.data.bookmarks, editing_bookmark_.value_or(0), &Bookmark::id);
    if (found == case_.data.bookmarks.end()) {
        bookmark_modal_ = false;
        ImGui::CloseCurrentPopup();
        cyui::endModal();
        return;
    }
    cyui::textMono("%s", lab::format_timecode(found->presentation - player_.origin()).c_str());
    if (found->snapshot.empty()) {
        ImGui::SameLine();
        cyui::textFaint("%s", tr("No snapshot: the SHA-256 was still being computed.").c_str());
    }
    cyui::space(4);
    cyui::textDim("%s", tr("Title").c_str());
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    input_string("##bookmark-title", bookmark_title_);
    cyui::textDim("%s", tr("Observation").c_str());
    input_string("##bookmark-note", bookmark_note_, true, {-1, cyui::dp(110)});
    const auto result = cyui::modalButtons("Save", "Cancel");
    if (result == 1) {
        found->title = bookmark_title_.empty() ? found->title : bookmark_title_;
        found->note = bookmark_note_;
        case_.save();
    }
    if (result != 0) editing_bookmark_.reset();
    cyui::endModal();
}

// ---- Case page ------------------------------------------------------------------------

void App::page_case() {
    if (player_.file().empty()) return no_video_state();
    header(tr("Case"), tr("The case number, examiner, notes and bookmarks of this examination, with a timestamped journal. "
        "They are saved automatically and tied to the video by its SHA-256, so they come back whenever the same file is opened."));
    if (!case_.bound()) {
        cyui::spinner("case-hash", 6);
        ImGui::SameLine();
        cyui::textDim("%s", tr("The case opens once the SHA-256 of the video is computed.").c_str());
        return;
    }
    if (!case_.error().empty()) cyui::callout(cyui::Tone::warning, tr(case_.error().c_str()).c_str());
    {
        cyui::ScopedDisabled disabled(busy() || dialog_open_);
        if (cyui::iconTextButton(cyui::icon::document, label("Export expert report...").c_str(), cyui::Variant::primary))
            dialog(Dialog::export_case);
    }
    ImGui::SameLine();
    cyui::textFaint("%s", tr("A self-contained HTML file: open it in a browser and print it to PDF.").c_str());
    cyui::space(6);
    if (ImGui::BeginTable("case-columns", 2, ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("form", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableSetupColumn("bookmarks", ImGuiTableColumnFlags_WidthStretch, 1.3f);
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        bool changed = false;
        if (cyui::beginCard("case-identity", tr("Identification").c_str(), 0)) {
            if (cyui::beginProperties("case-properties", 120)) {
                cyui::property(tr("Case number").c_str());
                changed |= input_string("##case-number", case_.data.case_number);
                cyui::property(tr("Examiner").c_str());
                changed |= input_string("##examiner", case_.data.examiner);
                cyui::property(tr("Organisation").c_str());
                changed |= input_string("##organisation", case_.data.organisation);
                cyui::property("SHA-256");
                cyui::textMono("%s…", case_.sha256().substr(0, 24).c_str());
                cyui::tooltip(case_.sha256().c_str());
                cyui::endProperties();
            }
        }
        cyui::endCard();
        cyui::space(6);
        if (cyui::beginCard("case-notes", tr("Examiner notes").c_str(), 0)) {
            changed |= input_string("##notes", case_.data.notes, true, {-1, cyui::dp(220)});
            cyui::textFaint("%s", tr("Notes are part of the expert report.").c_str());
        }
        cyui::endCard();
        if (changed) case_.save();

        ImGui::TableNextColumn();
        if (cyui::beginCard("case-bookmarks", tr("Bookmarks").c_str(), 0)) {
            if (case_.data.bookmarks.empty()) {
                paragraph(tr("Press B, or the flag in the toolbar, to bookmark the displayed frame with a title and an observation. "
                    "Each bookmark keeps a snapshot for the report."));
            }
            std::optional<std::uint64_t> remove;
            for (const auto& bookmark : case_.data.bookmarks) {
                ImGui::PushID(static_cast<int>(bookmark.id));
                const auto time = lab::format_timecode(bookmark.presentation - player_.origin());
                if (cyui::linkText(time.c_str())) review_time(bookmark.presentation);
                cyui::tooltip(tr("Show in Review").c_str());
                ImGui::SameLine();
                {
                    cyui::ScopedFont bold(cyui::boldFont());
                    ImGui::TextUnformatted(bookmark.title.c_str());
                }
                ImGui::SameLine();
                cyui::alignRight(ImGui::GetFrameHeight() * 2 + cyui::dp(6));
                if (cyui::iconButton(cyui::icon::edit, tr("Edit").c_str())) {
                    editing_bookmark_ = bookmark.id;
                    bookmark_title_ = bookmark.title;
                    bookmark_note_ = bookmark.note;
                    bookmark_modal_ = true;
                }
                ImGui::SameLine(0, cyui::dp(4));
                if (cyui::iconButton(cyui::icon::trash, tr("Delete").c_str())) remove = bookmark.id;
                if (!bookmark.note.empty()) paragraph(bookmark.note);
                cyui::textFaint("%s%s", local_time_text(bookmark.created).c_str(),
                    bookmark.snapshot.empty() ? "" : ("  ·  " + tr("snapshot saved")).c_str());
                cyui::divider(4);
                ImGui::PopID();
            }
            if (remove) {
                const auto found = std::ranges::find(case_.data.bookmarks, *remove, &Bookmark::id);
                if (found != case_.data.bookmarks.end()) {
                    std::error_code ignored;
                    if (!found->snapshot.empty()) fs::remove(case_.folder() / found->snapshot, ignored);
                    log(tr("Bookmark deleted") + ": " + found->title);
                    case_.data.bookmarks.erase(found);
                    case_.save();
                }
            }
        }
        cyui::endCard();
        cyui::space(6);
        if (cyui::beginCard("case-journal", tr("Journal").c_str(), 0)) {
            paragraph(tr("Every opening, analysis, import and export, in order. It documents the chain of custody in the report."));
            if (ImGui::BeginTable("journal", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_ScrollY,
                {0, cyui::dp(260)})) {
                ImGui::TableSetupColumn(tr("Time").c_str(), ImGuiTableColumnFlags_WidthFixed, cyui::dp(150));
                ImGui::TableSetupColumn(tr("Event").c_str(), ImGuiTableColumnFlags_WidthStretch);
                ImGui::TableSetupScrollFreeze(0, 1);
                ImGui::TableHeadersRow();
                for (auto entry = case_.data.journal.rbegin(); entry != case_.data.journal.rend(); ++entry) {
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    cyui::textMono("%s", local_time_text(entry->time).c_str());
                    ImGui::TableNextColumn();
                    ImGui::PushTextWrapPos(0);
                    ImGui::TextUnformatted(entry->event.c_str());
                    ImGui::PopTextWrapPos();
                }
                ImGui::EndTable();
            }
        }
        cyui::endCard();
        ImGui::EndTable();
    }
}

// ---- Frame analysis -------------------------------------------------------------------

void App::page_frames() {
    if (player_.file().empty()) return no_video_state();
    // Follow the player: decode the displayed frame at full resolution when it changes.
    if (const auto frame = player_.frame_presentation();
        frame && !frame_lab_.loading() && (!frame_lab_.requested_time() || std::abs(*frame_lab_.requested_time() - *frame) > 1e-7)) {
        frame_lab_.request(player_.file(), player_.video_index(), *frame);
    }
    const float panel = cyui::dp(330);
    const auto area = ImGui::GetContentRegionAvail();
    const ImVec2 canvas_size{std::max(cyui::dp(100), area.x - panel - cyui::dp(10)), area.y};
    const auto* frames = frame_lab_.frames();
    if (ImGui::BeginChild("frame-canvas-panel", canvas_size, ImGuiChildFlags_Borders, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
        const auto inner = ImGui::GetContentRegionAvail();
        if (!frames) {
            if (!frame_lab_.error().empty()) cyui::callout(cyui::Tone::error, frame_lab_.error().c_str());
            cyui::emptyState(tr("Decoding frame").c_str(), tr("The displayed frame is decoded at its full resolution.").c_str(), cyui::icon::photo);
        } else {
            const auto& image = frame_lab_.rendered();
            const bool side = frame_lab_.view() == FrameView::side_by_side && frame_lab_.reference();
            const double gap = image.width * .02;
            const double world_width = side ? image.width * 2 + gap : image.width;
            cyui::CanvasOptions options;
            options.grid = false;
            options.claimWheel = true;
            cyui::CanvasScope canvas("frame-canvas", frame_lab_.canvas, inner, options);
            const auto& frame = canvas.frame();
            if (frame_layout_ != frame_lab_.layout_revision()) {
                frame_layout_ = frame_lab_.layout_revision();
                frame_lab_.canvas.view.fit({0, 0}, {world_width, static_cast<double>(image.height)}, frame.bounds.size(), 12);
            }
            auto& view = frame_lab_.canvas.view;
            auto* draw = ImGui::GetWindowDrawList();
            const auto top_left = frame.bounds.min;
            const auto screen = [&](double x, double y) { return view.screen({x, y}, top_left); };
            SDL_SetTextureScaleMode(frame_lab_.texture(), view.zoom >= 2 ? SDL_SCALEMODE_NEAREST : SDL_SCALEMODE_LINEAR);
            if (frame_lab_.texture())
                draw->AddImage(static_cast<ImTextureID>(reinterpret_cast<std::intptr_t>(frame_lab_.texture())), screen(0, 0),
                    screen(image.width, image.height));
            if (side && frame_lab_.reference_texture()) {
                const auto* reference = frame_lab_.reference();
                SDL_SetTextureScaleMode(frame_lab_.reference_texture(), view.zoom >= 2 ? SDL_SCALEMODE_NEAREST : SDL_SCALEMODE_LINEAR);
                draw->AddImage(static_cast<ImTextureID>(reinterpret_cast<std::intptr_t>(frame_lab_.reference_texture())),
                    screen(image.width + gap, 0), screen(image.width + gap + reference->width, reference->height));
                const auto caption = tr("Reference") + " " + lab::format_timecode(reference->time - player_.origin());
                draw->AddText(screen(image.width + gap, 0), cyui::palette().accent, caption.c_str());
            }
            const auto& palette = cyui::palette();
            if (view.zoom >= 12) {
                // Pixel grid at high zoom.
                const auto low = view.world(frame.bounds.min, top_left);
                const auto high = view.world(frame.bounds.max, top_left);
                const int x0 = std::max(0, static_cast<int>(low.x)), x1 = std::min(image.width, static_cast<int>(high.x) + 1);
                const int y0 = std::max(0, static_cast<int>(low.y)), y1 = std::min(image.height, static_cast<int>(high.y) + 1);
                for (int x = x0; x <= x1; ++x) draw->AddLine(screen(x, y0), screen(x, y1), cyui::alpha(palette.grid, .6f));
                for (int y = y0; y <= y1; ++y) draw->AddLine(screen(x0, y), screen(x1, y), cyui::alpha(palette.grid, .6f));
            }
            if (frame.hovered) {
                const int x = static_cast<int>(std::floor(frame.mouse.x)), y = static_cast<int>(std::floor(frame.mouse.y));
                if (x >= 0 && y >= 0 && x < image.width && y < image.height) {
                    draw->AddRect(screen(x, y), screen(x + 1, y + 1), palette.accent, 0, 0, cyui::dp(1.5f));
                    const auto* original = frames->current.pixels.data() + (static_cast<std::size_t>(y) * image.width + x) * 3;
                    const auto* shown = image.pixels.data() + (static_cast<std::size_t>(y) * image.width + x) * 3;
                    ImGui::SetTooltip("x %d  y %d\n%s  %u %u %u\n%s  %u %u %u", x, y, tr("Original").c_str(), original[0], original[1],
                        original[2], tr("Displayed view").c_str(), shown[0], shown[1], shown[2]);
                }
            }
            // Overlay: timecode and zoom.
            char overlay[96]{};
            std::snprintf(overlay, sizeof(overlay), "%s  ·  %.0f %%", lab::format_timecode(image.time - player_.origin()).c_str(), view.zoom * 100);
            draw->AddRectFilled({frame.bounds.min.x + cyui::dp(6), frame.bounds.min.y + cyui::dp(6)},
                {frame.bounds.min.x + cyui::dp(14) + ImGui::CalcTextSize(overlay).x, frame.bounds.min.y + cyui::dp(10) + ImGui::GetTextLineHeight()},
                cyui::alpha(palette.bg0, .8f), cyui::dp(3));
            draw->AddText({frame.bounds.min.x + cyui::dp(10), frame.bounds.min.y + cyui::dp(8)}, palette.text, overlay);
            if (frame_lab_.loading()) {
                const ImVec2 at{frame.bounds.max.x - cyui::dp(24), frame.bounds.min.y + cyui::dp(18)};
                draw->AddCircle(at, cyui::dp(7), palette.accent, 0, cyui::dp(2));
            }
        }
    }
    ImGui::EndChild();
    ImGui::SameLine(0, cyui::dp(10));
    if (ImGui::BeginChild("frame-tools", {panel, 0}, ImGuiChildFlags_Borders)) {
        cyui::heading(tr("Frame analysis").c_str(), 3);
        paragraph(tr("Examine the displayed frame at full resolution. Wheel to zoom, middle drag or Space+drag to pan."));
        cyui::space(2);
        {
            const auto media = player_.snapshot();
            cyui::ScopedDisabled disabled(!media.ready);
            if (cyui::iconButton(cyui::icon::chevronLeft, tr("Previous frame (Left)").c_str())) player_.step(-1);
            ImGui::SameLine(0, cyui::dp(2));
            if (cyui::iconButton(cyui::icon::chevronRight, tr("Next frame (Right)").c_str())) player_.step(1);
            ImGui::SameLine(0, cyui::dp(2));
            if (cyui::iconButton(cyui::icon::zoomOut, tr("Fit to the panel").c_str())) frame_layout_ = ~0ULL;
            ImGui::SameLine(0, cyui::dp(2));
            if (cyui::iconButton(cyui::icon::flag, tr("Bookmark this frame (B)").c_str())) add_bookmark();
            ImGui::SameLine(0, cyui::dp(2));
            if (cyui::iconButton(cyui::icon::save, tr("Export this view as PNG").c_str())) dialog(Dialog::export_view);
        }
        if (frames) {
            const auto& current = frames->current;
            if (cyui::beginProperties("frame-info", 110)) {
                cyui::property(tr("Time").c_str());
                cyui::textMono("%s", lab::format_timecode(current.time - player_.origin()).c_str());
                cyui::property(tr("Picture").c_str());
                ImGui::Text("%c%s", current.type, current.key ? (" · " + tr("key frame")).c_str() : "");
                cyui::property(tr("Size").c_str());
                ImGui::Text("%d × %d", current.width, current.height);
                cyui::endProperties();
            }
        }
        cyui::sectionTitle(tr("Displayed view").c_str());
        for (const auto& entry : view_entries) {
            const bool needs_reference = entry.view == FrameView::reference_difference || entry.view == FrameView::side_by_side;
            cyui::ScopedDisabled disabled(needs_reference && !frame_lab_.reference());
            if (ImGui::Selectable(tr(entry.name).c_str(), frame_lab_.view() == entry.view)) frame_lab_.set_view(entry.view);
            cyui::tooltip(tr(entry.help).c_str());
        }
        const auto current_entry = std::ranges::find(view_entries, frame_lab_.view(), &ViewEntry::view);
        if (current_entry != view_entries.end()) {
            cyui::space(2);
            paragraph(tr(current_entry->help));
            if (current_entry->gain) {
                float gain = frame_lab_.gain();
                if (cyui::sliderBar("##gain", &gain, .25f, 32, (tr("Gain") + " ×%.2f").c_str(), -1)) frame_lab_.set_gain(gain);
            }
        }
        if (!frame_lab_.view_problem().empty()) cyui::callout(cyui::Tone::warning, tr(frame_lab_.view_problem().c_str()).c_str());
        cyui::sectionTitle(tr("Reference frame").c_str());
        if (const auto* reference = frame_lab_.reference()) {
            cyui::textMono("%s", lab::format_timecode(reference->time - player_.origin()).c_str());
            ImGui::SameLine();
            if (cyui::ghostButton(label("Clear").c_str())) frame_lab_.clear_reference();
        } else {
            cyui::textFaint("%s", tr("Pin a frame, move to another one, then compare them.").c_str());
        }
        {
            cyui::ScopedDisabled disabled(!frames);
            if (cyui::iconTextButton(cyui::icon::pin, label("Pin as reference").c_str())) frame_lab_.pin_reference();
        }
        cyui::sectionTitle(tr("Histogram").c_str());
        const auto& histogram = frame_lab_.histogram();
        const auto peak = std::max<std::uint32_t>(1, *std::max_element(histogram.begin(), histogram.end()));
        const auto origin = ImGui::GetCursorScreenPos();
        const ImVec2 size{ImGui::GetContentRegionAvail().x, cyui::dp(90)};
        ImGui::Dummy(size);
        auto* draw = ImGui::GetWindowDrawList();
        draw->AddRectFilled(origin, {origin.x + size.x, origin.y + size.y}, cyui::palette().bg0, cyui::dp(3));
        const float bar = size.x / 256.0f;
        for (int i = 0; i < 256; ++i) {
            const float height = size.y * std::sqrt(static_cast<float>(histogram[static_cast<std::size_t>(i)]) / peak);
            draw->AddRectFilled({origin.x + i * bar, origin.y + size.y - height}, {origin.x + (i + 1) * bar, origin.y + size.y},
                cyui::palette().info);
        }
        ImGui::PushTextWrapPos(0);
        cyui::textFaint("%s", tr("Luma of the view, square-root scale. Gaps or spikes reveal level adjustments.").c_str());
        ImGui::PopTextWrapPos();
    }
    ImGui::EndChild();
}

// ---- Audio ------------------------------------------------------------------------------

void App::page_audio() {
    const auto* media = player_.media_info();
    if (!media) return no_video_state();
    header(tr("Audio"), tr("Spectrogram and level of an audio track. A splice often shows as a vertical break, a change of background "
        "noise or a band that stops abruptly; digital silence and band-limited segments point to another source or codec."));
    std::vector<const lab::StreamInfo*> tracks;
    for (const auto& stream : media->streams)
        if (stream.kind == lab::StreamKind::audio) tracks.push_back(&stream);
    if (tracks.empty()) {
        cyui::emptyState(tr("No audio track").c_str(), tr("This video has no audio to examine.").c_str(), cyui::icon::audio);
        return;
    }
    if (audio_stream_ < 0) audio_stream_ = tracks.front()->index;
    const auto duration = player_.snapshot().duration;
    const auto describe = [&](const lab::StreamInfo& stream) {
        return "#" + std::to_string(stream.index) + " · " + stream.codec + " · " + std::to_string(stream.sample_rate) + " Hz · " +
            std::to_string(stream.channels) + " ch";
    };
    const auto selected = std::ranges::find(tracks, audio_stream_, [](const lab::StreamInfo* s) { return s->index; });
    ImGui::SetNextItemWidth(cyui::dp(260));
    if (ImGui::BeginCombo("##audio-track", selected != tracks.end() ? describe(**selected).c_str() : "")) {
        for (const auto* stream : tracks) {
            if (ImGui::Selectable(describe(*stream).c_str(), stream->index == audio_stream_)) {
                audio_stream_ = stream->index;
                audio_lab_.close();
            }
        }
        ImGui::EndCombo();
    }
    const auto* data = audio_lab_.result();
    if (!data && !audio_lab_.running() && audio_lab_.error().empty()) audio_lab_.compute(player_.file(), audio_stream_, duration);
    ImGui::SameLine();
    if (audio_lab_.running()) {
        cyui::progressBar(audio_lab_.progress(), {cyui::dp(220), 0}, tr("Computing spectrogram").c_str());
        return;
    }
    if (!audio_lab_.error().empty()) {
        cyui::callout(cyui::Tone::error, audio_lab_.error().c_str());
        if (cyui::button(label("Try again").c_str())) audio_lab_.compute(player_.file(), audio_stream_, duration);
        return;
    }
    if (!data) return;
    float range = audio_lab_.range();
    if (cyui::sliderBar("##db-range", &range, 30, 140, (tr("Dynamic range") + " %.0f dB").c_str(), cyui::dp(220))) audio_lab_.set_range(range);
    cyui::helpMarker(tr("Lower it to see only the loudest components, raise it to reveal the noise floor.").c_str());
    cyui::space(4);

    const auto origin_seconds = player_.origin();
    const double span = duration > 0 ? duration : data->column_seconds * static_cast<double>(data->columns());
    const float axis = cyui::dp(52);
    const auto area = ImGui::GetContentRegionAvail();
    const ImVec2 position = ImGui::GetCursorScreenPos();
    const ImVec2 image_min{position.x + axis, position.y};
    const ImVec2 image_max{position.x + area.x, position.y + std::max(cyui::dp(160), area.y * .58f)};
    ImGui::InvisibleButton("##spectrogram", {area.x, image_max.y - image_min.y});
    const bool hovered = ImGui::IsItemHovered();
    auto* draw = ImGui::GetWindowDrawList();
    const auto& palette = cyui::palette();
    draw->AddRectFilled(image_min, image_max, palette.bg0);
    // Place the columns on the media clock, so the playhead and the player agree.
    const double first = data->start - origin_seconds - data->column_seconds / 2;
    const double last = first + data->column_seconds * static_cast<double>(data->columns());
    const auto x_of = [&](double t) { return image_min.x + static_cast<float>(t / span) * (image_max.x - image_min.x); };
    if (audio_lab_.texture())
        draw->AddImage(static_cast<ImTextureID>(reinterpret_cast<std::intptr_t>(audio_lab_.texture())), {x_of(first), image_min.y},
            {x_of(last), image_max.y});
    const double nyquist = data->sample_rate / 2.0;
    for (int i = 0; i <= 4; ++i) {
        const float y = image_max.y - (image_max.y - image_min.y) * static_cast<float>(i) / 4;
        char text[32]{};
        std::snprintf(text, sizeof(text), "%.1f kHz", nyquist * i / 4 / 1000);
        draw->AddText({position.x + cyui::dp(2), y - ImGui::GetTextLineHeight() * (i == 4 ? 0.f : i == 0 ? 1.f : .5f)}, palette.textDim, text);
        draw->AddLine({image_min.x, y}, {image_max.x, y}, cyui::alpha(palette.grid, .5f));
    }
    const float head = x_of(player_.snapshot().position);
    draw->AddLine({head, image_min.y}, {head, image_max.y}, palette.accent, cyui::dp(2));
    if (hovered) {
        const auto mouse = ImGui::GetIO().MousePos;
        const double t = std::clamp((mouse.x - image_min.x) / (image_max.x - image_min.x), 0.0f, 1.0f) * span;
        const double frequency = std::clamp((image_max.y - mouse.y) / (image_max.y - image_min.y), 0.0f, 1.0f) * nyquist;
        const auto column = static_cast<long long>(std::floor((t - first) / data->column_seconds));
        const auto bin = std::min(data->bins - 1, static_cast<int>(frequency / nyquist * data->bins));
        float db = -120;
        if (column >= 0 && static_cast<std::size_t>(column) < data->columns())
            db = data->decibels[static_cast<std::size_t>(column) * data->bins + bin];
        ImGui::SetTooltip("%s  ·  %.0f Hz  ·  %.1f dB", lab::format_timecode(t).c_str(), frequency, db - data->peak_db);
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            player_.play(false);
            player_.seek(t);
        }
    }
    cyui::textFaint("%s", tr("Click to move the player to that moment.").c_str());

    // Level over time.
    if (rms_source_ != data) {
        rms_source_ = data;
        rms_points_.clear();
        for (std::size_t i = 0; i < data->rms.size(); ++i)
            rms_points_.push_back({data->start - origin_seconds + data->column_seconds * static_cast<double>(i), data->rms[i]});
        rms_plot_.x.range = {0, span > 0 ? span : 1};
        rms_plot_.y.range = {-100, 0};
    }
    const auto level_name = tr("Level (dBFS)");
    const std::array series{cyui::PlotSeries{1, level_name.c_str(), rms_points_, cyui::PlotStyle::line, 2}};
    cyui::PlotOptions options;
    options.formatX = [](double value) { return lab::format_timecode(value, false); };
    const auto result = cyui::plot("##rms", rms_plot_, {series.data(), series.size()}, {ImGui::GetContentRegionAvail().x,
        std::max(cyui::dp(100), ImGui::GetContentRegionAvail().y - cyui::dp(4))}, options);
    if (result.hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
        player_.play(false);
        player_.seek(result.mouse.x);
    }
}

} // namespace desktop
