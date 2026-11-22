#pragma once

#include <cyvideolab/media.hpp>

namespace cyvideolab {

enum class ContainerKind { iso_base_media, matroska };

struct ContainerElement {
    std::string name;
    std::uint32_t depth{};
    std::uint64_t offset{};
    std::uint64_t payload_offset{};
    std::optional<std::uint64_t> payload_size;
    std::optional<std::string> text;
    bool text_truncated{};
};

struct ContainerOptions {
    std::size_t max_elements{10000};
    std::uint32_t max_depth{12};
    std::size_t max_text_bytes{65536};
};

struct ContainerStructure {
    ContainerKind kind{};
    std::vector<ContainerElement> elements;
    bool truncated{};
};

struct SoftwareTrace {
    std::string location;
    std::string value;
};

[[nodiscard]] ContainerStructure inspect_container(const std::filesystem::path& file,
    const ContainerOptions& options = {}, std::stop_token stop = {});
[[nodiscard]] std::vector<SoftwareTrace> software_traces(const MediaInfo& media,
    const ContainerStructure* structure = nullptr);

} // namespace cyvideolab
