#pragma once

#include <cyvideolab/models.hpp>
#include <cymodelhub/client.hpp>

namespace desktop {

struct HubWeight {
    std::string id, version, sha256;
    std::optional<cymodelhub::Resolution> resolution;
    bool legacy{};
};

struct HubCatalog {
    std::vector<cymodelhub::Model> models;
    std::vector<HubWeight> weights;
    std::size_t total{};
    std::string error_code, error;
};

HubCatalog read_model_hub(const std::filesystem::path& legacy_cache, std::span<const cyvideolab::ModelSpec> models,
    std::string search, std::stop_token stop, cymodelhub::Options options = {});
cymodelhub::Resolution check_model_weight(cymodelhub::Client& hub, const cyvideolab::ModelSpec& model);
void install_model_weight(cymodelhub::Client& hub, const cyvideolab::ModelSpec& model, std::stop_token stop);
cyvideolab::ModelCache model_cache_with_hub(std::filesystem::path legacy_cache, cymodelhub::Options options = {});

} // namespace desktop
