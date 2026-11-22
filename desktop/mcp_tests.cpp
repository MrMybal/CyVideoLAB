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

void exercise(const fs::path& desktop, const fs::path& plugin, const fs::path& media, const fs::path& output) {
    const auto root = output / fs::path(u8"vid\u00E9os");
    fs::create_directories(root);
    fs::copy_file(media / "cut.mp4", root / fs::path(u8"sc\u00E8ne.mp4"), fs::copy_options::overwrite_existing);
    fs::copy_file(media / "gap.mp4", root / "other.mp4", fs::copy_options::overwrite_existing);
    fs::copy_file(media / "cut.mov", output / "outside.mov", fs::copy_options::overwrite_existing);
    cymcp::ProcessOptions process;
    process.executable = desktop;
    process.arguments = {"--mcp-stdio", "--media-root", cymcp::path_utf8(root),
        "--model-cache", cymcp::path_utf8(output / "models"), "--plugin", cymcp::path_utf8(plugin)};
    cymcp::Cancellation deadline;
    deadline.deadline = cymcp::Clock::now() + 35s;
    const auto video = cymcp::path_utf8(fs::path(u8"sc\u00E8ne.mp4"));
    {
        cymcp::McpClient client(process);
        client.connect(deadline);
        const auto tools = client.list_tools(deadline);
        require(tools.size() == 5 && std::ranges::any_of(tools, [](const Json& tool) {
            return tool.at("name") == "cyvideolab_analyze_video";
        }), "The MCP catalogue did not advertise the forensic tools");
        const auto call = [&](const std::string& name, const Json& args) {
            return client.call_tool(name, args, deadline);
        };
        const auto status = successful(call("ai_communication_status", {{"includeOperations", true}}));
        const auto& native = status.at("native");
        require(native.at("abi") == 1 && native.at("version") == "0.14.1" &&
            native.at("cymcp") == "0.7.2" &&
            native.at("cymcpRevision") == "e562c731a146d599e3404718ea8414bb5b96b66d",
            "The running server did not load the pinned CyToolsCore communication library");
        require(status.at("operationCount") == tools.size() && status.at("operations").size() == tools.size(),
            "Communication discovery did not report the effective catalogue");
        const auto catalogue = successful(call("cyvideolab_list_detectors", Json::object()));
        require(catalogue.at("detectors").size() == 4 &&
            catalogue.at("plugins").at(0).at("id") == "org.cyvideolab.source_duration", "The host plugin was not loaded");
        const auto info = successful(call("cyvideolab_inspect_video", {{"video", video}}));
        require(info.at("file_name") == video && info.at("streams").size() == 2, "Failed to inspect UTF-8 media path");
        const auto denied = call("cyvideolab_inspect_video", {{"video", "../outside.mov"}});
        require(denied.at("isError") == true && denied.dump().find("AccessDenied") != std::string::npos,
            "The MCP media directory was bypassed");

        const auto analysis = successful(call("cyvideolab_analyze_video", {{"video", video},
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
        const auto read = successful(call("cyvideolab_read_report", {{"video", video}, {"report", "report.json"}}));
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
        const auto mismatched = call("cyvideolab_read_report", {{"video", "other.mp4"}, {"report", "report.json"}});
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
    exercise(argv[1], argv[2], argv[3], argv[4]);
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
