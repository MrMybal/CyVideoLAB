#include <cyvideolab/plugin.hpp>

#include <json.hpp>

#include <algorithm>
#include <array>
#include <limits>
#include <set>
#include <utility>

namespace cyvideolab {
namespace {

using Json = nlohmann::json;

template<class Value>
std::optional<Value> optional_value(const Json& object, const char* key) {
    const auto& value = object.at(key);
    return value.is_null() ? std::nullopt : std::optional(value.get<Value>());
}

std::uint64_t nonnegative(const Json& value) {
    if (!value.is_number_unsigned() && (!value.is_number_integer() || value.get<std::int64_t>() < 0)) {
        throw std::runtime_error("Expected a nonnegative report integer");
    }
    return value.get<std::uint64_t>();
}

template<>
std::optional<std::uint64_t> optional_value(const Json& object, const char* key) {
    const auto& value = object.at(key);
    return value.is_null() ? std::nullopt : std::optional(nonnegative(value));
}

// nlohmann converts floating-point and out-of-range numbers with a plain cast: reject them instead.
std::int64_t integer(const Json& value) {
    if (value.is_number_unsigned()) {
        const auto number = value.get<std::uint64_t>();
        if (number > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
            throw std::runtime_error("A report integer is out of range");
        }
        return static_cast<std::int64_t>(number);
    }
    if (!value.is_number_integer()) {
        throw std::runtime_error("Expected a report integer");
    }
    return value.get<std::int64_t>();
}

int small_integer(const Json& value) {
    const auto number = integer(value);
    if (number < std::numeric_limits<int>::min() || number > std::numeric_limits<int>::max()) {
        throw std::runtime_error("A report integer is out of range");
    }
    return static_cast<int>(number);
}

template<>
std::optional<int> optional_value(const Json& object, const char* key) {
    const auto& value = object.at(key);
    return value.is_null() ? std::nullopt : std::optional(small_integer(value));
}

const Json& items(const Json& object, const char* key) {
    const auto& value = object.at(key);
    if (!value.is_array()) {
        throw std::runtime_error(std::string("Expected a report array for ") + key);
    }
    return value;
}

ReportMetric metric(const Json& value) {
    return {value.at("name").get<std::string>(), optional_value<double>(value, "value").value_or(
        std::numeric_limits<double>::quiet_NaN()), value.at("unit").get<std::string>()};
}

std::vector<ReportMetric> metrics(const Json& value, const char* key) {
    std::vector<ReportMetric> result;
    for (const auto& row : items(value, key)) {
        result.push_back(metric(row));
    }
    return result;
}

ReportMoment moment(const Json& value) {
    auto result = ReportMoment{optional_value<std::uint64_t>(value, "frame"),
        optional_value<double>(value, "seconds"), {}};
    const auto& pts = value.at("pts");
    if (!pts.is_null()) {
        const auto& base = pts.at("time_base");
        const Rational time_base{small_integer(base.at("numerator")), small_integer(base.at("denominator"))};
        if (time_base.numerator <= 0 || time_base.denominator <= 0) {
            throw std::runtime_error("Invalid report time base");
        }
        result.pts = Timestamp{integer(pts.at("ticks")), time_base};
    }
    return result;
}

ReportObservation observation(const Json& value) {
    ReportObservation result;
    result.kind = value.at("kind").get<std::string>();
    result.alert = value.at("alert").get<bool>();
    result.track_id = optional_value<std::uint64_t>(value, "track_id");
    result.start = moment(value.at("start"));
    result.end = moment(value.at("end"));
    const auto& region = value.at("region");
    if (!region.is_null()) {
        const ReportRegion r{region.at("x").get<double>(), region.at("y").get<double>(),
            region.at("width").get<double>(), region.at("height").get<double>(),
            small_integer(region.at("raster_width")), small_integer(region.at("raster_height")), nonnegative(region.at("frame"))};
        if (!(r.width > 0 && r.height > 0 && r.raster_width > 0 && r.raster_height > 0)) {
            throw std::runtime_error("Invalid report region");
        }
        result.region = r;
    }
    result.metrics = metrics(value, "metrics");
    for (const auto& item : items(value, "evidence_frames")) {
        result.evidence_frames.push_back({moment(item.at("position")), metric(item.at("metric"))});
    }
    return result;
}

AnalysisTool tool_name(std::string_view name) {
    for (auto tool : {AnalysisTool::face_swap, AnalysisTool::lip_sync,
        AnalysisTool::object_removal, AnalysisTool::double_compression}) {
        if (report_tool_name(tool) == name) {
            return tool;
        }
    }
    throw std::runtime_error("Unrecognized report detector");
}

AnalysisStatus status_name(std::string_view value) {
    if (value == "completed") return AnalysisStatus::completed;
    if (value == "unavailable") return AnalysisStatus::unavailable;
    if (value == "insufficient_data") return AnalysisStatus::insufficient_data;
    if (value == "failed") return AnalysisStatus::failed;
    throw std::runtime_error("Unrecognized detector status");
}

std::string digest(const Json& row, const char* key) {
    auto value = row.at(key).get<std::string>();
    if (value.size() != 64 || !std::ranges::all_of(value, [](char c) {
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
    })) {
        throw std::runtime_error(std::string("Invalid SHA-256 in ") + key);
    }
    return value;
}

template<class Detector>
void read_detector(Detector& detector, const Json& row, std::vector<ModelSpec>& models) {
    detector.status = status_name(row.at("status").get<std::string>());
    detector.method = row.at("method").get<std::string>();
    detector.method_version = row.at("method_version").get<std::string>();
    detector.detail = row.at("detail").get<std::string>();
    detector.video_stream = optional_value<int>(row, "video_stream");
    detector.audio_stream = optional_value<int>(row, "audio_stream");
    detector.limitations = row.at("limitations").get<std::vector<std::string>>();
    detector.summary = metrics(row, "summary");
    detector.settings = metrics(row, "settings");
    for (const auto& item : items(row, "models")) {
        ModelSpec model;
        model.id = item.at("id").get<std::string>();
        model.version = item.at("version").get<std::string>();
        model.sha256 = digest(item, "sha256");
        model.license_spdx = item.at("license").get<std::string>();
        model.license_url = item.at("license_url").get<std::string>();
        model.source_url = item.at("source").get<std::string>();
        models.push_back(std::move(model));
    }
    for (const auto& hit : items(row, "observations")) detector.observations.push_back(observation(hit));
}

StreamKind stream_kind(std::string_view name) {
    constexpr std::array kinds{
        std::pair{"video", StreamKind::video}, std::pair{"audio", StreamKind::audio},
        std::pair{"subtitle", StreamKind::subtitle}, std::pair{"data", StreamKind::data},
        std::pair{"attachment", StreamKind::attachment}, std::pair{"other", StreamKind::other}};
    for (const auto& [label, kind] : kinds) if (label == name) return kind;
    throw std::runtime_error("Unrecognized report stream kind");
}

Rational rational(const Json& value) {
    return {small_integer(value.at("numerator")), small_integer(value.at("denominator"))};
}

ForensicReportWithPlugins read_report(const Json& root) {
    if (root.at("schema_version") != report_schema_version) {
        throw std::runtime_error("The report schema version is unsupported");
    }
    ForensicReportWithPlugins result;
    auto& report = result.base;
    const auto& source = root.at("source");
    report.library_version = root.at("library_version").get<std::string>();
    report.file_name = source.at("file_name").get<std::string>();
    report.file_size = nonnegative(source.at("byte_size"));
    report.sha256 = digest(source, "sha256");
    report.media.format = source.at("format").get<std::string>();
    report.media.start_seconds = optional_value<double>(source, "start_seconds");
    report.media.duration_seconds = optional_value<double>(source, "duration_seconds");
    report.media.backend_version = source.at("ffmpeg_version").get<std::string>();
    for (const auto& item : items(source, "streams")) {
        StreamInfo stream;
        stream.index = small_integer(item.at("index"));
        if (stream.index < 0) throw std::runtime_error("Invalid report stream index");
        stream.kind = stream_kind(item.at("kind").get<std::string>());
        stream.codec = item.at("codec").get<std::string>();
        stream.profile = optional_value<std::string>(item, "profile");
        stream.width = small_integer(item.at("width"));
        stream.height = small_integer(item.at("height"));
        stream.sample_rate = small_integer(item.at("sample_rate"));
        stream.channels = small_integer(item.at("channels"));
        stream.attached_picture = item.at("attached_picture").get<bool>();
        stream.time_base = rational(item.at("time_base"));
        stream.average_frame_rate = rational(item.at("average_frame_rate"));
        report.media.streams.push_back(std::move(stream));
    }
    std::set<std::string> seen;
    for (const auto& row : items(root, "detectors")) {
        const auto id = row.at("tool").get<std::string>();
        if (!seen.insert(id).second) throw std::runtime_error("A report tool is listed more than once");
        DetectorReport detector;
        detector.tool = tool_name(id);
        read_detector(detector, row, detector.models);
        report.detectors.push_back(std::move(detector));
    }
    if (root.contains("plugins")) {
        for (const auto& row : items(root, "plugins")) {
            PluginReport detector;
            const auto& metadata = row.at("plugin");
            auto& info = detector.plugin;
            info.id = row.at("tool").get<std::string>();
            if (!seen.insert(info.id).second) throw std::runtime_error("A report tool is listed more than once");
            info.name = metadata.at("name").get<std::string>();
            info.version = metadata.at("version").get<std::string>();
            info.license_spdx = metadata.at("license").get<std::string>();
            info.source_url = metadata.at("source").get<std::string>();
            info.binary_sha256 = digest(metadata, "binary_sha256");
            const auto abi = nonnegative(metadata.at("abi_version"));
            if (info.id.empty() || info.name.empty() || abi != 1) {
                throw std::runtime_error("Invalid report plugin metadata");
            }
            info.abi_version = static_cast<std::uint32_t>(abi);
            read_detector(detector, row, info.models);
            result.plugins.push_back(std::move(detector));
        }
    }
    if (report.detectors.empty() && result.plugins.empty()) throw std::runtime_error("The report contains no analysis tools");
    return result;
}

} // namespace

ForensicReportWithPlugins parse_forensic_report_json(std::string_view json) {
    try {
        return read_report(Json::parse(json));
    } catch (const std::runtime_error& error) {
        throw Error(ErrorCode::invalid_input, error.what());
    } catch (const Json::exception& error) {
        throw Error(ErrorCode::invalid_input, error.what());
    }
}

} // namespace cyvideolab
