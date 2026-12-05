#include <cymcp/mcp.hpp>

#include <algorithm>
#include <fstream>
#include <iostream>

namespace {

namespace fs = std::filesystem;
using cymcp::Json;
using namespace std::chrono_literals;

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

Json successful(const Json& result) {
    if (result.value("isError", true)) throw std::runtime_error(result.dump());
    return result.at("structuredContent");
}

void exercise(const fs::path& desktop, const fs::path& plugin, const fs::path& media, const fs::path& output,
    bool code_mode, bool application_defaults = false) {
    const auto root = output / fs::path(u8"vid\u00E9os");
    fs::create_directories(root);
    fs::copy_file(media / "cut.mp4", root / fs::path(u8"sc\u00E8ne.mp4"), fs::copy_options::overwrite_existing);
    fs::copy_file(media / "gap.mp4", root / "other.mp4", fs::copy_options::overwrite_existing);
    fs::copy_file(media / "cut.mov", output / "outside.mov", fs::copy_options::overwrite_existing);
    cymcp::ProcessOptions process;
    process.executable = desktop;
    process.arguments = {"--mcp-stdio", "--media-root", cymcp::path_utf8(root),
        "--model-cache", cymcp::path_utf8(output / "models"), "--plugin", cymcp::path_utf8(plugin)};
    if (!application_defaults) {
        const auto config = output / "ai.json";
        { std::ofstream file(config); file << Json{{"code_mode", code_mode}, {"documentation", {{"enabled", true}}}}.dump(); }
        process.arguments.insert(process.arguments.end(), {"--ai-config", cymcp::path_utf8(config)});
        if (code_mode) process.arguments.push_back("--code-mode");
    }
    cymcp::Cancellation deadline;
    deadline.deadline = cymcp::Clock::now() + 35s;
    const auto video = cymcp::path_utf8(fs::path(u8"sc\u00E8ne.mp4"));
    {
        cymcp::McpClient client(process);
        client.connect(deadline);
        const auto tools = client.list_tools(deadline);
        require(tools.size() == (code_mode ? 6 : 5) && std::ranges::any_of(tools, [](const Json& tool) {
            return tool.at("name") == "cy_tools_search";
        }), "The MCP catalogue did not advertise the gateway");
        require(tools.dump().find("forensics.analyze_video") == std::string::npos,
            "The MCP bootstrap loaded the business schemas");
        const auto gateway = [&](const std::string& name, const Json& args) {
            return client.call_tool(name, args, deadline);
        };
        const auto call = [&](const std::string& name, const Json& args) {
            return gateway("cy_tools_call", {{"name", name}, {"arguments", args}});
        };
        const auto categories = successful(gateway("cy_tools_search", {{"view", "categories"}}));
        require(categories.at("total_categories") == 4 && categories.at("total_functions") == 5,
            "Incorrect forensic category totals");
        const auto search = successful(gateway("cy_tools_search", {{"category", "forensics"}, {"query", "analysis"}}));
        require(search.at("tools").size() == 1 && search.at("tools").at(0).at("name") == "forensics.analyze_video",
            "Scoped description search did not find forensic analysis");
        require(successful(gateway("cy_tools_describe", {{"name", "forensics.analyze_video"}})).contains("inputSchema"),
            "The operation schema could not be loaded");
        const auto docs = successful(gateway("cy_tools_search", {{"view", "documentation"}, {"kind", "ai"}}));
        require(docs.at("total_documents") == 1 && docs.at("documentation").at(0).at("readable") == true,
            "The AI guide is not readable");
        const auto guide = successful(gateway("cy_resources_read", {{"uri", docs.at("documentation").at(0).at("uri")}}));
        require(guide.at("contents").at(0).at("text").get<std::string>().find("CyVideoLab") != std::string::npos,
            "The application AI guide could not be read");
        const auto status = successful(call("diagnostics.communication_status", {{"includeOperations", true}}));
        const auto& native = status.at("native");
        require(native.at("cymcp") == "0.8.0" &&
            native.at("cymcpRevision") == "721df76c33e49d7d7b05bb55dc388e2b2207184b",
            "The running server did not use the pinned CyMCPSDK integration");
        require(status.at("operationCount") == 5 && status.at("operations").size() == 5,
            "Communication discovery did not report the effective catalogue");
        const auto catalogue = successful(call("forensics.list_detectors", Json::object()));
        require(catalogue.at("detectors").size() == 4 &&
            catalogue.at("plugins").at(0).at("id") == "org.cyvideolab.source_duration", "The host plugin was not loaded");
        const auto info = successful(call("media.inspect_video", {{"video", video}}));
        require(info.at("file_name") == video && info.at("streams").size() == 2, "Failed to inspect UTF-8 media path");
        const auto denied = call("media.inspect_video", {{"video", "../outside.mov"}});
        require(denied.at("isError") == true && denied.dump().find("AccessDenied") != std::string::npos,
            "The MCP media directory was bypassed");

        const auto filtered = successful(gateway("cy_tools_call", {{"name", "media.inspect_video"}, {"arguments", {{"video", video}}},
            {"grep", {{"text", "codec"}, {"limit", 1}, {"context_lines", 1}}}}));
        require(filtered.at("matches").size() == 1 && filtered.at("matches").at(0).at("before").size() == 1,
            "Native MCP grep lost matches/context");
        const auto continuation = successful(gateway("cy_resources_grep", {{"uri", filtered.at("resource").at("uri")},
            {"text", "codec"}, {"limit", 1}, {"context_lines", 1}, {"cursor", filtered.at("nextCursor")}}));
        require(continuation.at("matches").size() == 1 && continuation.at("matches").at(0).at("line") >
            filtered.at("matches").at(0).at("line"), "MCP grep pagination failed");
        if (code_mode) {
            const auto chain = successful(gateway("cy_tools_execute", {{"input", {{"video", video}}}, {"code",
                "const v = await tools.call('media.inspect_video', {video:input.video}); "
                "const d = await tools.call('forensics.list_detectors', {}); "
                "return {name:v.file_name,detectors:d.detectors.length};"}}));
            require(chain.at("calls") == 2 && chain.at("result").at("name") == video &&
                chain.at("result").at("detectors") == 4, "Embedded MCP API chain failed");
            const auto failure = successful(gateway("cy_tools_execute", {{"code",
                "try { await tools.call('media.inspect_video', {video:'../outside.mov'}); return 'unexpected'; } "
                "catch (error) { return error.code; }"}}));
            require(failure.at("result") == "AccessDenied",
                "Code Mode bypassed the media root");
        }
        const auto analysis = successful(call("forensics.analyze_video", {{"video", video},
            {"detectors", {"double_compression"}}, {"plugins", {"org.cyvideolab.source_duration"}}}));
        const auto& report = analysis.at("report");
        require(report.at("schema_version") == 1 && report.at("detectors").size() == 1 &&
            report.at("plugins").at(0).at("status") == "completed", "The common report was not returned");
        const auto wire = report.dump() + std::string(48 * 1024, ' ');
        {
            std::ofstream saved(root / "report.json", std::ios::binary);
            saved << wire;
            require(static_cast<bool>(saved), "Could not save report fixture");
        }
        const auto read = successful(call("reports.read_report", {{"video", video}, {"report", "report.json"}}));
        const auto uri = read.at("resource").at("uri").get<std::string>();
        auto manifest = Json::parse(client.read_resource(uri, deadline).at("contents").at(0).at("text").get<std::string>());
        require(manifest.at("type") == "cymcp.resource.v1", "Large report did not use the SDK resource manifest");
        auto next = manifest.at("firstUri").get<std::string>();
        std::string restored;
        while (!next.empty()) {
            const auto chunk = client.read_resource(next, deadline);
            restored += chunk.at("contents").at(0).at("text").get<std::string>();
            next = chunk.at("_meta").at("com.cymcp/chunk").value("nextUri", std::string{});
        }
        require(restored == wire, "The chunked resource did not preserve the original JSON");
        const auto mismatched = call("reports.read_report", {{"video", "other.mp4"}, {"report", "report.json"}});
        require(mismatched.at("isError") == true && mismatched.dump().find("IntegrityError") != std::string::npos,
            "The MCP report reader accepted a different video");
    }

    cymcp::Process legacy(process);
    const Json request{{"jsonrpc", "2.0"}, {"id", 1}, {"method", "initialize"},
        {"params", {{"protocolVersion", "2025-11-25"}, {"capabilities", Json::object()},
            {"clientInfo", {{"name", "Legacy test"}, {"version", "1"}}}}}};
    legacy.write(request.dump() + '\n', deadline);
    cymcp::ProcessLine reply;
    do {
        require(legacy.next(reply, deadline), "The legacy MCP client received no initialization response");
    } while (reply.stderr_stream);
    require(Json::parse(reply.text).at("result").at("protocolVersion") == "2025-11-25",
        "The SDK did not negotiate the legacy stdio protocol");
    legacy.close_input();
    require(legacy.wait(deadline) == 0, "The MCP process did not close on EOF");
}

} // namespace

#ifdef _WIN32
int wmain(int argc, wchar_t** argv) try {
#else
int main(int argc, char** argv) try {
#endif
    require(argc == 5, "Expected desktop executable, sample plugin, media and output");
    exercise(argv[1], argv[2], argv[3], fs::path(argv[4]) / "plain", false);
#if CYVIDEOLAB_CODE_MODE
    exercise(argv[1], argv[2], argv[3], fs::path(argv[4]) / "code", true);
#endif
    exercise(argv[1], argv[2], argv[3], fs::path(argv[4]) / "defaults", bool(CYVIDEOLAB_CODE_MODE), true);
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
