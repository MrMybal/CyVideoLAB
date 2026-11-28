#pragma once

#include <cyvideolab/media.hpp>

namespace cyvideolab {

struct ModelSpec {
    std::string id;
    std::string version;
    std::string download_url;
    std::string sha256;
    std::uint64_t byte_size{};
    std::string license_spdx;
    std::string license_url;
    std::string source_url;
};

using DownloadSink = std::function<void(std::span<const std::uint8_t>)>;
// A synchronous HTTPS transport supplied by the application. It must honor cancellation.
using ModelDownload = std::function<void(const std::string&, const DownloadSink&, std::stop_token)>;
// An optional read-only source of weights managed by the host application.
using ModelPathResolver = std::function<std::optional<std::filesystem::path>(const ModelSpec&, std::stop_token)>;

#if CYVIDEOLAB_HAS_HTTPS
struct HttpsOptions {
    std::filesystem::path ca_bundle;
};

[[nodiscard]] ModelDownload https_transport(const HttpsOptions& options = {});
#endif

class ModelCache {
public:
    explicit ModelCache(std::filesystem::path directory);
    ModelCache(std::filesystem::path directory, ModelPathResolver shared_model);
    // Checks the shared path first, then the private cache. Prefer load() before parsing weights: another
    // process could replace the file between this check and a later read.
    [[nodiscard]] std::optional<std::filesystem::path> find(
        const ModelSpec& model, std::stop_token stop = {}) const;
    // Reads the cached weights once and checks the size and SHA-256 of that buffer, so the bytes a
    // caller parses are exactly the verified bytes. Empty when the model is absent or does not match.
    [[nodiscard]] std::optional<std::vector<std::uint8_t>> load(
        const ModelSpec& model, std::stop_token stop = {}) const;
    [[nodiscard]] std::filesystem::path download(const ModelSpec& model,
        const ModelDownload& transport, std::stop_token stop = {}) const;

private:
    std::filesystem::path directory_;
    ModelPathResolver shared_model_;
};

enum class AnalysisTool { face_tracking, face_swap, lip_sync, object_removal,
                          shadow_consistency, reflection_consistency, double_compression };

enum class AnalysisStatus { completed, insufficient_data, unavailable, failed };

struct AnalysisRequest {
    AnalysisTool tool{};
    std::filesystem::path file;
    std::optional<int> video_stream_index;
    std::optional<int> audio_stream_index;
    std::optional<double> start_seconds;
    std::optional<double> end_seconds;
};

struct AnalysisObservation {
    double start_seconds{};
    double end_seconds{};
    std::string metric;
    double value{};
    std::string unit;
    std::optional<std::uint64_t> track_id;
};

struct AnalysisResult {
    AnalysisStatus status{AnalysisStatus::unavailable};
    std::string analyzer;
    std::string analyzer_version;
    std::string detail;
    std::vector<AnalysisObservation> observations;
};

class AnalysisBackend {
public:
    virtual ~AnalysisBackend() = default;
    [[nodiscard]] virtual bool supports(AnalysisTool tool) const noexcept = 0;
    [[nodiscard]] virtual AnalysisResult analyze(
        const AnalysisRequest& request, std::stop_token stop = {}) const = 0;
};

} // namespace cyvideolab
