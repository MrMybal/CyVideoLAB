#include "model_hub.hpp"

#include <algorithm>
#include <chrono>
#include <mutex>

namespace desktop {
namespace {

namespace fs = std::filesystem;
namespace lab = cyvideolab;
using cymodelhub::Availability;
using namespace std::chrono_literals;

void check_stop(std::stop_token stop) {
    if (stop.stop_requested()) throw lab::Error(lab::ErrorCode::cancelled, "Model operation cancelled");
}

std::string weight_filename(std::string_view url) {
    url = url.substr(0, url.find_first_of("?#"));
    return std::string(url.substr(url.rfind('/') + 1));
}

std::string weight_digest(std::string hash) {
    std::ranges::transform(hash, hash.begin(), [](char ch) {
        return ch >= 'A' && ch <= 'F' ? static_cast<char>(ch + ('a' - 'A')) : ch;
    });
    return hash;
}

fs::path weight_path(const cymodelhub::Resolution& resolution) {
    return resolution.entry.empty() ? resolution.path : resolution.entry;
}

void wait_for_model(cymodelhub::Client& hub, const cymodelhub::Installation& task,
    std::stop_token stop) {
    try {
        (void)hub.wait(task, 24h, [&](const auto&) { check_stop(stop); });
    } catch (...) {
        if (stop.stop_requested() && !task.ticket.empty()) {
            try { (void)hub.leave(task); } catch (const cymodelhub::Error&) {}
        }
        throw;
    }
}

struct HubLookup {
    explicit HubLookup(cymodelhub::Options options) : client(std::move(options)) {}
    cymodelhub::Client client;
    std::mutex mutex;
    bool unavailable{};
};

} // namespace

cymodelhub::Resolution check_model_weight(cymodelhub::Client& hub, const lab::ModelSpec& model) {
    // The pinned content hash also finds verified copies with a different filename.
    cymodelhub::Requirement need;
    const auto digest = weight_digest(model.sha256);
    need.sha256 = digest;
    need.integrity = "hashes";
    auto found = hub.check(need);
    if (found.status == Availability::absent) {
        // A scanned file may still need verification before its hash is in the catalogue.
        need.file = weight_filename(model.download_url);
        if (!need.file.empty()) {
            need.sha256.clear();
            need.files.push_back({need.file, model.byte_size, digest, "weights"});
            found = hub.check(need);
        }
    }
    if (!found.ready()) return found;
    const auto path = weight_path(found);
    std::error_code error;
    if (!path.is_absolute() || !fs::is_regular_file(path, error) ||
        fs::file_size(path, error) != model.byte_size || error) {
        found.status = Availability::incompatible;
        found.status_name = "incompatible";
        found.reasons.emplace_back("The shared entry is not a weight file of the expected size.");
    } else if (found.model && found.model->complete) {
        // A matching hash somewhere in a package does not identify its entry point.
        const auto package = found.model->raw.value("package", cymodelhub::Json::object());
        const auto entry = package.value("entry", std::string{});
        const auto files = package.value("files", cymodelhub::Json::array());
        if (!std::ranges::any_of(files, [&](const auto& file) {
            return file.value("path", std::string{}) == entry && file.value("sha256", std::string{}) == digest;
        })) {
            found.status = Availability::incompatible;
            found.status_name = "incompatible";
            found.reasons.emplace_back("The package entry does not identify the expected weights.");
        }
    }
    return found;
}

HubCatalog read_model_hub(const fs::path& legacy_cache, std::span<const lab::ModelSpec> models,
    std::string search, std::stop_token stop, cymodelhub::Options options) {
    HubCatalog catalog;
    for (const auto& model : models) {
        check_stop(stop);
        std::error_code error;
        const auto path = legacy_cache / model.id / model.version / (weight_digest(model.sha256) + ".weights");
        const auto bytes = fs::file_size(path, error);
        catalog.weights.push_back({model.id, model.version, model.sha256, {}, !error && bytes == model.byte_size});
    }
    try {
        cymodelhub::Client hub(std::move(options));
        cymodelhub::Query query;
        query.text = std::move(search);
        check_stop(stop);
        catalog.models = hub.list(query, &catalog.total);
        for (std::size_t i = 0; i < models.size(); ++i) {
            check_stop(stop);
            catalog.weights[i].resolution = check_model_weight(hub, models[i]);
        }
    } catch (const cymodelhub::Error& error) {
        catalog.error_code = error.code;
        catalog.error = error.what();
    }
    return catalog;
}

void install_model_weight(cymodelhub::Client& hub, const lab::ModelSpec& model, std::stop_token stop) {
    check_stop(stop);
    auto found = check_model_weight(hub, model);
    check_stop(stop);
    if ((found.ready() || found.status == Availability::unverified) && found.model) {
        wait_for_model(hub, hub.verify(found.model->id), stop);
    } else if (found.status == Availability::installing && !found.job.empty()) {
        // The in-flight job can belong to a complete package with a different artifact identity.
        cymodelhub::Installation task;
        task.job = found.job;
        wait_for_model(hub, task, stop);
    } else if (found.status == Availability::absent || found.status == Availability::incomplete) {
        cymodelhub::InstallRequest request;
        request.url = model.download_url;
        request.sha256 = model.sha256;
        request.filename = weight_filename(model.download_url);
        wait_for_model(hub, hub.install(std::move(request)), stop);
    }
    check_stop(stop);
    found = check_model_weight(hub, model);
    if (!found.ready()) {
        throw cymodelhub::Error("ModelNotReady", model.id + ": " + found.status_name +
            (found.reasons.empty() ? "" : " — " + found.reasons.front()));
    }
}

lab::ModelCache model_cache_with_hub(fs::path legacy_cache, cymodelhub::Options options) {
    return lab::ModelCache(std::move(legacy_cache),
        [hub = std::make_shared<HubLookup>(std::move(options))](const lab::ModelSpec& model, std::stop_token stop)
            -> std::optional<fs::path> {
            check_stop(stop);
            std::lock_guard lock(hub->mutex);
            if (hub->unavailable) return {};
            try {
                auto found = check_model_weight(hub->client, model);
                if (found.status == Availability::unverified && found.model) {
                    check_stop(stop);
                    wait_for_model(hub->client, hub->client.verify(found.model->id), stop);
                    found = check_model_weight(hub->client, model);
                }
                check_stop(stop);
                if (found.ready()) return weight_path(found);
            } catch (const cymodelhub::Error& error) {
                hub->unavailable = error.code == "ServiceUnavailable" || error.code == "UnknownOperation";
            }
            return {};
        });
}

} // namespace desktop
