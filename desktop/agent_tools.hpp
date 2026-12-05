#pragma once

#include <cymcp/resources.hpp>

namespace desktop {

struct AgentToolOptions {
    bool code_mode = false;
    cymcp::ToolGatewayOptions gateway;
    std::vector<cymcp::Resource> documents;
};

struct AgentTools {
    std::shared_ptr<const cymcp::Registry> tools;
    std::shared_ptr<cymcp::ResourceRegistry> resources;
};

std::filesystem::path agent_documentation_directory(const std::filesystem::path& bin);
// Host configuration only. No configuration or document path is accepted from a tool call.
// An empty config path uses CYVIDEOLAB_AI_CONFIG or the application's defaults:
// embedded Code Mode when compiled, plus metadata-only documentation discovery.
AgentToolOptions read_agent_options(const std::filesystem::path& documentation,
    const std::filesystem::path& config = {});
AgentTools make_agent_tools(std::shared_ptr<const cymcp::Registry>, const AgentToolOptions&,
    std::shared_ptr<cymcp::ResourceRegistry>);

} // namespace desktop
