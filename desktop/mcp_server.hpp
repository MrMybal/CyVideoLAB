#pragma once

#include <filesystem>
#include <span>
#include <string>
#include <string_view>

namespace desktop {

int run_mcp(int argc, char** argv, const std::filesystem::path& default_cache,
    const std::filesystem::path& documentation);
std::string mcp_configuration(const std::filesystem::path& executable, const std::filesystem::path& media_root,
    const std::filesystem::path& model_cache, std::span<const std::filesystem::path> plugins);

} // namespace desktop
