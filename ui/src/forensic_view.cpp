#include <cyvideolab/ui/forensic_view.hpp>

#include <cyui/Core.h>
#include <cyui/modules/Timeline.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

#if CYVIDEOLAB_UI_TESTS
#include "forensic_view_probe.hpp"
#endif

namespace cyvideolab::ui {

void register_translations() {
    const cyui::TranslationCatalog english_to_french{
        {"Playback", "Lecture"}, {"Evidence", "Observations"},
        {"Timeline", "Chronologie"}, {"Alerts only", "Alertes seules"},
        {"Fit timeline", "Tout afficher"}, {"Object removal", "Objet effacé"},
        {"Open a video", "Ouvrir une vidéo"}, {"Decoding frame", "Décodage de l’image"},
        {"Mute audio", "Couper le son"}, {"Unmute audio", "Rétablir le son"},
        {"Selected video stream", "Piste vidéo sélectionnée"}, {"No report loaded", "Aucun rapport chargé"},
        {"Load a report or analyze this video.", "Chargez un rapport ou analysez cette vidéo."}, {"No alerts in this report", "Aucune alerte dans ce rapport"},
        {"Show all observations to inspect measurements.", "Affichez toutes les observations pour consulter les mesures."}, {"No observations", "Aucune observation"},
        {"The detector statuses explain coverage.", "Les états des détecteurs indiquent la couverture."}, {"Completed", "Terminé"},
        {"Insufficient data", "Données insuffisantes"}, {"Unavailable", "Indisponible"},
        {"Failed", "Échec"}, {"Not run", "Non exécuté"},
        {"Alert", "Alerte"}, {"Measurement", "Mesure"},
        {"Back to observations", "Retour aux observations"}, {"Go to marker", "Aller au repère"},
        {"Show prior frame", "Voir l’image précédente"}, {"Frame", "Image"},
        {"Track", "Piste"}, {"Method and limitations", "Méthode et limites"},
        {"Wheel to zoom, middle drag to pan", "Molette pour zoomer, glisser avec le bouton du milieu pour défiler"}, {"Model score", "Score du modèle"},
        {"Audio delay", "Décalage audio"}, {"Correlation", "Corrélation"},
        {"Overlap", "Recouvrement"}, {"Mean luma change", "Écart moyen de luminance"},
        {"Best patch distance", "Distance minimale du patch"}, {"GOP period", "Période GOP"},
        {"GOP phase", "Phase GOP"}, {"Peak count", "Nombre de pics"},
        {"Usable positions", "Positions exploitables"}, {"Expected false alarms", "Fausses alertes attendues"},
        {"Coded size", "Taille encodée"}, {"Unable to complete the operation", "L’opération n’a pas pu aboutir"},
        {"The host could not switch to the observation's video stream.", "Le lecteur ne peut pas sélectionner le flux vidéo de cette observation."}, {"Binary SHA-256", "SHA-256 du binaire"},
        {"Ctrl + wheel to scroll tracks", "Ctrl + molette pour faire défiler les pistes"}, {"Previous frame", "Image précédente"},
        {"Next frame", "Image suivante"}, {"Play", "Lire"},
        {"Pause", "Pause"}, {"P frames", "Images P"},
    };
    cyui::TranslationCatalog messages;
    for (const auto& [key, value] : english_to_french) messages.emplace("cyvideolab." + key, value);
    cyui::registerTranslations("fr", messages);
}


namespace {

std::string tr(const char* text) { return cyui::tr((std::string("cyvideolab.") + text).c_str(), text); }
std::string label(const char* text) { return cyui::trLabel((std::string("cyvideolab.") + text).c_str(), text); }

struct StatusLabel {
    const char* caption;
    cyui::Tone tone;
};

StatusLabel status_label(std::optional<AnalysisStatus> status) {
    if (!status) return {"Not run", cyui::Tone::neutral};
    switch (*status) {
    case AnalysisStatus::completed: return {"Completed", cyui::Tone::success};
    case AnalysisStatus::insufficient_data: return {"Insufficient data", cyui::Tone::warning};
    case AnalysisStatus::unavailable: return {"Unavailable", cyui::Tone::neutral};
    case AnalysisStatus::failed: return {"Failed", cyui::Tone::error};
    }
    return {"Unavailable", cyui::Tone::neutral};
}

const char* metric_label(const std::string& name) {
    constexpr std::array<std::pair<std::string_view, const char*>, 13> names{{
        {"model_score", "Model score"}, {"audio_delay", "Audio delay"}, {"correlation", "Correlation"},
        {"overlap", "Overlap"}, {"mean_luma_change", "Mean luma change"}, {"best_patch_distance", "Best patch distance"},
        {"gop_period", "GOP period"}, {"gop_phase", "GOP phase"}, {"peak_count", "Peak count"},
        {"usable_positions", "Usable positions"}, {"expected_false_alarms", "Expected false alarms"},
        {"coded_size", "Coded size"}, {"usable_p_frames", "P frames"}
    }};
    const auto found = std::ranges::find(names, name, &decltype(names)::value_type::first);
    return found == names.end() ? name.c_str() : found->second;
}

std::string metric_text(const ReportMetric& metric) {
    if (!std::isfinite(metric.value)) return "-";
    char buffer[96]{};
    if (metric.name == "audio_delay") {
        std::snprintf(buffer, sizeof(buffer), "%+.0f ms", metric.value * 1000);
    } else {
        std::snprintf(buffer, sizeof(buffer), "%.5g %s", metric.value, metric.unit.c_str());
    }
    return buffer;
}

std::optional<double> seconds_of(const ReportMoment& value) {
    const auto t = value.seconds ? value.seconds : value.pts ? std::optional(value.pts->seconds()) : std::nullopt;
    return t && std::isfinite(*t) ? t : std::nullopt;
}


struct Lane {
    std::string_view id;
    const char* label;
    bool built_in;
    std::optional<AnalysisStatus> status;
    std::optional<int> video_stream;
    std::string_view detail, method, method_version;
    std::span<const ModelSpec> models;
    std::span<const std::string> limitations;
    std::span<const ReportMetric> summary, settings;
    std::span<const ReportObservation> observations;
    const PluginInfo* plugin{};

    [[nodiscard]] std::string title() const { return built_in ? tr(label) : label; }
};

template<class Detector>
Lane make_lane(std::string_view id, const char* label, const Detector* result,
    std::span<const ModelSpec> models = {}, const PluginInfo* plugin = nullptr) {
    if (!result) return {id, label, true, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, nullptr};
    return {id, label, !plugin, result->status, result->video_stream, result->detail,
        result->method, result->method_version, models, result->limitations,
        result->summary, result->settings, result->observations, plugin};
}

struct Marker {
    std::size_t lane{}, observation{};
    std::optional<std::size_t> evidence;
    double start{}, end{};
    bool timed{};
};

ImVec2 full_size(ImVec2 size) {
    const auto available = ImGui::GetContentRegionAvail();
    return {size.x > 0 ? size.x : available.x, size.y > 0 ? size.y : available.y};
}

} // namespace

struct ForensicView::Impl {
    void preview(Playback& player) {
        const auto media = player.snapshot();
        cyui::sectionTitle(tr("Playback").c_str());
        const auto* metadata = player.media_info();
        const auto track = player.video_index();
        if (media.ready && metadata) {
            ImGui::SameLine(0, cyui::dp(12));
            const auto info = std::ranges::find(metadata->streams, track, &StreamInfo::index);
            if (info != metadata->streams.end())
                cyui::textDim("%s  %d × %d", info->codec.c_str(), info->width, info->height);
        }
        if (metadata && track >= 0 && std::ranges::count_if(metadata->streams, [](const StreamInfo& stream) {
            return stream.kind == StreamKind::video && !stream.attached_picture;
        }) > 1) {
            ImGui::SameLine();
            ImGui::SetNextItemWidth(cyui::dp(86));
            const auto selected = std::to_string(player.video_index());
            if (ImGui::BeginCombo("##video-stream", selected.c_str())) {
                for (const auto& stream : metadata->streams) {
                    if (stream.kind == StreamKind::video && !stream.attached_picture &&
                        ImGui::Selectable(std::to_string(stream.index).c_str(), stream.index == player.video_index())) {
                        player.select_video(stream.index);
                    }
                }
                ImGui::EndCombo();
            }
            cyui::tooltip(tr("Selected video stream").c_str());
        }
        const auto available = ImGui::GetContentRegionAvail();
        const ImVec2 size{std::max(cyui::dp(1), available.x),
            std::max(cyui::dp(1), available.y - ImGui::GetFrameHeightWithSpacing() - cyui::dp(6))};
        const auto origin = ImGui::GetCursorScreenPos();
        const ImVec2 corner{origin.x + size.x, origin.y + size.y};
        auto* draw = ImGui::GetWindowDrawList();
        const auto& palette = cyui::palette();
        draw->AddRectFilled(origin, corner, palette.bg0, cyui::dp(5));
        if (media.frame.texture && media.frame.width > 0 && media.frame.height > 0) {
            const float scale = std::min(size.x / media.frame.width, size.y / media.frame.height);
            const ImVec2 dimensions{media.frame.width * scale, media.frame.height * scale};
            const ImVec2 first{origin.x + (size.x - dimensions.x) / 2, origin.y + (size.y - dimensions.y) / 2};
            const ImVec2 last{first.x + dimensions.x, first.y + dimensions.y};
            draw->AddImage(media.frame.texture, first, last);
            draw_region(player, draw, first, last);
        } else {
            const auto heading = tr(!media.error.empty() ? "Unable to complete the operation" :
                media.ready ? "Decoding frame" : "Open a video");
            const ImVec2 title_end{corner.x, origin.y + size.y};
            cyui::centredText(draw, origin, title_end, palette.textDim, heading.c_str());
        }
        ImGui::Dummy(size);
        {
            cyui::ScopedDisabled disabled(!media.ready);
            if (cyui::iconButton(cyui::icon::chevronLeft, tr("Previous frame").c_str())) player.step(-1);
            ImGui::SameLine();
            if (cyui::iconButton(media.playing ? cyui::icon::pause : cyui::icon::play,
                tr(media.playing ? "Pause" : "Play").c_str(), media.playing)) player.play(!media.playing);
            ImGui::SameLine();
            if (cyui::iconButton(cyui::icon::chevronRight, tr("Next frame").c_str())) player.step(1);
        }
        ImGui::SameLine(0, cyui::dp(10));
        cyui::textMono("%s / %s", format_timecode(media.position).c_str(), format_timecode(media.duration).c_str());
        ImGui::SameLine();
        cyui::alignRight(cyui::dp(154));
        {
            cyui::ScopedDisabled disabled(!media.ready || !player.has_audio());
            if (cyui::iconButton(media.muted ? cyui::icon::mute : cyui::icon::volume,
                tr(media.muted ? "Unmute audio" : "Mute audio").c_str(), media.muted)) player.mute(!media.muted);
            ImGui::SameLine();
            float volume = media.volume * 100;
            if (cyui::sliderBar("##volume", &volume, 0, 100, "%.0f%%", cyui::dp(108))) player.volume(volume / 100);
        }
    }

    void draw_region(const Playback& player, ImDrawList* draw, ImVec2 first, ImVec2 last) const {
        if (!selection_ || !overlay_position_ || !player.frame_presentation() ||
            std::abs(*overlay_position_ - *player.frame_presentation()) > 0.012) return;
        const auto& marker = markers_[*selection_];
        const auto stream = lanes_[marker.lane].video_stream;
        if (stream && player.video_index() >= 0 && *stream != player.video_index()) return;
        const auto& region = hit(marker).region;
        if (!region || region->raster_width <= 0 || region->raster_height <= 0) return;
        const auto& r = *region;
        const auto x = [&](double p) { return first.x + static_cast<float>(p / r.raster_width) * (last.x - first.x); };
        const auto y = [&](double p) { return first.y + static_cast<float>(p / r.raster_height) * (last.y - first.y); };
        draw->PushClipRect(first, last, true);
        draw->AddRect({x(r.x), y(r.y)}, {x(r.x + r.width), y(r.y + r.height)}, cyui::palette().accent,
            cyui::dp(2), 0, cyui::dp(2));
        draw->PopClipRect();
    }

    void set_report(std::shared_ptr<const ForensicReportWithPlugins> report) {
        report_ = std::move(report);
        lanes_.clear();
        markers_.clear();
        list_.clear();
        clear_selection();
        problem_.clear();
        timeline_.verticalScroll = 0;
        ++revision_;
        fit_pending_ = true;
#if CYVIDEOLAB_UI_TESTS
        target_.reset();
        target_marker_.reset();
#endif
        constexpr std::array tools{AnalysisTool::face_swap, AnalysisTool::lip_sync,
            AnalysisTool::object_removal, AnalysisTool::double_compression};
        constexpr std::array labels{"Face-swap", "Lip-sync", "Object removal", "Double compression"};
        const bool plugins_only = report_ && report_->base.detectors.empty() && !report_->plugins.empty();
        for (std::size_t i = 0; !plugins_only && i < tools.size(); ++i) {
            const DetectorReport* detector = nullptr;
            if (report_) {
                const auto& results = report_->base.detectors;
                const auto it = std::ranges::find(results, tools[i], &DetectorReport::tool);
                if (it != results.end()) detector = &*it;
            }
            lanes_.push_back(make_lane(report_tool_name(tools[i]), labels[i], detector,
                detector ? std::span<const ModelSpec>(detector->models) : std::span<const ModelSpec>{}));
        }
        if (report_) {
            for (const auto& result : report_->plugins) {
                const auto& plugin = result.plugin;
                lanes_.push_back(make_lane(plugin.id, plugin.name.empty() ? plugin.id.c_str() : plugin.name.c_str(),
                    &result, plugin.models, &plugin));
            }
        }
        for (std::size_t lane = 0; lane < lanes_.size(); ++lane) {
            const auto hits = lanes_[lane].observations;
            for (std::size_t i = 0; i < hits.size(); ++i) {
                const auto& observation = hits[i];
                const auto time = seconds_of(observation.start);
                list_.push_back(markers_.size());
                markers_.push_back({lane, i, {}, time.value_or(0),
                    time ? std::max(*time, seconds_of(observation.end).value_or(*time)) : 0, time.has_value()});
                for (std::size_t e = 0; e < observation.evidence_frames.size(); ++e) {
                    if (const auto t = seconds_of(observation.evidence_frames[e].position)) {
                        markers_.push_back({lane, i, e, *t, *t, true});
                    }
                }
            }
        }
        std::ranges::stable_sort(list_, [&](std::size_t a, std::size_t b) {
            const auto& first = markers_[a];
            const auto& second = markers_[b];
            return first.timed != second.timed ? first.timed : first.start < second.start;
        });
    }

    const ReportObservation& hit(const Marker& m) const { return lanes_[m.lane].observations[m.observation]; }

    void clear_selection() {
        selection_.reset();
        selected_lane_.reset();
        overlay_position_.reset();
        prior_cutoff_.reset();
        timeline_.selected.clear();
    }

    void update_overlay(const Playback& player) {
        const auto frame = player.frame_presentation();
        if (prior_cutoff_ && frame && *frame < *prior_cutoff_ - 1e-9) {
            overlay_position_ = frame;
            prior_cutoff_.reset();
        }
    }

    void select_marker(std::size_t index, Playback& player) {
        const auto& marker = markers_[index];
        const auto& entry = lanes_[marker.lane];
        const auto& observation = hit(marker);
        clear_selection();
        problem_.clear();
        selection_ = index;
        selected_lane_ = marker.lane;
        timeline_.selected = {index + 1};
        if (!marker.timed || !player.snapshot().ready) return;
        try {
            player.play(false);
            if (entry.video_stream && player.video_index() >= 0 && player.video_index() != *entry.video_stream &&
                !player.select_video(*entry.video_stream)) {
                problem_ = tr("The host could not switch to the observation's video stream.");
                return;
            }
            player.jump_to_presentation(marker.start);
            if (!marker.evidence && observation.region && observation.region->frame == observation.start.frame)
                overlay_position_ = marker.start;
        } catch (const std::exception& error) {
            problem_ = error.what();
        }
    }

    void fit(const Playback& player) {
        const auto duration = player.snapshot().duration;
        const auto from_report = report_ ? report_->base.media.duration_seconds.value_or(0) : 0;
        const auto span = duration > 0 && std::isfinite(duration) ? duration : from_report;
        timeline_.view = {0, span > 0 && std::isfinite(span) ? span : 10};
    }

    float timeline_height() const {
        return cyui::dp(33 * static_cast<float>(std::clamp(lanes_.size(), std::size_t{1}, std::size_t{6}))) +
            ImGui::GetFrameHeight() + cyui::dp(2);
    }

    std::string short_caption(const Marker& marker) const {
        const auto& observation = hit(marker);
        const auto m = std::ranges::find_if(observation.metrics, [](const ReportMetric& value) {
            return value.name == "audio_delay" || value.name == "gop_period";
        });
        return m == observation.metrics.end() ? std::string{} : metric_text(*m);
    }

    void timeline_panel(Playback& player, float height) {
        const auto playback = player.snapshot();
        if (fit_pending_) {
            fit(player);
            fit_pending_ = !playback.ready && !report_;
        }
        cyui::sectionTitle(tr("Timeline").c_str());
        ImGui::SameLine(0, cyui::dp(14));
        if (ImGui::GetContentRegionAvail().x >= cyui::dp(570)) {
            cyui::textFaint("%s", tr(lanes_.size() > 6 ? "Ctrl + wheel to scroll tracks" :
                "Wheel to zoom, middle drag to pan").c_str());
            ImGui::SameLine();
        }
        const auto fit_label = label("Fit timeline");
        const auto alert_label = label("Alerts only");
        cyui::alignRight(cyui::buttonWidth(fit_label.c_str()) + cyui::buttonWidth(alert_label.c_str()) + cyui::dp(40));
        ImGui::Checkbox(alert_label.c_str(), &alerts_only_);
        ImGui::SameLine();
        if (cyui::ghostButton(fit_label.c_str())) fit(player);

        std::vector<cyui::TimelineLane> lanes;
        lanes.reserve(lanes_.size());
        for (std::size_t i = 0; i < lanes_.size(); ++i) lanes.push_back({i + 1, lanes_[i].title(), 33});
        const auto available = ImGui::GetContentRegionAvail();
        const ImVec2 size{available.x, height > 0 ? height : timeline_height()};
        const auto position = ImGui::GetCursorScreenPos();
        const auto mouse = ImGui::GetIO().MousePos;
        const bool clicked = ImGui::IsWindowHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left) &&
            mouse.x >= position.x && mouse.y >= position.y && mouse.x < position.x + size.x && mouse.y < position.y + size.y;
        const auto origin = player.origin();
        const double point_width = timeline_.view.span() * cyui::dp(9) / std::max(cyui::dp(20), available.x - cyui::dp(150));
        std::vector<cyui::TimelineClip> clips;
        for (std::size_t i = 0; i < markers_.size(); ++i) {
            const auto& marker = markers_[i];
            const auto& observation = hit(marker);
            const double start = marker.start - origin, end = marker.end - origin;
            if (!marker.timed || (alerts_only_ && !observation.alert) || end + point_width < timeline_.view.min ||
                start > timeline_.view.max) continue;
            const auto caption = !marker.evidence && end - start > point_width * 10 ? short_caption(marker) : std::string{};
            clips.push_back({i + 1, marker.lane + 1, start, std::max(point_width, marker.evidence ? 0.0 : end - start),
                caption, static_cast<int>(marker.lane % 12), true});
        }
        cyui::TimelineOptions options;
        options.playhead = playback.position;
        options.readOnly = true;
        options.revision = revision_;
        options.formatTime = [](double value) { return format_timecode(value, std::abs(value) < 10); };
#if CYVIDEOLAB_UI_TESTS
        if (exercise_ && !target_ && playback.ready && player.frame_presentation()) {
            options.drawClip = [&](const cyui::TimelineClip& clip, const cyui::Rect& bounds) {
                const auto index = static_cast<std::size_t>(clip.id - 1);
                if (!target_ && (tool_.empty() || lanes_[markers_[index].lane].id == tool_)) {
                    target_ = ImVec2{(bounds.min.x + bounds.max.x) / 2, (bounds.min.y + bounds.max.y) / 2};
                    target_marker_ = index;
                }
            };
        }
#endif
        if (clicked) timeline_.selected.clear();
        const auto result = cyui::timeline("forensic-timeline", timeline_, lanes, clips, {}, size, options);
        if (result.seek && playback.seekable) {
            overlay_position_.reset();
            prior_cutoff_.reset();
            player.seek(result.time);
        } else if (clicked && !timeline_.selected.empty() && timeline_.selected.back() != 0) {
            select_marker(static_cast<std::size_t>(timeline_.selected.back() - 1), player);
        } else if (selection_) {
            timeline_.selected = {*selection_ + 1};
        }
    }

    void properties(std::span<const ReportMetric> measures) const {
        for (const auto& value : measures) {
            cyui::property(tr(metric_label(value.name)).c_str());
            cyui::textMono("%s", metric_text(value).c_str());
        }
    }

    void selected_evidence(Playback& player) {
        const auto& entry = lanes_[*selected_lane_];
        const auto status = status_label(entry.status);
        cyui::sectionTitle(entry.title().c_str());
        if (!selection_) {
            cyui::badge(tr(status.caption).c_str(), status.tone);
            if (!entry.detail.empty()) ImGui::TextWrapped("%s", entry.detail.data());
            if (!entry.summary.empty() && cyui::beginProperties("tool-summary", 130)) {
                properties(entry.summary);
                cyui::endProperties();
            }
        } else {
            const auto selected_index = *selection_;
            const auto& marker = markers_[selected_index];
            const auto& observation = hit(marker);
            const auto* evidence = marker.evidence ? &observation.evidence_frames[*marker.evidence] : nullptr;
            const auto& position = evidence ? evidence->position : observation.start;
            cyui::badge(tr(observation.alert ? "Alert" : "Measurement").c_str(),
                observation.alert ? cyui::Tone::warning : cyui::Tone::info);
            if (marker.timed) {
                ImGui::SameLine();
                cyui::textMono("%s", format_timecode(marker.start - player.origin()).c_str());
                if (player.snapshot().ready) {
                    if (cyui::button(label("Go to marker").c_str())) select_marker(selected_index, player);
                    if (!evidence && observation.region && observation.start.frame &&
                        observation.region->frame < *observation.start.frame && problem_.empty()) {
                        ImGui::SameLine();
                        if (cyui::ghostButton(label("Show prior frame").c_str())) {
                            player.play(false);
                            player.show_frame_before(marker.start);
                            overlay_position_.reset();
                            prior_cutoff_ = marker.start;
                        }
                    }
                }
            }
            cyui::divider(4);
            if (cyui::beginProperties("evidence-properties", 130)) {
                if (position.frame) {
                    cyui::property(tr("Frame").c_str());
                    cyui::textMono("%llu", static_cast<unsigned long long>(*position.frame));
                }
                if (observation.track_id) {
                    cyui::property(tr("Track").c_str());
                    cyui::textMono("%llu", static_cast<unsigned long long>(*observation.track_id));
                }
                properties(observation.metrics);
                if (evidence) properties(std::span(&evidence->metric, 1));
                cyui::endProperties();
            }
        }
        if (cyui::beginSection(label("Method and limitations").c_str(), false)) {
            ImGui::TextWrapped("%s  v%s", entry.method.data(), entry.method_version.data());
            if (entry.plugin) {
                const auto& plugin = *entry.plugin;
                ImGui::TextWrapped("%s %s (%s)", plugin.id.c_str(), plugin.version.c_str(), plugin.license_spdx.c_str());
                ImGui::TextWrapped("%s", plugin.source_url.c_str());
                cyui::textFaint("%s", tr("Binary SHA-256").c_str());
                ImGui::TextWrapped("%s", plugin.binary_sha256.c_str());
            }
            for (const auto& model : entry.models)
                ImGui::TextWrapped("%s %s · %s", model.id.c_str(), model.version.c_str(), model.license_spdx.c_str());
            for (const auto& item : entry.limitations) ImGui::BulletText("%s", item.c_str());
            if (!entry.settings.empty() && cyui::beginProperties("tool-settings", 130)) {
                properties(entry.settings);
                cyui::endProperties();
            }
            cyui::endSection();
        }
    }

    void evidence_panel(Playback& player) {
        cyui::heading(tr("Evidence").c_str(), 3);
        if (selected_lane_) {
            if (cyui::ghostButton(label("Back to observations").c_str())) clear_selection();
            else selected_evidence(player);
            return;
        }
        for (std::size_t i = 0; i < lanes_.size(); ++i) {
            const auto& lane = lanes_[i];
            const auto status = status_label(lane.status);
            const auto title = lane.title();
            cyui::statusDot(cyui::categorical(static_cast<int>(i % 12)), title.c_str());
            ImGui::SameLine();
            const auto status_text = tr(status.caption);
            if (lane.status) {
                ImGui::PushID(static_cast<int>(i));
                const auto available = ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize(status_text.c_str()).x;
                if (ImGui::Selectable((title + "###tool").c_str(), false, ImGuiSelectableFlags_None,
                    {std::max(cyui::dp(30), available - cyui::dp(32)), 0})) selected_lane_ = i;
                ImGui::PopID();
            } else {
                ImGui::TextUnformatted(title.c_str());
            }
            ImGui::SameLine();
            cyui::alignRight(ImGui::CalcTextSize(status_text.c_str()).x + cyui::dp(14));
            cyui::badge(status_text.c_str(), status.tone);
        }
        cyui::divider(5);
        if (!report_) {
            cyui::emptyState(tr("No report loaded").c_str(), tr("Load a report or analyze this video.").c_str(), cyui::icon::document);
            return;
        }
        std::vector<std::size_t> visible;
        visible.reserve(list_.size());
        for (auto i : list_) if (!alerts_only_ || hit(markers_[i]).alert) visible.push_back(i);
        if (visible.empty()) {
            cyui::emptyState(tr(alerts_only_ ? "No alerts in this report" : "No observations").c_str(),
                tr(alerts_only_ ? "Show all observations to inspect measurements." :
                    "The detector statuses explain coverage.").c_str(), cyui::icon::search);
            return;
        }
        ImGuiListClipper clip;
        clip.Begin(static_cast<int>(visible.size()));
        while (clip.Step()) {
            for (int i = clip.DisplayStart; i < clip.DisplayEnd; ++i) {
                const auto index = visible[static_cast<std::size_t>(i)];
                const auto& marker = markers_[index];
                const auto time = marker.timed ? format_timecode(marker.start - player.origin()) + "   " : std::string{};
                const auto row = time + lanes_[marker.lane].title() + "###row-" + std::to_string(index);
                if (ImGui::Selectable(row.c_str())) select_marker(index, player);
            }
        }
    }

    std::shared_ptr<const ForensicReportWithPlugins> report_;
    std::vector<Lane> lanes_;
    std::vector<Marker> markers_;
    std::vector<std::size_t> list_;
    std::optional<std::size_t> selection_, selected_lane_;
    std::optional<double> overlay_position_, prior_cutoff_;
    cyui::TimelineState timeline_;
    std::uint64_t revision_{};
    std::string problem_;
    bool alerts_only_{true}, fit_pending_{true};
#if CYVIDEOLAB_UI_TESTS
    bool exercise_{};
    std::string tool_;
    std::optional<ImVec2> target_;
    std::optional<std::size_t> target_marker_;
#endif
};

ForensicView::ForensicView() : impl_(std::make_unique<Impl>()) { impl_->set_report({}); }
ForensicView::~ForensicView() = default;
void ForensicView::set_report(std::shared_ptr<const ForensicReportWithPlugins> value) { impl_->set_report(std::move(value)); }
void ForensicView::set_alerts_only(bool value) noexcept { impl_->alerts_only_ = value; }
bool ForensicView::alerts_only() const noexcept { return impl_->alerts_only_; }
std::string_view ForensicView::error() const noexcept { return impl_->problem_; }

std::optional<EvidenceSelection> ForensicView::selection() const noexcept {
    if (!impl_->selection_) return {};
    const auto& marker = impl_->markers_[*impl_->selection_];
    return EvidenceSelection{impl_->lanes_[marker.lane].id, marker.observation,
        marker.evidence, marker.timed ? std::optional(marker.start) : std::nullopt};
}

void ForensicView::draw(const char* id, Playback& playback, ImVec2 size) {
    if (ImGui::BeginChild(id, full_size(size), ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar)) {
        if (!error().empty()) cyui::callout(cyui::Tone::error, impl_->problem_.c_str());
        const auto area = ImGui::GetContentRegionAvail();
        const float timeline_height = std::min(impl_->timeline_height(), std::max(cyui::dp(54), area.y * .55f));
        const float panel_height = std::max(cyui::dp(64), area.y - timeline_height - cyui::dp(36));
        const float gap = cyui::dp(10);
        const float inspector = std::min(area.x * .43f, std::clamp(area.x * .28f, cyui::dp(235), cyui::dp(430)));
        draw_player("preview-panel", playback, {std::max(cyui::dp(30), area.x - inspector - gap), panel_height});
        ImGui::SameLine(0, gap);
        draw_observations("evidence-panel", playback, {inspector, panel_height});
        cyui::space(4);
        impl_->timeline_panel(playback, timeline_height);
    }
    ImGui::EndChild();
}

void ForensicView::draw_player(const char* id, Playback& playback, ImVec2 size) {
    if (ImGui::BeginChild(id, full_size(size), ImGuiChildFlags_Borders, ImGuiWindowFlags_NoScrollbar)) {
        impl_->update_overlay(playback);
        impl_->preview(playback);
    }
    ImGui::EndChild();
}

void ForensicView::draw_timeline(const char* id, Playback& playback, ImVec2 size) {
    if (size.y <= 0) size.y = impl_->timeline_height() + ImGui::GetFrameHeightWithSpacing() + cyui::dp(6);
    if (ImGui::BeginChild(id, full_size(size), ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar)) {
        impl_->timeline_panel(playback, std::max(cyui::dp(25), size.y - ImGui::GetFrameHeightWithSpacing() - cyui::dp(6)));
    }
    ImGui::EndChild();
}

void ForensicView::draw_observations(const char* id, Playback& playback, ImVec2 size) {
    if (ImGui::BeginChild(id, full_size(size), ImGuiChildFlags_Borders)) impl_->evidence_panel(playback);
    ImGui::EndChild();
}

#if CYVIDEOLAB_UI_TESTS
void ForensicViewProbe::start(ForensicView& view, std::string tool_id) {
    view.impl_->exercise_ = true;
    view.impl_->tool_ = std::move(tool_id);
}
std::optional<ImVec2> ForensicViewProbe::target(const ForensicView& view) { return view.impl_->target_; }
std::optional<double> ForensicViewProbe::selected_time(const ForensicView& view) {
    const auto& impl = *view.impl_;
    if (!impl.target_marker_ || impl.selection_ != impl.target_marker_) return {};
    return impl.markers_[*impl.target_marker_].start;
}
#endif

} // namespace cyvideolab::ui

