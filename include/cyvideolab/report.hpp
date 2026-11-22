#pragma once

#include <string_view>

#include <cyvideolab/compression.hpp>
#include <cyvideolab/face_forensics.hpp>
#include <cyvideolab/object_removal.hpp>

namespace cyvideolab {

inline constexpr unsigned report_schema_version = 1;

struct ReportMetric {
    std::string name;
    double value{};
    std::string unit;
};

struct ReportMoment {
    std::optional<std::uint64_t> frame;
    std::optional<double> seconds;
    std::optional<Timestamp> pts;
};

struct ReportRegion {
    double x{}, y{}, width{}, height{};
    int raster_width{}, raster_height{};
    std::uint64_t frame{};
};

struct ReportEvidenceFrame {
    ReportMoment position;
    ReportMetric metric;
};

struct ReportObservation {
    std::string kind;
    bool alert{};
    std::optional<std::uint64_t> track_id;
    ReportMoment start;
    ReportMoment end;
    std::optional<ReportRegion> region;
    std::vector<ReportMetric> metrics;
    std::vector<ReportEvidenceFrame> evidence_frames;
};

struct DetectorReport {
    AnalysisTool tool{};
    AnalysisStatus status{AnalysisStatus::unavailable};
    std::string method;
    std::string method_version;
    std::string detail;
    std::optional<int> video_stream;
    std::optional<int> audio_stream;
    std::vector<ModelSpec> models;
    std::vector<std::string> limitations;
    std::vector<ReportMetric> settings;
    std::vector<ReportMetric> summary;
    std::vector<ReportObservation> observations;
};

struct ForensicReport {
    std::string library_version;
    std::string file_name;
    std::uint64_t file_size{};
    std::string sha256;
    MediaInfo media;
    std::vector<DetectorReport> detectors;
};

struct ReportOptions {
    std::vector<AnalysisTool> detectors{AnalysisTool::face_swap, AnalysisTool::lip_sync,
        AnalysisTool::object_removal, AnalysisTool::double_compression};
#if CYVIDEOLAB_HAS_FACE_SWAP
    FaceSwapOptions face_swap;
#endif
#if CYVIDEOLAB_HAS_LIP_SYNC
    LipSyncOptions lip_sync;
#endif
#if CYVIDEOLAB_HAS_OPTICAL_FLOW
    ObjectRemovalOptions object_removal;
#endif
    DoubleCompressionOptions double_compression;
};

[[nodiscard]] std::string_view report_tool_name(AnalysisTool tool) noexcept;

// Uses local model files only. A missing model or an unavailable detector is recorded in its entry.
[[nodiscard]] ForensicReport build_forensic_report(const std::filesystem::path& file,
    const ReportOptions& options = {}, const ModelCache* cache = nullptr, std::stop_token stop = {});
[[nodiscard]] std::string forensic_report_json(const ForensicReport& report, int indent = 2);

} // namespace cyvideolab
