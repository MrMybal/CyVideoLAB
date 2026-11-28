#include "app.hpp"
#if CYVIDEOLAB_DESKTOP_MCP
#include "mcp_server.hpp"
#endif

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>

namespace desktop {

namespace fs = std::filesystem;

namespace {

const char* stream_kind(lab::StreamKind kind) {
    switch (kind) {
    case lab::StreamKind::video: return "Video";
    case lab::StreamKind::audio: return "Audio";
    case lab::StreamKind::subtitle: return "Subtitles";
    case lab::StreamKind::data: return "Data";
    case lab::StreamKind::attachment: return "Attachment";
    case lab::StreamKind::other: break;
    }
    return "Other";
}

const char* event_kind(lab::TimelineEventKind kind) {
    switch (kind) {
    case lab::TimelineEventKind::scene_change: return "Scene change";
    case lab::TimelineEventKind::exact_duplicate: return "Exact duplicate";
    case lab::TimelineEventKind::freeze: return "Frozen picture";
    case lab::TimelineEventKind::presentation_gap: return "Timestamp gap";
    }
    return "Event";
}

const char* event_help(lab::TimelineEventKind kind) {
    switch (kind) {
    case lab::TimelineEventKind::scene_change: return "A large luma difference between consecutive frames: a cut or a splice point.";
    case lab::TimelineEventKind::exact_duplicate: return "Consecutive frames identical at the analysis resolution: repeated frames can hide a cut or a frame-rate change.";
    case lab::TimelineEventKind::freeze: return "A run of nearly unchanged frames: a still, a paused source or padding.";
    case lab::TimelineEventKind::presentation_gap: return "The presentation time jumps beyond the usual frame interval: frames may have been removed.";
    }
    return "";
}

std::string timecode(double presentation, double origin) {
    return std::isfinite(presentation) ? lab::format_timecode(presentation - origin) : std::string("—");
}

double seconds(const std::optional<lab::Timestamp>& value) {
    if (!value) return no_time;
    const auto t = value->seconds();
    return std::isfinite(t) ? t : no_time;
}

std::string rational(const lab::Rational& value) {
    if (value.denominator == 0) return "—";
    return std::to_string(value.numerator) + "/" + std::to_string(value.denominator);
}

// A page title with an optional subtitle on the next line.
void page_header(const char* title, const char* subtitle = nullptr) {
    cyui::heading(title, 1);
    if (subtitle && *subtitle) {
        ImGui::PushTextWrapPos(0);
        cyui::textDim("%s", subtitle);
        ImGui::PopTextWrapPos();
    }
    cyui::space(6);
}

// Wrapped secondary text.
void paragraph(const std::string& text) {
    ImGui::PushTextWrapPos(0);
    cyui::textDim("%s", text.c_str());
    ImGui::PopTextWrapPos();
}

void step_card(int number, const char* title, const char* text) {
    auto* draw = ImGui::GetWindowDrawList();
    const auto& palette = cyui::palette();
    const auto origin = ImGui::GetCursorScreenPos();
    const float radius = cyui::dp(13);
    draw->AddCircleFilled({origin.x + radius, origin.y + radius}, radius, cyui::alpha(palette.accent, .18f));
    const auto digit = std::to_string(number);
    cyui::centredText(draw, origin, {origin.x + radius * 2, origin.y + radius * 2}, palette.accent, digit.c_str());
    ImGui::SetCursorScreenPos({origin.x + radius * 2 + cyui::dp(10), origin.y});
    ImGui::BeginGroup();
    {
        cyui::ScopedFont bold(cyui::boldFont());
        ImGui::TextUnformatted(tr(title).c_str());
    }
    ImGui::PushTextWrapPos(0);
    cyui::textDim("%s", tr(text).c_str());
    ImGui::PopTextWrapPos();
    ImGui::EndGroup();
    cyui::space(4);
}

// A selectable table row spanning all columns; true when clicked.
bool row_selectable(const char* id, bool selected) {
    return ImGui::Selectable(id, selected, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap);
}

constexpr ImGuiTableFlags list_table = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_BordersOuterH |
    ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable | ImGuiTableFlags_SizingStretchProp;

} // namespace

// ---- Shared helpers -------------------------------------------------------------

int App::video_stream() const {
    if (player_.video_index() >= 0) return player_.video_index();
    if (const auto* media = player_.media_info()) {
        for (const auto& stream : media->streams)
            if (stream.kind == lab::StreamKind::video && !stream.attached_picture) return stream.index;
    }
    return 0;
}

std::vector<DetectorView> App::detectors() const {
    std::vector<DetectorView> result;
    constexpr std::array tools{lab::AnalysisTool::face_swap, lab::AnalysisTool::lip_sync,
        lab::AnalysisTool::object_removal, lab::AnalysisTool::double_compression};
    const auto* report = document_ ? document_->report.get() : nullptr;
    const bool plugins_only = report && report->base.detectors.empty() && !report->plugins.empty();
    const auto fill = [](DetectorView& entry, const auto& data) {
        entry.status = data.status;
        entry.detail = data.detail;
        entry.method = data.method;
        entry.method_version = data.method_version;
        entry.limitations = data.limitations;
        entry.settings = data.settings;
        entry.summary = data.summary;
        entry.observations = data.observations;
        entry.alerts = static_cast<std::size_t>(std::ranges::count_if(data.observations,
            [](const lab::ReportObservation& hit) { return hit.alert; }));
    };
    for (std::size_t i = 0; !plugins_only && i < tools.size(); ++i) {
        DetectorView entry;
        entry.id = std::string(lab::report_tool_name(tools[i]));
        entry.title = view::detector_title(entry.id);
        entry.colour = static_cast<int>(result.size() % 12);
        if (report) {
            const auto it = std::ranges::find(report->base.detectors, tools[i], &lab::DetectorReport::tool);
            if (it != report->base.detectors.end()) {
                fill(entry, *it);
                entry.models = it->models;
            }
        }
        result.push_back(std::move(entry));
    }
    if (report) {
        for (const auto& plugin : report->plugins) {
            DetectorView entry;
            entry.id = plugin.plugin.id;
            entry.title = plugin.plugin.name.empty() ? plugin.plugin.id : plugin.plugin.name;
            entry.plugin = &plugin.plugin;
            entry.models = plugin.plugin.models;
            entry.colour = static_cast<int>(result.size() % 12);
            fill(entry, plugin);
            result.push_back(std::move(entry));
        }
    }
    return result;
}

std::vector<lab::ModelSpec> App::known_models() const {
    std::vector<lab::ModelSpec> models;
#if CYVIDEOLAB_HAS_FACE_SWAP || CYVIDEOLAB_HAS_LIP_SYNC
    models.push_back(lab::yunet_model());
#endif
#if CYVIDEOLAB_HAS_LIP_SYNC
    models.push_back(lab::face_landmark_model());
#endif
#if CYVIDEOLAB_HAS_FACE_SWAP
    models.push_back(lab::face_swap_model());
#endif
    for (const auto& plugin : plugins_)
        for (const auto& model : plugin.info().models) models.push_back(model);
    return models;
}

bool App::model_present(const lab::ModelSpec& model) const {
    const auto* weight = hub_weight(model);
    return weight && (weight->legacy || (weight->resolution && weight->resolution->ready()));
}

const HubWeight* App::hub_weight(const lab::ModelSpec& model) const {
    const auto& catalog = hub_catalog_.result();
    if (!catalog) return nullptr;
    const auto found = std::ranges::find_if(catalog->weights, [&](const HubWeight& weight) {
        return weight.id == model.id && weight.version == model.version && weight.sha256 == model.sha256;
    });
    return found == catalog->weights.end() ? nullptr : &*found;
}

void App::no_video_state() {
    cyui::emptyState(tr("No video open").c_str(), tr("Open a video (Ctrl+O) or drop a file in the window.").c_str(),
        cyui::icon::video);
}

void App::no_report_state() {
    cyui::callout(cyui::Tone::info, tr("This video has not been analyzed yet. Run the analysis (Ctrl+R) or open a "
        "saved JSON report (Ctrl+I) to see the detector results.").c_str());
    cyui::space(2);
    {
        cyui::ScopedDisabled disabled(busy() || dialog_open_);
        if (cyui::iconTextButton(cyui::icon::play, label("Run the analysis").c_str(), cyui::Variant::primary)) analyze();
        ImGui::SameLine();
        if (cyui::iconTextButton(cyui::icon::importFile, label("Open a report...").c_str())) dialog(Dialog::import_report);
    }
}

std::vector<ProvenanceHint> App::provenance_hints() const {
    std::vector<ProvenanceHint> hints;
    const auto* media = player_.media_info();
    if (!media) return hints;
    const auto lower = [](std::string text) {
        std::ranges::transform(text, text.begin(), [](char ch) { return static_cast<char>(std::tolower(static_cast<unsigned char>(ch))); });
        return text;
    };
    // Content Credentials.
    bool c2pa = false;
    if (const auto& scan = inspection_.container.result(); scan && scan->structure) {
        for (const auto& element : scan->structure->elements)
            c2pa = c2pa || element.name == "uuid (C2PA)" || element.name == "jumb" || lower(element.name) == "c2pa";
    }
    const auto visit_tags = [&](const auto& action) {
        for (const auto& tag : media->tags) action(tag);
        for (const auto& stream : media->streams)
            for (const auto& tag : stream.tags) action(tag);
    };
    visit_tags([&](const lab::Tag& tag) { c2pa = c2pa || lower(tag.key).find("c2pa") != std::string::npos; });
    if (c2pa) {
        hints.push_back({tr("Content Credentials (C2PA) present"), tr("The file carries a signed provenance manifest. Check it "
            "with a C2PA verifier: it can name the generator or the editing software."), cyui::Tone::info});
    }
    // Device tags.
    std::string device;
    visit_tags([&](const lab::Tag& tag) {
        const auto key = lower(tag.key);
        const bool camera = key == "make" || key == "model" || key.ends_with(".make") || key.ends_with(".model") ||
            key.ends_with(".manufacturer") || key == "manufacturer";
        if (camera && !tag.value.empty() && device.find(tag.value) == std::string::npos)
            device += (device.empty() ? "" : " · ") + tag.value;
    });
    if (!device.empty()) {
        hints.push_back({tr("Camera tags") + ": " + device, tr("Device tags support a camera origin, but any tool can write them: "
            "compare them with the claimed device."), cyui::Tone::success});
    } else {
        hints.push_back({tr("No camera make or model tag"), tr("Camera originals usually record the device. Without it, the file "
            "was written or rewritten by software."), cyui::Tone::neutral});
    }
    // Default output formats of video generators.
    const auto video = std::ranges::find(media->streams, video_stream(), &lab::StreamInfo::index);
    const auto& packets = inspection_.packets.result();
    if (video != media->streams.end() && packets) {
        const auto stream = std::ranges::find(packets->streams, video->index, &StreamPackets::stream);
        const auto frames = stream != packets->streams.end() ? stream->count : 0;
        const double fps = video->average_frame_rate.value();
        struct Preset { const char* name; double fps; std::uint64_t frames; std::array<std::pair<int, int>, 4> sizes; };
        constexpr std::array<Preset, 3> presets{{
            {"Wan 2.1 / 2.2", 16, 81, {{{832, 480}, {480, 832}, {1280, 720}, {720, 1280}}}},
            {"CogVideoX", 8, 49, {{{720, 480}, {480, 720}, {720, 480}, {720, 480}}}},
            {"HunyuanVideo", 24, 129, {{{1280, 720}, {720, 1280}, {960, 544}, {544, 960}}}},
        }};
        for (const auto& preset : presets) {
            const bool size = std::ranges::any_of(preset.sizes, [&](const auto& item) {
                return item.first == video->width && item.second == video->height;
            });
            if (std::abs(fps - preset.fps) < .01 && frames == preset.frames && size) {
                char text[160]{};
                std::snprintf(text, sizeof(text), "%d × %d, %llu %s, %.0f fps", video->width, video->height,
                    static_cast<unsigned long long>(frames), tr("frames").c_str(), fps);
                hints.push_back({tr("Format of a known video generator") + ": " + preset.name, std::string(text) + ". " +
                    tr("This is the default output of the generator. Re-encoding keeps the format, so it is a hint, not a proof."),
                    cyui::Tone::warning});
            }
        }
    }
    return hints;
}

// ---- Start page -------------------------------------------------------------------

void App::page_home() {
    const float width = std::min(ImGui::GetContentRegionAvail().x, cyui::dp(860));
    const float indent = std::max(0.0f, (ImGui::GetContentRegionAvail().x - width) / 2);
    cyui::space(18);
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + indent);
    ImGui::BeginGroup();
    ImGui::PushItemWidth(width);
    cyui::overline(tr("FORENSIC VIDEO ANALYSIS").c_str());
    cyui::heading(tr("Examine a video for signs of manipulation").c_str(), 1);
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width);
    cyui::textDim("%s", tr("CyVideoLab inspects the container, the packet and GOP structure and the timeline of a video, "
        "then runs detectors for face-swap, lip-sync, object removal and H.264 recompression. Every result points to "
        "a moment you can examine frame by frame.").c_str());
    ImGui::PopTextWrapPos();
    cyui::space(10);
    {
        cyui::ScopedDisabled disabled(busy() || dialog_open_);
        if (cyui::iconTextButton(cyui::icon::openFile, label("Open a video...").c_str(), cyui::Variant::primary,
            cyui::dp(190, 34))) dialog(Dialog::video);
    }
    ImGui::SameLine();
    cyui::kbd("Ctrl+O");
    ImGui::SameLine();
    cyui::textFaint("%s", tr("or drop an MP4, MOV, MKV or WebM file in the window").c_str());
    cyui::space(14);

    if (ImGui::BeginTable("home-columns", 2, ImGuiTableFlags_SizingStretchSame, {width, 0})) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        if (cyui::beginCard("recent", tr("Recent videos").c_str(), 0)) {
            if (recent_.empty()) cyui::textFaint("%s", tr("The videos you open appear here.").c_str());
            for (std::size_t i = 0; i < recent_.size(); ++i) {
                const auto& file = recent_[i];
                std::error_code error;
                const bool exists = fs::is_regular_file(file, error);
                ImGui::PushID(static_cast<int>(i));
                const cyui::ScopedDisabled missing(!exists || busy());
                const auto name = std::string(cyui::icon::video) + "  " + utf8(file.filename());
                if (ImGui::Selectable(name.c_str())) open_video(file);
                cyui::tooltip(utf8(file).c_str());
                ImGui::PopID();
            }
        }
        cyui::endCard();
        cyui::space(6);
        if (cyui::beginCard("models", tr("Detection models").c_str(), 0)) {
            const auto models = known_models();
            std::size_t present = 0;
            for (const auto& model : models) present += model_present(model) ? 1 : 0;
            if (models.empty()) {
                cyui::textFaint("%s", tr("This build has no detector that needs model weights.").c_str());
            } else {
                cyui::badge((std::to_string(present) + " / " + std::to_string(models.size())).c_str(),
                    present == models.size() ? cyui::Tone::success : cyui::Tone::warning);
                ImGui::SameLine();
                ImGui::PushTextWrapPos(0);
                cyui::textDim("%s", tr(present == models.size() ? "All model weights are installed." :
                    "Open Models to check the shared weights.").c_str());
                ImGui::PopTextWrapPos();
                if (cyui::button(label("Manage models").c_str())) page_ = Page::models;
            }
        }
        cyui::endCard();
        ImGui::TableNextColumn();
        if (cyui::beginCard("workflow", tr("How it works").c_str(), 0)) {
            step_card(1, "Open", "Open a video. CyVideoLab hashes it and reads its container, tracks and packets right away.");
            step_card(2, "Analyze", "Run the detectors (Ctrl+R). Missing model weights are reported, never guessed.");
            step_card(3, "Examine", "Go through the alerts with N and P. Each one shows the flagged frame, region and measurement.");
            step_card(4, "Report", "Save the versioned JSON report. It is tied to the video by its SHA-256.");
        }
        cyui::endCard();
        ImGui::EndTable();
    }
    ImGui::PopItemWidth();
    ImGui::EndGroup();
}

// ---- Overview -----------------------------------------------------------------------

void App::page_overview() {
    const auto* media = player_.media_info();
    if (!media) return no_video_state();
    const auto name = utf8(player_.file().filename());
    const auto path = utf8(player_.file());
    page_header(name.c_str(), path.c_str());

    if (job_ == Job::analyzing) {
        cyui::spinner("analysis", 7);
        ImGui::SameLine();
        cyui::textDim("%s", tr("The detectors are running. Results appear here when they finish.").c_str());
        cyui::space(4);
    } else if (!document_) {
        no_report_state();
        cyui::space(6);
    }

    const auto views = detectors();
    std::size_t alerts = 0, observations = 0, ran = 0;
    for (const auto& entry : views) {
        alerts += entry.alerts;
        observations += entry.observations.size();
        ran += entry.status == lab::AnalysisStatus::completed ? 1 : 0;
    }
    const auto origin = player_.origin();

    if (ImGui::BeginTable("overview-columns", 2, ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("left", ImGuiTableColumnFlags_WidthStretch, 1.6f);
        ImGui::TableSetupColumn("right", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableNextRow();
        ImGui::TableNextColumn();

        // Verdict.
        if (document_) {
            const auto tone = alerts ? cyui::Tone::warning : cyui::Tone::success;
            if (cyui::beginCard("verdict", tr("Summary").c_str(), 0, tone)) {
                {
                    cyui::ScopedFont big(cyui::boldFont(), 2.0f);
                    cyui::textColoured(cyui::toneColour(tone), "%zu", alerts);
                }
                ImGui::SameLine();
                ImGui::BeginGroup();
                cyui::space(4);
                ImGui::TextUnformatted(tr(alerts == 1 ? "alert to examine" : "alerts to examine").c_str());
                cyui::textDim("%zu %s · %zu / %zu %s", observations, tr("observations").c_str(), ran, views.size(),
                    tr("detectors completed").c_str());
                ImGui::EndGroup();
                paragraph(tr(alerts ? "Examine each alert in context before drawing a conclusion. An alert is compatible "
                    "with a manipulation; it does not prove one." : "No detector raised an alert. This does not prove the video is "
                    "authentic: check the detector coverage below."));
                if (alerts) {
                    if (cyui::iconTextButton(cyui::icon::forward, label("Examine the first alert").c_str(), cyui::Variant::primary)) {
                        go(Page::review);
                        forensic_.set_alerts_only(true);
                        forensic_.set_tool_filter({});
                        forensic_.clear_selection();
                        player_.seek(0);
                        forensic_.step_observation(1, player_);
                    }
                }
            }
            cyui::endCard();
            cyui::space(6);
        }

        // Detector cards.
        cyui::sectionTitle(tr("Detectors").c_str());
        for (const auto& entry : views) {
            ImGui::PushID(entry.id.c_str());
            const auto tone = entry.alerts ? cyui::Tone::warning : cyui::Tone::neutral;
            if (cyui::beginCard("detector", nullptr, 0, tone)) {
                cyui::statusDot(cyui::categorical(entry.colour));
                ImGui::SameLine();
                {
                    cyui::ScopedFont bold(cyui::boldFont());
                    ImGui::TextUnformatted(entry.title.c_str());
                }
                ImGui::SameLine();
                cyui::badge(view::status_caption(entry.status).c_str(), view::status_tone(entry.status));
                if (entry.alerts) {
                    ImGui::SameLine();
                    cyui::badge((std::to_string(entry.alerts) + " " + tr(entry.alerts == 1 ? "alert" : "alerts")).c_str(),
                        cyui::Tone::warning);
                } else if (!entry.observations.empty()) {
                    ImGui::SameLine();
                    cyui::badge((std::to_string(entry.observations.size()) + " " + tr("measurements")).c_str(), cyui::Tone::info);
                }
                const auto description = view::detector_description(entry.id);
                if (!description.empty()) paragraph(description);
                if (const auto reliability = reliability_text(entry.id); !reliability.empty()) {
                    ImGui::PushTextWrapPos(0);
                    cyui::textFaint("%s %s", cyui::icon::info, reliability.c_str());
                    ImGui::PopTextWrapPos();
                }
                if (!entry.detail.empty()) {
                    ImGui::PushTextWrapPos(0);
                    cyui::textColoured(cyui::toneColour(entry.status == lab::AnalysisStatus::failed ? cyui::Tone::error :
                        cyui::Tone::info), "%s", view::report_text(entry.detail).c_str());
                    ImGui::PopTextWrapPos();
                }
                if (!entry.observations.empty()) {
                    if (cyui::button(label("Show observations").c_str())) {
                        go(Page::review);
                        forensic_.set_tool_filter(entry.id);
                        if (!entry.alerts) forensic_.set_alerts_only(false);
                        forensic_.clear_selection();
                    }
                    ImGui::SameLine();
                }
                if (cyui::ghostButton(label("Details").c_str())) {
                    selected_detector_ = entry.id;
                    go(Page::detectors);
                }
            }
            cyui::endCard();
            ImGui::PopID();
            cyui::space(4);
        }

        // Main alerts.
        if (alerts) {
            cyui::sectionTitle(tr("Alerts").c_str());
            struct AlertRow { double time; const DetectorView* detector; std::size_t index; };
            std::vector<AlertRow> rows;
            for (const auto& entry : views) {
                for (std::size_t i = 0; i < entry.observations.size(); ++i) {
                    const auto& hit = entry.observations[i];
                    if (!hit.alert) continue;
                    const auto t = hit.start.seconds ? *hit.start.seconds : hit.start.pts ? hit.start.pts->seconds() : no_time;
                    rows.push_back({t, &entry, i});
                }
            }
            std::ranges::stable_sort(rows, [](const AlertRow& a, const AlertRow& b) {
                return std::isfinite(a.time) != std::isfinite(b.time) ? std::isfinite(a.time) : a.time < b.time;
            });
            const auto shown = std::min<std::size_t>(rows.size(), 12);
            if (ImGui::BeginTable("alert-table", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH)) {
                ImGui::TableSetupColumn(tr("Time").c_str(), ImGuiTableColumnFlags_WidthFixed, cyui::dp(90));
                ImGui::TableSetupColumn(tr("Detector").c_str(), ImGuiTableColumnFlags_WidthFixed, cyui::dp(170));
                ImGui::TableSetupColumn(tr("Measurement").c_str(), ImGuiTableColumnFlags_WidthStretch);
                ImGui::TableHeadersRow();
                for (std::size_t i = 0; i < shown; ++i) {
                    const auto& row = rows[i];
                    const auto& hit = row.detector->observations[row.index];
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::PushID(static_cast<int>(i));
                    const auto time = timecode(row.time, origin);
                    if (row_selectable(("##alert" + time).c_str(), false)) review_observation(row.detector->id, row.index);
                    ImGui::SameLine();
                    cyui::textMono("%s", time.c_str());
                    ImGui::TableNextColumn();
                    cyui::statusDot(cyui::categorical(row.detector->colour));
                    ImGui::SameLine();
                    ImGui::TextUnformatted(row.detector->title.c_str());
                    ImGui::TableNextColumn();
                    std::string text = view::observation_kind(hit.kind);
                    if (!hit.metrics.empty())
                        text += " · " + view::metric_name(hit.metrics.front().name) + " " + view::metric_value(hit.metrics.front());
                    ImGui::TextUnformatted(text.c_str());
                    ImGui::PopID();
                }
                ImGui::EndTable();
            }
            if (rows.size() > shown) cyui::textFaint("%s %zu", tr("More alerts in Review:").c_str(), rows.size() - shown);
        }

        ImGui::TableNextColumn();

        // File identity.
        if (cyui::beginCard("identity", tr("File identity").c_str(), 0)) {
            if (cyui::beginProperties("identity-properties", 110)) {
                const auto& hash = inspection_.hash.result();
                std::error_code error;
                const auto size = hash ? hash->size : fs::file_size(player_.file(), error);
                cyui::property(tr("Size").c_str());
                ImGui::Text("%s", format_bytes(size).c_str());
                cyui::tooltip((std::to_string(size) + " " + tr("bytes")).c_str());
                cyui::property("SHA-256");
                const std::string sha = hash ? hash->sha256 : document_ ? document_->report->base.sha256 : std::string{};
                if (!sha.empty()) {
                    cyui::textMono("%s…%s", sha.substr(0, 12).c_str(), sha.substr(sha.size() - 6).c_str());
                    cyui::tooltip(sha.c_str());
                    ImGui::SameLine();
                    if (cyui::iconButton(cyui::icon::copy, tr("Copy the SHA-256").c_str())) copy_text(sha, "SHA-256");
                } else if (inspection_.hash.running()) {
                    cyui::spinner("hash", 5);
                    ImGui::SameLine();
                    cyui::textFaint("%s", tr("Computing").c_str());
                } else {
                    cyui::textFaint("%s", inspection_.hash.error().empty() ? "—" : inspection_.hash.error().c_str());
                }
                cyui::property(tr("Container").c_str());
                ImGui::TextUnformatted(media->format.c_str());
                cyui::tooltip(media->format_description.c_str());
                cyui::property(tr("Duration").c_str());
                cyui::textMono("%s", media->duration_seconds ? format_seconds(*media->duration_seconds).c_str() : "—");
                if (media->start_seconds && *media->start_seconds != 0) {
                    cyui::property(tr("Start time").c_str());
                    cyui::textMono("%s", format_seconds(*media->start_seconds).c_str());
                }
                if (media->duration_seconds && *media->duration_seconds > 0) {
                    cyui::property(tr("Overall bitrate").c_str());
                    ImGui::Text("%.0f kbit/s", static_cast<double>(size) * 8 / 1000 / *media->duration_seconds);
                }
                for (const auto& stream : media->streams) {
                    ImGui::PushID(stream.index);
                    cyui::property((tr(stream_kind(stream.kind)) + " #" + std::to_string(stream.index)).c_str());
                    if (stream.kind == lab::StreamKind::video)
                        ImGui::Text("%s · %d × %d · %.3g fps", stream.codec.c_str(), stream.width, stream.height,
                            stream.average_frame_rate.value());
                    else if (stream.kind == lab::StreamKind::audio)
                        ImGui::Text("%s · %d Hz · %d ch", stream.codec.c_str(), stream.sample_rate, stream.channels);
                    else
                        ImGui::TextUnformatted(stream.codec.c_str());
                    ImGui::PopID();
                }
                cyui::endProperties();
            }
            if (cyui::ghostButton(label("All metadata").c_str())) go(Page::metadata);
        }
        cyui::endCard();
        cyui::space(6);

        // Origin traces.
        if (cyui::beginCard("traces", tr("Software traces").c_str(), 0)) {
            const auto& scan = inspection_.container.result();
            if (inspection_.container.running()) {
                cyui::spinner("traces", 5);
                ImGui::SameLine();
                cyui::textFaint("%s", tr("Reading container").c_str());
            } else if (!scan || scan->traces.empty()) {
                cyui::textFaint("%s", tr("No encoder or muxer name is recorded in the file.").c_str());
            } else {
                for (const auto& trace : scan->traces) {
                    cyui::textMono("%s", trace.value.c_str());
                    cyui::tooltip(trace.location.c_str());
                }
                paragraph(tr("Encoder and muxer names show which software wrote the file last. An editing tool here means "
                    "the file is not a camera original."));
            }
        }
        cyui::endCard();
        cyui::space(6);

        // Provenance.
        if (cyui::beginCard("provenance", tr("Provenance").c_str(), 0)) {
            if (inspection_.container.running() || inspection_.packets.running()) {
                cyui::spinner("provenance", 5);
                ImGui::SameLine();
                cyui::textFaint("%s", tr("Reading container").c_str());
            } else {
                for (const auto& hint : provenance_hints()) {
                    cyui::statusDot(cyui::toneColour(hint.tone));
                    ImGui::SameLine();
                    {
                        cyui::ScopedFont bold(cyui::boldFont());
                        ImGui::PushTextWrapPos(0);
                        ImGui::TextUnformatted(hint.title.c_str());
                        ImGui::PopTextWrapPos();
                    }
                    paragraph(hint.detail);
                    cyui::space(2);
                }
            }
        }
        cyui::endCard();
        cyui::space(6);

        // Stream integrity.
        if (cyui::beginCard("integrity", tr("Stream integrity").c_str(), 0)) {
            const auto& scan = inspection_.packets.result();
            if (inspection_.packets.running()) {
                const auto progress = inspection_.packets.progress();
                cyui::progressBar(progress, {-1, 0}, tr("Reading packets").c_str());
            } else if (!scan) {
                cyui::textFaint("%s", inspection_.packets.error().empty() ? "—" : inspection_.packets.error().c_str());
            } else if (cyui::beginProperties("integrity-properties", 150)) {
                std::uint64_t corrupt = 0, regressions = 0, missing = 0;
                for (const auto& stream : scan->streams) {
                    corrupt += stream.corrupt;
                    regressions += stream.dts_regressions;
                    missing += stream.missing_pts;
                }
                const auto row = [](const char* name, std::uint64_t value, const char* help) {
                    cyui::property(tr(name).c_str(), tr(help).c_str());
                    if (value) cyui::textColoured(cyui::palette().warning, "%llu", static_cast<unsigned long long>(value));
                    else cyui::textColoured(cyui::palette().success, "0");
                };
                cyui::property(tr("Packets").c_str());
                ImGui::Text("%zu%s", scan->rows.size(), scan->truncated ? "+" : "");
                row("Corrupt packets", corrupt, "Packets the demuxer flagged as corrupt.");
                row("DTS regressions", regressions, "Decoding timestamps going backwards: a sign of splicing or a broken mux.");
                row("Packets without PTS", missing, "Packets without a presentation time.");
                if (const auto stream = std::ranges::find(scan->streams, video_stream(), &StreamPackets::stream);
                    stream != scan->streams.end()) {
                    cyui::property(tr("Key frame interval").c_str(), tr("Mean and maximum time between key frames of the video track.").c_str());
                    ImGui::Text("%s / %s", format_seconds(stream->mean_key_interval).c_str(), format_seconds(stream->max_key_interval).c_str());
                }
                cyui::endProperties();
            }
            if (cyui::ghostButton(label("Packets and GOP").c_str())) go(Page::packets);
            ImGui::SameLine();
            if (cyui::ghostButton(label("Temporal events").c_str())) go(Page::events);
        }
        cyui::endCard();
        ImGui::EndTable();
    }
}

// ---- Review -------------------------------------------------------------------------

void App::page_review(ImVec2 size) {
    forensic_.draw("video-evidence", player_, size);
}

// ---- Detectors ----------------------------------------------------------------------

void App::page_detectors() {
    page_header(tr("Detectors").c_str(), tr("What each detector measures, its settings, its limits and every observation it returned.").c_str());
    if (!document_) {
        no_report_state();
        cyui::space(6);
    }
    const auto views = detectors();
    if (views.empty()) return;
    auto selected = std::ranges::find(views, selected_detector_, &DetectorView::id);
    if (selected == views.end()) {
        selected = views.begin();
        selected_detector_ = selected->id;
    }
    const float list_width = cyui::dp(250);
    if (ImGui::BeginChild("detector-list", {list_width, 0}, ImGuiChildFlags_Borders)) {
        for (const auto& entry : views) {
            ImGui::PushID(entry.id.c_str());
            if (ImGui::Selectable("##detector", entry.id == selected_detector_, ImGuiSelectableFlags_AllowOverlap,
                {0, ImGui::GetTextLineHeight() * 2 + cyui::dp(6)})) selected_detector_ = entry.id;
            const auto min = ImGui::GetItemRectMin();
            auto* draw = ImGui::GetWindowDrawList();
            const auto& palette = cyui::palette();
            draw->AddCircleFilled({min.x + cyui::dp(8), min.y + cyui::dp(3) + ImGui::GetTextLineHeight() / 2}, cyui::dp(4),
                cyui::categorical(entry.colour));
            draw->AddText({min.x + cyui::dp(20), min.y + cyui::dp(3)}, palette.text, entry.title.c_str());
            auto status = view::status_caption(entry.status);
            if (entry.alerts) status += " · " + std::to_string(entry.alerts) + " " + tr(entry.alerts == 1 ? "alert" : "alerts");
            draw->AddText({min.x + cyui::dp(20), min.y + cyui::dp(3) + ImGui::GetTextLineHeight()},
                entry.alerts ? palette.warning : cyui::toneColour(view::status_tone(entry.status)), status.c_str());
            ImGui::PopID();
        }
    }
    ImGui::EndChild();
    ImGui::SameLine(0, cyui::dp(10));
    if (ImGui::BeginChild("detector-detail", {0, 0}, ImGuiChildFlags_None)) {
        const auto& entry = *selected;
        cyui::heading(entry.title.c_str(), 2);
        cyui::badge(view::status_caption(entry.status).c_str(), view::status_tone(entry.status));
        ImGui::SameLine();
        cyui::textDim("%s", view::status_explanation(entry.status).c_str());
        if (!entry.detail.empty())
            cyui::callout(entry.status == lab::AnalysisStatus::failed ? cyui::Tone::error : cyui::Tone::info,
                view::report_text(entry.detail).c_str());
        if (const auto description = view::detector_description(entry.id); !description.empty()) {
            cyui::space(2);
            paragraph(description);
        }
        if (entry.plugin) {
            cyui::space(2);
            cyui::textDim("%s %s · %s %s", tr("Plugin").c_str(), entry.plugin->version.c_str(), tr("Licence").c_str(),
                entry.plugin->license_spdx.c_str());
        }
        if (const auto* measured = reliability(entry.id)) {
            cyui::space(4);
            const auto tone = measured->negative_with_alert ? cyui::Tone::warning : cyui::Tone::success;
            if (cyui::beginCard("reliability", tr("Measured reliability").c_str(), 0, tone)) {
                if (cyui::beginProperties("reliability-properties", 260)) {
                    cyui::property(tr("Videos without this manipulation").c_str());
                    ImGui::Text("%zu", measured->negative_measured);
                    cyui::property(tr("...of which raised an alert").c_str());
                    cyui::textColoured(cyui::toneColour(tone), "%zu (%zu %s)", measured->negative_with_alert,
                        measured->negative_alerts, tr("alerts").c_str());
                    cyui::property(tr("Known manipulations detected").c_str());
                    ImGui::Text("%zu / %zu", measured->positive_detected, measured->positive_measured);
                    cyui::endProperties();
                }
                paragraph(reliability_text(entry.id));
                cyui::textFaint("%s · %zu %s · %s", reliability_corpus_.c_str(), reliability_videos_, tr("videos").c_str(),
                    reliability_date_.c_str());
            }
            cyui::endCard();
        }
        cyui::space(4);
        if (cyui::beginSection(label("Results").c_str(), true)) {
            if (cyui::beginProperties("detector-summary", 190)) {
                cyui::property(tr("Observations").c_str());
                ImGui::Text("%zu", entry.observations.size());
                cyui::property(tr("Alerts").c_str());
                ImGui::Text("%zu", entry.alerts);
                for (const auto& metric : entry.summary) {
                    cyui::property(view::metric_name(metric.name).c_str());
                    cyui::textMono("%s", view::metric_value(metric).c_str());
                }
                cyui::endProperties();
            }
            cyui::endSection();
        }
        if (!entry.observations.empty() && cyui::beginSection(label("Observation list").c_str(), true)) {
            const auto origin = player_.origin();
            std::size_t columns = 1;
            for (const auto& hit : entry.observations) columns = std::max(columns, hit.metrics.size());
            columns = std::min<std::size_t>(columns, 5);
            const float height = std::min(cyui::dp(360), (ImGui::GetTextLineHeightWithSpacing() + cyui::dp(4)) *
                static_cast<float>(entry.observations.size() + 1) + cyui::dp(8));
            if (ImGui::BeginTable("observation-table", static_cast<int>(4 + columns), list_table, {0, height})) {
                ImGui::TableSetupScrollFreeze(0, 1);
                ImGui::TableSetupColumn("#", ImGuiTableColumnFlags_WidthFixed, cyui::dp(40));
                ImGui::TableSetupColumn(tr("Start").c_str(), ImGuiTableColumnFlags_WidthFixed, cyui::dp(80));
                ImGui::TableSetupColumn(tr("End").c_str(), ImGuiTableColumnFlags_WidthFixed, cyui::dp(80));
                ImGui::TableSetupColumn(tr("Result").c_str(), ImGuiTableColumnFlags_WidthFixed, cyui::dp(80));
                const auto& first = entry.observations.front();
                for (std::size_t c = 0; c < columns; ++c) {
                    const auto name = c < first.metrics.size() ? view::metric_name(first.metrics[c].name) : std::string(" ");
                    ImGui::TableSetupColumn((name + "##m" + std::to_string(c)).c_str());
                }
                ImGui::TableHeadersRow();
                ImGuiListClipper clip;
                clip.Begin(static_cast<int>(entry.observations.size()));
                while (clip.Step()) {
                    for (int i = clip.DisplayStart; i < clip.DisplayEnd; ++i) {
                        const auto& hit = entry.observations[static_cast<std::size_t>(i)];
                        ImGui::TableNextRow();
                        ImGui::TableNextColumn();
                        ImGui::PushID(i);
                        if (row_selectable(std::to_string(i + 1).c_str(), false))
                            review_observation(entry.id, static_cast<std::size_t>(i));
                        cyui::tooltip(tr("Open in Review").c_str());
                        ImGui::TableNextColumn();
                        const auto start = hit.start.seconds ? *hit.start.seconds : hit.start.pts ? hit.start.pts->seconds() : no_time;
                        const auto end = hit.end.seconds ? *hit.end.seconds : hit.end.pts ? hit.end.pts->seconds() : no_time;
                        cyui::textMono("%s", timecode(start, origin).c_str());
                        ImGui::TableNextColumn();
                        cyui::textMono("%s", timecode(end, origin).c_str());
                        ImGui::TableNextColumn();
                        if (hit.alert) cyui::textColoured(cyui::palette().warning, "%s", tr("Alert").c_str());
                        else cyui::textDim("%s", tr("Measurement").c_str());
                        for (std::size_t c = 0; c < columns; ++c) {
                            ImGui::TableNextColumn();
                            if (c < hit.metrics.size()) cyui::textMono("%s", view::metric_value(hit.metrics[c]).c_str());
                        }
                        ImGui::PopID();
                    }
                }
                ImGui::EndTable();
            }
            cyui::textFaint("%s", tr("Click a row to open it in Review.").c_str());
            cyui::endSection();
        }
        if (!entry.settings.empty() && cyui::beginSection(label("Settings").c_str(), false)) {
            if (cyui::beginProperties("detector-settings", 230)) {
                for (const auto& metric : entry.settings) {
                    cyui::property(view::metric_name(metric.name).c_str());
                    cyui::textMono("%s", view::metric_value(metric).c_str());
                }
                cyui::endProperties();
            }
            cyui::endSection();
        }
        if ((!entry.limitations.empty() || !entry.method.empty()) && cyui::beginSection(label("Method and limitations").c_str(), true)) {
            if (!entry.method.empty())
                cyui::textMono("%.*s v%.*s", static_cast<int>(entry.method.size()), entry.method.data(),
                    static_cast<int>(entry.method_version.size()), entry.method_version.data());
            for (const auto& item : entry.limitations) {
                ImGui::Bullet();
                ImGui::SameLine();
                ImGui::PushTextWrapPos(0);
                ImGui::TextUnformatted(view::report_text(item).c_str());
                ImGui::PopTextWrapPos();
            }
            cyui::endSection();
        }
        if (!entry.models.empty() && cyui::beginSection(label("Models").c_str(), false)) {
            for (const auto& model : entry.models) {
                ImGui::PushID(model.id.c_str());
                cyui::statusDot(cyui::toneColour(model_present(model) ? cyui::Tone::success : cyui::Tone::warning));
                ImGui::SameLine();
                ImGui::Text("%s %s · %s · %s", model.id.c_str(), model.version.c_str(), format_bytes(model.byte_size).c_str(),
                    model.license_spdx.c_str());
                ImGui::PopID();
            }
            if (cyui::ghostButton(label("Manage models").c_str())) go(Page::models);
            cyui::endSection();
        }
    }
    ImGui::EndChild();
}

// ---- Metadata -----------------------------------------------------------------------

void App::page_metadata() {
    const auto* media = player_.media_info();
    if (!media) return no_video_state();
    page_header(tr("Metadata").c_str(), tr("Container properties, tags and tracks as written in the file. Tags can be edited "
        "by any tool: compare them with the expected capture device.").c_str());
    cyui::filterBox("metadata-filter", metadata_filter_, {tr("Filter tags (Ctrl+F)").c_str()});
    cyui::space(4);
    if (ImGui::BeginChild("metadata-scroll", {0, 0})) {
        if (cyui::beginSection(label("Container").c_str(), true)) {
            if (cyui::beginProperties("container-properties", 170)) {
                cyui::property(tr("Format").c_str());
                ImGui::Text("%s", media->format.c_str());
                cyui::property(tr("Description").c_str());
                ImGui::TextUnformatted(media->format_description.c_str());
                cyui::property(tr("Start time").c_str());
                cyui::textMono("%s", media->start_seconds ? format_seconds(*media->start_seconds).c_str() : "—");
                cyui::property(tr("Duration").c_str());
                cyui::textMono("%s", media->duration_seconds ? format_seconds(*media->duration_seconds).c_str() : "—");
                cyui::property(tr("Tracks").c_str());
                ImGui::Text("%zu", media->streams.size());
                cyui::property(tr("Decoder").c_str());
                cyui::textMono("%s", media->backend_version.c_str());
                cyui::endProperties();
            }
            cyui::endSection();
        }
        const auto tags_table = [&](const char* id, std::span<const lab::Tag> tags) {
            std::size_t shown = 0;
            if (ImGui::BeginTable(id, 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_Resizable)) {
                ImGui::TableSetupColumn(tr("Key").c_str(), ImGuiTableColumnFlags_WidthFixed, cyui::dp(220));
                ImGui::TableSetupColumn(tr("Value").c_str(), ImGuiTableColumnFlags_WidthStretch);
                ImGui::TableHeadersRow();
                for (std::size_t i = 0; i < tags.size(); ++i) {
                    const auto& tag = tags[i];
                    if (!metadata_filter_.matches(tag.key, tag.value)) continue;
                    ++shown;
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::PushID(static_cast<int>(i));
                    if (row_selectable(("##tag" + tag.key).c_str(), false)) copy_text(tag.value, "Value");
                    cyui::tooltip(tr("Click to copy the value").c_str());
                    ImGui::SameLine();
                    cyui::textMono("%s", tag.key.c_str());
                    ImGui::TableNextColumn();
                    ImGui::PushTextWrapPos(0);
                    ImGui::TextUnformatted(tag.value.c_str());
                    ImGui::PopTextWrapPos();
                    ImGui::PopID();
                }
                ImGui::EndTable();
            }
            if (!shown) cyui::textFaint("%s", tr(tags.empty() ? "No tags." : "No tag matches the filter.").c_str());
        };
        if (cyui::beginSection(label("Container tags").c_str(), true)) {
            tags_table("format-tags", media->tags);
            cyui::endSection();
        }
        if (cyui::beginSection(label("Tracks").c_str(), true)) {
            if (ImGui::BeginTable("stream-table", 9, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV |
                ImGuiTableFlags_Resizable | ImGuiTableFlags_SizingStretchProp)) {
                for (const auto* column : {"#", "Type", "Codec", "Tag", "Profile", "Format", "Frame rate", "Time base", "Duration"})
                    ImGui::TableSetupColumn(tr(column).c_str());
                ImGui::TableHeadersRow();
                for (const auto& stream : media->streams) {
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::Text("%d", stream.index);
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(tr(stream_kind(stream.kind)).c_str());
                    if (stream.attached_picture) {
                        ImGui::SameLine();
                        cyui::badge(tr("cover").c_str());
                    }
                    ImGui::TableNextColumn();
                    cyui::textMono("%s", stream.codec.c_str());
                    ImGui::TableNextColumn();
                    cyui::textMono("%s", stream.codec_tag.c_str());
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(stream.profile.value_or("—").c_str());
                    ImGui::TableNextColumn();
                    if (stream.kind == lab::StreamKind::video) ImGui::Text("%d × %d", stream.width, stream.height);
                    else if (stream.kind == lab::StreamKind::audio) ImGui::Text("%d Hz · %d ch", stream.sample_rate, stream.channels);
                    else ImGui::TextUnformatted("—");
                    ImGui::TableNextColumn();
                    const auto fps = stream.average_frame_rate.value();
                    if (fps > 0) ImGui::Text("%.3f (%s)", fps, rational(stream.average_frame_rate).c_str());
                    else ImGui::TextUnformatted("—");
                    ImGui::TableNextColumn();
                    cyui::textMono("%s", rational(stream.time_base).c_str());
                    ImGui::TableNextColumn();
                    cyui::textMono("%s", format_seconds(seconds(stream.duration)).c_str());
                }
                ImGui::EndTable();
            }
            for (const auto& stream : media->streams) {
                if (stream.tags.empty()) continue;
                ImGui::PushID(stream.index);
                const auto title = tr("Tags of track") + " #" + std::to_string(stream.index) + " (" + tr(stream_kind(stream.kind)) + ")";
                if (ImGui::TreeNodeEx(title.c_str(), ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanAvailWidth)) {
                    tags_table("stream-tags", stream.tags);
                    ImGui::TreePop();
                }
                ImGui::PopID();
            }
            cyui::endSection();
        }
        if (cyui::beginSection(label("Software traces").c_str(), true)) {
            const auto& scan = inspection_.container.result();
            if (inspection_.container.running()) cyui::textFaint("%s", tr("Reading container").c_str());
            else if (!scan || scan->traces.empty()) cyui::textFaint("%s", tr("No encoder or muxer name is recorded in the file.").c_str());
            else if (ImGui::BeginTable("trace-table", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_Resizable)) {
                ImGui::TableSetupColumn(tr("Location").c_str(), ImGuiTableColumnFlags_WidthFixed, cyui::dp(260));
                ImGui::TableSetupColumn(tr("Value").c_str(), ImGuiTableColumnFlags_WidthStretch);
                ImGui::TableHeadersRow();
                for (const auto& trace : scan->traces) {
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    cyui::textMono("%s", trace.location.c_str());
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(trace.value.c_str());
                }
                ImGui::EndTable();
            }
            cyui::endSection();
        }
    }
    ImGui::EndChild();
}

// ---- Container structure ----------------------------------------------------------

void App::page_structure() {
    if (player_.file().empty()) return no_video_state();
    page_header(tr("Container structure").c_str(), tr("The boxes (MP4, MOV) or elements (MKV, WebM) of the file, in file order. "
        "Unusual boxes, a moov after mdat or extra free space can reveal a re-mux or an edit.").c_str());
    if (inspection_.container.running()) {
        cyui::spinner("container", 7);
        ImGui::SameLine();
        cyui::textDim("%s", tr("Reading container").c_str());
        return;
    }
    const auto& scan = inspection_.container.result();
    if (!scan || !scan->structure) {
        cyui::callout(cyui::Tone::warning, (tr("The container structure is unavailable.") + " " +
            (scan ? scan->error : inspection_.container.error())).c_str());
        return;
    }
    const auto& structure = *scan->structure;
    const auto& elements = structure.elements;
    cyui::badge(structure.kind == lab::ContainerKind::matroska ? "Matroska / EBML" : "ISO BMFF (MP4 / MOV)", cyui::Tone::info);
    ImGui::SameLine();
    cyui::textDim("%zu %s", elements.size(), tr("elements").c_str());
    if (structure.truncated) {
        ImGui::SameLine();
        cyui::badge(tr("truncated").c_str(), cyui::Tone::warning);
        cyui::tooltip(tr("The file holds more elements than the inspection limit.").c_str());
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(cyui::dp(260));
    cyui::filterBox("structure-filter", structure_filter_, {tr("Filter elements (Ctrl+F)").c_str(), cyui::dp(260)});
    ImGui::SameLine();
    if (cyui::ghostButton(label("Expand all").c_str())) collapsed_elements_.clear();
    ImGui::SameLine();
    if (cyui::ghostButton(label("Collapse all").c_str())) {
        collapsed_elements_.clear();
        for (std::size_t i = 0; i + 1 < elements.size(); ++i)
            if (elements[i + 1].depth > elements[i].depth) collapsed_elements_.insert(i);
    }
    cyui::space(4);

    // Rows to show: descendants of collapsed elements are hidden unless a filter is active.
    std::vector<std::size_t> rows;
    rows.reserve(elements.size());
    const bool filtering = structure_filter_.active();
    std::optional<std::uint32_t> hidden_below;
    for (std::size_t i = 0; i < elements.size(); ++i) {
        const auto& element = elements[i];
        if (filtering) {
            if (structure_filter_.matches(element.name, element.text.value_or(""))) rows.push_back(i);
            continue;
        }
        if (hidden_below && element.depth > *hidden_below) continue;
        hidden_below.reset();
        rows.push_back(i);
        if (collapsed_elements_.contains(i)) hidden_below = element.depth;
    }

    const float detail_width = selected_element_ ? cyui::dp(340) : 0.0f;
    if (ImGui::BeginTable("structure-table", 4, list_table,
        {selected_element_ ? ImGui::GetContentRegionAvail().x - detail_width - cyui::dp(10) : 0.0f, 0})) {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn(tr("Element").c_str(), ImGuiTableColumnFlags_WidthStretch, 2.0f);
        ImGui::TableSetupColumn(tr("Offset").c_str(), ImGuiTableColumnFlags_WidthFixed, cyui::dp(110));
        ImGui::TableSetupColumn(tr("Size").c_str(), ImGuiTableColumnFlags_WidthFixed, cyui::dp(100));
        ImGui::TableSetupColumn(tr("Value").c_str(), ImGuiTableColumnFlags_WidthStretch, 2.0f);
        ImGui::TableHeadersRow();
        ImGuiListClipper clip;
        clip.Begin(static_cast<int>(rows.size()));
        while (clip.Step()) {
            for (int r = clip.DisplayStart; r < clip.DisplayEnd; ++r) {
                const auto index = rows[static_cast<std::size_t>(r)];
                const auto& element = elements[index];
                const bool parent = index + 1 < elements.size() && elements[index + 1].depth > element.depth;
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::PushID(static_cast<int>(index));
                if (row_selectable("##element", selected_element_ == index))
                    selected_element_ = selected_element_ == index ? std::nullopt : std::optional(index);
                ImGui::SameLine(0, 0);
                ImGui::SetCursorPosX(ImGui::GetCursorPosX() + cyui::dp(14) * static_cast<float>(element.depth));
                if (parent && !filtering) {
                    const bool collapsed = collapsed_elements_.contains(index);
                    if (cyui::iconButton(collapsed ? cyui::icon::chevronRight : cyui::icon::chevronDown, nullptr, false, 0,
                        {ImGui::GetTextLineHeight(), ImGui::GetTextLineHeight()})) {
                        if (collapsed) collapsed_elements_.erase(index);
                        else collapsed_elements_.insert(index);
                    }
                    ImGui::SameLine(0, cyui::dp(4));
                } else {
                    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetTextLineHeight() + cyui::dp(4));
                }
                cyui::textMono("%s", element.name.c_str());
                ImGui::TableNextColumn();
                cyui::textMono("0x%llX", static_cast<unsigned long long>(element.offset));
                ImGui::TableNextColumn();
                if (element.payload_size) ImGui::TextUnformatted(format_bytes(*element.payload_size).c_str());
                else cyui::textFaint("%s", tr("open-ended").c_str());
                ImGui::TableNextColumn();
                if (element.text) {
                    auto text = element.text->substr(0, 160);
                    std::ranges::replace(text, '\n', ' ');
                    cyui::textDim("%s%s", text.c_str(), element.text->size() > 160 || element.text_truncated ? "…" : "");
                }
                ImGui::PopID();
            }
        }
        ImGui::EndTable();
    }
    if (selected_element_ && *selected_element_ < elements.size()) {
        ImGui::SameLine(0, cyui::dp(10));
        if (ImGui::BeginChild("element-detail", {detail_width, 0}, ImGuiChildFlags_Borders)) {
            const auto& element = elements[*selected_element_];
            cyui::heading(element.name.c_str(), 3);
            if (cyui::beginProperties("element-properties", 120)) {
                cyui::property(tr("Depth").c_str());
                ImGui::Text("%u", element.depth);
                cyui::property(tr("Offset").c_str());
                cyui::textMono("0x%llX (%llu)", static_cast<unsigned long long>(element.offset),
                    static_cast<unsigned long long>(element.offset));
                cyui::property(tr("Data offset").c_str());
                cyui::textMono("0x%llX", static_cast<unsigned long long>(element.payload_offset));
                cyui::property(tr("Data size").c_str());
                if (element.payload_size) ImGui::Text("%llu %s", static_cast<unsigned long long>(*element.payload_size), tr("bytes").c_str());
                else cyui::textFaint("%s", tr("open-ended").c_str());
                cyui::endProperties();
            }
            if (element.text) {
                cyui::sectionTitle(tr("Value").c_str());
                if (element.text_truncated) cyui::textFaint("%s", tr("Truncated to the inspection limit.").c_str());
                ImGui::PushTextWrapPos(0);
                cyui::textMono("%s", element.text->c_str());
                ImGui::PopTextWrapPos();
                if (cyui::iconTextButton(cyui::icon::copy, label("Copy").c_str())) copy_text(*element.text, "Value");
            }
        }
        ImGui::EndChild();
    }
}

// ---- Packets and GOP ----------------------------------------------------------------

void App::page_packets() {
    const auto* media = player_.media_info();
    if (!media) return no_video_state();
    page_header(tr("Packets and GOP").c_str(), tr("Every compressed packet of the file with its timestamps, size and key-frame flag. "
        "Irregular key frames, size bursts and timestamp regressions point to edits and re-encoding.").c_str());
    if (inspection_.packets.running()) {
        cyui::progressBar(inspection_.packets.progress(), {cyui::dp(320), 0}, tr("Reading packets").c_str());
        return;
    }
    const auto& scan = inspection_.packets.result();
    if (!scan) {
        cyui::callout(cyui::Tone::warning, (tr("The packets could not be read.") + " " + inspection_.packets.error()).c_str());
        return;
    }
    if (scan->streams.empty()) {
        cyui::emptyState(tr("No packets").c_str(), tr("The demuxer returned no packet.").c_str(), cyui::icon::grid);
        return;
    }
    if (packet_stream_ < 0 || std::ranges::none_of(scan->streams, [&](const StreamPackets& s) { return s.stream == packet_stream_; }))
        packet_stream_ = std::ranges::any_of(scan->streams, [&](const StreamPackets& s) { return s.stream == video_stream(); })
            ? video_stream() : scan->streams.front().stream;
    const auto& stream = *std::ranges::find(scan->streams, packet_stream_, &StreamPackets::stream);
    const auto origin = player_.origin();

    // Track selector.
    cyui::textDim("%s", tr("Track").c_str());
    ImGui::SameLine();
    ImGui::SetNextItemWidth(cyui::dp(220));
    const auto describe = [&](const StreamPackets& item) {
        return "#" + std::to_string(item.stream) + " · " + tr(stream_kind(item.kind)) + " · " + std::to_string(item.count) + " " + tr("packets");
    };
    if (ImGui::BeginCombo("##packet-stream", describe(stream).c_str())) {
        for (const auto& item : scan->streams)
            if (ImGui::Selectable(describe(item).c_str(), item.stream == packet_stream_)) {
                packet_stream_ = item.stream;
                selected_packet_.reset();
            }
        ImGui::EndCombo();
    }
    if (scan->truncated) {
        ImGui::SameLine();
        cyui::badge(tr("truncated").c_str(), cyui::Tone::warning);
        cyui::tooltip(tr("Only the first two million packets were read.").c_str());
    }
    cyui::space(4);

    // Statistics.
    if (ImGui::BeginTable("packet-stats", 4, ImGuiTableFlags_SizingStretchSame)) {
        const auto cell = [](const char* name, const std::string& value, cyui::Tone tone = cyui::Tone::neutral) {
            ImGui::TableNextColumn();
            if (cyui::beginCard(name, nullptr, 0, tone)) {
                cyui::textDim("%s", tr(name).c_str());
                cyui::ScopedFont big(cyui::boldFont(), 1.3f);
                ImGui::TextUnformatted(value.c_str());
            }
            cyui::endCard();
        };
        const double span = std::isfinite(stream.first) && std::isfinite(stream.last) ? stream.last - stream.first : 0;
        char buffer[64]{};
        cell("Packets", std::to_string(stream.count));
        cell("Key frames", std::to_string(stream.key_frames));
        std::snprintf(buffer, sizeof(buffer), "%.0f kbit/s", span > 0 ? static_cast<double>(stream.bytes) * 8 / 1000 / span : 0.0);
        cell("Mean bitrate", buffer);
        cell("Key frame interval", format_seconds(stream.mean_key_interval) + " / " + format_seconds(stream.max_key_interval));
        ImGui::TableNextRow();
        cell("Packet size", format_bytes(stream.min_size == std::numeric_limits<std::uint32_t>::max() ? 0 : stream.min_size) + " – " +
            format_bytes(stream.max_size));
        cell("Corrupt packets", std::to_string(stream.corrupt), stream.corrupt ? cyui::Tone::warning : cyui::Tone::neutral);
        cell("DTS regressions", std::to_string(stream.dts_regressions), stream.dts_regressions ? cyui::Tone::warning : cyui::Tone::neutral);
        cell("Packets without PTS", std::to_string(stream.missing_pts), stream.missing_pts ? cyui::Tone::warning : cyui::Tone::neutral);
        ImGui::EndTable();
    }

    // Plots, prepared once per scan and track.
    if (plot_revision_ != inspection_.revision() || plot_stream_ != packet_stream_) {
        plot_revision_ = inspection_.revision();
        plot_stream_ = packet_stream_;
        std::vector<cyui::Point> sizes;
        key_points_.clear();
        for (const auto index : stream.rows) {
            const auto& row = scan->rows[index];
            if (!std::isfinite(row.pts)) continue;
            sizes.push_back({row.pts - origin, row.size / 1024.0});
            if (row.key) key_points_.push_back({row.pts - origin, row.size / 1024.0});
        }
        std::ranges::sort(sizes, {}, &cyui::Point::x);
        size_points_ = cyui::reducePlot(sizes, 6000);
        if (key_points_.size() > 6000) key_points_ = cyui::reducePlot(key_points_, 6000);
        bitrate_points_.clear();
        for (std::size_t i = 0; i < stream.bitrate.size(); ++i)
            bitrate_points_.push_back({stream.first - origin + static_cast<double>(i) + .5, stream.bitrate[i]});
        size_plot_fit_ = bitrate_plot_fit_ = true;
    }
    const auto fit = [](cyui::PlotState& state, const std::vector<cyui::Point>& points) {
        if (points.empty()) return;
        double x0 = points.front().x, x1 = points.front().x, y1 = 0;
        for (const auto& p : points) {
            x0 = std::min(x0, p.x);
            x1 = std::max(x1, p.x);
            y1 = std::max(y1, p.y);
        }
        state.x.range = {x0, x1 > x0 ? x1 : x0 + 1};
        state.y.range = {0, y1 > 0 ? y1 * 1.1 : 1};
    };
    if (size_plot_fit_) {
        fit(size_plot_, size_points_);
        size_plot_fit_ = false;
    }
    if (bitrate_plot_fit_) {
        fit(bitrate_plot_, bitrate_points_);
        bitrate_plot_fit_ = false;
    }
    const auto size_name = tr("Packet size (KiB)");
    const auto key_name = tr("Key frames");
    const auto rate_name = tr("Bitrate (kbit/s)");
    cyui::PlotOptions options;
    options.formatX = [](double value) { return lab::format_timecode(value, false); };
    options.formatY = [](double value) {
        char buffer[32]{};
        std::snprintf(buffer, sizeof(buffer), std::abs(value) >= 100 ? "%.0f" : "%.3g", value);
        return std::string(buffer);
    };
    const float plot_height = cyui::dp(190);
    const float plot_width = (ImGui::GetContentRegionAvail().x - cyui::dp(10)) / 2;
    {
        const std::array series{
            cyui::PlotSeries{1, size_name.c_str(), size_points_, cyui::PlotStyle::bars, 1},
            cyui::PlotSeries{2, key_name.c_str(), key_points_, cyui::PlotStyle::points, 0}};
        const auto result = cyui::plot("##packet-sizes", size_plot_, {series.data(), series.size()}, {plot_width, plot_height}, options);
        if (result.hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) review_time(result.mouse.x + origin);
    }
    ImGui::SameLine(0, cyui::dp(10));
    {
        cyui::PlotSeries rate{3, rate_name.c_str(), bitrate_points_, cyui::PlotStyle::area, 2};
        rate.fillAlpha = .3f;
        rate.gradient = true;
        const std::array series{rate};
        const auto result = cyui::plot("##bitrate", bitrate_plot_, {series.data(), series.size()}, {plot_width, plot_height}, options);
        if (result.hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) review_time(result.mouse.x + origin);
    }
    cyui::textFaint("%s", tr("Wheel to zoom, middle drag to pan, double-click to open the moment in Review.").c_str());
    cyui::space(4);

    const char* tabs[]{"Packets", "GOP"};
    const std::array<std::string, 2> tab_names{tr(tabs[0]), tr(tabs[1])};
    const std::array<const char*, 2> tab_labels{tab_names[0].c_str(), tab_names[1].c_str()};
    cyui::segmented("##packet-tabs", tab_labels.data(), 2, &packet_tab_, cyui::dp(220));
    if (packet_tab_ == 0) {
        ImGui::SameLine(0, cyui::dp(16));
        cyui::toggleSwitch(label("Key frames only").c_str(), &packet_key_only_);
        std::vector<std::size_t> rows;
        rows.reserve(stream.rows.size());
        for (const auto index : stream.rows)
            if (!packet_key_only_ || scan->rows[index].key) rows.push_back(index);
        if (ImGui::BeginTable("packet-table", 8, list_table)) {
            ImGui::TableSetupScrollFreeze(0, 1);
            for (const auto* column : {"#", "PTS", "DTS", "Duration", "Size", "File offset", "Key", "Corrupt"})
                ImGui::TableSetupColumn(tr(column).c_str());
            ImGui::TableHeadersRow();
            ImGuiListClipper clip;
            clip.Begin(static_cast<int>(rows.size()));
            while (clip.Step()) {
                for (int r = clip.DisplayStart; r < clip.DisplayEnd; ++r) {
                    const auto index = rows[static_cast<std::size_t>(r)];
                    const auto& row = scan->rows[index];
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::PushID(static_cast<int>(index));
                    if (row_selectable(std::to_string(r).c_str(), selected_packet_ == index)) selected_packet_ = index;
                    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && std::isfinite(row.pts))
                        review_time(row.pts);
                    ImGui::TableNextColumn();
                    cyui::textMono("%s", timecode(row.pts, origin).c_str());
                    ImGui::TableNextColumn();
                    cyui::textMono("%s", timecode(row.dts, origin).c_str());
                    ImGui::TableNextColumn();
                    cyui::textMono("%s", format_seconds(row.duration).c_str());
                    ImGui::TableNextColumn();
                    cyui::textMono("%u", row.size);
                    ImGui::TableNextColumn();
                    if (row.offset != std::numeric_limits<std::uint64_t>::max())
                        cyui::textMono("0x%llX", static_cast<unsigned long long>(row.offset));
                    ImGui::TableNextColumn();
                    if (row.key) cyui::textColoured(cyui::palette().accent, "%s", tr("key").c_str());
                    ImGui::TableNextColumn();
                    if (row.corrupt) cyui::textColoured(cyui::palette().error, "%s", tr("corrupt").c_str());
                    ImGui::PopID();
                }
            }
            ImGui::EndTable();
        }
    } else {
        const auto* info = std::ranges::find(media->streams, packet_stream_, &lab::StreamInfo::index) != media->streams.end()
            ? &*std::ranges::find(media->streams, packet_stream_, &lab::StreamInfo::index) : nullptr;
        const bool is_video = info && info->kind == lab::StreamKind::video && !info->attached_picture;
        ImGui::SameLine(0, cyui::dp(16));
        {
            cyui::ScopedDisabled disabled(!is_video || inspection_.gops.running());
            if (cyui::button(label(inspection_.gops.result() ? "Decode GOP again" : "Decode GOP structure").c_str()))
                inspection_.scan_gops(packet_stream_);
        }
        if (!is_video) {
            ImGui::SameLine();
            cyui::textFaint("%s", tr("Select a video track.").c_str());
        }
        if (inspection_.gops.running()) {
            ImGui::SameLine();
            cyui::progressBar(inspection_.gops.progress(), {cyui::dp(220), 0}, tr("Decoding GOP").c_str());
            ImGui::SameLine();
            if (cyui::ghostButton(label("Stop").c_str())) inspection_.gops.reset();
            return;
        }
        if (!inspection_.gops.error().empty()) cyui::callout(cyui::Tone::error, inspection_.gops.error().c_str());
        const auto& gops = inspection_.gops.result();
        if (!gops) {
            paragraph(tr("Decoding gives the real picture types (I, P, B) of every group of pictures. It reads the whole "
                "track and can take a while on long videos."));
            return;
        }
        cyui::textDim("%zu GOP · %s #%d", gops->gops.size(), tr("track").c_str(), gops->stream);
        if (ImGui::BeginTable("gop-table", 9, list_table)) {
            ImGui::TableSetupScrollFreeze(0, 1);
            for (const auto* column : {"#", "Start", "End", "Frames", "I", "P", "B", "Other", "Opens on key frame"})
                ImGui::TableSetupColumn(tr(column).c_str());
            ImGui::TableHeadersRow();
            ImGuiListClipper clip;
            clip.Begin(static_cast<int>(gops->gops.size()));
            while (clip.Step()) {
                for (int r = clip.DisplayStart; r < clip.DisplayEnd; ++r) {
                    const auto& gop = gops->gops[static_cast<std::size_t>(r)];
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::PushID(r);
                    if (row_selectable(std::to_string(r + 1).c_str(), false)) review_time(seconds(gop.start));
                    cyui::tooltip(tr("Open in Review").c_str());
                    ImGui::TableNextColumn();
                    cyui::textMono("%s", timecode(seconds(gop.start), origin).c_str());
                    ImGui::TableNextColumn();
                    cyui::textMono("%s", timecode(seconds(gop.end), origin).c_str());
                    ImGui::TableNextColumn();
                    ImGui::Text("%llu", static_cast<unsigned long long>(gop.last_frame - gop.first_frame + 1));
                    ImGui::TableNextColumn();
                    ImGui::Text("%llu", static_cast<unsigned long long>(gop.i_frames));
                    ImGui::TableNextColumn();
                    ImGui::Text("%llu", static_cast<unsigned long long>(gop.p_frames));
                    ImGui::TableNextColumn();
                    ImGui::Text("%llu", static_cast<unsigned long long>(gop.b_frames));
                    ImGui::TableNextColumn();
                    ImGui::Text("%llu", static_cast<unsigned long long>(gop.other_frames));
                    ImGui::TableNextColumn();
                    if (gop.starts_with_key_frame) cyui::textColoured(cyui::palette().success, "%s", tr("yes").c_str());
                    else cyui::textColoured(cyui::palette().warning, "%s", tr("no").c_str());
                    ImGui::PopID();
                }
            }
            ImGui::EndTable();
        }
    }
}

// ---- Temporal events ----------------------------------------------------------------

void App::page_events() {
    const auto* media = player_.media_info();
    if (!media) return no_video_state();
    page_header(tr("Temporal events").c_str(), tr("Decodes the video track and lists cuts, repeated frames, frozen pictures and "
        "timestamp gaps. These are the places where footage is most often joined or removed.").c_str());
    {
        cyui::ScopedDisabled disabled(inspection_.events.running());
        if (cyui::iconTextButton(cyui::icon::search, label(inspection_.events.result() ? "Detect again" : "Detect temporal events").c_str(),
            inspection_.events.result() ? cyui::Variant::secondary : cyui::Variant::primary)) inspection_.scan_events(video_stream());
    }
    if (inspection_.events.running()) {
        ImGui::SameLine();
        cyui::progressBar(inspection_.events.progress(), {cyui::dp(260), 0}, tr("Detecting events").c_str());
        ImGui::SameLine();
        if (cyui::ghostButton(label("Stop").c_str())) inspection_.events.reset();
        return;
    }
    if (!inspection_.events.error().empty()) cyui::callout(cyui::Tone::error, inspection_.events.error().c_str());
    const auto& scan = inspection_.events.result();
    if (!scan) {
        cyui::space(6);
        for (const auto kind : {lab::TimelineEventKind::scene_change, lab::TimelineEventKind::exact_duplicate,
                 lab::TimelineEventKind::freeze, lab::TimelineEventKind::presentation_gap}) {
            ImGui::Bullet();
            ImGui::SameLine();
            {
                cyui::ScopedFont bold(cyui::boldFont());
                ImGui::TextUnformatted(tr(event_kind(kind)).c_str());
            }
            ImGui::SameLine();
            ImGui::PushTextWrapPos(0);
            cyui::textDim("%s", tr(event_help(kind)).c_str());
            ImGui::PopTextWrapPos();
        }
        return;
    }
    const auto origin = player_.origin();
    ImGui::SameLine(0, cyui::dp(16));
    cyui::textDim("%llu %s · %d × %d · %zu %s", static_cast<unsigned long long>(scan->summary.frames_analyzed),
        tr("frames analyzed").c_str(), scan->summary.analysis_width, scan->summary.analysis_height, scan->events.size(),
        tr("events").c_str());
    cyui::space(4);

    // Filters with counts.
    constexpr std::array kinds{lab::TimelineEventKind::scene_change, lab::TimelineEventKind::exact_duplicate,
        lab::TimelineEventKind::freeze, lab::TimelineEventKind::presentation_gap};
    for (std::size_t k = 0; k < kinds.size(); ++k) {
        const auto count = std::ranges::count(scan->events, kinds[k], &lab::TimelineEvent::kind);
        const auto text = tr(event_kind(kinds[k])) + " (" + std::to_string(count) + ")";
        if (k) ImGui::SameLine(0, cyui::dp(6));
        cyui::toggleButton((text + "###kind" + std::to_string(k)).c_str(), &event_kinds_[k], cyui::categorical(static_cast<int>(k + 4)),
            {}, tr(event_help(kinds[k])).c_str());
    }
    cyui::space(4);

    // Overview strip.
    const auto duration = player_.snapshot().duration;
    if (duration > 0) {
        const float height = cyui::dp(34);
        const auto min = ImGui::GetCursorScreenPos();
        const float width = ImGui::GetContentRegionAvail().x;
        ImGui::InvisibleButton("##event-strip", {width, height});
        auto* draw = ImGui::GetWindowDrawList();
        const auto& palette = cyui::palette();
        draw->AddRectFilled(min, {min.x + width, min.y + height}, palette.bg0, cyui::dp(4));
        const auto x_of = [&](double t) { return min.x + static_cast<float>(std::clamp((t - origin) / duration, 0.0, 1.0)) * width; };
        for (const auto& event : scan->events) {
            const auto k = static_cast<std::size_t>(event.kind);
            if (k >= kinds.size() || !event_kinds_[k]) continue;
            const auto start = seconds(event.start);
            if (!std::isfinite(start)) continue;
            const auto end = std::isfinite(seconds(event.end)) ? seconds(event.end) : start;
            const float lane = height / 4;
            const float y = min.y + lane * static_cast<float>(k);
            draw->AddRectFilled({x_of(start), y + cyui::dp(2)}, {std::max(x_of(end), x_of(start) + cyui::dp(2)), y + lane - cyui::dp(1)},
                cyui::categorical(static_cast<int>(k + 4)));
        }
        const float head = x_of(player_.snapshot().position + origin);
        draw->AddLine({head, min.y}, {head, min.y + height}, palette.accent, cyui::dp(2));
        if (ImGui::IsItemHovered()) {
            const double t = origin + std::clamp((ImGui::GetIO().MousePos.x - min.x) / width, 0.0f, 1.0f) * duration;
            ImGui::SetTooltip("%s", lab::format_timecode(t - origin).c_str());
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                player_.play(false);
                player_.jump_to_presentation(t);
            }
        }
    }
    cyui::space(4);

    if (ImGui::BeginTable("event-table", 6, list_table)) {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn(tr("Type").c_str(), ImGuiTableColumnFlags_WidthStretch, 1.4f);
        ImGui::TableSetupColumn(tr("Start").c_str(), ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableSetupColumn(tr("End").c_str(), ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableSetupColumn(tr("Frames").c_str(), ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableSetupColumn(tr("Measurement").c_str(), ImGuiTableColumnFlags_WidthStretch, 1.2f);
        ImGui::TableSetupColumn("##actions", ImGuiTableColumnFlags_WidthFixed, cyui::dp(90));
        ImGui::TableHeadersRow();
        std::vector<std::size_t> rows;
        for (std::size_t i = 0; i < scan->events.size(); ++i) {
            const auto k = static_cast<std::size_t>(scan->events[i].kind);
            if (k < kinds.size() && event_kinds_[k]) rows.push_back(i);
        }
        ImGuiListClipper clip;
        clip.Begin(static_cast<int>(rows.size()));
        while (clip.Step()) {
            for (int r = clip.DisplayStart; r < clip.DisplayEnd; ++r) {
                const auto index = rows[static_cast<std::size_t>(r)];
                const auto& event = scan->events[index];
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::PushID(static_cast<int>(index));
                if (row_selectable("##event", selected_event_ == index)) {
                    selected_event_ = index;
                    player_.play(false);
                    if (std::isfinite(seconds(event.start))) player_.jump_to_presentation(seconds(event.start));
                }
                ImGui::SameLine();
                cyui::statusDot(cyui::categorical(static_cast<int>(event.kind) + 4));
                ImGui::SameLine();
                ImGui::TextUnformatted(tr(event_kind(event.kind)).c_str());
                ImGui::TableNextColumn();
                cyui::textMono("%s", timecode(seconds(event.start), origin).c_str());
                ImGui::TableNextColumn();
                cyui::textMono("%s", timecode(seconds(event.end), origin).c_str());
                ImGui::TableNextColumn();
                ImGui::Text("%llu – %llu", static_cast<unsigned long long>(event.first_frame), static_cast<unsigned long long>(event.last_frame));
                ImGui::TableNextColumn();
                switch (event.kind) {
                case lab::TimelineEventKind::scene_change: ImGui::Text("%.3f %s", event.measurement, tr("difference").c_str()); break;
                case lab::TimelineEventKind::exact_duplicate: ImGui::Text("%.0f %s", event.measurement, tr("repeats").c_str()); break;
                case lab::TimelineEventKind::freeze:
                case lab::TimelineEventKind::presentation_gap: ImGui::TextUnformatted(format_seconds(event.measurement).c_str()); break;
                }
                ImGui::TableNextColumn();
                if (cyui::ghostButton(label("Review").c_str())) review_time(seconds(event.start));
                ImGui::PopID();
            }
        }
        ImGui::EndTable();
    }
}

// ---- JSON report ---------------------------------------------------------------------

void App::page_report() {
    if (!document_) {
        page_header(tr("JSON report").c_str());
        no_report_state();
        return;
    }
    const auto& report = document_->report->base;
    page_header(tr("JSON report").c_str(), tr("The versioned report saved with Ctrl+S. It records the source SHA-256, the decoder, "
        "every detector setting and every observation, so another examiner can check the result.").c_str());
    if (cyui::beginProperties("report-properties", 150)) {
        cyui::property(tr("Source").c_str());
        ImGui::TextUnformatted(report.file_name.c_str());
        cyui::property("SHA-256");
        cyui::textMono("%s", report.sha256.c_str());
        cyui::property(tr("Library").c_str());
        cyui::textMono("CyVideoLab %s", report.library_version.c_str());
        cyui::property(tr("Size").c_str());
        ImGui::TextUnformatted(format_bytes(document_->json.size()).c_str());
        cyui::endProperties();
    }
    {
        cyui::ScopedDisabled disabled(busy() || dialog_open_);
        if (cyui::iconTextButton(cyui::icon::save, label("Save report...").c_str(), cyui::Variant::primary)) dialog(Dialog::export_report);
    }
    ImGui::SameLine();
    if (cyui::iconTextButton(cyui::icon::copy, label("Copy JSON").c_str())) copy_text(document_->json, "JSON report");
    cyui::space(4);
    constexpr std::size_t shown_limit = 4 * 1024 * 1024;
    auto& json = document_->json;
    if (json.size() > shown_limit) cyui::textFaint("%s", tr("Only the first 4 MiB are shown. Save or copy the report for the whole text.").c_str());
    cyui::ScopedFont mono(cyui::monoFont());
    cyui::ScopedColor ground(ImGuiCol_FrameBg, cyui::palette().bg0);
    const auto size = std::min(json.size(), shown_limit);
    // The buffer is read-only for ImGui; the trailing null of the string ends the view.
    if (size < json.size()) {
        static std::string excerpt;
        excerpt.assign(json, 0, size);
        ImGui::InputTextMultiline("##json", excerpt.data(), excerpt.size() + 1, {-1, -1}, ImGuiInputTextFlags_ReadOnly);
    } else {
        ImGui::InputTextMultiline("##json", json.data(), json.size() + 1, {-1, -1}, ImGuiInputTextFlags_ReadOnly);
    }
}

// ---- Models --------------------------------------------------------------------------

void App::page_models() {
    using cymodelhub::Availability;
    page_header(tr("Models").c_str(), tr("Find shared weights in CyModelHub and install the models required by your detectors.").c_str());
    if (cyui::beginCard("hub-catalogue", "CyModelHub", 0)) {
        {
            cyui::ScopedDisabled disabled(hub_catalog_.running() || job_ == Job::downloading);
            ImGui::SetNextItemWidth(cyui::dp(280));
            if (ImGui::InputTextWithHint("##hub-query", tr("Find a shared model").c_str(), hub_search_.data(),
                    hub_search_.size(), ImGuiInputTextFlags_EnterReturnsTrue)) refresh_model_hub();
            ImGui::SameLine();
            if (cyui::ghostButton(label("Refresh catalogue").c_str())) refresh_model_hub();
        }
        if (hub_catalog_.running()) {
            cyui::textDim("%s", tr("Checking the CyModelHub catalogue…").c_str());
        } else if (!hub_catalog_.error().empty()) {
            cyui::callout(cyui::Tone::error, hub_catalog_.error().c_str());
        } else if (const auto& catalog = hub_catalog_.result(); catalog) {
            if (!catalog->error.empty()) {
                if (catalog->error_code == "ServiceUnavailable")
                    cyui::callout(cyui::Tone::error, tr("The CyModelHub service is unavailable.").c_str());
                else
                    cyui::callout(cyui::Tone::error, catalog->error.c_str());
                if (catalog->error_code == "ServiceUnavailable" || catalog->error_code == "UnknownOperation") {
                    if (cyui::linkText(tr("Download the CyModelHub installer").c_str()))
                        SDL_OpenURL("https://github.com/MrMybal/CyModelHub/releases/latest");
                    cyui::textDim("%s", tr("You can set CYMODELHUB_SERVICE to the service executable.").c_str());
                }
            } else if (catalog->models.empty()) {
                cyui::textDim("%s", tr("No shared models match this search.").c_str());
            } else {
                cyui::textDim("%zu / %zu", catalog->models.size(), catalog->total);
                if (ImGui::BeginChild("shared-model-results", {0, cyui::dp(156)})) {
                    for (const auto& model : catalog->models) {
                        ImGui::PushID(model.id.c_str());
                        {
                            cyui::ScopedDisabled disabled(model.missing || !model.path.is_absolute());
                            if (ImGui::Selectable(model.name.c_str())) {
                                const auto folder = model.folder ? model.path : model.path.parent_path();
                                if (!SDL_OpenURL(local_file_url(folder).c_str())) problem_ = SDL_GetError();
                            }
                        }
                        cyui::tooltip(utf8(model.path).c_str());
                        ImGui::PopID();
                    }
                }
                ImGui::EndChild();
            }
        }
    }
    cyui::endCard();
    cyui::space(6);
    if (cyui::beginCard("cache", tr("Legacy model cache").c_str(), 0)) {
        cyui::textMono("%s", utf8(cache_).c_str());
        cyui::ScopedDisabled disabled(busy() || dialog_open_ || hub_catalog_.running());
        if (cyui::iconTextButton(cyui::icon::folder, label("Change folder").c_str())) dialog(Dialog::cache);
        ImGui::SameLine();
        if (cyui::ghostButton(label("Open folder").c_str()))
            if (!SDL_OpenURL(local_file_url(cache_).c_str())) problem_ = SDL_GetError();
    }
    cyui::endCard();
    cyui::space(6);
    const auto models = known_models();
    if (models.empty()) {
        cyui::emptyState(tr("No model needed").c_str(), tr("This build has no detector that needs model weights.").c_str(),
            cyui::icon::download);
        return;
    }
    if (ImGui::BeginTable("model-table", 6, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp)) {
        for (const auto* column : {"Model", "Used by", "Size", "Licence", "State", ""}) ImGui::TableSetupColumn(tr(column).c_str());
        ImGui::TableHeadersRow();
        for (const auto& model : models) {
            ImGui::PushID((model.id + model.version).c_str());
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            {
                cyui::ScopedFont bold(cyui::boldFont());
                ImGui::TextUnformatted(model.id.c_str());
            }
            cyui::textFaint("%s", model.version.c_str());
            ImGui::TableNextColumn();
            const char* use = model.id.find("yunet") != std::string::npos ? "Face tracking (face-swap, lip-sync)" :
                model.id.find("landmark") != std::string::npos || model.id.find("mesh") != std::string::npos ? "Lip-sync" :
                model.id.find("clip") != std::string::npos || model.id.find("swap") != std::string::npos ? "Face-swap" : "Plugin";
            ImGui::TextUnformatted(tr(use).c_str());
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(format_bytes(model.byte_size).c_str());
            ImGui::TableNextColumn();
            if (cyui::linkText(model.license_spdx.c_str())) SDL_OpenURL(model.license_url.c_str());
            cyui::tooltip(model.license_url.c_str());
            ImGui::TableNextColumn();
            const auto* weight = hub_weight(model);
            const auto* shared = weight && weight->resolution ? &*weight->resolution : nullptr;
            const auto status = shared ? shared->status : Availability::absent;
            const char* state = "Unchecked";
            if (shared) {
                switch (status) {
                case Availability::ready: state = "Shared and verified"; break;
                case Availability::absent: state = "Absent from CyModelHub"; break;
                case Availability::installing: state = "Installation in progress"; break;
                case Availability::incomplete: state = "Incomplete model"; break;
                case Availability::invalid: state = "Invalid model"; break;
                case Availability::unverified: state = "Model to verify"; break;
                case Availability::incompatible: state = "Incompatible model"; break;
                case Availability::ambiguous: state = "Several matching models"; break;
                }
            }
            const bool ready = shared && shared->ready();
            cyui::badge(tr(state).c_str(), ready ? cyui::Tone::success : cyui::Tone::warning);
            if (ready) cyui::tooltip(utf8(shared->entry.empty() ? shared->path : shared->entry).c_str());
            else if (shared && !shared->reasons.empty()) cyui::tooltip(shared->reasons.front().c_str());
            if (!ready && weight && weight->legacy) cyui::textFaint("%s", tr("Legacy model cache").c_str());
            ImGui::TableNextColumn();
            if (shared && status != Availability::invalid && status != Availability::ambiguous &&
                status != Availability::incompatible) {
                cyui::ScopedDisabled disabled(busy() || dialog_open_);
                const char* action = ready || status == Availability::unverified ? "Verify" :
                    status == Availability::installing ? "Wait for installation" : "Install via CyModelHub";
                if (cyui::iconTextButton(cyui::icon::download, label(action).c_str(),
                    ready ? cyui::Variant::ghost : cyui::Variant::primary)) download_model(model);
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    cyui::space(4);
    cyui::textFaint("%s", tr("CyVideoLab checks the size and SHA-256 of the weights before loading them.").c_str());
}

// ---- MCP integration ------------------------------------------------------------------

void App::page_integration() {
    page_header(tr("MCP integration").c_str(), tr("AI clients that support the Model Context Protocol (Claude Desktop, IDEs...) can "
        "start CyVideoLab in stdio mode to inspect and analyze videos of one folder.").c_str());
#if CYVIDEOLAB_DESKTOP_MCP
    const auto root = mcp_root_.empty()
        ? (player_.file().empty() ? fs::current_path() : fs::absolute(player_.file()).parent_path()) : mcp_root_;
    if (cyui::beginProperties("mcp-properties", 150)) {
        cyui::property(tr("Media folder").c_str(), tr("The MCP client can only read files inside this folder.").c_str());
        cyui::textMono("%s", utf8(root).c_str());
        cyui::property(tr("Legacy model cache").c_str());
        cyui::textMono("%s", utf8(cache_).c_str());
        cyui::property(tr("Plugins").c_str());
        ImGui::Text("%zu", plugin_paths_.size());
        cyui::endProperties();
    }
    {
        cyui::ScopedDisabled unavailable(busy() || dialog_open_);
        if (cyui::iconTextButton(cyui::icon::folder, label("Change folder").c_str())) dialog(Dialog::mcp_root);
    }
    ImGui::SameLine();
    const auto config = mcp_configuration(executable_, root, cache_, plugin_paths_);
    if (cyui::iconTextButton(cyui::icon::copy, label("Copy configuration").c_str(), cyui::Variant::primary))
        copy_text(config, "MCP configuration");
    cyui::space(4);
    cyui::sectionTitle(tr("Client configuration").c_str());
    {
        cyui::ScopedFont mono(cyui::monoFont());
        cyui::ScopedColor ground(ImGuiCol_FrameBg, cyui::palette().bg0);
        auto text = config;
        ImGui::InputTextMultiline("##mcp-config", text.data(), text.size() + 1, {-1, cyui::dp(220)}, ImGuiInputTextFlags_ReadOnly);
    }
    cyui::space(4);
    cyui::sectionTitle(tr("Tools offered").c_str());
    for (const auto& [name, text] : std::array<std::pair<const char*, const char*>, 4>{{
             {"cyvideolab_list_detectors", "List the detectors and configured plugins."},
             {"cyvideolab_inspect_video", "Read the container, duration and tracks of a video."},
             {"cyvideolab_analyze_video", "Run the detectors and return the JSON report."},
             {"cyvideolab_read_report", "Read a saved report after checking its SHA-256 against the video."}}}) {
        cyui::textMono("%s", name);
        ImGui::SameLine();
        cyui::textDim("— %s", tr(text).c_str());
    }
#else
    cyui::callout(cyui::Tone::info, tr("This build was compiled without the MCP server.").c_str());
#endif
}

} // namespace desktop
