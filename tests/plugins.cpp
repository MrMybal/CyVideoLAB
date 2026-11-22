#include <cyvideolab/plugin.hpp>

#include <json.hpp>

#include <array>
#include <chrono>
#include <fstream>
#include <iostream>

namespace {

namespace fs = std::filesystem;
namespace lab = cyvideolab;
using Json = nlohmann::json;

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

template<class Action>
void expect_error(lab::ErrorCode code, Action action) {
    try {
        action();
    } catch (const lab::Error& error) {
        if (error.code() == code) return;
        throw;
    }
    throw std::runtime_error("Expected a plugin-related error");
}

void exercise(const fs::path& example, const fs::path& model, const fs::path& wrong_abi,
    const fs::path& media, const fs::path& scratch) {
    fs::create_directories(scratch);
    auto unicode_module = scratch / fs::path(u8"dur\u00E9e");
    unicode_module += example.extension();
    fs::copy_file(example, unicode_module, fs::copy_options::overwrite_existing);
    const std::array plugins{lab::AnalysisPlugin::load(unicode_module), lab::AnalysisPlugin::load(model)};
    require(plugins[0].info().id == "org.cyvideolab.source_duration" && plugins[0].info().abi_version == 1 &&
        plugins[0].info().binary_sha256 == lab::sha256_file(example), "Plugin provenance is wrong");
    expect_error(lab::ErrorCode::unsupported, [&] { (void)lab::AnalysisPlugin::load(wrong_abi); });
    expect_error(lab::ErrorCode::io, [&] { (void)lab::AnalysisPlugin::load(scratch / "missing.dll"); });

    const auto video = media / "cut.mp4";
    lab::ReportOptions options;
    options.detectors = {lab::AnalysisTool::double_compression};
    const auto legacy = lab::forensic_report_json(lab::build_forensic_report(video, options));
    require(!Json::parse(legacy).contains("plugins") &&
        legacy == lab::forensic_report_with_plugins_json(lab::build_forensic_report_with_plugins(video, {}, options)),
        "The original report format changed without plugins");
    const auto legacy_parsed = lab::parse_forensic_report_json(legacy);
    require(legacy_parsed.plugins.empty() && lab::forensic_report_json(legacy_parsed.base) == legacy,
        "A legacy JSON report did not round-trip");
    const auto mixed = lab::build_forensic_report_with_plugins(video, plugins, options);
    require(mixed.base.detectors.size() == 1 && mixed.plugins[0].status == lab::AnalysisStatus::completed &&
        mixed.plugins[0].summary.size() == 1 && mixed.plugins[1].status == lab::AnalysisStatus::unavailable &&
        mixed.plugins[1].detail.find("plugin-test-model") != std::string::npos, "The missing model was not reported");
    require(mixed.plugins[0].summary[0].value > 2.3 && mixed.plugins[0].summary[0].value < 2.5,
        "The example plugin did not measure the real source");

    const std::array duplicates{plugins[0], plugins[0]};
    expect_error(lab::ErrorCode::invalid_input, [&] {
        (void)lab::build_forensic_report_with_plugins(video, duplicates, options);
    });
    const auto run_id = std::chrono::steady_clock::now().time_since_epoch().count();
    const lab::ModelCache cache(scratch / fs::path(u8"poids-v\u00E9rifi\u00E9s") / std::to_string(run_id));
    unsigned transfers = 0;
    const auto transport = [&](const std::string& url, const lab::DownloadSink& sink, std::stop_token) {
        require(url == "https://example.test/model", "Unexpected download URL");
        ++transfers;
        const std::uint8_t data[]{'a', 'b', 'c'};
        sink(data);
    };
    const auto paths = plugins[1].download_models(cache, transport);
    require(paths.size() == 1 && transfers == 1 && fs::file_size(paths[0]) == 3, "Plugin model was not cached");
    require(plugins[1].download_models(cache, transport) == paths && transfers == 1, "Verified model was downloaded twice");

    options.detectors.clear();
    const auto report = lab::build_forensic_report_with_plugins(video, plugins, options, &cache);
    const auto serialized = lab::forensic_report_with_plugins_json(report);
    const auto json = Json::parse(serialized);
    require(lab::forensic_report_with_plugins_json(lab::parse_forensic_report_json(serialized)) == serialized,
        "A plugin-only JSON report did not round-trip");
    const auto& item = json.at("plugins").at(1);
    const auto& observation = item.at("observations").at(0);
    require(json.at("schema_version") == 1 && json.at("detectors").empty() && item.at("status") == "completed" &&
        item.at("tool") == "org.cyvideolab.test_model" && item.at("video_stream") == 0 && item.at("audio_stream") == 1 &&
        item.at("models").at(0).at("sha256") == plugins[1].info().models[0].sha256 &&
        item.at("plugin").at("license") == "MIT" && item.at("plugin").at("binary_sha256") == lab::sha256_file(model) &&
        observation.at("alert") == true && observation.at("start").at("seconds") == 0 &&
        observation.at("start").at("pts").at("time_base").at("denominator") == 25 &&
        observation.at("region").at("raster_width") == 160 && observation.at("metrics").at(0).at("value") == .8 &&
        observation.at("evidence_frames").at(0).at("metric").at("value").is_null(),
        "Plugin observations or provenance did not round-trip into the common JSON");

    const auto malformed = lab::build_forensic_report_with_plugins(media / "cut.mkv", plugins, options, &cache);
    require(malformed.plugins[0].status == lab::AnalysisStatus::completed &&
        malformed.plugins[1].status == lab::AnalysisStatus::failed && malformed.plugins[1].observations.empty(),
        "Bad plugin output did not produce a failed entry");
    {
        std::ofstream corrupt(paths[0], std::ios::binary | std::ios::trunc);
        corrupt << "abd";
    }
    const auto corrupted = lab::build_forensic_report_with_plugins(video, plugins, options, &cache);
    require(corrupted.plugins[1].status == lab::AnalysisStatus::unavailable, "An unverified model reached the plugin");
    require(plugins[1].download_models(cache, transport) == paths && transfers == 2,
        "The explicit download could not replace a corrupted model");
    std::stop_source stop;
    stop.request_stop();
    expect_error(lab::ErrorCode::cancelled, [&] {
        (void)lab::build_forensic_report_with_plugins(video, plugins, options, &cache, stop.get_token());
    });
}

} // namespace

#ifdef _WIN32
int wmain(int argc, wchar_t** argv) try {
#else
int main(int argc, char** argv) try {
#endif
    require(argc == 6, "Expected example plugin, model plugin, wrong-ABI plugin, media and test cache directory");
    exercise(argv[1], argv[2], argv[3], argv[4], argv[5]);
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
