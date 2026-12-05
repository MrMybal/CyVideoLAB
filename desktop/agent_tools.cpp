#include "agent_tools.hpp"

#include <cymcp/insight.hpp>
#if CYVIDEOLAB_CODE_MODE
#include <cymcp/code_mode.hpp>
#endif

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <optional>

namespace desktop {
namespace {
namespace fs = std::filesystem;
using cymcp::Json;
constexpr std::size_t document_limit = 16 * 1024 * 1024;

std::string read_file(const fs::path& path, std::size_t bound, const cymcp::Cancellation& cancellation = {}) {
    cancellation.check();
    std::ifstream input(path, std::ios::binary);
    if (!input) throw cymcp::Error("ConfigurationError", "Cannot open the configured agent file");
    std::string bytes;
    char block[8192];
    while (input) {
        cancellation.check();
        input.read(block, sizeof(block));
        const auto count = static_cast<std::size_t>(input.gcount());
        if (count > bound - bytes.size()) throw cymcp::Error("ConfigurationError", "Configured agent file exceeds its limit");
        bytes.append(block, count);
    }
    if (!input.eof()) throw cymcp::Error("ConfigurationError", "Cannot read the configured agent file");
    return bytes;
}

cymcp::Resource document_resource(const cymcp::DocumentationLink& link, const fs::path& path, bool binary) {
    // Stat metadata only at startup. Freeze the contents on first authorized read, then
    // retain that immutable snapshot for all chunks and grep cursors of this session.
    struct Snapshot {
        std::mutex mutex;
        std::optional<std::string> bytes;
    };
    std::error_code error;
    const auto size = fs::file_size(path, error);
    if (error || size > document_limit)
        throw cymcp::Error("ConfigurationError", "Expected a bounded local documentation file");
    auto snapshot = std::make_shared<Snapshot>();
    cymcp::Resource resource;
    resource.uri = link.uri;
    resource.name = link.title;
    resource.description = link.description;
    resource.mime_type = link.mime_type.empty() ? "text/plain" : link.mime_type;
    resource.binary = binary;
    resource.size = static_cast<std::size_t>(size);
    resource.read = [snapshot, path, size](std::size_t offset, std::size_t length, const cymcp::CallContext& context) {
        CYMCP_INSIGHT_SCOPE("CyVideoLab/DocumentationRead");
        context.cancellation.check();
        std::lock_guard lock(snapshot->mutex);
        if (!snapshot->bytes) {
            auto bytes = read_file(path, document_limit, context.cancellation);
            if (bytes.size() != size) throw cymcp::Error("ResourceChanged", "Documentation changed; restart the agent session");
            snapshot->bytes = std::move(bytes);
        }
        context.cancellation.check();
        return snapshot->bytes->substr(offset, length);
    };
    return resource;
}

std::string file_uri(const fs::path& path) {
    auto text = cymcp::path_utf8(fs::absolute(path).lexically_normal());
#ifdef _WIN32
    std::replace(text.begin(), text.end(), '\\', '/');
#endif
    std::string result = text.starts_with('/') ? "file://" : "file:///";
    if (text.starts_with("//")) text.erase(0, 2); // UNC authority
    constexpr char hex[] = "0123456789ABCDEF";
    for (const unsigned char c : text) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
            c == '/' || c == ':' || c == '-' || c == '_' || c == '.' || c == '~') result += static_cast<char>(c);
        else { result += '%'; result += hex[c >> 4]; result += hex[c & 15]; }
    }
    return result;
}

Json default_documents(const fs::path& directory) {
    return Json::array({
        {{"id", "ai-guide"}, {"title", "CyVideoLab agent guide"}, {"kind", "ai"}, {"format", "markdown"},
            {"uri", "cyvideolab://documentation/ai"}, {"mime_type", "text/markdown"}, {"language", "en"},
            {"resource_path", cymcp::path_utf8(directory / "DocData" / "assets" / "agent-guide.md")}},
        {{"id", "app-manual"}, {"title", "CyVideoLab complete manual (English / French)"}, {"format", "cydoc"},
            {"uri", file_uri(directory / "Documentation.html") + "#/en/overview"}, {"mime_type", "text/html"}},
        {{"id", "app-manual-content"}, {"title", "CyVideoLab manual pages (English / French)"}, {"format", "json"},
            {"uri", "cyvideolab://documentation/manual"}, {"mime_type", "application/json"},
            {"description", "CyDoc manifest containing the complete rendered pages in both languages; read or grep on demand."},
            {"resource_path", cymcp::path_utf8(directory / "DocData" / "manifest.json")}}
    });
}
} // namespace

fs::path agent_documentation_directory(const fs::path& bin) {
    const auto beside = bin / "Documentation";
    if (fs::is_directory(beside)) return fs::absolute(beside);
    return fs::absolute(bin / CYVIDEOLAB_DESKTOP_MANUAL_DIR).lexically_normal();
}

AgentToolOptions read_agent_options(const fs::path& documentation, const fs::path& config) {
    CYMCP_INSIGHT_SCOPE("CyVideoLab/AgentConfiguration");
    auto path = config;
    auto value = Json::object();
    if (path.empty()) {
        const auto* environment = std::getenv("CYVIDEOLAB_AI_CONFIG");
        if (environment && *environment) path = fs::u8path(environment);
    }
    if (!path.empty()) {
        auto bytes = read_file(path, 1024 * 1024);
        if (bytes.starts_with("\xef\xbb\xbf")) bytes.erase(0, 3);
        value = cymcp::parse_json(bytes);
    }
    const Json text{{"type", "string"}};
    const Json entry_schema{{"type", "object"}, {"additionalProperties", false}, {"required", {"id", "title", "uri"}},
        {"properties", {{"id", text}, {"title", text}, {"uri", text}, {"kind", text}, {"format", text},
            {"mime_type", text}, {"description", text}, {"language", text}, {"version", text},
            {"resource_path", text}, {"binary", {{"type", "boolean"}}}}}};
    const Json docs_schema{{"type", "object"}, {"additionalProperties", false}, {"properties", {
        {"enabled", {{"type", "boolean"}}},
        {"entries", {{"type", "array"}, {"maxItems", 1024}, {"items", entry_schema}}}}}};
    cymcp::validate(value, {{"type", "object"}, {"additionalProperties", false}, {"properties", {
        {"code_mode", {{"type", "boolean"}}}, {"documentation", docs_schema}}}});
    AgentToolOptions options;
    options.code_mode = value.value("code_mode", bool(CYVIDEOLAB_CODE_MODE));
    const auto docs = value.value("documentation", Json::object());
    if (!docs.value("enabled", true)) return options;
    const auto entries = docs.value("entries", default_documents(documentation));
    if (entries.empty()) throw cymcp::Error("ConfigurationError", "Enabled documentation needs entries");
    for (const auto& entry : entries) {
        cymcp::DocumentationLink link;
        link.id = entry.at("id"); link.title = entry.at("title"); link.uri = entry.at("uri");
        link.kind = entry.value("kind", "app"); link.format = entry.value("format", "link");
        link.mime_type = entry.value("mime_type", ""); link.description = entry.value("description", "");
        link.language = entry.value("language", ""); link.version = entry.value("version", "");
        if (entry.contains("resource_path")) {
            // Explicit host-selected files only; relative paths belong to the config directory.
            const auto file = path.parent_path() / fs::u8path(entry.at("resource_path").get<std::string>());
            options.documents.push_back(document_resource(link, fs::absolute(file), entry.value("binary", false)));
        }
        options.gateway.documentation.push_back(std::move(link));
    }
    return options;
}

AgentTools make_agent_tools(std::shared_ptr<const cymcp::Registry> registry, const AgentToolOptions& options,
    std::shared_ptr<cymcp::ResourceRegistry> resources) {
    CYMCP_INSIGHT_SCOPE("CyVideoLab/AgentGateway");
    if (!resources) throw cymcp::Error("InvalidOptions", "An application-owned resource registry is required");
    if (options.code_mode) {
#if CYVIDEOLAB_CODE_MODE
        cymcp::CodeModeOptions code;
        code.gateway = options.gateway;
        cymcp::CodeModeGateway gateway(std::move(registry), std::move(code), resources);
        for (const auto& document : options.documents) resources->add(document);
        return {gateway.tools(), std::move(resources)};
#else
        throw cymcp::Error("Unsupported", "Code Mode requires CYVIDEOLAB_CODE_MODE=ON and CyMCP::CodeMode");
#endif
    }
    cymcp::ToolGateway gateway(std::move(registry), options.gateway, resources);
    for (const auto& document : options.documents) resources->add(document);
    return {gateway.tools(), std::move(resources)};
}
} // namespace desktop
