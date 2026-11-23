#include "evaluate.hpp"
#include "reliability.hpp"

#include <cyvideolab/plugin.hpp>

#include <algorithm>
#include <array>
#include <fstream>
#include <iostream>
#include <random>

namespace lab = cyvideolab;
namespace val = cyvideolab::validation;
namespace fs = std::filesystem;

namespace {

void write_compression_source(const fs::path& output, bool periodic_light) {
    constexpr int width = 160, height = 96, frames = 425;
    std::mt19937 random(723);
    std::array<int, width * height> texture{}, blurred{};
    for (auto& sample : texture) {
        sample = 35 + static_cast<int>(random() % 180);
    }
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            int sum = 0;
            for (int dy = -4; dy <= 4; ++dy) {
                for (int dx = -4; dx <= 4; ++dx) {
                    sum += texture[std::clamp(y + dy, 0, height - 1) * width + std::clamp(x + dx, 0, width - 1)];
                }
            }
            blurred[y * width + x] = sum / 81;
        }
    }
    std::ofstream stream(output, std::ios::binary | std::ios::trunc);
    if (!stream) {
        throw std::runtime_error("Cannot open synthetic texture output");
    }
    std::array<unsigned char, width * height> pixels{};
    for (int frame = 0; frame < frames; ++frame) {
        const int center = 30 + std::abs(frame % 120 - 60);
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                const int base = blurred[y * width + x] + static_cast<int>(random() % 21) - 10;
                const int dx = x - center, dy = y - 48;
                const int light = periodic_light && (frame / 17) % 2 != 0 ? 24 : 0;
                pixels[y * width + x] = static_cast<unsigned char>(std::min(255,
                    (dx * dx + dy * dy <= 49 ? 102 : base) + light));
            }
        }
        stream.write(reinterpret_cast<const char*>(pixels.data()), static_cast<std::streamsize>(pixels.size()));
    }
    stream.close();
    if (!stream) {
        throw std::runtime_error("Could not write the synthetic texture sequence");
    }
}

void write_report(const std::vector<fs::path>& args) {
    const auto& video = args[1];
    const auto& output = args[2];
    val::protect_input(video, output);
    auto next = std::size_t{3};
    std::optional<lab::ModelCache> cache;
    if (next < args.size()) {
        const auto& value = args[next].native();
        if (value.size() < 2 || value[0] != '-' || value[1] != '-') cache.emplace(args[next++]);
    }
    const auto* models = cache ? &*cache : nullptr;
    lab::ReportOptions options;
    std::vector<lab::AnalysisPlugin> plugins;
    for (; next < args.size(); ++next) {
        if (args[next] == "--plugins-only") {
            options.detectors.clear();
        } else if (args[next] == "--plugin" && next + 1 < args.size()) {
            const auto& module = args[++next];
            val::protect_input(module, output);
            plugins.push_back(lab::AnalysisPlugin::load(module));
        } else {
            throw std::runtime_error("Expected --plugins-only or --plugin <file>");
        }
    }
    const auto report = lab::build_forensic_report_with_plugins(video, plugins, options, models);
    val::write_file(output, lab::forensic_report_with_plugins_json(report));
}

int run(const std::vector<fs::path>& args) {
    if (args.size() >= 3 && args[0] == "report") {
        write_report(args);
        return 0;
    }
    if (args.size() >= 3 && args.size() <= 4 && args[0] == "corpus") {
        const auto cache = args.size() == 4 ? std::optional(lab::ModelCache(args[3])) : std::nullopt;
        const auto summary = val::evaluate_corpus(args[1], args[2], cache ? &*cache : nullptr);
        val::write_file(args[2] / "summary.json", summary.dump(2));
        std::cout << summary.at("detectors").dump(2) << '\n';
        return 0;
    }
    if (args.size() >= 4 && args[0] == "reliability") {
        std::optional<lab::ModelCache> cache;
        std::vector<lab::AnalysisPlugin> plugins;
        for (std::size_t next = 4; next < args.size(); ++next) {
            if (args[next] == "--plugin" && next + 1 < args.size()) plugins.push_back(lab::AnalysisPlugin::load(args[++next]));
            else if (!cache) cache.emplace(args[next]);
            else throw std::runtime_error("Expected [model-cache] [--plugin <file>]...");
        }
        const auto summary = val::measure_reliability(args[1], args[3], plugins, cache ? &*cache : nullptr);
        val::write_file(args[2], summary.dump(2));
        for (const auto& [tool, data] : summary.at("detectors").items()) {
            std::cout << tool << ": " << data.at("negative_with_alert") << "/" << data.at("negative_measured")
                << " clean videos alerted, " << data.at("positive_detected") << "/" << data.at("positive_measured")
                << " positives detected\n";
        }
        return 0;
    }
    if (args.size() >= 3 && args.size() <= 4 && args[0] == "fetch-plugin-models") {
#if CYVIDEOLAB_HAS_HTTPS
        const auto plugin = lab::AnalysisPlugin::load(args[1]);
        const lab::ModelCache cache(args[2]);
        const auto transport = lab::https_transport({args.size() == 4 ? args[3] : fs::path{}});
        (void)plugin.download_models(cache, transport);
        for (const auto& model : plugin.info().models) {
            std::cout << model.id << " " << model.version << " " << model.sha256 << '\n';
        }
        return 0;
#else
        throw std::runtime_error("Enable HTTPS to use fetch-plugin-models");
#endif
    }
    if (args.size() >= 2 && args.size() <= 3 && args[0] == "fetch-models") {
#if CYVIDEOLAB_HAS_HTTPS && (CYVIDEOLAB_HAS_FACE_SWAP || CYVIDEOLAB_HAS_LIP_SYNC)
        const lab::ModelCache cache(args[1]);
        const auto transport = lab::https_transport({args.size() == 3 ? args[2] : fs::path{}});
        std::vector models{lab::yunet_model()};
#if CYVIDEOLAB_HAS_FACE_SWAP
        models.push_back(lab::face_swap_model());
#endif
#if CYVIDEOLAB_HAS_LIP_SYNC
        models.push_back(lab::face_landmark_model());
#endif
        for (const auto& model : models) {
            (void)cache.download(model, transport);
            std::cout << model.id << " " << model.version << " " << model.sha256 << '\n';
        }
        return 0;
#else
        throw std::runtime_error("Enable HTTPS and a model-based detector to use fetch-models");
#endif
    }
    if ((args.size() == 2 || (args.size() == 3 && args[2] == "periodic-light")) &&
        args[0] == "write-compression-source") {
        write_compression_source(args[1], args.size() == 3);
        return 0;
    }
    std::cerr << "Usage\n"
        "  cyvideolab_validation report <video> <report.json> [model-cache] [--plugin <file>]... [--plugins-only]\n"
        "  cyvideolab_validation corpus <manifest.json> <output-dir> [model-cache]\n"
        "  cyvideolab_validation reliability <manifest.json> <summary.json> <work-dir> [model-cache] [--plugin <file>]...\n"
        "  cyvideolab_validation fetch-plugin-models <plugin> <model-cache> [ca-bundle.pem]\n"
        "  cyvideolab_validation fetch-models <model-cache> [ca-bundle.pem]\n";
    return 2;
}

} // namespace

#ifdef _WIN32
int wmain(int argc, wchar_t** argv) try {
#else
int main(int argc, char** argv) try {
#endif
    return run(std::vector<fs::path>(argv + 1, argv + argc));
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
