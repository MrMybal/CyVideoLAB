#include "agent_tools.hpp"
#include "insight_session.hpp"

#include <algorithm>
#include <fstream>
#include <iostream>

namespace {
namespace fs = std::filesystem;
using cymcp::Json;
void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
template<class F> void rejected(F action) {
    bool failed = false;
    try { action(); } catch (const cymcp::Error&) { failed = true; }
    require(failed, "Expected a rejected operation");
}
void save(const fs::path& path, const std::string& bytes) {
    std::ofstream out(path, std::ios::binary);
    out << bytes;
    require(bool(out), "Cannot write test fixture");
}

void exercise(const fs::path& output, bool code_mode) {
    auto registry = std::make_shared<cymcp::Registry>(cymcp::Policy([](const auto&, const std::string& name, const auto&) {
        return name == "private.denied" ? cymcp::Decision::deny : cymcp::Decision::allow;
    }));
    const Json empty{{"type", "object"}, {"additionalProperties", false}};
    const Json object{{"type", "object"}};
    int calls = 0;
    registry->add({"logs.once", "Produce unique diagnostics with needle matches and surrounding context.", empty,
        Json::object(), false, [&](const Json&, const cymcp::CallContext& context) {
            context.cancellation.check(); ++calls;
            require(context.principal == "alice", "Gateway changed the principal");
            require(context.request_id == "integration", "Gateway changed the request ID");
            require(context.transport_scope == "test", "Gateway changed the transport scope");
            return Json("begin\nNeedle one\nmiddle\nneedle two\nend\n");
        }, {}});
    registry->add({"media.first", "Read the selected item identifier.", empty, object, true,
        [](const Json&, const cymcp::CallContext&) { return Json{{"id", 3}}; }, {}});
    registry->add({"reports.second", "Read a report for the selected item identifier.",
        {{"type", "object"}, {"properties", {{"id", {{"type", "integer"}}}}},
            {"required", {"id"}}, {"additionalProperties", false}}, object, true,
        [](const Json& args, const cymcp::CallContext&) { return Json{{"value", args.at("id").get<int>() * 2}}; }, {}});
    registry->add({"private.denied", "An operation forbidden by application policy.", empty, object, true,
        [](const Json&, const cymcp::CallContext&) { throw std::runtime_error("Policy was bypassed"); return Json{}; }, {}});

    const auto doc = output / "guide.md";
    const std::string original = "# Agent guide\nneedle document\nlast line\n";
    save(doc, original);
    const auto config = output / "agent.json";
    save(config, Json{{"code_mode", code_mode}, {"documentation", {{"enabled", true}, {"entries", Json::array({
        {{"id", "ai-guide"}, {"title", "Agent guide"}, {"uri", "cyvideolab://test/guide"},
            {"kind", "ai"}, {"format", "markdown"}, {"mime_type", "text/markdown"}, {"resource_path", "guide.md"}},
        {{"id", "manual"}, {"title", "CyDoc manual"}, {"uri", "https://example.invalid/manual#/fr/overview"},
            {"format", "cydoc"}},
        {{"id", "pdf"}, {"title", "PDF manual"}, {"uri", "https://example.invalid/manual.pdf"}, {"format", "pdf"}},
        {{"id", "api"}, {"title", "API reference"}, {"uri", "https://example.invalid/api.json"}, {"format", "openapi"}},
        {{"id", "custom"}, {"title", "Custom help"}, {"uri", "help+custom://manual/start"}, {"format", "custom"}}
    })}}}}.dump());
    auto options = desktop::read_agent_options({}, config);
    options.gateway.page_size = 2;
    auto resources = std::make_shared<cymcp::ResourceRegistry>(cymcp::Policy::allow_all());
    const auto gateway = desktop::make_agent_tools(registry, options, resources);
    require(gateway.resources == resources, "Gateway replaced the application's resources");
    require(gateway.tools->size() == (code_mode ? 6 : 5), "Unexpected gateway bootstrap size");
    require(gateway.tools->describe().dump().find("example.invalid") == std::string::npos, "Documentation leaked into bootstrap");
    require(gateway.tools->describe().dump().find("logs.once") == std::string::npos, "Business schema leaked into bootstrap");
    cymcp::CallContext alice;
    alice.principal = "alice"; alice.request_id = "integration"; alice.transport_scope = "test";
    const auto invoke = [&](const std::string& tool, const Json& args) { return gateway.tools->invoke(tool, args, alice); };
    auto groups = invoke("cy_tools_search", {{"view", "categories"}});
    require(groups.at("total_categories") == 4 && groups.at("total_functions") == 4, "Incorrect category totals");
    require(groups.at("categories").size() == 2 && groups.contains("nextCursor"), "Category pagination failed");
    auto next = invoke("cy_tools_search", {{"view", "categories"}, {"cursor", groups.at("nextCursor")}});
    require(next.at("categories").size() == 2, "Category continuation failed");
    const auto search = invoke("cy_tools_search", {{"category", "logs"}, {"query", "surrounding"}});
    require(search.at("tools").size() == 1 && search.at("tools").at(0).at("name") == "logs.once", "Description/category search failed");
    require(!search.at("tools").at(0).contains("inputSchema"), "Search returned full schemas");
    require(invoke("cy_tools_describe", {{"name", "reports.second"}}).contains("inputSchema"), "Schema not available on demand");
    rejected([&] { invoke("cy_tools_call", {{"name", "private.denied"}}); });
    rejected([&] { invoke("cy_tools_call", {{"name", "reports.second"}, {"arguments", {{"id", "bad"}}}}); });
    rejected([&] { invoke("cy_tools_call", {{"name", "logs.once"}, {"grep", {{"text", "needle"}, {"limit", 0}}}}); });
    require(calls == 0, "Invalid grep executed the operation");

    auto page = invoke("cy_tools_call", {{"name", "logs.once"}, {"grep", {
        {"text", "needle"}, {"ignore_case", true}, {"limit", 1}, {"context_lines", 1}}}});
    require(calls == 1 && page.at("matches").size() == 1 && page.at("matches").at(0).at("line") == 2,
        "Native result grep failed");
    require(page.at("matches").at(0).at("before").size() == 1 &&
        page.at("matches").at(0).at("after").size() == 1, "Grep lost context");
    const auto uri = page.at("resource").at("uri").get<std::string>();
    const auto query = Json{{"uri", uri}, {"text", "needle"}, {"ignore_case", true},
        {"limit", 1}, {"context_lines", 1}, {"cursor", page.at("nextCursor")}};
    rejected([&] { auto changed = query; changed["text"] = "middle"; invoke("cy_resources_grep", changed); });
    const auto second = invoke("cy_resources_grep", query);
    require(second.at("matches").at(0).at("line") == 4 && calls == 1, "Grep replayed the operation");
    cymcp::CallContext bob;
    bob.principal = "bob";
    rejected([&] { gateway.tools->invoke("cy_resources_read", {{"uri", uri}}, bob); });
    rejected([&] { gateway.tools->invoke("cy_resources_grep", {{"uri", uri}, {"text", "needle"}}, bob); });
    const auto listed = resources->list().dump();
    require(listed.find(uri) == std::string::npos, "Private retained result was publicly listed");

    // Removing a file after configuration cannot affect metadata discovery: no document
    // contents have been opened yet. The first actual read freezes the restored snapshot.
    fs::remove(doc);
    auto docs = invoke("cy_tools_search", {{"view", "documentation"}, {"kind", "ai"}});
    require(docs.at("total_documents") == 1 && docs.at("documentation").at(0).at("readable") == true,
        "Readable AI guide was not discoverable");
    rejected([&] { invoke("cy_resources_read", {{"uri", "cyvideolab://test/guide"}}); });
    save(doc, original);
    const auto read = invoke("cy_resources_read", {{"uri", "cyvideolab://test/guide"}});
    require(read.at("contents").at(0).at("text") == original, "Lazy document read failed");
    save(doc, "modified");
    require(invoke("cy_resources_read", {{"uri", "cyvideolab://test/guide"}}) == read, "Documentation snapshot changed");
    auto all_docs = invoke("cy_tools_search", {{"view", "documentation"}});
    std::size_t count = all_docs.at("documentation").size();
    while (all_docs.contains("nextCursor")) {
        all_docs = invoke("cy_tools_search", {{"view", "documentation"}, {"cursor", all_docs.at("nextCursor")}});
        count += all_docs.at("documentation").size();
    }
    require(count == 5, "Documentation formats or pagination lost entries");
    auto manual = invoke("cy_tools_search", {{"view", "documentation"}, {"query", "cydoc"}});
    require(manual.at("documentation").at(0).at("readable") == false, "Index implicitly exposed a web document");
    cymcp::CallContext cancelled = alice;
    cancelled.cancellation = alice.cancellation.child();
    cancelled.cancellation.cancel();
    rejected([&] { gateway.tools->invoke("cy_tools_call", {{"name", "logs.once"}}, cancelled); });
    require(calls == 1, "Cancelled operation executed");

    if (code_mode) {
        const auto result = invoke("cy_tools_execute", {{"code",
            "const a = await tools.call('media.first', {}); "
            "const b = await tools.call('reports.second', {id:a.id}); return b.value;"}});
        require(result.at("result") == 6 && result.at("calls") == 2, "Embedded API chain failed");
        require(invoke("cy_tools_execute", {{"code", "return typeof process + '/' + typeof require + '/' + typeof fetch;"}})
            .at("result") == "undefined/undefined/undefined", "Host runtime exposed to JavaScript");
        rejected([&] { invoke("cy_tools_execute", {{"code", "return await tools.call('private.denied', {});"}}); });
        rejected([&] { invoke("cy_tools_execute", {{"code", "return await tools.call('reports.second', {id:'bad'});"}}); });
        rejected([&] { gateway.tools->invoke("cy_tools_execute", {{"code", "return await tools.call('logs.once', {});"}}, cancelled); });
        const auto filtered = invoke("cy_tools_execute", {{"code",
            "const p = await tools.call('logs.once', {}, {grep:{text:'needle',ignore_case:true,limit:1,context_lines:1}}); "
            "const q = resources.grep({uri:p.resource.uri,text:'needle',ignore_case:true,limit:1,context_lines:1,cursor:p.nextCursor}); "
            "return q.matches[0].line;"}});
        require(filtered.at("result") == 4 && filtered.at("calls") == 1 && calls == 2, "Code Mode grep replayed the operation");
    }
    desktop::AgentToolOptions disabled;
    auto plain = desktop::make_agent_tools(registry, disabled,
        std::make_shared<cymcp::ResourceRegistry>(cymcp::Policy::allow_all()));
    require(plain.tools->size() == 5, "The explicit plain gateway enabled Code Mode");
    require(plain.tools->describe().dump().find("documentation") == std::string::npos, "The explicit plain gateway enabled documentation");
    const auto bundled = output / "Documentation";
    fs::create_directories(bundled / "DocData" / "assets");
    save(bundled / "DocData" / "assets" / "agent-guide.md", original);
    save(bundled / "DocData" / "manifest.json", R"({"pages":[]})");
    const auto defaults_file = output / "defaults.json";
    save(defaults_file, "{}");
    const auto defaults = desktop::read_agent_options(bundled, defaults_file);
    require(defaults.code_mode == bool(CYVIDEOLAB_CODE_MODE), "Default Code Mode does not match the compiled module");
    require(defaults.gateway.documentation.size() == 3 && defaults.documents.size() == 2,
        "Default documentation discovery is not enabled");
    const auto default_gateway = desktop::make_agent_tools(registry, defaults,
        std::make_shared<cymcp::ResourceRegistry>(cymcp::Policy::allow_all()));
    require(default_gateway.tools->invoke("cy_tools_search", {{"view", "documentation"}}, alice).at("total_documents") == 3,
        "Default documentation cannot be discovered");
    const auto minimal_file = output / "minimal.json";
    save(minimal_file, R"({"code_mode":false,"documentation":{"enabled":false}})");
    const auto minimal = desktop::read_agent_options({}, minimal_file);
    require(!minimal.code_mode && minimal.gateway.documentation.empty() && minimal.documents.empty(),
        "Explicitly disabling the optional features failed");
#if !CYVIDEOLAB_CODE_MODE
    disabled.code_mode = true;
    rejected([&] { desktop::make_agent_tools(registry, disabled, resources); });
#endif
}
} // namespace

int main(int argc, char** argv) try {
    desktop::InsightSession insight;
    require(argc == 2, "Expected an isolated fixture directory");
    const auto output = fs::u8path(argv[1]);
    fs::create_directories(output / "plain");
    exercise(output / "plain", false);
#if CYVIDEOLAB_CODE_MODE
    fs::create_directories(output / "code");
    exercise(output / "code", true);
#endif
    std::cout << "Agent gateway integration passed\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n'; return 1;
}
