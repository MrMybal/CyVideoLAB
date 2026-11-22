#pragma once

#include <cyvideolab/report.hpp>

#include <json.hpp>

namespace cyvideolab::validation {

using Json = nlohmann::json;

void protect_input(const std::filesystem::path& input, const std::filesystem::path& output);
void write_file(const std::filesystem::path& path, const std::string& data);
[[nodiscard]] Json evaluate_corpus(const std::filesystem::path& manifest,
    const std::filesystem::path& reports, const ModelCache* cache);

} // namespace cyvideolab::validation
