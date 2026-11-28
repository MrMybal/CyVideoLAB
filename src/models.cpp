#include "model_manifest.hpp"

#include <picosha2.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <fstream>
#include <limits>
#include <string_view>

namespace cyvideolab {
namespace {

void check_stop(std::stop_token stop) {
    if (stop.stop_requested()) {
        throw Error(ErrorCode::cancelled, "Model or hash operation cancelled");
    }
}

bool safe_component(std::string_view value) {
    const auto alphanumeric = [](char ch) {
        return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9');
    };
    if (value.empty() || value.size() > 64 || !alphanumeric(value.front()) || value.back() == '.' ||
        !std::ranges::all_of(value, [&](char ch) { return alphanumeric(ch) || ch == '.' || ch == '-' || ch == '_'; })) {
        return false;
    }
    std::string stem(value.substr(0, value.find('.')));
    for (char& ch : stem) {
        if (ch >= 'a' && ch <= 'z') {
            ch = static_cast<char>(ch - ('a' - 'A'));
        }
    }
    return stem != "CON" && stem != "PRN" && stem != "AUX" && stem != "NUL" &&
        !(stem.size() == 4 && (stem.starts_with("COM") || stem.starts_with("LPT"))
          && stem.back() >= '0' && stem.back() <= '9');
}

bool https_url(std::string_view value) {
    return value.starts_with("https://") && value.size() > 8 &&
        std::ranges::none_of(value, [](unsigned char ch) { return ch <= ' ' || ch == 127; });
}

std::string normalized_digest(std::string digest) {
    if (digest.size() != 64) {
        throw Error(ErrorCode::invalid_input, "Expected a 64-character SHA-256 digest");
    }
    for (auto& ch : digest) {
        if (ch >= 'A' && ch <= 'F') {
            ch = static_cast<char>(ch + ('a' - 'A'));
        }
        if (!(ch >= '0' && ch <= '9') && !(ch >= 'a' && ch <= 'f')) {
            throw Error(ErrorCode::invalid_input, "Invalid SHA-256 digest");
        }
    }
    return digest;
}

std::filesystem::path target_path(const std::filesystem::path& root, const ModelSpec& model,
                                  const std::string& digest) {
    return root / model.id / model.version / (digest + ".weights");
}

bool matches(const std::filesystem::path& file, std::uint64_t size, const std::string& digest,
             std::stop_token stop) {
    std::error_code error;
    const auto current_size = std::filesystem::file_size(file, error);
    if (error == std::errc::no_such_file_or_directory) {
        return false;
    }
    if (error) {
        throw Error(ErrorCode::io, "Reading cached model size failed: " + error.message());
    }
    return current_size == size && sha256_file(file, stop) == digest;
}

std::filesystem::path make_staging_directory(const std::filesystem::path& parent) {
    static std::atomic<std::uint64_t> sequence{};
    for (int attempt = 0; attempt < 16; ++attempt) {
        const auto clock = std::chrono::steady_clock::now().time_since_epoch().count();
        const auto name = ".download-" + std::to_string(clock) + '-' + std::to_string(sequence++);
        const auto path = parent / name;
        std::error_code error;
        if (std::filesystem::create_directory(path, error)) {
            return path;
        }
        if (error && error != std::errc::file_exists) {
            throw Error(ErrorCode::io, "Creating model staging directory failed: " + error.message());
        }
    }
    throw Error(ErrorCode::io, "Could not reserve a model staging directory");
}

struct StagedFile {
    std::filesystem::path directory;
    std::filesystem::path file;

    ~StagedFile() {
        std::error_code error;
        std::filesystem::remove(file, error);
        std::filesystem::remove(directory, error);
    }
};

} // namespace

std::string detail::validate_model_spec(const ModelSpec& model) {
    if (!safe_component(model.id) || !safe_component(model.version) || model.byte_size == 0 ||
        !https_url(model.download_url) || model.license_spdx.empty() ||
        !https_url(model.source_url) || !https_url(model.license_url)) {
        throw Error(ErrorCode::invalid_input, "Incomplete model manifest or invalid cache identifier");
    }
    return normalized_digest(model.sha256);
}

std::string sha256_file(const std::filesystem::path& file, std::stop_token stop) {
    check_stop(stop);
    std::ifstream input(file, std::ios::binary);
    if (!input) {
        throw Error(ErrorCode::io, "Cannot open file to compute SHA-256");
    }
    picosha2::hash256_one_by_one hash;
    std::array<char, 64 * 1024> bytes{};
    while (input) {
        check_stop(stop);
        input.read(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        hash.process(bytes.data(), bytes.data() + input.gcount());
    }
    if (input.bad() || !input.eof()) {
        throw Error(ErrorCode::io, "Reading file for SHA-256 failed");
    }
    check_stop(stop);
    hash.finish();
    return picosha2::get_hash_hex_string(hash);
}

ModelCache::ModelCache(std::filesystem::path directory) : ModelCache(std::move(directory), {}) {}

ModelCache::ModelCache(std::filesystem::path directory, ModelPathResolver shared_model)
    : directory_(std::move(directory)), shared_model_(std::move(shared_model)) {
    if (directory_.empty()) {
        throw Error(ErrorCode::invalid_input, "Model cache directory cannot be empty");
    }
    std::error_code error;
    directory_ = std::filesystem::absolute(directory_, error);
    if (error) {
        throw Error(ErrorCode::io, "Resolving model cache directory failed: " + error.message());
    }
}

std::optional<std::filesystem::path> ModelCache::find(const ModelSpec& model, std::stop_token stop) const {
    check_stop(stop);
    const auto digest = detail::validate_model_spec(model);
    if (shared_model_) {
        if (const auto shared = shared_model_(model, stop); shared && matches(*shared, model.byte_size, digest, stop))
            return shared;
    }
    const auto target = target_path(directory_, model, digest);
    return matches(target, model.byte_size, digest, stop) ? std::optional(target) : std::nullopt;
}

namespace {
std::optional<std::vector<std::uint8_t>> read_weights(const std::filesystem::path& target,
    const ModelSpec& model, const std::string& digest, std::stop_token stop) {
    check_stop(stop);
    std::ifstream input(target, std::ios::binary);
    if (!input) {
        std::error_code error;
        if (!std::filesystem::exists(target, error) && !error) {
            return std::nullopt;
        }
        throw Error(ErrorCode::io, "Cannot open cached model weights");
    }
    if (model.byte_size > std::numeric_limits<std::size_t>::max()) {
        throw Error(ErrorCode::invalid_input, "Model is too large for this platform");
    }
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(model.byte_size));
    picosha2::hash256_one_by_one hash;
    std::size_t offset = 0;
    while (offset < bytes.size()) {
        check_stop(stop);
        const auto count = std::min<std::size_t>(bytes.size() - offset, 1024 * 1024);
        input.read(reinterpret_cast<char*>(bytes.data() + offset), static_cast<std::streamsize>(count));
        const auto read = static_cast<std::size_t>(input.gcount());
        hash.process(bytes.begin() + static_cast<std::ptrdiff_t>(offset),
            bytes.begin() + static_cast<std::ptrdiff_t>(offset + read));
        offset += read;
        if (read < count) {
            break;
        }
    }
    // A shorter or longer file, or other content, is not the declared model.
    if (offset != bytes.size() || input.peek() != std::char_traits<char>::eof()) {
        return std::nullopt;
    }
    check_stop(stop);
    hash.finish();
    if (picosha2::get_hash_hex_string(hash) != digest) {
        return std::nullopt;
    }
    return bytes;
}
} // namespace

std::optional<std::vector<std::uint8_t>> ModelCache::load(const ModelSpec& model, std::stop_token stop) const {
    check_stop(stop);
    const auto digest = detail::validate_model_spec(model);
    if (shared_model_) {
        if (const auto shared = shared_model_(model, stop)) {
            if (auto bytes = read_weights(*shared, model, digest, stop)) return bytes;
        }
    }
    return read_weights(target_path(directory_, model, digest), model, digest, stop);
}

std::filesystem::path ModelCache::download(const ModelSpec& model, const ModelDownload& transport,
                                           std::stop_token stop) const {
    check_stop(stop);
    const auto digest = detail::validate_model_spec(model);
    const auto target = target_path(directory_, model, digest);
    if (matches(target, model.byte_size, digest, stop)) {
        return target;
    }
    if (!transport) {
        throw Error(ErrorCode::invalid_input, "A model download transport is required");
    }
    std::error_code error;
    std::filesystem::create_directories(target.parent_path(), error);
    if (error) {
        throw Error(ErrorCode::io, "Creating model cache failed: " + error.message());
    }
    const auto directory = make_staging_directory(target.parent_path());
    StagedFile staged{directory, directory / "model.partial"};
    std::ofstream output(staged.file, std::ios::binary);
    if (!output) {
        throw Error(ErrorCode::io, "Opening staged model file failed");
    }
    picosha2::hash256_one_by_one hash;
    std::uint64_t written = 0;
    transport(model.download_url, [&](std::span<const std::uint8_t> bytes) {
        check_stop(stop);
        if (bytes.size() > model.byte_size - written) {
            throw Error(ErrorCode::integrity, "Model download exceeds its declared size");
        }
        if (bytes.empty()) {
            return;
        }
        for (std::size_t offset = 0; offset < bytes.size();) {
            const auto count = std::min<std::size_t>(bytes.size() - offset, 64 * 1024);
            const auto chunk = bytes.subspan(offset, count);
            output.write(reinterpret_cast<const char*>(chunk.data()), static_cast<std::streamsize>(count));
            if (!output) {
                throw Error(ErrorCode::io, "Writing staged model failed");
            }
            hash.process(chunk.begin(), chunk.end());
            offset += count;
            written += count;
            check_stop(stop);
        }
    }, stop);
    output.close();
    if (!output) {
        throw Error(ErrorCode::io, "Closing staged model failed");
    }
    check_stop(stop);
    hash.finish();
    if (written != model.byte_size || picosha2::get_hash_hex_string(hash) != digest) {
        throw Error(ErrorCode::integrity, "Model size or SHA-256 verification failed");
    }
    std::filesystem::rename(staged.file, target, error);
    if (error && !matches(target, model.byte_size, digest, stop)) {
        throw Error(ErrorCode::io, "Publishing verified model failed: " + error.message());
    }
    return target;
}

} // namespace cyvideolab
