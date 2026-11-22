#include "evaluate.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <fstream>
#include <limits>
#include <map>
#include <set>

namespace cyvideolab::validation {
namespace {

namespace fs = std::filesystem;
constexpr std::array tools{AnalysisTool::face_swap, AnalysisTool::lip_sync, AnalysisTool::object_removal,
    AnalysisTool::double_compression};

struct Region { double x{}, y{}, width{}, height{}; };

struct Expected {
    std::optional<double> onset, delay;
    std::optional<unsigned> period;
    std::optional<Region> region;
    double onset_tolerance{.08};
    double delay_tolerance{.08};
    double minimum_iou{.4};
};

struct Case {
    std::string id;
    std::string source_group;
    fs::path media;
    AnalysisTool tool{};
    bool positive{};
    Expected expected;
};

struct Stats {
    unsigned true_positive{}, false_positive{}, true_negative{}, false_negative{};
    unsigned unreadable{}, missing_media{}, unavailable{}, insufficient_data{}, failed{};
    unsigned annotated_positive{}, annotation_matches{};
    std::size_t alerts_on_negative{};
    double negative_seconds{};
};

std::optional<double> number(const Json& object, const char* key) {
    if (!object.contains(key)) {
        return {};
    }
    const auto value = object.at(key).get<double>();
    if (!std::isfinite(value)) {
        throw std::runtime_error(std::string("Expected a finite annotation: ") + key);
    }
    return value;
}

Expected read_expected(const Json& value) {
    if (!value.is_object()) {
        throw std::runtime_error("Expected annotations must be an object");
    }
    Expected result;
    result.onset = number(value, "onset_seconds");
    result.delay = number(value, "audio_delay_seconds");
    result.onset_tolerance = number(value, "onset_tolerance_seconds").value_or(result.onset_tolerance);
    result.delay_tolerance = number(value, "delay_tolerance_seconds").value_or(result.delay_tolerance);
    result.minimum_iou = number(value, "minimum_iou").value_or(result.minimum_iou);
    if (const auto period = number(value, "gop_period_frames")) {
        if (*period <= 0 || *period > (std::numeric_limits<unsigned>::max)() || std::floor(*period) != *period) {
            throw std::runtime_error("Expected a positive integer GOP period");
        }
        result.period = static_cast<unsigned>(*period);
    }
    if (value.contains("region")) {
        const auto& r = value.at("region");
        result.region = Region{r.at("x").get<double>(), r.at("y").get<double>(),
            r.at("width").get<double>(), r.at("height").get<double>()};
        const auto [x, y, width, height] = *result.region;
        if (!(x >= 0 && y >= 0 && width > 0 && height > 0 && x + width <= 1 && y + height <= 1)) {
            throw std::runtime_error("Expected a normalized region inside the raster");
        }
    }
    if (result.onset_tolerance < 0 || result.delay_tolerance < 0 || result.minimum_iou < 0 || result.minimum_iou > 1) {
        throw std::runtime_error("Invalid annotation tolerance");
    }
    return result;
}

bool has_annotations(const Expected& expected) {
    return expected.onset || expected.delay || expected.period || expected.region;
}

std::vector<Case> read_cases(const fs::path& manifest) {
    std::ifstream stream(manifest, std::ios::binary);
    if (!stream) {
        throw std::runtime_error("Cannot read corpus manifest");
    }
    const Json document = Json::parse(stream);
    const auto& cases = document.at("cases");
    if (document.at("schema_version") != 1 || !cases.is_array() || cases.empty()) {
        throw std::runtime_error("Expected a nonempty corpus manifest with schema version 1");
    }
    std::set<std::string> ids;
    std::vector<Case> result;
    for (const auto& row : cases) {
        Case item;
        item.id = row.at("id").get<std::string>();
        if (item.id.empty() || !std::ranges::all_of(item.id, [](char byte) {
            return (byte >= 'a' && byte <= 'z') || (byte >= '0' && byte <= '9') || byte == '-' || byte == '_';
        }) || item.id == "summary" || !ids.insert(item.id).second) {
            throw std::runtime_error("Expected distinct lowercase case IDs using letters, digits, hyphens or underscores");
        }
        item.source_group = row.at("source_group").get<std::string>();
        const auto media = row.at("file").get<std::string>();
        if (item.source_group.empty() || media.empty()) {
            throw std::runtime_error("Expected a source group and a media path");
        }
        item.media = manifest.parent_path() / fs::path(std::u8string(media.begin(), media.end()));
        const auto name = row.at("detector").get<std::string>();
        const auto tool = std::ranges::find_if(tools, [&](AnalysisTool detector) { return report_tool_name(detector) == name; });
        if (tool == tools.end()) {
            throw std::runtime_error("Unknown corpus detector: " + name);
        }
        item.tool = *tool;
        const auto label = row.at("label").get<std::string>();
        if (label != "positive" && label != "negative") {
            throw std::runtime_error("Expected positive or negative corpus label");
        }
        item.positive = label == "positive";
        item.expected = read_expected(row.value("expected", Json::object()));
        if (has_annotations(item.expected) && !item.positive) {
            throw std::runtime_error("Localization annotations require a positive case");
        }
        result.push_back(std::move(item));
    }
    return result;
}

std::optional<double> metric(const ReportObservation& item, std::string_view name) {
    const auto found = std::ranges::find(item.metrics, name, &ReportMetric::name);
    return found == item.metrics.end() ? std::nullopt : std::optional(found->value);
}

double iou(const ReportRegion& r, const Region& expected) {
    if (r.raster_width <= 0 || r.raster_height <= 0 || r.width <= 0 || r.height <= 0) {
        return 0;
    }
    const Region measured{r.x / r.raster_width, r.y / r.raster_height,
        r.width / r.raster_width, r.height / r.raster_height};
    const double width = std::max(0.0, std::min(measured.x + measured.width, expected.x + expected.width) -
        std::max(measured.x, expected.x));
    const double height = std::max(0.0, std::min(measured.y + measured.height, expected.y + expected.height) -
        std::max(measured.y, expected.y));
    const double area = width * height;
    return area / (measured.width * measured.height + expected.width * expected.height - area);
}

Json annotation_metrics(const DetectorReport& detector, const Expected& expected) {
    bool matched = false, match_period = false;
    std::optional<double> best_onset, best_delay, best_iou;
    for (const auto& hit : detector.observations) {
        if (!hit.alert) {
            continue;
        }
        bool qualifies = true;
        if (expected.onset) {
            const auto error = hit.start.seconds ? std::optional(std::abs(*hit.start.seconds - *expected.onset)) : std::nullopt;
            if (error && (!best_onset || *error < *best_onset)) {
                best_onset = error;
            }
            qualifies &= error && *error <= expected.onset_tolerance;
        }
        if (expected.delay) {
            const auto measurement = metric(hit, "audio_delay");
            const auto error = measurement ? std::optional(std::abs(*measurement - *expected.delay)) : std::nullopt;
            if (error && (!best_delay || *error < *best_delay)) {
                best_delay = error;
            }
            qualifies &= error && *error <= expected.delay_tolerance;
        }
        if (expected.region) {
            const auto overlap = hit.region ? std::optional(iou(*hit.region, *expected.region)) : std::nullopt;
            if (overlap && (!best_iou || *overlap > *best_iou)) {
                best_iou = overlap;
            }
            qualifies &= overlap && *overlap >= expected.minimum_iou;
        }
        if (expected.period) {
            const auto measured = metric(hit, "gop_period");
            const bool equal = measured && *measured == static_cast<double>(*expected.period);
            match_period |= equal;
            qualifies &= equal;
        }
        matched |= qualifies;
    }
    return {{"matched", matched}, {"best_onset_error_seconds", best_onset ? Json(*best_onset) : Json(nullptr)},
        {"best_delay_error_seconds", best_delay ? Json(*best_delay) : Json(nullptr)},
        {"best_region_iou", best_iou ? Json(*best_iou) : Json(nullptr)},
        {"gop_period_matched", expected.period ? Json(match_period) : Json(nullptr)}};
}

Json ratio(double top, double bottom) {
    return bottom > 0 ? Json(top / bottom) : Json(nullptr);
}

Json summarize(const Stats& stats) {
    const auto evaluated = stats.true_positive + stats.true_negative + stats.false_positive + stats.false_negative;
    const auto total = evaluated + stats.missing_media + stats.unreadable + stats.insufficient_data + stats.unavailable + stats.failed;
    return {{"total_cases", total}, {"evaluated_cases", evaluated},
        {"coverage", ratio(evaluated, total)}, {"true_positive", stats.true_positive},
        {"false_positive", stats.false_positive}, {"true_negative", stats.true_negative},
        {"false_negative", stats.false_negative}, {"unavailable", stats.unavailable},
        {"missing_media", stats.missing_media}, {"unreadable_media", stats.unreadable},
        {"insufficient_data", stats.insufficient_data}, {"failed", stats.failed},
        {"precision", ratio(stats.true_positive, stats.true_positive + stats.false_positive)},
        {"recall", ratio(stats.true_positive, stats.true_positive + stats.false_negative)},
        {"specificity", ratio(stats.true_negative, stats.true_negative + stats.false_positive)},
        {"negative_seconds", stats.negative_seconds}, {"alerts_on_negative_cases", stats.alerts_on_negative},
        {"false_alerts_per_negative_minute", ratio(static_cast<double>(stats.alerts_on_negative), stats.negative_seconds / 60)},
        {"annotated_positives_evaluated", stats.annotated_positive}, {"annotation_matches", stats.annotation_matches}};
}

} // namespace

void protect_input(const fs::path& input, const fs::path& output) {
    std::error_code error;
    if (fs::equivalent(input, output, error) || fs::weakly_canonical(input) == fs::weakly_canonical(output)) {
        throw std::runtime_error("A JSON output would overwrite an input file");
    }
}

void write_file(const fs::path& path, const std::string& data) {
    const auto target = fs::absolute(path);
    fs::create_directories(target.parent_path());
    static std::atomic<unsigned> sequence{};
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto temporary = target.parent_path() / (".report-" + std::to_string(stamp) + "-" + std::to_string(sequence++));
    if (!fs::create_directory(temporary)) {
        throw std::runtime_error("Could not reserve a staging directory for the report");
    }
    struct Cleanup {
        fs::path folder;
        ~Cleanup() {
            std::error_code error;
            fs::remove(folder / "data.json", error);
            fs::remove(folder, error);
        }
    } cleanup{temporary};
    const auto staged = temporary / "data.json";
    std::ofstream stream(staged, std::ios::binary | std::ios::trunc);
    stream << data << '\n';
    stream.close();
    if (!stream) {
        throw std::runtime_error("Cannot write JSON output");
    }
    fs::rename(staged, target);
}

Json evaluate_corpus(const fs::path& manifest, const fs::path& reports, const ModelCache* cache) {
    const auto manifest_digest = sha256_file(manifest);
    const auto cases = read_cases(manifest);
    std::set<fs::path> input_paths{fs::weakly_canonical(manifest)};
    for (const auto& item : cases) {
        input_paths.insert(fs::weakly_canonical(item.media));
    }
    auto protect_output = [&](const fs::path& output) {
        if (input_paths.contains(fs::weakly_canonical(output))) {
            throw std::runtime_error("A corpus output would overwrite an input file");
        }
    };
    protect_output(reports / "summary.json");
    for (const auto& item : cases) {
        protect_output(reports / (item.id + ".json"));
    }
    std::map<AnalysisTool, Stats> stats;
    auto evaluations = Json::array();
    for (const auto& item : cases) {
        auto& counts = stats[item.tool];
        Json record{{"id", item.id}, {"source_group", item.source_group}, {"tool", report_tool_name(item.tool)},
            {"label", item.positive ? "positive" : "negative"}, {"report", nullptr}, {"alert_count", nullptr},
            {"annotations", nullptr}};
        std::error_code error;
        if (!fs::is_regular_file(item.media, error)) {
            const bool missing = !error || error == std::errc::no_such_file_or_directory;
            record["outcome"] = missing ? "missing_media" : "unreadable_media";
            if (missing) {
                ++counts.missing_media;
            } else {
                ++counts.unreadable;
                record["detail"] = error.message();
            }
            evaluations.push_back(std::move(record));
            continue;
        }
        ReportOptions options;
        options.detectors = {item.tool};
        ForensicReport report;
        try {
            report = build_forensic_report(item.media, options, cache);
        } catch (const Error& failure) {
            ++counts.unreadable;
            record["outcome"] = "unreadable_media";
            record["detail"] = failure.what();
            evaluations.push_back(std::move(record));
            continue;
        } catch (const fs::filesystem_error& failure) {
            ++counts.unreadable;
            record["outcome"] = "unreadable_media";
            record["detail"] = failure.what();
            evaluations.push_back(std::move(record));
            continue;
        }
        const auto report_name = item.id + ".json";
        write_file(reports / report_name, forensic_report_json(report));
        record["report"] = report_name;
        const auto& detector = report.detectors.front();
        const auto alerts = static_cast<std::size_t>(std::ranges::count(detector.observations, true, &ReportObservation::alert));
        record["alert_count"] = alerts;
        switch (detector.status) {
        case AnalysisStatus::unavailable:
            ++counts.unavailable;
            record["outcome"] = "unavailable";
            break;
        case AnalysisStatus::insufficient_data:
            ++counts.insufficient_data;
            record["outcome"] = "insufficient_data";
            break;
        case AnalysisStatus::failed:
            ++counts.failed;
            record["outcome"] = "failed";
            break;
        case AnalysisStatus::completed:
            if (item.positive) {
                if (alerts > 0) {
                    ++counts.true_positive;
                    record["outcome"] = "true_positive";
                } else {
                    ++counts.false_negative;
                    record["outcome"] = "false_negative";
                }
                if (has_annotations(item.expected)) {
                    ++counts.annotated_positive;
                    auto annotations = annotation_metrics(detector, item.expected);
                    counts.annotation_matches += annotations.at("matched").get<bool>();
                    record["annotations"] = std::move(annotations);
                }
            } else {
                if (alerts > 0) {
                    ++counts.false_positive;
                    record["outcome"] = "false_positive";
                } else {
                    ++counts.true_negative;
                    record["outcome"] = "true_negative";
                }
                const auto duration = report.media.duration_seconds.value_or(0);
                if (std::isfinite(duration) && duration > 0) {
                    counts.negative_seconds += duration;
                    counts.alerts_on_negative += alerts;
                }
            }
            break;
        }
        evaluations.push_back(std::move(record));
    }
    auto detectors = Json::object();
    for (const auto& [tool, counts] : stats) {
        detectors[std::string(report_tool_name(tool))] = summarize(counts);
    }
    if (manifest_digest != sha256_file(manifest)) {
        throw Error(ErrorCode::integrity, "The corpus manifest changed during evaluation");
    }
    return {{"schema_version", 1}, {"manifest_sha256", manifest_digest},
        {"detectors", detectors}, {"cases", evaluations}};
}

} // namespace cyvideolab::validation
