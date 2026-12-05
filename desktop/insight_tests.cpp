#include "agent_tools.hpp"
#include <cymcp/insight.hpp>
#if CYMCP_INSIGHT_ENABLED
#include <CyInsightLib/Trace.hpp>
#endif
#include <iostream>
#include <set>

namespace {
void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
#if CYMCP_INSIGHT_ENABLED
struct Visitor : cyi::TraceVisitor {
    std::set<std::string> sites;
    void Site(const cyi::SiteInfo& site) override {
        require(site.name.find("PRIVATE_SENTINEL") == std::string::npos, "Private data in trace label");
        require(site.name.find("private.operation") == std::string::npos, "Dynamic tool name in trace label");
        sites.insert(site.name);
    }
    void Event(const cyi::TraceEvent& event) override {
        require(event.payload.empty(), "Application payload in trace");
        require(event.text.find("PRIVATE_SENTINEL") == std::string::npos, "Private data in trace text");
    }
};
#endif
}

int main(int argc, char** argv) try {
    require(argc == 2, "Expected a capture path");
#if CYMCP_INSIGHT_ENABLED
    cyi::Session session;
    cyi::Config config;
    config.file = argv[1];
    config.background_thread = false;
    std::string error;
    require(session.Start(config, error), "Cannot start the application trace session");
    {
        CYMCP_INSIGHT_SCOPE("CyVideoLab/TraceTest");
        auto registry = std::make_shared<cymcp::Registry>(cymcp::Policy::allow_all());
        registry->add({"private.operation", "PRIVATE_SENTINEL description", {{"type", "object"}}, {{"type", "object"}}, true,
            [](const auto& args, const auto&) { return args; }, {}});
        desktop::AgentToolOptions options;
        options.gateway.documentation.push_back({"private", "PRIVATE_SENTINEL title", "https://example.invalid/PRIVATE_SENTINEL"});
        options.code_mode = bool(CYVIDEOLAB_CODE_MODE);
        auto resources = std::make_shared<cymcp::ResourceRegistry>(cymcp::Policy::allow_all());
        const auto gateway = desktop::make_agent_tools(registry, options, resources);
        gateway.tools->invoke("cy_tools_search", {{"view", "documentation"}, {"query", "PRIVATE_SENTINEL"}});
        gateway.tools->invoke("cy_tools_call", {{"name", "private.operation"}, {"arguments", {{"secret", "PRIVATE_SENTINEL"}}}});
#if CYVIDEOLAB_CODE_MODE
        gateway.tools->invoke("cy_tools_execute", {{"code",
            "return await tools.call('private.operation', {script:'PRIVATE_SENTINEL'});"}});
#endif
    }
    session.Stop();
    Visitor visitor;
    cyi::TraceSummary summary;
    require(cyi::ReadTrace(argv[1], visitor, summary, error, false), "Cannot read the captured trace");
    require(summary.complete && !summary.dropped && !summary.oversized && !summary.scope_errors, "Incomplete or invalid trace");
    require(visitor.sites.contains("CyVideoLab/AgentGateway") && visitor.sites.contains("CyMCP.Core/Registry::invoke"),
        "Application and SDK did not share the trace session");
    std::cout << summary.events << " trace events; static labels and private payload checks passed\n";
#else
    int evaluations = 0;
    CYMCP_INSIGHT_SCOPE((++evaluations, "disabled"));
    require(evaluations == 0, "Disabled instrumentation evaluated its arguments");
    require(!std::filesystem::exists(argv[1]), "Disabled instrumentation created a capture");
    std::cout << "Disabled instrumentation has no runtime or side effects\n";
#endif
    return 0;
} catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
