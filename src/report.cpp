#include <cyvideolab/plugin.hpp>

#include <json.hpp>

#include <algorithm>
#include <cmath>
#include <set>

namespace cyvideolab {
namespace {

using Json = nlohmann::json;

ReportMoment moment(std::uint64_t frame, std::optional<Timestamp> time) {
    return {frame, time ? std::optional(time->seconds()) : std::nullopt, time};
}

std::optional<int> first_stream(const MediaInfo& media, StreamKind kind) {
    const auto it = std::ranges::find_if(media.streams, [kind](const StreamInfo& item) {
        return item.kind == kind && !item.attached_picture;
    });
    return it == media.streams.end() ? std::nullopt : std::optional(it->index);
}

DetectorReport initialize(AnalysisTool tool, std::optional<int> video) {
    DetectorReport detector;
    detector.tool = tool;
    detector.method_version = "1";
    detector.video_stream = video;
    switch (tool) {
    case AnalysisTool::face_swap:
        detector.method = "clip_face_manipulation";
        detector.limitations = {"Frame-level manipulation score; threshold needs validation for each domain.",
            "Faces below the size or tracking threshold are outside coverage."};
        break;
    case AnalysisTool::lip_sync:
        detector.method = "face_mesh_audio_envelope";
        detector.limitations = {"Measures timing between mouth aperture and audio activity; phonetic agreement is outside scope.",
            "Dubbing, multiple speakers and off-camera speech can affect the measurement."};
        break;
    case AnalysisTool::object_removal:
        detector.method = "motion_patch_disappearance";
        detector.limitations = {"Detects a local disappearance after visible motion.",
            "Occlusion and departures from the search region can resemble removal.",
            "Continuous inpainting can leave no detectable transition."};
        break;
    case AnalysisTool::double_compression:
        detector.method = "h264_coded_p_frame_size";
        detector.limitations = {"Targets a previous regular, displaced H.264 GOP.",
            "Coded P-frame sizes are indirect evidence; periodic content can also produce peaks.",
            "The false-alarm estimate is conditional on the statistical model."};
        break;
    default:
        throw Error(ErrorCode::unsupported, "This tool is outside the common report");
    }
    return detector;
}

#if CYVIDEOLAB_HAS_LIP_SYNC || CYVIDEOLAB_HAS_FACE_SWAP
std::vector<ReportMetric> tracking_settings(const FaceTrackingOptions& options) {
    return {{"analysis_dimension", options.analysis_dimension * 1.0, "px"},
        {"face_detection_threshold", options.score_threshold, "score"},
        {"minimum_track_iou", options.minimum_track_iou, "ratio"},
        {"maximum_missed_frames", options.maximum_missed_frames * 1.0, "frames"}};
}
#endif

void run_detector(DetectorReport& detector, const ForensicReport& report, const std::filesystem::path& file,
    const ReportOptions& options, [[maybe_unused]] const ModelCache* cache, std::stop_token stop) {
    switch (detector.tool) {
    case AnalysisTool::face_swap:
#if CYVIDEOLAB_HAS_FACE_SWAP
        {
            auto settings = options.face_swap;
            settings.tracking.stream_index = settings.tracking.stream_index ? settings.tracking.stream_index : detector.video_stream;
            detector.video_stream = settings.tracking.stream_index;
            detector.settings = tracking_settings(settings.tracking);
            detector.settings.insert(detector.settings.end(), {
                {"sample_interval", settings.sample_interval_seconds, "s"},
                {"score_threshold", settings.score_threshold, "score"},
                {"minimum_face_pixels", settings.minimum_face_pixels * 1.0, "px"}});
            detector.models = {yunet_model(), face_swap_model()};
            if (!cache) {
                detector.detail = "A model cache with YuNet and CLIP weights is required.";
                return;
            }
            visit_face_swap_observations(file, *cache, settings, [&](const FaceSwapObservation& hit) {
                const auto time = moment(hit.frame, hit.time);
                detector.observations.push_back({"face_manipulation_score", hit.exceeds_threshold, hit.track_id,
                    time, time, ReportRegion{hit.region.x, hit.region.y, hit.region.width, hit.region.height,
                        hit.analysis_width, hit.analysis_height, hit.frame}, {{"model_score", hit.model_score, "score"}}, {}});
                return true;
            }, stop);
            detector.status = detector.observations.empty() ? AnalysisStatus::insufficient_data : AnalysisStatus::completed;
        }
#else
        detector.detail = "Face-swap was disabled in this build.";
#endif
        break;
    case AnalysisTool::lip_sync:
#if CYVIDEOLAB_HAS_LIP_SYNC
        {
            auto settings = options.lip_sync;
            settings.tracking.stream_index = settings.tracking.stream_index ? settings.tracking.stream_index : detector.video_stream;
            if (!settings.audio_stream_index) {
                settings.audio_stream_index = first_stream(report.media, StreamKind::audio);
            }
            detector.video_stream = settings.tracking.stream_index;
            detector.audio_stream = settings.audio_stream_index;
            detector.settings = tracking_settings(settings.tracking);
            detector.settings.insert(detector.settings.end(), {
                {"window", settings.window_seconds, "s"}, {"step", settings.step_seconds, "s"},
                {"maximum_lag", settings.maximum_lag_seconds, "s"}, {"minimum_correlation", settings.minimum_correlation, "ratio"},
                {"alarm_lag", settings.alarm_lag_seconds, "s"},
                {"minimum_agreeing_windows", settings.minimum_agreeing_windows * 1.0, "windows"},
                {"agreement_tolerance", settings.agreement_tolerance_seconds, "s"}});
            if (settings.track_id) {
                detector.settings.push_back({"selected_track_id", static_cast<double>(*settings.track_id), "track"});
            }
            detector.models = {yunet_model(), face_landmark_model()};
            if (!cache) {
                detector.detail = "A model cache with YuNet and Face Mesh weights is required.";
                return;
            }
            const auto result = analyze_lip_sync(file, *cache, settings, stop);
            detector.status = result.status;
            if (result.status == AnalysisStatus::unavailable) {
                detector.detail = "The verified Face Mesh weights are unavailable.";
            }
            for (const auto& hit : result.observations) {
                detector.observations.push_back({"audio_visual_delay", hit.delay_detected, hit.track_id,
                    {{}, hit.start_seconds, {}}, {{}, hit.end_seconds, {}}, {},
                    {{"audio_delay", hit.audio_delay_seconds, "s"}, {"correlation", hit.correlation, "ratio"},
                        {"overlap", hit.overlap_seconds, "s"}}, {}});
            }
        }
#else
        (void)report;
        detector.detail = "Lip-sync was disabled in this build.";
#endif
        break;
    case AnalysisTool::object_removal:
#if CYVIDEOLAB_HAS_OPTICAL_FLOW
        {
            auto settings = options.object_removal;
            settings.stream_index = settings.stream_index ? settings.stream_index : detector.video_stream;
            detector.video_stream = settings.stream_index;
            detector.settings = {{"analysis_dimension", settings.analysis_dimension * 1.0, "px"},
                {"confirmation_frames", settings.confirmation_frames * 1.0, "frames"},
                {"search_radius", settings.search_radius * 1.0, "px"},
                {"minimum_area_fraction", settings.minimum_area_fraction, "ratio"},
                {"maximum_area_fraction", settings.maximum_area_fraction, "ratio"},
                {"minimum_luma_change", settings.minimum_luma_change, "ratio"},
                {"maximum_patch_distance", settings.maximum_patch_distance, "ratio"},
                {"maximum_scene_change", settings.maximum_scene_change, "ratio"},
                {"maximum_frame_gap", settings.maximum_frame_gap_seconds, "s"}};
            const auto result = analyze_object_removals(file, settings, [&](const ObjectRemovalCandidate& hit) {
                detector.observations.push_back({"local_disappearance", true, {},
                    moment(hit.first_missing_frame, hit.onset), moment(hit.confirmed_through_frame, hit.confirmed_through),
                    ReportRegion{hit.region.x * 1.0, hit.region.y * 1.0, hit.region.width * 1.0, hit.region.height * 1.0,
                        hit.analysis_width, hit.analysis_height, hit.last_visible_frame},
                    {{"mean_luma_change", hit.mean_luma_change, "ratio"},
                        {"best_patch_distance", hit.best_patch_distance, "ratio"}}, {}});
                return true;
            }, stop);
            detector.summary = {{"decoded_frames", static_cast<double>(result.frames), "frames"},
                {"usable_pairs", static_cast<double>(result.usable_pairs), "pairs"}};
            detector.status = !detector.observations.empty() || result.usable_pairs > settings.confirmation_frames
                ? AnalysisStatus::completed : AnalysisStatus::insufficient_data;
        }
#else
        detector.detail = "Object removal was disabled in this build.";
#endif
        break;
    case AnalysisTool::double_compression:
        {
            auto settings = options.double_compression;
            settings.stream_index = settings.stream_index ? settings.stream_index : detector.video_stream;
            detector.video_stream = settings.stream_index;
            detector.settings = {{"minimum_period", settings.minimum_period * 1.0, "frames"},
                {"maximum_period", settings.maximum_period * 1.0, "frames"},
                {"neighborhood", settings.neighborhood * 1.0, "frames"},
                {"minimum_peaks", settings.minimum_peaks * 1.0, "peaks"},
                {"minimum_peak_ratio", settings.minimum_peak_ratio, "ratio"},
                {"maximum_expected_false_alarms", settings.maximum_expected_false_alarms, "count"}};
            const auto result = analyze_double_compression(file, settings, stop);
            detector.status = result.status;
            if (detector.status == AnalysisStatus::unavailable) {
                detector.detail = "The selected video stream is outside the H.264 detector's scope.";
            }
            detector.summary = {{"usable_p_frames", static_cast<double>(result.p_frames), "frames"}};
            for (const auto& candidate : result.candidates) {
                ReportObservation hit;
                hit.kind = "historical_gop_candidate";
                hit.alert = true;
                hit.metrics = {{"gop_period", candidate.period_frames * 1.0, "frames"},
                    {"gop_phase", candidate.phase_frames * 1.0, "frames"},
                    {"peak_count", candidate.peak_count * 1.0, "peaks"},
                    {"usable_positions", candidate.usable_positions * 1.0, "positions"},
                    {"expected_false_alarms", candidate.expected_false_alarms, "count"}};
                for (const auto& sample : candidate.peaks) {
                    hit.evidence_frames.push_back({moment(sample.frame, sample.time), {"coded_size", sample.value, "bytes"}});
                }
                if (!hit.evidence_frames.empty()) {
                    hit.start = hit.evidence_frames.front().position;
                    hit.end = hit.evidence_frames.back().position;
                }
                detector.observations.push_back(std::move(hit));
            }
        }
        break;
    default:
        break;
    }
    if (detector.status == AnalysisStatus::insufficient_data && detector.detail.empty()) {
        detector.detail = "The input did not provide enough usable evidence for this detector.";
    }
}

const char* status_name(AnalysisStatus status) {
    switch (status) {
    case AnalysisStatus::completed: return "completed";
    case AnalysisStatus::insufficient_data: return "insufficient_data";
    case AnalysisStatus::unavailable: return "unavailable";
    case AnalysisStatus::failed: return "failed";
    }
    return "failed";
}

const char* stream_kind(StreamKind kind) {
    switch (kind) {
    case StreamKind::video: return "video";
    case StreamKind::audio: return "audio";
    case StreamKind::subtitle: return "subtitle";
    case StreamKind::data: return "data";
    case StreamKind::attachment: return "attachment";
    default: return "other";
    }
}

template<class Value>
Json nullable(const std::optional<Value>& value) {
    return value ? Json(*value) : Json(nullptr);
}

Json rational(const Rational& value) {
    return {{"numerator", value.numerator}, {"denominator", value.denominator}};
}

Json to_json(const ReportMoment& value) {
    const auto pts = value.pts ? Json{{"ticks", value.pts->ticks}, {"time_base", rational(value.pts->time_base)}} : Json(nullptr);
    return {{"frame", nullable(value.frame)}, {"seconds", nullable(value.seconds)}, {"pts", pts}};
}

Json to_json(const ReportMetric& metric) {
    return {{"name", metric.name}, {"value", metric.value}, {"unit", metric.unit}};
}

Json to_json(const std::vector<ReportMetric>& metrics) {
    auto output = Json::array();
    for (const auto& metric : metrics) {
        output.push_back(to_json(metric));
    }
    return output;
}

Json to_json(const ReportObservation& hit) {
    Json region = nullptr;
    if (hit.region) {
        const auto& r = *hit.region;
        region = {{"x", r.x}, {"y", r.y}, {"width", r.width}, {"height", r.height},
            {"raster_width", r.raster_width}, {"raster_height", r.raster_height}, {"frame", r.frame}};
    }
    auto frames = Json::array();
    for (const auto& evidence : hit.evidence_frames) {
        frames.push_back({{"position", to_json(evidence.position)}, {"metric", to_json(evidence.metric)}});
    }
    return {{"kind", hit.kind}, {"alert", hit.alert}, {"track_id", nullable(hit.track_id)}, {"start", to_json(hit.start)},
        {"end", to_json(hit.end)}, {"region", region}, {"metrics", to_json(hit.metrics)}, {"evidence_frames", frames}};
}

template<class Detector>
Json detector_json(const Detector& detector, std::string_view tool, const std::vector<ModelSpec>& specs) {
    auto models = Json::array();
    for (const auto& model : specs) {
        models.push_back({{"id", model.id}, {"version", model.version}, {"sha256", model.sha256},
            {"license", model.license_spdx}, {"license_url", model.license_url}, {"source", model.source_url}});
    }
    auto observations = Json::array();
    for (const auto& item : detector.observations) observations.push_back(to_json(item));
    return {{"tool", tool}, {"status", status_name(detector.status)}, {"method", detector.method},
        {"method_version", detector.method_version}, {"detail", detector.detail},
        {"video_stream", nullable(detector.video_stream)}, {"audio_stream", nullable(detector.audio_stream)},
        {"models", models}, {"limitations", detector.limitations}, {"settings", to_json(detector.settings)},
        {"summary", to_json(detector.summary)}, {"observations", observations}};
}

Json report_json(const ForensicReport& report) {
    auto streams = Json::array();
    for (const auto& stream : report.media.streams) {
        streams.push_back({{"index", stream.index}, {"kind", stream_kind(stream.kind)}, {"codec", stream.codec},
            {"profile", nullable(stream.profile)}, {"width", stream.width}, {"height", stream.height},
            {"sample_rate", stream.sample_rate}, {"channels", stream.channels}, {"attached_picture", stream.attached_picture},
            {"time_base", rational(stream.time_base)}, {"average_frame_rate", rational(stream.average_frame_rate)}});
    }
    auto detectors = Json::array();
    for (const auto& detector : report.detectors) {
        detectors.push_back(detector_json(detector, report_tool_name(detector.tool), detector.models));
    }
    return {{"schema_version", report_schema_version}, {"library_version", report.library_version},
        {"source", {{"file_name", report.file_name}, {"byte_size", report.file_size}, {"sha256", report.sha256},
            {"format", report.media.format}, {"start_seconds", nullable(report.media.start_seconds)},
            {"duration_seconds", nullable(report.media.duration_seconds)}, {"ffmpeg_version", report.media.backend_version},
            {"streams", streams}}}, {"detectors", detectors}};
}

} // namespace

std::string_view report_tool_name(AnalysisTool tool) noexcept {
    switch (tool) {
    case AnalysisTool::face_swap: return "face_swap";
    case AnalysisTool::lip_sync: return "lip_sync";
    case AnalysisTool::object_removal: return "object_removal";
    case AnalysisTool::double_compression: return "double_compression";
    default: return {};
    }
}

ForensicReport build_forensic_report(const std::filesystem::path& file, const ReportOptions& options,
    const ModelCache* cache, std::stop_token stop) {
    return build_forensic_report_with_plugins(file, {}, options, cache, stop).base;
}

ForensicReportWithPlugins build_forensic_report_with_plugins(const std::filesystem::path& file,
    std::span<const AnalysisPlugin> plugins, const ReportOptions& options, const ModelCache* cache, std::stop_token stop) {
    if (options.detectors.empty() && plugins.empty()) {
        throw Error(ErrorCode::invalid_input, "Select at least one detector");
    }
    std::set<AnalysisTool> selected;
    for (const auto tool : options.detectors) {
        if (report_tool_name(tool).empty() || !selected.insert(tool).second) {
            throw Error(ErrorCode::invalid_input, "Expected distinct supported report detectors");
        }
    }
    std::set<std::string_view> plugin_ids;
    for (const auto& plugin : plugins) {
        if (!plugin_ids.insert(plugin.info().id).second) {
            throw Error(ErrorCode::invalid_input, "Duplicate report plugin ID: " + plugin.info().id);
        }
    }
    const auto source = std::filesystem::absolute(file);
    const auto size = std::filesystem::file_size(source);
    const auto modified = std::filesystem::last_write_time(source);
    const auto name = source.filename().u8string();
    ForensicReportWithPlugins result{{CYVIDEOLAB_VERSION, std::string(name.begin(), name.end()), size,
        sha256_file(source, stop), inspect_media(source, stop), {}}, {}};
    auto& report = result.base;
    const auto video = first_stream(report.media, StreamKind::video);
    for (const auto tool : options.detectors) {
        if (stop.stop_requested()) {
            throw Error(ErrorCode::cancelled, "Forensic report cancelled");
        }
        auto detector = initialize(tool, video);
        try {
            run_detector(detector, report, source, options, cache, stop);
        } catch (const Error& error) {
            if (error.code() == ErrorCode::cancelled) {
                throw;
            }
            detector.status = error.code() == ErrorCode::unsupported ? AnalysisStatus::unavailable : AnalysisStatus::failed;
            detector.detail = error.what();
            detector.observations.clear();
            detector.summary.clear();
        } catch (const std::exception& error) {
            // A failure outside the library's own errors (allocation, file system, inference runtime)
            // must not discard the results of the other detectors.
            if (stop.stop_requested()) {
                throw Error(ErrorCode::cancelled, "Forensic report cancelled");
            }
            detector.status = AnalysisStatus::failed;
            detector.detail = error.what();
            detector.observations.clear();
            detector.summary.clear();
        }
        report.detectors.push_back(std::move(detector));
    }
    for (const auto& plugin : plugins) {
        result.plugins.push_back(plugin.analyze(source, report, cache, stop));
    }
    if (std::filesystem::file_size(source) != size || std::filesystem::last_write_time(source) != modified) {
        throw Error(ErrorCode::integrity, "The source file changed during report generation");
    }
    return result;
}

std::string forensic_report_json(const ForensicReport& report, int indent) {
    return report_json(report).dump(indent, ' ', false, Json::error_handler_t::replace);
}

std::string forensic_report_with_plugins_json(const ForensicReportWithPlugins& report, int indent) {
    auto result = report_json(report.base);
    if (!report.plugins.empty()) {
        auto plugins = Json::array();
        for (const auto& extension : report.plugins) {
            const auto& info = extension.plugin;
            auto entry = detector_json(extension, info.id, info.models);
            entry["plugin"] = {{"name", info.name}, {"version", info.version}, {"license", info.license_spdx},
                {"source", info.source_url}, {"binary_sha256", info.binary_sha256}, {"abi_version", info.abi_version}};
            plugins.push_back(std::move(entry));
        }
        result["plugins"] = std::move(plugins);
    }
    return result.dump(indent, ' ', false, Json::error_handler_t::replace);
}

} // namespace cyvideolab
