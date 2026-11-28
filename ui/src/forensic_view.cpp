#include <cyvideolab/ui/forensic_view.hpp>

#include <cyui/CyUI.h>
#include <cyui/modules/Timeline.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string_view>

#if CYVIDEOLAB_UI_TESTS
#include "forensic_view_probe.hpp"
#endif

namespace cyvideolab::ui {

static_assert(CYUI_VERSION_NUM == 10300 && std::string_view(CYUI_VERSION) == "1.3.0",
    "CyVideoLab requires CyUI 1.3.0");

namespace {

// English source texts and their French translations. Keys are prefixed with "cyvideolab."
// so they never collide with host catalogs.
const cyui::TranslationCatalog& french_catalog() {
    static const cyui::TranslationCatalog catalog{
        {"Playback", "Lecture"}, {"Observations", "Observations"}, {"Evidence", "Observations"},
        {"Timeline", "Chronologie"}, {"Alerts only", "Alertes seules"},
        {"Fit timeline", "Tout afficher"}, {"Face-swap", "Échange de visage"}, {"Lip-sync", "Synchronisation labiale"},
        {"Object removal", "Objet effacé"}, {"Double compression", "Double compression"},
        {"Open a video", "Ouvrez une vidéo"}, {"Decoding frame", "Décodage de l’image"},
        {"Mute audio", "Couper le son"}, {"Unmute audio", "Rétablir le son"},
        {"Selected video stream", "Piste vidéo sélectionnée"}, {"No report loaded", "Aucun rapport chargé"},
        {"Run the analysis or open a saved JSON report to list observations.",
            "Lancez l’analyse ou ouvrez un rapport JSON enregistré pour lister les observations."},
        {"No alerts in this report", "Aucune alerte dans ce rapport"},
        {"Turn off \"Alerts only\" to inspect every measurement.", "Désactivez « Alertes seules » pour consulter toutes les mesures."},
        {"No observations", "Aucune observation"},
        {"The detector statuses explain coverage.", "Les états des détecteurs indiquent la couverture."},
        {"Completed", "Terminé"}, {"Insufficient data", "Données insuffisantes"}, {"Unavailable", "Indisponible"},
        {"Failed", "Échec"}, {"Not run", "Non exécuté"},
        {"The detector ran on usable material.", "Le détecteur a fonctionné sur des données exploitables."},
        {"The video did not provide enough usable material for this detector.",
            "La vidéo ne contient pas assez de matière exploitable pour ce détecteur."},
        {"The detector lacks its model weights or does not apply to this stream.",
            "Le détecteur n’a pas ses poids de modèle ou ne s’applique pas à ce flux."},
        {"The detector stopped on an error. See its detail.", "Le détecteur s’est arrêté sur une erreur. Consultez le détail."},
        {"This detector is absent from the report.", "Ce détecteur est absent du rapport."},
        {"Alert", "Alerte"}, {"Measurement", "Mesure"},
        {"Back to observations", "Retour aux observations"}, {"Go to marker", "Aller au repère"},
        {"Show prior frame", "Voir l’image précédente"}, {"Frame", "Image"},
        {"Track", "Piste"}, {"Method and limitations", "Méthode et limites"},
        {"Wheel to zoom, middle drag to pan", "Molette : zoom · bouton du milieu : défilement"},
        {"Ctrl + wheel to scroll tracks", "Ctrl + molette pour faire défiler les pistes"},
        {"Unable to complete the operation", "L’opération n’a pas pu aboutir"},
        {"The host could not switch to the observation's video stream.", "Le lecteur ne peut pas sélectionner le flux vidéo de cette observation."},
        {"Binary SHA-256", "SHA-256 du binaire"}, {"Previous frame (Left)", "Image précédente (←)"},
        {"Next frame (Right)", "Image suivante (→)"}, {"Play (Space)", "Lire (Espace)"},
        {"Pause (Space)", "Pause (Espace)"}, {"Back to start (Home)", "Revenir au début (Début)"},
        {"Previous observation (P)", "Observation précédente (P)"}, {"Next observation (N)", "Observation suivante (N)"},
        {"Show flagged regions", "Afficher les zones signalées"}, {"Hide flagged regions", "Masquer les zones signalées"},
        {"Flagged region", "Zone signalée"}, {"All detectors", "Tous les détecteurs"},
        {"Detectors", "Détecteurs"}, {"How to read this result", "Comment lire ce résultat"},
        {"An alert is an indication to examine in context, never proof of manipulation on its own.",
            "Une alerte est un indice à examiner dans son contexte, jamais une preuve de manipulation à elle seule."},
        {"Start", "Début"}, {"End", "Fin"}, {"Duration", "Durée"}, {"Region", "Zone"}, {"Kind", "Type"},
        {"Show only this detector", "N’afficher que ce détecteur"}, {"Show all detectors", "Afficher tous les détecteurs"},
        {"Status", "État"}, {"Alerts", "Alertes"}, {"alert", "alerte"}, {"alerts", "alertes"}, {"Models", "Modèles"}, {"Plugin", "Extension"},
        {"Click a marker to inspect it.", "Cliquez sur un repère pour l’examiner."},
        {"Untimed observation", "Observation sans horodatage"},
        // Metric names.
        {"Model score", "Score du modèle"}, {"Audio delay", "Décalage audio"}, {"Correlation", "Corrélation"},
        {"Overlap", "Recouvrement"}, {"Mean luma change", "Écart moyen de luminance"},
        {"Best patch distance", "Distance minimale du patch"}, {"GOP period", "Période GOP"},
        {"GOP phase", "Phase GOP"}, {"Peak count", "Nombre de pics"},
        {"Usable positions", "Positions exploitables"}, {"Expected false alarms", "Fausses alertes attendues"},
        {"Coded size", "Taille encodée"}, {"Usable P frames", "Images P exploitables"},
        {"Decoded frames", "Images décodées"}, {"Usable frame pairs", "Paires d’images exploitables"},
        {"Analysis size", "Taille d’analyse"}, {"Face detection threshold", "Seuil de détection des visages"},
        {"Minimum track overlap", "Recouvrement minimal du suivi"}, {"Maximum missed frames", "Images manquées maximales"},
        {"Sampling interval", "Intervalle d’échantillonnage"}, {"Score threshold", "Seuil du score"},
        {"Minimum face size", "Taille minimale du visage"}, {"Window", "Fenêtre"}, {"Step", "Pas"},
        {"Maximum lag", "Décalage maximal"}, {"Minimum correlation", "Corrélation minimale"},
        {"Alarm delay", "Décalage d’alerte"}, {"Agreeing windows", "Fenêtres concordantes"},
        {"Agreement tolerance", "Tolérance de concordance"}, {"Selected track", "Piste choisie"},
        {"Confirmation frames", "Images de confirmation"}, {"Search radius", "Rayon de recherche"},
        {"Minimum area", "Surface minimale"}, {"Maximum area", "Surface maximale"},
        {"Minimum luma change", "Écart minimal de luminance"}, {"Maximum patch distance", "Distance maximale du patch"},
        {"Maximum scene change", "Changement de scène maximal"}, {"Maximum frame gap", "Écart maximal entre images"},
        {"Minimum period", "Période minimale"}, {"Maximum period", "Période maximale"},
        {"Neighbourhood", "Voisinage"}, {"Minimum peaks", "Pics minimaux"}, {"Minimum peak ratio", "Rapport minimal des pics"},
        {"Maximum expected false alarms", "Fausses alertes attendues maximales"},
        {"frames", "images"}, {"pairs", "paires"}, {"peaks", "pics"}, {"positions", "positions"},
        {"windows", "fenêtres"}, {"bytes", "octets"},
        // Observation kinds.
        {"Face manipulation score", "Score de manipulation du visage"}, {"Audio-visual delay", "Décalage audio-vidéo"},
        {"Local disappearance", "Disparition locale"}, {"Previous GOP candidate", "Ancien GOP candidat"},
        // Detector explanations.
        {"Scores tracked faces with a CLIP classifier trained on manipulated faces. A score above the threshold marks a face compatible with a face-swap.",
            "Évalue les visages suivis avec un classifieur CLIP entraîné sur des visages manipulés. Un score au-dessus du seuil signale un visage compatible avec un échange de visage."},
        {"Compares lip motion with audio activity in sliding windows. A stable delay beyond the alarm threshold suggests desynchronised or dubbed speech.",
            "Compare le mouvement des lèvres à l’activité audio sur des fenêtres glissantes. Un décalage stable au-delà du seuil d’alerte suggère une parole désynchronisée ou doublée."},
        {"Follows motion and looks for a region that disappears suddenly while its surroundings stay consistent, as object removal or inpainting can leave.",
            "Suit le mouvement et cherche une zone qui disparaît brusquement alors que son entourage reste cohérent, comme peut le laisser un effacement d’objet ou un remplissage."},
        {"Looks for periodic peaks in the coded size of H.264 P-frames. A regular, displaced period suggests a previous encoding with another GOP.",
            "Cherche des pics périodiques dans la taille encodée des images P H.264. Une période régulière et décalée suggère un encodage antérieur avec un autre GOP."},
        // Fixed report texts written by the built-in detectors.
        {"Frame-level manipulation score; threshold needs validation for each domain.",
            "Score de manipulation par image ; le seuil doit être validé pour chaque domaine."},
        {"Faces below the size or tracking threshold are outside coverage.",
            "Les visages sous le seuil de taille ou de suivi ne sont pas couverts."},
        {"Measures timing between mouth aperture and audio activity; phonetic agreement is outside scope.",
            "Mesure le décalage entre l’ouverture de la bouche et l’activité audio ; la concordance phonétique n’est pas évaluée."},
        {"Dubbing, multiple speakers and off-camera speech can affect the measurement.",
            "Le doublage, plusieurs locuteurs ou une voix hors champ peuvent fausser la mesure."},
        {"Detects a local disappearance after visible motion.", "Détecte une disparition locale après un mouvement visible."},
        {"Occlusion and departures from the search region can resemble removal.",
            "Une occlusion ou une sortie de la zone de recherche peut ressembler à un effacement."},
        {"Continuous inpainting can leave no detectable transition.",
            "Un remplissage continu peut ne laisser aucune transition détectable."},
        {"Targets a previous regular, displaced H.264 GOP.", "Cible un ancien GOP H.264 régulier et décalé."},
        {"Coded P-frame sizes are indirect evidence; periodic content can also produce peaks.",
            "La taille des images P est un indice indirect ; un contenu périodique peut aussi produire des pics."},
        {"The false-alarm estimate is conditional on the statistical model.",
            "L’estimation des fausses alertes dépend du modèle statistique."},
        {"A model cache with YuNet and CLIP weights is required.", "Un cache de modèles contenant YuNet et CLIP est requis."},
        {"Face-swap was disabled in this build.", "L’échange de visage est désactivé dans cette compilation."},
        {"A model cache with YuNet and Face Mesh weights is required.", "Un cache de modèles contenant YuNet et Face Mesh est requis."},
        {"The verified Face Mesh weights are unavailable.", "Les poids vérifiés de Face Mesh sont indisponibles."},
        {"Lip-sync was disabled in this build.", "La synchronisation labiale est désactivée dans cette compilation."},
        {"Object removal was disabled in this build.", "La détection d’objet effacé est désactivée dans cette compilation."},
        {"The selected video stream is outside the H.264 detector's scope.",
            "Le flux vidéo sélectionné n’entre pas dans le champ du détecteur H.264."},
        {"The input did not provide enough usable evidence for this detector.",
            "La vidéo n’a pas fourni assez d’éléments exploitables pour ce détecteur."},
    };
    return catalog;
}

std::string tr(std::string_view text) {
    std::string key = "cyvideolab.";
    key += text;
    const std::string fallback(text);
    return cyui::tr(key.c_str(), fallback.c_str());
}

std::string label(const char* text) { return cyui::trLabel((std::string("cyvideolab.") + text).c_str(), text); }

constexpr std::array<std::pair<std::string_view, std::string_view>, 4> built_in_tools{{
    {"face_swap", "Face-swap"}, {"lip_sync", "Lip-sync"},
    {"object_removal", "Object removal"}, {"double_compression", "Double compression"}}};

std::optional<double> seconds_of(const ReportMoment& value) {
    const auto t = value.seconds ? value.seconds : value.pts ? std::optional(value.pts->seconds()) : std::nullopt;
    return t && std::isfinite(*t) ? t : std::nullopt;
}

struct Lane {
    std::string id;
    std::string title;
    bool built_in{};
    std::optional<AnalysisStatus> status;
    std::optional<int> video_stream;
    std::string_view detail, method, method_version;
    std::span<const ModelSpec> models;
    std::span<const std::string> limitations;
    std::span<const ReportMetric> summary, settings;
    std::span<const ReportObservation> observations;
    const PluginInfo* plugin{};
    std::size_t alerts{};
};

template<class Detector>
Lane make_lane(std::string_view id, const Detector* result, std::span<const ModelSpec> models = {},
    const PluginInfo* plugin = nullptr) {
    Lane lane;
    lane.id = std::string(id);
    lane.built_in = !plugin;
    lane.plugin = plugin;
    if (!result) return lane;
    lane.status = result->status;
    lane.video_stream = result->video_stream;
    lane.detail = result->detail;
    lane.method = result->method;
    lane.method_version = result->method_version;
    lane.models = models;
    lane.limitations = result->limitations;
    lane.summary = result->summary;
    lane.settings = result->settings;
    lane.observations = result->observations;
    lane.alerts = static_cast<std::size_t>(std::ranges::count_if(result->observations,
        [](const ReportObservation& hit) { return hit.alert; }));
    return lane;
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

// Draws a right-aligned pill ending at `right`, vertically centred on `centre`; returns its width.
float pill(ImDrawList* draw, float right, float centre, const std::string& text, cyui::Tone tone) {
    const auto colour = cyui::toneColour(tone);
    const float scale = .86f;
    const auto size = ImGui::CalcTextSize(text.c_str());
    const ImVec2 padding = cyui::dp(6, 1);
    const float width = size.x * scale + padding.x * 2;
    const float height = size.y * scale + padding.y * 2;
    const ImVec2 min{right - width, centre - height / 2};
    draw->AddRectFilled(min, {right, centre + height / 2}, cyui::alpha(colour, .16f), cyui::metrics().roundingSmall);
    draw->AddText(nullptr, ImGui::GetFontSize() * scale, {min.x + padding.x, min.y + padding.y}, colour, text.c_str());
    return width;
}

} // namespace

void register_translations() {
    cyui::TranslationCatalog messages;
    for (const auto& [key, value] : french_catalog()) messages.emplace("cyvideolab." + key, value);
    // Labels kept for hosts that registered the previous keys.
    messages.emplace("cyvideolab.P frames", "Images P");
    cyui::registerTranslations("fr", messages);
}

std::string status_caption(std::optional<AnalysisStatus> status) {
    if (!status) return tr("Not run");
    switch (*status) {
    case AnalysisStatus::completed: return tr("Completed");
    case AnalysisStatus::insufficient_data: return tr("Insufficient data");
    case AnalysisStatus::unavailable: return tr("Unavailable");
    case AnalysisStatus::failed: return tr("Failed");
    }
    return tr("Unavailable");
}

std::string status_explanation(std::optional<AnalysisStatus> status) {
    if (!status) return tr("This detector is absent from the report.");
    switch (*status) {
    case AnalysisStatus::completed: return tr("The detector ran on usable material.");
    case AnalysisStatus::insufficient_data: return tr("The video did not provide enough usable material for this detector.");
    case AnalysisStatus::unavailable: return tr("The detector lacks its model weights or does not apply to this stream.");
    case AnalysisStatus::failed: return tr("The detector stopped on an error. See its detail.");
    }
    return {};
}

cyui::Tone status_tone(std::optional<AnalysisStatus> status) {
    if (!status) return cyui::Tone::neutral;
    switch (*status) {
    case AnalysisStatus::completed: return cyui::Tone::success;
    case AnalysisStatus::insufficient_data: return cyui::Tone::warning;
    case AnalysisStatus::unavailable: return cyui::Tone::neutral;
    case AnalysisStatus::failed: return cyui::Tone::error;
    }
    return cyui::Tone::neutral;
}

std::string metric_name(std::string_view name) {
    static constexpr std::array<std::pair<std::string_view, std::string_view>, 45> names{{
        {"model_score", "Model score"}, {"audio_delay", "Audio delay"}, {"correlation", "Correlation"},
        {"overlap", "Overlap"}, {"mean_luma_change", "Mean luma change"}, {"best_patch_distance", "Best patch distance"},
        {"gop_period", "GOP period"}, {"gop_phase", "GOP phase"}, {"peak_count", "Peak count"},
        {"usable_positions", "Usable positions"}, {"expected_false_alarms", "Expected false alarms"},
        {"coded_size", "Coded size"}, {"usable_p_frames", "Usable P frames"},
        {"decoded_frames", "Decoded frames"}, {"usable_pairs", "Usable frame pairs"},
        {"analysis_dimension", "Analysis size"}, {"face_detection_threshold", "Face detection threshold"},
        {"minimum_track_iou", "Minimum track overlap"}, {"maximum_missed_frames", "Maximum missed frames"},
        {"sample_interval", "Sampling interval"}, {"score_threshold", "Score threshold"},
        {"minimum_face_pixels", "Minimum face size"}, {"window", "Window"}, {"step", "Step"},
        {"maximum_lag", "Maximum lag"}, {"minimum_correlation", "Minimum correlation"}, {"alarm_lag", "Alarm delay"},
        {"minimum_agreeing_windows", "Agreeing windows"}, {"agreement_tolerance", "Agreement tolerance"},
        {"selected_track_id", "Selected track"}, {"confirmation_frames", "Confirmation frames"},
        {"search_radius", "Search radius"}, {"minimum_area_fraction", "Minimum area"},
        {"maximum_area_fraction", "Maximum area"}, {"minimum_luma_change", "Minimum luma change"},
        {"maximum_patch_distance", "Maximum patch distance"}, {"maximum_scene_change", "Maximum scene change"},
        {"maximum_frame_gap", "Maximum frame gap"}, {"minimum_period", "Minimum period"},
        {"maximum_period", "Maximum period"}, {"neighborhood", "Neighbourhood"}, {"minimum_peaks", "Minimum peaks"},
        {"minimum_peak_ratio", "Minimum peak ratio"}, {"maximum_expected_false_alarms", "Maximum expected false alarms"},
        {"duration", "Duration"},
    }};
    const auto found = std::ranges::find(names, name, &decltype(names)::value_type::first);
    return found == names.end() ? std::string(name) : tr(found->second);
}

std::string metric_value(const ReportMetric& metric) {
    if (!std::isfinite(metric.value)) return "—";
    char buffer[96]{};
    const auto& unit = metric.unit;
    if (metric.name == "audio_delay") {
        std::snprintf(buffer, sizeof(buffer), "%+.0f ms", metric.value * 1000);
    } else if (unit == "s") {
        if (metric.value != 0 && std::abs(metric.value) < 1) std::snprintf(buffer, sizeof(buffer), "%.0f ms", metric.value * 1000);
        else std::snprintf(buffer, sizeof(buffer), "%.3g s", metric.value);
    } else if (unit == "ratio" || unit == "score" || unit == "count" || unit == "track" || unit.empty()) {
        std::snprintf(buffer, sizeof(buffer), "%.4g", metric.value);
    } else if (unit == "px") {
        std::snprintf(buffer, sizeof(buffer), "%.0f px", metric.value);
    } else if (unit == "bytes" && std::abs(metric.value) >= 1024) {
        std::snprintf(buffer, sizeof(buffer), "%.0f %s (%.1f KiB)", metric.value, tr("bytes").c_str(), metric.value / 1024);
    } else {
        std::snprintf(buffer, sizeof(buffer), "%.5g %s", metric.value, tr(unit).c_str());
    }
    return buffer;
}

std::string observation_kind(std::string_view kind) {
    static constexpr std::array<std::pair<std::string_view, std::string_view>, 4> kinds{{
        {"face_manipulation_score", "Face manipulation score"}, {"audio_visual_delay", "Audio-visual delay"},
        {"local_disappearance", "Local disappearance"}, {"historical_gop_candidate", "Previous GOP candidate"}}};
    const auto found = std::ranges::find(kinds, kind, &decltype(kinds)::value_type::first);
    return found == kinds.end() ? std::string(kind) : tr(found->second);
}

std::string detector_title(std::string_view tool_id) {
    const auto found = std::ranges::find(built_in_tools, tool_id, &decltype(built_in_tools)::value_type::first);
    return found == built_in_tools.end() ? std::string(tool_id) : tr(found->second);
}

std::string detector_description(std::string_view tool_id) {
    if (tool_id == "face_swap") return tr("Scores tracked faces with a CLIP classifier trained on manipulated faces. "
        "A score above the threshold marks a face compatible with a face-swap.");
    if (tool_id == "lip_sync") return tr("Compares lip motion with audio activity in sliding windows. "
        "A stable delay beyond the alarm threshold suggests desynchronised or dubbed speech.");
    if (tool_id == "object_removal") return tr("Follows motion and looks for a region that disappears suddenly while its "
        "surroundings stay consistent, as object removal or inpainting can leave.");
    if (tool_id == "double_compression") return tr("Looks for periodic peaks in the coded size of H.264 P-frames. "
        "A regular, displaced period suggests a previous encoding with another GOP.");
    return {};
}

std::string report_text(std::string_view text) {
    return french_catalog().contains(std::string(text)) ? tr(text) : std::string(text);
}

struct ForensicView::Impl {
    // ---- Report model ------------------------------------------------------------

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
        const bool plugins_only = report_ && report_->base.detectors.empty() && !report_->plugins.empty();
        for (std::size_t i = 0; !plugins_only && i < tools.size(); ++i) {
            const DetectorReport* detector = nullptr;
            if (report_) {
                const auto& results = report_->base.detectors;
                const auto it = std::ranges::find(results, tools[i], &DetectorReport::tool);
                if (it != results.end()) detector = &*it;
            }
            auto lane = make_lane(report_tool_name(tools[i]), detector,
                detector ? std::span<const ModelSpec>(detector->models) : std::span<const ModelSpec>{});
            lanes_.push_back(std::move(lane));
        }
        if (report_) {
            for (const auto& result : report_->plugins) {
                const auto& plugin = result.plugin;
                auto lane = make_lane(plugin.id, &result, plugin.models, &plugin);
                lane.title = plugin.name.empty() ? plugin.id : plugin.name;
                lanes_.push_back(std::move(lane));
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
        if (!tool_filter_.empty() && std::ranges::none_of(lanes_, [&](const Lane& lane) { return lane.id == tool_filter_; }))
            tool_filter_.clear();
    }

    [[nodiscard]] std::string lane_title(const Lane& lane) const {
        return lane.built_in ? detector_title(lane.id) : lane.title;
    }

    const ReportObservation& hit(const Marker& m) const { return lanes_[m.lane].observations[m.observation]; }

    [[nodiscard]] bool listed(const Marker& m) const {
        return (!alerts_only_ || hit(m).alert) && (tool_filter_.empty() || lanes_[m.lane].id == tool_filter_);
    }

    [[nodiscard]] std::vector<std::size_t> visible_list() const {
        std::vector<std::size_t> visible;
        visible.reserve(list_.size());
        for (auto i : list_) if (listed(markers_[i])) visible.push_back(i);
        return visible;
    }

    [[nodiscard]] std::size_t alert_total() const {
        std::size_t total = 0;
        for (const auto& lane : lanes_) total += lane.alerts;
        return total;
    }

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
        reveal_selection_ = true;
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
            const auto relative = marker.start - player.origin();
            if (relative < timeline_.view.min || relative > timeline_.view.max) {
                const auto span = timeline_.view.span();
                timeline_.view = {relative - span / 2, relative + span / 2};
            }
        } catch (const std::exception& error) {
            problem_ = error.what();
        }
    }

    // The observation marker behind the current selection (evidence frames resolve to their observation).
    [[nodiscard]] std::optional<std::size_t> selected_observation_marker() const {
        if (!selection_) return {};
        const auto& current = markers_[*selection_];
        for (auto i : list_) {
            const auto& m = markers_[i];
            if (m.lane == current.lane && m.observation == current.observation) return i;
        }
        return {};
    }

    bool step(int direction, Playback& player) {
        const auto visible = visible_list();
        if (visible.empty()) return false;
        std::optional<std::size_t> target;
        if (const auto current = selected_observation_marker()) {
            const auto found = std::ranges::find(visible, *current);
            if (found != visible.end()) {
                const auto position = static_cast<std::ptrdiff_t>(found - visible.begin()) + (direction > 0 ? 1 : -1);
                if (position < 0 || position >= static_cast<std::ptrdiff_t>(visible.size())) return false;
                target = visible[static_cast<std::size_t>(position)];
            }
        }
        if (!target) {
            // Nothing listed is selected: move relative to the playhead.
            const auto now = player.snapshot().position + player.origin();
            if (direction > 0) {
                const auto next = std::ranges::find_if(visible, [&](std::size_t i) {
                    return !markers_[i].timed || markers_[i].start > now + 1e-6;
                });
                target = next != visible.end() ? *next : visible.front();
            } else {
                const auto previous = std::find_if(visible.rbegin(), visible.rend(), [&](std::size_t i) {
                    return markers_[i].timed && markers_[i].start < now - 1e-6;
                });
                target = previous != visible.rend() ? *previous : visible.back();
            }
        }
        select_marker(*target, player);
        return true;
    }

    // ---- Player ------------------------------------------------------------------

    void preview(Playback& player) {
        const auto media = player.snapshot();
        cyui::sectionTitle(tr("Playback").c_str());
        const auto* metadata = player.media_info();
        const auto track = player.video_index();
        if (media.ready && metadata) {
            ImGui::SameLine(0, cyui::dp(12));
            const auto info = std::ranges::find(metadata->streams, track, &StreamInfo::index);
            if (info != metadata->streams.end()) {
                const auto fps = info->average_frame_rate.value();
                if (fps > 0) cyui::textDim("%s · %d × %d · %.3g fps", info->codec.c_str(), info->width, info->height, fps);
                else cyui::textDim("%s · %d × %d", info->codec.c_str(), info->width, info->height);
            }
        }
        if (metadata && track >= 0 && std::ranges::count_if(metadata->streams, [](const StreamInfo& stream) {
            return stream.kind == StreamKind::video && !stream.attached_picture;
        }) > 1) {
            ImGui::SameLine();
            ImGui::SetNextItemWidth(cyui::dp(86));
            const auto selected = "#" + std::to_string(player.video_index());
            if (ImGui::BeginCombo("##video-stream", selected.c_str())) {
                for (const auto& stream : metadata->streams) {
                    if (stream.kind == StreamKind::video && !stream.attached_picture &&
                        ImGui::Selectable(("#" + std::to_string(stream.index)).c_str(), stream.index == player.video_index())) {
                        try {
                            player.select_video(stream.index);
                        } catch (const std::exception& error) {
                            problem_ = error.what();
                        }
                    }
                }
                ImGui::EndCombo();
            }
            cyui::tooltip(tr("Selected video stream").c_str());
        }
        const auto details = player.frame_details();
        if (!details.empty() && media.frame.texture) {
            ImGui::SameLine();
            float width = 0;
            {
                cyui::ScopedFont mono(cyui::monoFont());
                width = ImGui::CalcTextSize(details.c_str()).x;
            }
            cyui::alignRight(width + cyui::dp(4));
            cyui::textMono("%s", details.c_str());
        }

        const auto& style = ImGui::GetStyle();
        const float controls = ImGui::GetFrameHeight() + style.ItemSpacing.y + cyui::dp(22) + style.ItemSpacing.y;
        const auto available = ImGui::GetContentRegionAvail();
        const ImVec2 size{std::max(cyui::dp(1), available.x), std::max(cyui::dp(1), available.y - controls)};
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
            if (show_regions_) draw_region(player, draw, first, last);
        } else {
            const auto heading = tr(!media.error.empty() ? "Unable to complete the operation" :
                media.ready ? "Decoding frame" : "Open a video");
            cyui::centredText(draw, origin, corner, palette.textDim, heading.c_str());
        }
        ImGui::Dummy(size);
        scrub_bar(player, media);
        controls_row(player, media);
    }

    void scrub_bar(Playback& player, const cyui::MediaSnapshot& media) {
        const float width = ImGui::GetContentRegionAvail().x;
        const float height = cyui::dp(22);
        const auto origin = ImGui::GetCursorScreenPos();
        ImGui::InvisibleButton("##scrub", {std::max(width, cyui::dp(1)), height});
        const bool enabled = media.seekable && media.duration > 0;
        const bool hovered = ImGui::IsItemHovered();
        const auto& palette = cyui::palette();
        auto* draw = ImGui::GetWindowDrawList();
        const float pad = cyui::dp(6);
        const float left = origin.x + pad, right = origin.x + width - pad;
        const float span = std::max(right - left, 1.0f);
        const float centre = origin.y + height * .5f;
        const auto x_of = [&](double seconds) {
            return left + static_cast<float>(std::clamp(seconds / media.duration, 0.0, 1.0)) * span;
        };
        const auto seconds_at = [&](float x) { return std::clamp(static_cast<double>((x - left) / span), 0.0, 1.0) * media.duration; };
        if (enabled && ImGui::IsItemActive()) scrub_ = seconds_at(ImGui::GetIO().MousePos.x);
        if (enabled && ImGui::IsItemDeactivated() && scrub_) {
            overlay_position_.reset();
            prior_cutoff_.reset();
            player.seek(*scrub_);
            scrub_.reset();
        }
        const float track = cyui::dp(hovered || scrub_ ? 5.f : 3.f);
        draw->AddRectFilled({left, centre - track / 2}, {right, centre + track / 2}, palette.bg3, track);
        if (!enabled) return;
        const double position = scrub_ ? *scrub_ : media.position;
        draw->AddRectFilled({left, centre - track / 2}, {x_of(position), centre + track / 2}, palette.accentDim, track);
        // Observation ticks: alerts stand out, measurements stay faint.
        const auto origin_seconds = player.origin();
        for (auto i : list_) {
            const auto& marker = markers_[i];
            if (!marker.timed || !listed(marker)) continue;
            const bool alert = hit(marker).alert;
            const bool chosen = selection_ && markers_[*selection_].lane == marker.lane &&
                markers_[*selection_].observation == marker.observation;
            const float x = x_of(marker.start - origin_seconds);
            const float x2 = std::max(x + cyui::dp(2), x_of(marker.end - origin_seconds));
            const float half = cyui::dp(chosen ? 8.f : alert ? 6.f : 4.f);
            const auto colour = chosen ? palette.accent : alert ? palette.warning : cyui::alpha(palette.textFaint, .8f);
            draw->AddRectFilled({x, centre - half}, {x2, centre + half}, colour, cyui::dp(1));
        }
        for (const auto bookmark : bookmarks_) {
            const float x = x_of(bookmark - origin_seconds);
            const float top = centre - cyui::dp(10);
            draw->AddTriangleFilled({x - cyui::dp(4), top}, {x + cyui::dp(4), top}, {x, top + cyui::dp(6)}, palette.info);
        }
        const float head = x_of(position);
        draw->AddCircleFilled({head, centre}, cyui::dp(hovered || scrub_ ? 6.f : 5.f), palette.accent);
        if (hovered || scrub_) {
            const auto at = scrub_ ? *scrub_ : seconds_at(ImGui::GetIO().MousePos.x);
            ImGui::SetTooltip("%s", format_timecode(at).c_str());
        }
    }

    void controls_row(Playback& player, const cyui::MediaSnapshot& media) {
        {
            cyui::ScopedDisabled disabled(!media.ready);
            if (cyui::iconButton(cyui::icon::previous, tr("Back to start (Home)").c_str())) {
                overlay_position_.reset();
                player.seek(0);
            }
            ImGui::SameLine(0, cyui::dp(2));
            if (cyui::iconButton(cyui::icon::chevronLeft, tr("Previous frame (Left)").c_str())) player.step(-1);
            ImGui::SameLine(0, cyui::dp(2));
            if (cyui::iconButton(media.playing ? cyui::icon::pause : cyui::icon::play,
                tr(media.playing ? "Pause (Space)" : "Play (Space)").c_str(), media.playing)) player.play(!media.playing);
            ImGui::SameLine(0, cyui::dp(2));
            if (cyui::iconButton(cyui::icon::chevronRight, tr("Next frame (Right)").c_str())) player.step(1);
        }
        ImGui::SameLine(0, cyui::dp(10));
        cyui::textMono("%s / %s", format_timecode(media.position).c_str(), format_timecode(media.duration).c_str());
        ImGui::SameLine(0, cyui::dp(14));
        {
            cyui::ScopedDisabled disabled(!media.ready || list_.empty());
            if (cyui::iconButton(cyui::icon::back, tr("Previous observation (P)").c_str())) step(-1, player);
            ImGui::SameLine(0, cyui::dp(2));
            if (cyui::iconButton(cyui::icon::forward, tr("Next observation (N)").c_str())) step(1, player);
            ImGui::SameLine(0, cyui::dp(2));
            if (cyui::iconButton(cyui::icon::view, tr(show_regions_ ? "Hide flagged regions" : "Show flagged regions").c_str(),
                show_regions_)) show_regions_ = !show_regions_;
        }
        ImGui::SameLine();
        cyui::alignRight(ImGui::GetFrameHeight() + cyui::dp(112));
        {
            cyui::ScopedDisabled disabled(!media.ready || !player.has_audio());
            if (cyui::iconButton(media.muted ? cyui::icon::mute : cyui::icon::volume,
                tr(media.muted ? "Unmute audio" : "Mute audio").c_str(), media.muted)) player.mute(!media.muted);
            ImGui::SameLine(0, cyui::dp(4));
            float volume = media.volume * 100;
            if (cyui::sliderBar("##volume", &volume, 0, 100, "%.0f%%", cyui::dp(104))) player.volume(volume / 100);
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
        const auto& palette = cyui::palette();
        const ImVec2 min{x(r.x), y(r.y)}, max{x(r.x + r.width), y(r.y + r.height)};
        draw->PushClipRect(first, last, true);
        draw->AddRectFilled(min, max, cyui::alpha(palette.accent, .12f), cyui::dp(2));
        draw->AddRect(min, max, palette.accent, cyui::dp(2), 0, cyui::dp(2));
        const auto caption = tr("Flagged region");
        const auto text = ImGui::CalcTextSize(caption.c_str());
        const ImVec2 at{min.x, std::max(first.y, min.y - text.y - cyui::dp(4))};
        draw->AddRectFilled(at, {at.x + text.x + cyui::dp(8), at.y + text.y + cyui::dp(2)}, palette.accent, cyui::dp(2));
        draw->AddText({at.x + cyui::dp(4), at.y + cyui::dp(1)}, palette.accentText, caption.c_str());
        draw->PopClipRect();
    }

    // ---- Timeline ------------------------------------------------------------------

    void fit(const Playback& player) {
        const auto duration = player.snapshot().duration;
        const auto from_report = report_ ? report_->base.media.duration_seconds.value_or(0) : 0;
        const auto span = duration > 0 && std::isfinite(duration) ? duration : from_report;
        timeline_.view = {0, span > 0 && std::isfinite(span) ? span : 10};
    }

    float tracks_height() const {
        return cyui::dp(30 * static_cast<float>(std::clamp(lanes_.size(), std::size_t{1}, std::size_t{6}))) +
            ImGui::GetFrameHeight() + cyui::dp(2);
    }

    std::string short_caption(const Marker& marker) const {
        const auto& observation = hit(marker);
        const auto m = std::ranges::find_if(observation.metrics, [](const ReportMetric& value) {
            return value.name == "audio_delay" || value.name == "gop_period" || value.name == "model_score";
        });
        return m == observation.metrics.end() ? std::string{} : metric_value(*m);
    }

    void timeline_panel(Playback& player, float height) {
        const auto playback = player.snapshot();
        if (fit_pending_) {
            fit(player);
            fit_pending_ = !playback.ready && !report_;
        }
        cyui::sectionTitle(tr("Timeline").c_str());
        ImGui::SameLine(0, cyui::dp(14));
        if (ImGui::GetContentRegionAvail().x >= cyui::dp(520)) {
            cyui::textFaint("%s", tr(lanes_.size() > 6 ? "Ctrl + wheel to scroll tracks" :
                "Wheel to zoom, middle drag to pan").c_str());
            ImGui::SameLine();
        }
        const auto fit_label = label("Fit timeline");
        cyui::alignRight(cyui::buttonWidth(fit_label.c_str()));
        if (cyui::ghostButton(fit_label.c_str())) fit(player);

        std::vector<cyui::TimelineLane> lanes;
        lanes.reserve(lanes_.size());
        for (std::size_t i = 0; i < lanes_.size(); ++i) {
            auto caption = lane_title(lanes_[i]);
            if (lanes_[i].alerts) caption += "  · " + std::to_string(lanes_[i].alerts);
            lanes.push_back({i + 1, std::move(caption), 30});
        }
        const auto available = ImGui::GetContentRegionAvail();
        const ImVec2 size{available.x, std::max(cyui::dp(40), height > 0 ? height : tracks_height())};
        const auto position = ImGui::GetCursorScreenPos();
        const auto mouse = ImGui::GetIO().MousePos;
        const bool clicked = ImGui::IsWindowHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left) &&
            mouse.x >= position.x && mouse.y >= position.y && mouse.x < position.x + size.x && mouse.y < position.y + size.y;
        const auto origin = player.origin();
        const double point_width = timeline_.view.span() * cyui::dp(9) / std::max(cyui::dp(20), available.x - cyui::dp(150));
        std::vector<cyui::TimelineClip> clips;
        for (std::size_t i = 0; i < markers_.size(); ++i) {
            const auto& marker = markers_[i];
            const double start = marker.start - origin, end = marker.end - origin;
            if (!marker.timed || !listed(marker) || end + point_width < timeline_.view.min || start > timeline_.view.max) continue;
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

    // ---- Observations ------------------------------------------------------------

    void properties(std::span<const ReportMetric> measures) const {
        for (const auto& value : measures) {
            cyui::property(metric_name(value.name).c_str());
            cyui::textMono("%s", metric_value(value).c_str());
        }
    }

    void method_section(const Lane& entry) const {
        if (!cyui::beginSection(label("Method and limitations").c_str(), false)) return;
        if (!entry.method.empty()) {
            cyui::textMono("%.*s  v%.*s", static_cast<int>(entry.method.size()), entry.method.data(),
                static_cast<int>(entry.method_version.size()), entry.method_version.data());
        }
        if (entry.plugin) {
            const auto& plugin = *entry.plugin;
            ImGui::TextWrapped("%s %s (%s)", plugin.id.c_str(), plugin.version.c_str(), plugin.license_spdx.c_str());
            ImGui::TextWrapped("%s", plugin.source_url.c_str());
            cyui::textFaint("%s", tr("Binary SHA-256").c_str());
            cyui::textMono("%s", plugin.binary_sha256.c_str());
        }
        if (!entry.models.empty()) {
            cyui::textFaint("%s", tr("Models").c_str());
            for (const auto& model : entry.models)
                ImGui::BulletText("%s %s · %s", model.id.c_str(), model.version.c_str(), model.license_spdx.c_str());
        }
        for (const auto& item : entry.limitations) {
            const auto text = report_text(item);
            ImGui::Bullet();
            ImGui::SameLine();
            ImGui::TextWrapped("%s", text.c_str());
        }
        if (!entry.settings.empty() && cyui::beginProperties("tool-settings", 150)) {
            properties(entry.settings);
            cyui::endProperties();
        }
        cyui::endSection();
    }

    void lane_details(const Lane& entry, std::size_t lane_index) {
        cyui::statusDot(cyui::categorical(static_cast<int>(lane_index % 12)));
        ImGui::SameLine();
        cyui::heading(lane_title(entry).c_str(), 3);
        cyui::badge(status_caption(entry.status).c_str(), status_tone(entry.status));
        ImGui::SameLine();
        cyui::textDim("%s", status_explanation(entry.status).c_str());
        if (!entry.detail.empty()) cyui::callout(entry.status == AnalysisStatus::failed ? cyui::Tone::error : cyui::Tone::info,
            report_text(entry.detail).c_str());
        if (const auto description = detector_description(entry.id); !description.empty()) {
            cyui::space(2);
            ImGui::PushTextWrapPos(0);
            cyui::textDim("%s", description.c_str());
            ImGui::PopTextWrapPos();
        }
        cyui::space(2);
        if (cyui::beginProperties("tool-summary", 150)) {
            cyui::property(tr("Observations").c_str());
            cyui::textMono("%zu", entry.observations.size());
            cyui::property(tr("Alerts").c_str());
            cyui::textMono("%zu", entry.alerts);
            properties(entry.summary);
            cyui::endProperties();
        }
        if (!entry.observations.empty()) {
            const bool only = tool_filter_ == entry.id;
            if (cyui::button(label(only ? "Show all detectors" : "Show only this detector").c_str())) {
                tool_filter_ = only ? std::string{} : entry.id;
                clear_selection();
            }
        }
        method_section(entry);
    }

    void selected_evidence(Playback& player) {
        const auto& entry = lanes_[*selected_lane_];
        if (!selection_) {
            lane_details(entry, *selected_lane_);
            return;
        }
        const auto selected_index = *selection_;
        const auto& marker = markers_[selected_index];
        const auto& observation = hit(marker);
        const auto* evidence = marker.evidence ? &observation.evidence_frames[*marker.evidence] : nullptr;
        const auto& position = evidence ? evidence->position : observation.start;

        cyui::statusDot(cyui::categorical(static_cast<int>(marker.lane % 12)));
        ImGui::SameLine();
        cyui::heading(lane_title(entry).c_str(), 3);
        cyui::badge(tr(observation.alert ? "Alert" : "Measurement").c_str(),
            observation.alert ? cyui::Tone::warning : cyui::Tone::info);
        ImGui::SameLine();
        cyui::textDim("%s", observation_kind(observation.kind).c_str());
        if (marker.timed) {
            cyui::textMono("%s", format_timecode(marker.start - player.origin()).c_str());
            if (player.snapshot().ready) {
                ImGui::SameLine();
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
        } else {
            cyui::textFaint("%s", tr("Untimed observation").c_str());
        }
        cyui::divider(4);
        if (cyui::beginProperties("evidence-properties", 150)) {
            if (const auto end = seconds_of(observation.end); !evidence && marker.timed && end && *end > marker.start + 1e-6) {
                cyui::property(tr("End").c_str());
                cyui::textMono("%s", format_timecode(*end - player.origin()).c_str());
                cyui::property(tr("Duration").c_str());
                cyui::textMono("%s", metric_value({"duration", *end - marker.start, "s"}).c_str());
            }
            if (position.frame) {
                cyui::property(tr("Frame").c_str());
                cyui::textMono("%llu", static_cast<unsigned long long>(*position.frame));
            }
            if (observation.track_id) {
                cyui::property(tr("Track").c_str());
                cyui::textMono("%llu", static_cast<unsigned long long>(*observation.track_id));
            }
            if (observation.region && !evidence) {
                const auto& r = *observation.region;
                cyui::property(tr("Region").c_str());
                cyui::textMono("%.0f, %.0f · %.0f × %.0f / %d × %d", r.x, r.y, r.width, r.height, r.raster_width, r.raster_height);
            }
            properties(observation.metrics);
            if (evidence) properties(std::span(&evidence->metric, 1));
            cyui::endProperties();
        }
        if (cyui::beginSection(label("How to read this result").c_str(), true)) {
            ImGui::PushTextWrapPos(0);
            if (const auto description = detector_description(entry.id); !description.empty())
                ImGui::TextUnformatted(description.c_str());
            cyui::textDim("%s", tr("An alert is an indication to examine in context, never proof of manipulation on its own.").c_str());
            ImGui::PopTextWrapPos();
            cyui::endSection();
        }
        method_section(entry);
    }

    void observation_filters() {
        const auto all = tr("All detectors");
        std::string current = all;
        if (!tool_filter_.empty()) {
            const auto lane = std::ranges::find(lanes_, tool_filter_, &Lane::id);
            if (lane != lanes_.end()) current = lane_title(*lane);
        }
        const auto toggle = label("Alerts only");
        const float toggle_width = ImGui::CalcTextSize(toggle.c_str(), nullptr, true).x + ImGui::GetFrameHeight() * 1.8f +
            ImGui::GetStyle().ItemInnerSpacing.x + ImGui::GetStyle().ItemSpacing.x;
        ImGui::SetNextItemWidth(std::max(cyui::dp(90), ImGui::GetContentRegionAvail().x - toggle_width));
        if (ImGui::BeginCombo("##tool-filter", current.c_str())) {
            if (ImGui::Selectable(all.c_str(), tool_filter_.empty())) tool_filter_.clear();
            for (std::size_t i = 0; i < lanes_.size(); ++i) {
                const auto& lane = lanes_[i];
                if (lane.observations.empty()) continue;
                ImGui::PushID(static_cast<int>(i));
                const auto text = lane_title(lane) + "  (" + std::to_string(lane.observations.size()) + ")";
                if (ImGui::Selectable(text.c_str(), tool_filter_ == lane.id)) tool_filter_ = lane.id;
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        cyui::toggleSwitch(toggle.c_str(), &alerts_only_);
    }

    void detector_rows() {
        auto* draw = ImGui::GetWindowDrawList();
        const auto& palette = cyui::palette();
        const float line = ImGui::GetTextLineHeight();
        const float height = line + cyui::dp(6);
        for (std::size_t i = 0; i < lanes_.size(); ++i) {
            const auto& lane = lanes_[i];
            ImGui::PushID(static_cast<int>(i));
            if (ImGui::Selectable("##lane", false, ImGuiSelectableFlags_None, {0, height})) {
                clear_selection();
                selected_lane_ = i;
            }
            cyui::tooltip(status_explanation(lane.status).c_str());
            const auto min = ImGui::GetItemRectMin();
            const auto max = ImGui::GetItemRectMax();
            const float centre = (min.y + max.y) / 2;
            draw->AddCircleFilled({min.x + cyui::dp(7), centre}, cyui::dp(4), cyui::categorical(static_cast<int>(i % 12)));
            const auto title = lane_title(lane);
            float right = max.x - cyui::dp(4);
            right -= pill(draw, right, centre, status_caption(lane.status), status_tone(lane.status)) + cyui::dp(6);
            if (lane.alerts) {
                const auto count = std::to_string(lane.alerts) + " " + tr(lane.alerts == 1 ? "alert" : "alerts");
                right -= pill(draw, right, centre, count, cyui::Tone::warning) + cyui::dp(6);
            } else if (!lane.observations.empty()) {
                const auto count = std::to_string(lane.observations.size());
                right -= pill(draw, right, centre, count, cyui::Tone::info) + cyui::dp(6);
            }
            cyui::clippedText(draw, {min.x + cyui::dp(18), centre - line / 2}, right - min.x - cyui::dp(22),
                lane.status ? palette.text : palette.textDim, title.c_str());
            ImGui::PopID();
        }
    }

    std::string observation_summary(const Marker& marker) const {
        const auto& observation = hit(marker);
        std::string text = observation_kind(observation.kind);
        std::size_t count = 0;
        for (const auto& metric : observation.metrics) {
            if (count++ == 2) break;
            text += " · " + metric_name(metric.name) + " " + metric_value(metric);
        }
        if (!observation.evidence_frames.empty())
            text += " · " + std::to_string(observation.evidence_frames.size()) + " " + tr("frames");
        return text;
    }

    void observation_rows(Playback& player, const std::vector<std::size_t>& visible) {
        const auto& palette = cyui::palette();
        const float line = ImGui::GetTextLineHeight();
        const float height = line * 2 + cyui::dp(8);
        const auto current = selected_observation_marker();
        std::optional<int> reveal;
        if (reveal_selection_ && current) {
            const auto found = std::ranges::find(visible, *current);
            if (found != visible.end()) reveal = static_cast<int>(found - visible.begin());
        }
        ImGuiListClipper clip;
        clip.Begin(static_cast<int>(visible.size()), height + ImGui::GetStyle().ItemSpacing.y);
        if (reveal) clip.IncludeItemByIndex(*reveal);
        while (clip.Step()) {
            for (int row = clip.DisplayStart; row < clip.DisplayEnd; ++row) {
                const auto index = visible[static_cast<std::size_t>(row)];
                const auto& marker = markers_[index];
                const auto& observation = hit(marker);
                ImGui::PushID(static_cast<int>(index));
                const bool selected = current == index;
                if (ImGui::Selectable("##observation", selected, ImGuiSelectableFlags_None, {0, height}))
                    select_marker(index, player);
                if (reveal && *reveal == row) {
                    ImGui::SetScrollHereY(.35f);
                    reveal_selection_ = false;
                }
                auto* draw = ImGui::GetWindowDrawList();
                const auto min = ImGui::GetItemRectMin();
                const auto max = ImGui::GetItemRectMax();
                const float top = min.y + cyui::dp(4);
                draw->AddCircleFilled({min.x + cyui::dp(8), top + line / 2}, cyui::dp(4),
                    cyui::categorical(static_cast<int>(marker.lane % 12)));
                float x = min.x + cyui::dp(20);
                const auto time = marker.timed ? format_timecode(marker.start - player.origin()) : std::string("--:--");
                ImFont* mono = cyui::monoFont();
                draw->AddText(mono, ImGui::GetFontSize(), {x, top}, palette.text, time.c_str());
                const float time_width = mono ? mono->CalcTextSizeA(ImGui::GetFontSize(), FLT_MAX, 0, time.c_str()).x
                                              : ImGui::CalcTextSize(time.c_str()).x;
                x += time_width + cyui::dp(10);
                float right = max.x - cyui::dp(4);
                if (observation.alert) right -= pill(draw, right, top + line / 2, tr("Alert"), cyui::Tone::warning) + cyui::dp(6);
                cyui::clippedText(draw, {x, top}, right - x, palette.text, lane_title(lanes_[marker.lane]).c_str());
                cyui::clippedText(draw, {min.x + cyui::dp(20), top + line + cyui::dp(1)}, max.x - min.x - cyui::dp(24),
                    palette.textDim, observation_summary(marker).c_str());
                ImGui::PopID();
            }
        }
        if (reveal_selection_ && !reveal) reveal_selection_ = false;
    }

    void evidence_panel(Playback& player) {
        if (selected_lane_) {
            if (cyui::iconTextButton(cyui::icon::back, label("Back to observations").c_str(), cyui::Variant::ghost))
                clear_selection();
            if (selection_) {
                const auto visible = visible_list();
                const auto current = selected_observation_marker();
                const auto found = current ? std::ranges::find(visible, *current) : visible.end();
                ImGui::SameLine();
                const float buttons = ImGui::GetFrameHeight() * 2 + cyui::dp(64);
                cyui::alignRight(buttons);
                {
                    cyui::ScopedDisabled first(found == visible.end() || found == visible.begin());
                    if (cyui::iconButton(cyui::icon::chevronLeft, tr("Previous observation (P)").c_str())) step(-1, player);
                }
                ImGui::SameLine(0, cyui::dp(4));
                if (found != visible.end()) {
                    cyui::textMono("%zu / %zu", static_cast<std::size_t>(found - visible.begin()) + 1, visible.size());
                } else {
                    cyui::textMono("– / %zu", visible.size());
                }
                ImGui::SameLine(0, cyui::dp(4));
                {
                    cyui::ScopedDisabled last(found == visible.end() || found + 1 == visible.end());
                    if (cyui::iconButton(cyui::icon::chevronRight, tr("Next observation (N)").c_str())) step(1, player);
                }
            }
            cyui::divider(4);
            if (ImGui::BeginChild("evidence-inspector", {0, 0}, ImGuiChildFlags_None)) {
                if (selected_lane_) selected_evidence(player);
            }
            ImGui::EndChild();
            return;
        }
        cyui::heading(tr("Observations").c_str(), 3);
        if (report_) {
            ImGui::SameLine();
            const auto total = alert_total();
            const auto text = std::to_string(total) + " " + tr(total == 1 ? "alert" : "alerts");
            cyui::alignRight(ImGui::CalcTextSize(text.c_str()).x + cyui::dp(16));
            cyui::badge(text.c_str(), total ? cyui::Tone::warning : cyui::Tone::success);
        }
        if (!report_) {
            cyui::divider(4);
            detector_rows();
            cyui::divider(4);
            cyui::emptyState(tr("No report loaded").c_str(),
                tr("Run the analysis or open a saved JSON report to list observations.").c_str(), cyui::icon::document);
            return;
        }
        observation_filters();
        cyui::space(2);
        if (cyui::beginSection(label("Detectors").c_str(), true)) {
            detector_rows();
            cyui::endSection();
        }
        const auto visible = visible_list();
        if (visible.empty()) {
            cyui::emptyState(tr(alerts_only_ ? "No alerts in this report" : "No observations").c_str(),
                tr(alerts_only_ ? "Turn off \"Alerts only\" to inspect every measurement." :
                    "The detector statuses explain coverage.").c_str(), cyui::icon::search);
            return;
        }
        if (ImGui::BeginChild("observation-list", {0, 0}, ImGuiChildFlags_None)) observation_rows(player, visible);
        ImGui::EndChild();
    }

    std::shared_ptr<const ForensicReportWithPlugins> report_;
    std::vector<double> bookmarks_;
    std::vector<Lane> lanes_;
    std::vector<Marker> markers_;
    std::vector<std::size_t> list_;
    std::optional<std::size_t> selection_, selected_lane_;
    std::optional<double> overlay_position_, prior_cutoff_, scrub_;
    cyui::TimelineState timeline_;
    std::uint64_t revision_{};
    std::string problem_, tool_filter_;
    bool alerts_only_{true}, fit_pending_{true}, show_regions_{true}, reveal_selection_{};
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
void ForensicView::set_tool_filter(std::string_view tool_id) {
    impl_->tool_filter_ = std::string(tool_id);
    if (impl_->selection_ && !impl_->listed(impl_->markers_[*impl_->selection_])) impl_->clear_selection();
}
std::string_view ForensicView::tool_filter() const noexcept { return impl_->tool_filter_; }
std::size_t ForensicView::alert_count() const noexcept { return impl_->alert_total(); }
std::size_t ForensicView::observation_count() const noexcept { return impl_->list_.size(); }
std::string_view ForensicView::error() const noexcept { return impl_->problem_; }
void ForensicView::clear_selection() noexcept { impl_->clear_selection(); }
void ForensicView::set_bookmarks(std::vector<double> presentation_seconds) { impl_->bookmarks_ = std::move(presentation_seconds); }
float ForensicView::timeline_height() const {
    return impl_->tracks_height() + ImGui::GetFrameHeightWithSpacing() + cyui::dp(6);
}

std::optional<EvidenceSelection> ForensicView::selection() const noexcept {
    if (!impl_->selection_) return {};
    const auto& marker = impl_->markers_[*impl_->selection_];
    return EvidenceSelection{impl_->lanes_[marker.lane].id, marker.observation,
        marker.evidence, marker.timed ? std::optional(marker.start) : std::nullopt};
}

bool ForensicView::select_observation(std::string_view tool_id, std::size_t observation_index, Playback& playback) {
    auto& impl = *impl_;
    for (auto i : impl.list_) {
        const auto& marker = impl.markers_[i];
        if (impl.lanes_[marker.lane].id == tool_id && marker.observation == observation_index) {
            if (!impl.listed(marker)) {
                if (!impl.hit(marker).alert) impl.alerts_only_ = false;
                if (!impl.tool_filter_.empty() && impl.tool_filter_ != tool_id) impl.tool_filter_.clear();
            }
            impl.select_marker(i, playback);
            return true;
        }
    }
    return false;
}

bool ForensicView::step_observation(int direction, Playback& playback) { return impl_->step(direction, playback); }

void ForensicView::draw(const char* id, Playback& playback, ImVec2 size) {
    if (ImGui::BeginChild(id, full_size(size), ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar)) {
        if (!error().empty()) cyui::callout(cyui::Tone::error, impl_->problem_.c_str());
        const auto area = ImGui::GetContentRegionAvail();
        const float gap = cyui::dp(8);
        const float timeline = std::min(timeline_height(), std::max(cyui::dp(90), area.y * .42f));
        const float panel_height = std::max(cyui::dp(64), area.y - timeline - gap);
        const float inspector = std::min(area.x * .45f, std::clamp(area.x * .3f, cyui::dp(280), cyui::dp(440)));
        draw_player("preview-panel", playback, {std::max(cyui::dp(30), area.x - inspector - gap), panel_height});
        ImGui::SameLine(0, gap);
        draw_observations("evidence-panel", playback, {inspector, panel_height});
        ImGui::Dummy({0, gap - ImGui::GetStyle().ItemSpacing.y});
        draw_timeline("timeline-panel", playback, {area.x, timeline});
    }
    ImGui::EndChild();
}

void ForensicView::draw_player(const char* id, Playback& playback, ImVec2 size) {
    if (ImGui::BeginChild(id, full_size(size), ImGuiChildFlags_Borders, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
        impl_->update_overlay(playback);
        impl_->preview(playback);
    }
    ImGui::EndChild();
}

void ForensicView::draw_timeline(const char* id, Playback& playback, ImVec2 size) {
    if (size.y <= 0) size.y = timeline_height();
    if (ImGui::BeginChild(id, full_size(size), ImGuiChildFlags_Borders, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
        const float header = ImGui::GetFrameHeightWithSpacing();
        impl_->timeline_panel(playback, std::max(cyui::dp(40), ImGui::GetContentRegionAvail().y - header));
    }
    ImGui::EndChild();
}

void ForensicView::draw_observations(const char* id, Playback& playback, ImVec2 size) {
    if (ImGui::BeginChild(id, full_size(size), ImGuiChildFlags_Borders, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
        impl_->evidence_panel(playback);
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
