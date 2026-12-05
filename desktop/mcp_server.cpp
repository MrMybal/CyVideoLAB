#include "mcp_server.hpp"
#include "agent_tools.hpp"
#include "communication.hpp"
#include "model_hub.hpp"
#include "report_view.hpp"

#include <cyvideolab/cyvideolab.hpp>
#include <cymcp/insight.hpp>
#include <cymcp/mcp.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <iostream>
#include <set>
#include <utility>

namespace desktop {
namespace {

namespace fs = std::filesystem;
namespace lab = cyvideolab;
using cymcp::CallContext;
using cymcp::Json;
using namespace std::chrono_literals;

struct Detector {
    lab::AnalysisTool tool;
    bool compiled;
};
constexpr std::array detectors{
    Detector{lab::AnalysisTool::face_swap, CYVIDEOLAB_HAS_FACE_SWAP},
    Detector{lab::AnalysisTool::lip_sync, CYVIDEOLAB_HAS_LIP_SYNC},
    Detector{lab::AnalysisTool::object_removal, CYVIDEOLAB_HAS_OPTICAL_FLOW},
    Detector{lab::AnalysisTool::double_compression, true}};

struct Settings {
    fs::path root;
    fs::path cache;
    fs::path ai_config;
    bool code_mode = false;
    std::vector<lab::AnalysisPlugin> plugins;
};

Settings read_settings(int argc, char** argv, const fs::path& default_cache) {
    auto root = fs::current_path();
    auto cache = default_cache;
    fs::path ai_config;
    bool code_mode = false;
    std::vector<fs::path> modules;
    for (int i = 2; i < argc; ++i) {
        const std::string_view option(argv[i]);
        if (option == "--code-mode") { code_mode = true; continue; }
        if (i + 1 >= argc) throw std::runtime_error("MCP option requires a path: " + std::string(option));
        const auto path = path_from_utf8(argv[++i]);
        if (option == "--media-root") root = path;
        else if (option == "--model-cache") cache = path;
        else if (option == "--plugin") modules.push_back(path);
        else if (option == "--ai-config") ai_config = path;
        else throw std::runtime_error("Unknown MCP option: " + std::string(option));
    }
    std::error_code error;
    root = fs::canonical(root, error);
    if (error || !fs::is_directory(root, error)) throw std::runtime_error("Expected an existing MCP media directory");
    Settings result{std::move(root), std::move(cache), std::move(ai_config), code_mode, {}};
    std::set<std::string_view> ids;
    for (const auto& module : modules) {
        auto plugin = lab::AnalysisPlugin::load(module);
        if (!ids.insert(plugin.info().id).second) throw std::runtime_error("Duplicate MCP plugin ID: " + plugin.info().id);
        result.plugins.push_back(plugin);
    }
    return result;
}

fs::path media_file(const fs::path& root, const std::string& name) {
    if (name.find('\0') != std::string::npos) throw cymcp::Error("InvalidPath", "Invalid local file name");
    std::error_code error;
    const auto chosen = fs::canonical(root / path_from_utf8(name), error);
    if (error || !fs::is_regular_file(chosen, error)) throw cymcp::Error("FileNotFound", "Expected an existing local file");
    const auto relative = chosen.lexically_relative(root);
    if (relative.empty() || relative.is_absolute() || *relative.begin() == "..") {
        throw cymcp::Error("AccessDenied", "The file is outside the configured media directory");
    }
    return chosen;
}

const char* error_code(lab::ErrorCode code) {
    switch (code) {
    case lab::ErrorCode::invalid_input: return "InvalidMedia";
    case lab::ErrorCode::unsupported: return "UnsupportedMedia";
    case lab::ErrorCode::decode: return "DecodeError";
    case lab::ErrorCode::integrity: return "IntegrityError";
    case lab::ErrorCode::cancelled: return "Cancelled";
    case lab::ErrorCode::download: return "DownloadError";
    case lab::ErrorCode::io: return "FileError";
    }
    return "AnalysisError";
}

template<class Action>
Json with_stop(const CallContext& context, Action action) {
    context.cancellation.check();
    std::stop_source stop;
    const std::jthread watcher([&](std::stop_token lifetime) {
        while (!lifetime.stop_requested()) {
            if (context.cancellation.cancelled() || cymcp::Clock::now() >= context.cancellation.deadline) {
                stop.request_stop();
                return;
            }
            std::this_thread::sleep_for(15ms);
        }
    });
    try {
        auto result = action(stop.get_token());
        context.cancellation.check();
        return result;
    } catch (const lab::Error& error) {
        context.cancellation.check();
        throw cymcp::Error(error_code(error.code()), error.what());
    } catch (const fs::filesystem_error&) {
        throw cymcp::Error("FileError", "The requested file could not be read");
    }
}

const char* label(lab::AnalysisStatus status) {
    switch (status) {
    case lab::AnalysisStatus::completed: return "completed";
    case lab::AnalysisStatus::insufficient_data: return "insufficient_data";
    case lab::AnalysisStatus::unavailable: return "unavailable";
    case lab::AnalysisStatus::failed: return "failed";
    }
    return "failed";
}

const char* label(lab::StreamKind kind) {
    switch (kind) {
    case lab::StreamKind::video: return "video";
    case lab::StreamKind::audio: return "audio";
    case lab::StreamKind::subtitle: return "subtitle";
    case lab::StreamKind::data: return "data";
    case lab::StreamKind::attachment: return "attachment";
    case lab::StreamKind::other: return "other";
    }
    return "other";
}

template<class Value>
Json nullable(const std::optional<Value>& value) {
    return value ? Json(*value) : Json(nullptr);
}

Json inspect(const fs::path& path, std::stop_token stop) {
    const auto media = lab::inspect_media(path, stop);
    auto streams = Json::array();
    for (const auto& stream : media.streams) {
        streams.push_back({{"index", stream.index}, {"kind", label(stream.kind)}, {"codec", stream.codec},
            {"profile", nullable(stream.profile)}, {"attached_picture", stream.attached_picture},
            {"width", stream.width}, {"height", stream.height}, {"sample_rate", stream.sample_rate},
            {"channels", stream.channels}, {"frame_rate", stream.average_frame_rate.value()}});
    }
    return {{"file_name", utf8(path.filename())}, {"byte_size", fs::file_size(path)}, {"format", media.format},
        {"start_seconds", nullable(media.start_seconds)}, {"duration_seconds", nullable(media.duration_seconds)},
        {"streams", std::move(streams)}};
}

Json describe(const Settings& settings) {
    auto built_in = Json::array();
    for (const auto& detector : detectors) {
        built_in.push_back({{"id", lab::report_tool_name(detector.tool)}, {"compiled", detector.compiled}});
    }
    auto plugins = Json::array();
    for (const auto& plugin : settings.plugins) {
        const auto& info = plugin.info();
        auto weights = Json::array();
        for (const auto& model : info.models) weights.push_back({{"id", model.id}, {"version", model.version}});
        plugins.push_back({{"id", info.id}, {"name", info.name}, {"version", info.version}, {"models", std::move(weights)}});
    }
    return {{"detectors", std::move(built_in)}, {"plugins", std::move(plugins)}};
}

Json report_result(const lab::ForensicReportWithPlugins& report, std::string wire,
    cymcp::ResourceRegistry& resources, const CallContext& context) {
    context.cancellation.check();
    if (wire.size() <= 24 * 1024) return {{"report", Json::parse(wire)}};

    auto tools = Json::array();
    const auto add = [&](std::string_view id, const auto& result) {
        tools.push_back({{"id", id}, {"status", label(result.status)}, {"observation_count", result.observations.size()}});
    };
    for (const auto& result : report.base.detectors) add(lab::report_tool_name(result.tool), result);
    for (const auto& result : report.plugins) add(result.plugin.id, result);
    auto resource = resources.store(std::move(wire), "application/json", context);
    return {{"source", {{"file_name", report.base.file_name}, {"sha256", report.base.sha256}}},
        {"tools", std::move(tools)}, {"resource", std::move(resource)}};
}

lab::ReportOptions select_detectors(const Json& arguments) {
    lab::ReportOptions options;
    if (arguments.contains("detectors")) {
        options.detectors.clear();
        for (const auto& entry : arguments.at("detectors")) {
            const auto it = std::ranges::find_if(detectors, [&](const Detector& item) {
                return lab::report_tool_name(item.tool) == entry.get_ref<const std::string&>();
            });
            if (it == detectors.end()) throw cymcp::Error("InvalidParameters", "Unknown detector ID");
            options.detectors.push_back(it->tool);
        }
    }
    return options;
}

std::vector<lab::AnalysisPlugin> select_plugins(const Settings& settings, const Json& arguments) {
    if (!arguments.contains("plugins")) return settings.plugins;
    std::vector<lab::AnalysisPlugin> selection;
    for (const auto& entry : arguments.at("plugins")) {
        const auto it = std::ranges::find_if(settings.plugins, [&](const lab::AnalysisPlugin& plugin) {
            return plugin.info().id == entry.get_ref<const std::string&>();
        });
        if (it == settings.plugins.end()) throw cymcp::Error("InvalidParameters", "Plugin is not configured for this MCP session");
        selection.push_back(*it);
    }
    return selection;
}

void register_operations(cymcp::Registry& registry, const Settings& settings, cymcp::ResourceRegistry& resources) {
    registry.add({"diagnostics.communication_status", "Inspect the loaded native communication stack and effective MCP catalogue.",
        {{"type", "object"}, {"properties", {{"includeOperations", {{"type", "boolean"}}}}},
            {"additionalProperties", false}},
        {{"type", "object"}}, true, [&registry](const Json& args, const CallContext&) {
            Json status{{"native", native_communication()}, {"transports", {"mcp-stdio"}},
                {"operationCount", registry.size()}};
            if (args.value("includeOperations", false)) status["operations"] = registry.describe();
            return status;
        }, {}});
    const Json path{{"type", "string"}, {"minLength", 1}, {"maxLength", 32767},
        {"description", "A local path relative to or inside the configured media directory."}};
    const Json output{{"type", "object"}};
    const Json video{{"type", "object"}, {"properties", {{"video", path}}}, {"required", {"video"}},
        {"additionalProperties", false}};
    registry.add({"forensics.list_detectors", "List available forensic detectors and host-configured plugins.",
        {{"type", "object"}, {"additionalProperties", false}}, output, true,
        [&](const Json&, const CallContext&) { return describe(settings); }, {}});
    registry.add({"media.inspect_video", "Read container, duration and track metadata for a local video.",
        video, output, true, [&](const Json& args, const CallContext& ctx) {
            return with_stop(ctx, [&](std::stop_token stop) {
                return inspect(media_file(settings.root, args.at("video").get<std::string>()), stop);
            });
        }, {}});

    auto analysis = video;
    auto builtin_ids = Json::array();
    for (const auto& detector : detectors) builtin_ids.push_back(lab::report_tool_name(detector.tool));
    analysis["properties"]["detectors"] = {{"type", "array"}, {"uniqueItems", true}, {"maxItems", detectors.size()},
        {"items", {{"type", "string"}, {"enum", std::move(builtin_ids)}}},
        {"description", "Select built-in detectors. Omit for all, or pass [] for plugins only."}};
    analysis["properties"]["plugins"] = {{"type", "array"}, {"uniqueItems", true},
        {"items", {{"type", "string"}, {"minLength", 1}, {"maxLength", 128}}},
        {"description", "Select configured plugin IDs. Omit for all configured plugins."}};
    registry.add({"forensics.analyze_video",
        "Run forensic analysis with verified weights and return the common report or a readable MCP resource.",
        std::move(analysis), output, true, [&](const Json& args, const CallContext& ctx) {
            return with_stop(ctx, [&](std::stop_token stop) {
                const auto file = media_file(settings.root, args.at("video").get<std::string>());
                const auto selected = select_plugins(settings, args);
                const auto models = model_cache_with_hub(settings.cache);
                const auto report = lab::build_forensic_report_with_plugins(file, selected, select_detectors(args),
                    &models, stop);
                return report_result(report, lab::forensic_report_with_plugins_json(report, -1), resources, ctx);
            });
        }, {}});
    auto existing = video;
    existing["properties"]["report"] = path;
    existing["required"].push_back("report");
    registry.add({"reports.read_report", "Read a saved JSON report and verify its SHA-256 against the selected video.",
        std::move(existing), output, true, [&](const Json& args, const CallContext& ctx) {
            return with_stop(ctx, [&](std::stop_token stop) {
                const auto source = media_file(settings.root, args.at("video").get<std::string>());
                const auto path = media_file(settings.root, args.at("report").get<std::string>());
                auto document = import_report(path, source, stop);
                return report_result(*document.report, std::move(document.json), resources, ctx);
            });
        }, {}});
}

} // namespace

int run_mcp(int argc, char** argv, const fs::path& default_cache, const fs::path& documentation) {
    try {
        CYMCP_INSIGHT_SCOPE("CyVideoLab/McpSession");
        (void)native_communication();
        const auto settings = read_settings(argc, argv, default_cache);
        auto resources = std::make_shared<cymcp::ResourceRegistry>(cymcp::Policy::allow_all());
        auto registry = std::make_shared<cymcp::Registry>(cymcp::Policy::allow_all());
        register_operations(*registry, settings, *resources);
        auto config = read_agent_options(documentation, settings.ai_config);
        if (settings.code_mode) config.code_mode = true;
        const auto gateway = make_agent_tools(registry, config, resources);
        cymcp::McpServerOptions options;
        options.resources = resources;
        cymcp::McpServer(*gateway.tools, "CyVideoLab", std::move(options)).serve_stdio(std::cin, std::cout, 2);
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

std::string mcp_configuration(const fs::path& executable, const fs::path& media_root,
    const fs::path& model_cache, std::span<const fs::path> plugins) {
    auto args = Json::array({"--mcp-stdio", "--media-root", utf8(fs::absolute(media_root)),
        "--model-cache", utf8(fs::absolute(model_cache))});
    for (const auto& plugin : plugins) {
        args.push_back("--plugin");
        args.push_back(utf8(fs::absolute(plugin)));
    }
    return Json{{"mcpServers", {{"cyvideolab", {{"command", utf8(fs::absolute(executable))},
        {"args", std::move(args)}}}}}}.dump(2);
}

} // namespace desktop
