#include "reliability.hpp"

#include <chrono>
#include <ctime>
#include <fstream>
#include <map>

namespace cyvideolab::validation {

namespace fs = std::filesystem;

namespace {

struct Tally {
    std::size_t negative_videos{}, negative_measured{}, negative_with_alert{}, negative_alerts{};
    double negative_seconds{};
    std::size_t positive_videos{}, positive_measured{}, positive_detected{};
    Json cases = Json::array();
};

std::string today() {
    const auto now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm parts{};
#if defined(_WIN32)
    gmtime_s(&parts, &now);
#else
    gmtime_r(&now, &parts);
#endif
    char buffer[16]{};
    std::strftime(buffer, sizeof(buffer), "%Y-%m-%d", &parts);
    return buffer;
}

template<class Result>
void count(Tally& tally, const std::string& label, const Result& result, double seconds, const std::string& file) {
    const bool measured = result.status == AnalysisStatus::completed;
    std::size_t alerts = 0;
    for (const auto& hit : result.observations) alerts += hit.alert ? 1U : 0U;
    if (label == "negative") {
        ++tally.negative_videos;
        if (measured) {
            ++tally.negative_measured;
            tally.negative_alerts += alerts;
            tally.negative_seconds += seconds;
            if (alerts) ++tally.negative_with_alert;
        }
    } else if (label == "positive") {
        ++tally.positive_videos;
        if (measured) {
            ++tally.positive_measured;
            if (alerts) ++tally.positive_detected;
        }
    } else {
        throw std::runtime_error("A reliability label must be positive or negative: " + file);
    }
    tally.cases.push_back({{"file", file}, {"label", label}, {"status", measured ? "completed" : "not_measured"},
        {"alerts", alerts}});
}

} // namespace

Json measure_reliability(const fs::path& manifest_path, const fs::path& work, std::span<const AnalysisPlugin> plugins,
    const ModelCache* cache) {
    std::ifstream input(manifest_path, std::ios::binary);
    if (!input) throw std::runtime_error("Cannot open the reliability manifest");
    const auto manifest = Json::parse(input);
    if (manifest.at("schema_version") != 1) throw std::runtime_error("Unsupported reliability manifest");
    fs::create_directories(work);
    const auto root = manifest_path.parent_path();
    std::map<std::string, Tally> tallies;
    std::size_t videos = 0;
    std::string version;
    for (const auto& entry : manifest.at("videos")) {
        const auto relative = entry.at("file").get<std::string>();
        const auto file = root / fs::path(std::u8string(relative.begin(), relative.end()));
        const auto report = build_forensic_report_with_plugins(file, plugins, {}, cache);
        const auto stem = fs::path(file).stem().u8string();
        write_file(work / (std::u8string(stem) + u8".json"), forensic_report_with_plugins_json(report));
        const double seconds = report.base.media.duration_seconds.value_or(0);
        version = report.base.library_version;
        ++videos;
        for (const auto& [tool, label_value] : entry.at("labels").items()) {
            const auto label = label_value.get<std::string>();
            auto& tally = tallies[tool];
            bool found = false;
            for (const auto& detector : report.base.detectors) {
                if (report_tool_name(detector.tool) == tool) {
                    count(tally, label, detector, seconds, relative);
                    found = true;
                }
            }
            for (const auto& plugin : report.plugins) {
                if (plugin.plugin.id == tool) {
                    count(tally, label, plugin, seconds, relative);
                    found = true;
                }
            }
            if (!found) tally.cases.push_back({{"file", relative}, {"label", label}, {"status", "absent"}, {"alerts", 0}});
        }
    }
    Json detectors = Json::object();
    for (const auto& [tool, tally] : tallies) {
        detectors[tool] = {{"negative_videos", tally.negative_videos}, {"negative_measured", tally.negative_measured},
            {"negative_with_alert", tally.negative_with_alert}, {"negative_alerts", tally.negative_alerts},
            {"negative_seconds", tally.negative_seconds}, {"positive_videos", tally.positive_videos},
            {"positive_measured", tally.positive_measured}, {"positive_detected", tally.positive_detected},
            {"cases", tally.cases}};
    }
    return {{"schema_version", 1}, {"corpus", manifest.at("name")}, {"videos", videos}, {"generated", today()},
        {"library_version", version}, {"detectors", std::move(detectors)}};
}

} // namespace cyvideolab::validation
