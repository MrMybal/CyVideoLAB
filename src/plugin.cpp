#include <cyvideolab/plugin.hpp>
#include <cyvideolab/plugin_abi.h>

#include "model_manifest.hpp"
#include <json.hpp>
#include <picosha2.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <limits>
#include <set>
#include <utility>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(__unix__) || defined(__APPLE__)
#include <dlfcn.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#endif

namespace cyvideolab {
namespace {

using Json = nlohmann::json;
constexpr std::uint32_t max_manifest_size = 256 * 1024;
constexpr std::uint32_t max_result_size = 16 * 1024 * 1024;

void check_stop(std::stop_token stop) {
    if (stop.stop_requested()) {
        throw Error(ErrorCode::cancelled, "Plugin operation cancelled");
    }
}

std::string utf8(const std::filesystem::path& path) {
    const auto bytes = path.u8string();
    return {bytes.begin(), bytes.end()};
}

class NativeModule {
public:
    explicit NativeModule([[maybe_unused]] const std::filesystem::path& file) {
#if defined(_WIN32)
        handle_ = LoadLibraryExW(file.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!handle_) {
            const auto code = GetLastError();
            throw Error(ErrorCode::io, "Could not load plugin DLL (Windows error " + std::to_string(code) + ")");
        }
#elif defined(__unix__) || defined(__APPLE__)
        handle_ = dlopen(file.c_str(), RTLD_NOW | RTLD_LOCAL);
        if (!handle_) {
            throw Error(ErrorCode::io, std::string("Could not load plugin: ") + dlerror());
        }
#else
        throw Error(ErrorCode::unsupported, "Native plugin loading is unavailable on this platform");
#endif
    }

    NativeModule(const NativeModule&) = delete;
    NativeModule& operator=(const NativeModule&) = delete;

    ~NativeModule() {
#if defined(_WIN32)
        FreeLibrary(handle_);
#elif defined(__unix__) || defined(__APPLE__)
        dlclose(handle_);
#endif
    }

#if defined(_WIN32)
    [[nodiscard]] HMODULE native() const noexcept { return handle_; }
#endif

    [[nodiscard]] CyVideoLabPluginEntryV1 entry() const noexcept {
#if defined(_WIN32)
        const auto symbol = GetProcAddress(handle_, CYVIDEOLAB_PLUGIN_ENTRY_V1);
#elif defined(__unix__) || defined(__APPLE__)
        const auto symbol = dlsym(handle_, CYVIDEOLAB_PLUGIN_ENTRY_V1);
#else
        return nullptr;
#endif
#if defined(_WIN32) || defined(__unix__) || defined(__APPLE__)
        return symbol ? std::bit_cast<CyVideoLabPluginEntryV1>(symbol) : nullptr;
#endif
    }

private:
#if defined(_WIN32)
    HMODULE handle_{};
#elif defined(__unix__) || defined(__APPLE__)
    void* handle_{};
#endif
};

// Keeps the plugin file open from hashing until its module is mapped, so the reported SHA-256
// describes the code that runs. Windows denies writes, renames and deletion while the handle is
// open, then checks that the mapped image is this file. POSIX checks that the path still names the
// hashed inode and that the inode was not modified meanwhile.
class PinnedFile {
public:
    explicit PinnedFile(const std::filesystem::path& file) : path_(file) {
#if defined(_WIN32)
        handle_ = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
            FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
        if (handle_ == INVALID_HANDLE_VALUE) {
            const auto code = GetLastError();
            throw Error(ErrorCode::io, code == ERROR_SHARING_VIOLATION
                ? std::string("Another process has the plugin file open for writing")
                : "Could not open the plugin file (Windows error " + std::to_string(code) + ")");
        }
#elif defined(__unix__) || defined(__APPLE__)
        descriptor_ = ::open(file.c_str(), O_RDONLY | O_CLOEXEC);
        if (descriptor_ < 0) {
            throw Error(ErrorCode::io, "Could not open the plugin file");
        }
        if (::fstat(descriptor_, &status_) != 0) {
            ::close(descriptor_);
            throw Error(ErrorCode::io, "Could not read the plugin file status");
        }
#endif
    }

    PinnedFile(const PinnedFile&) = delete;
    PinnedFile& operator=(const PinnedFile&) = delete;

    ~PinnedFile() {
#if defined(_WIN32)
        CloseHandle(handle_);
#elif defined(__unix__) || defined(__APPLE__)
        ::close(descriptor_);
#endif
    }

    [[nodiscard]] std::string sha256(std::stop_token stop) const {
        picosha2::hash256_one_by_one hash;
        std::array<unsigned char, 64 * 1024> bytes{};
        while (true) {
            check_stop(stop);
#if defined(_WIN32)
            DWORD read = 0;
            if (!ReadFile(handle_, bytes.data(), static_cast<DWORD>(bytes.size()), &read, nullptr)) {
                throw Error(ErrorCode::io, "Reading the plugin file failed");
            }
#elif defined(__unix__) || defined(__APPLE__)
            const auto read = ::read(descriptor_, bytes.data(), bytes.size());
            if (read < 0) {
                if (errno == EINTR) {
                    continue;
                }
                throw Error(ErrorCode::io, "Reading the plugin file failed");
            }
#else
            const std::size_t read = 0;
#endif
            if (read == 0) {
                break;
            }
            hash.process(bytes.begin(), bytes.begin() + static_cast<std::ptrdiff_t>(read));
        }
        hash.finish();
        return picosha2::get_hash_hex_string(hash);
    }

    // Throws unless the module the loader mapped is the hashed file, unchanged.
    void check_loaded([[maybe_unused]] const NativeModule& module) const {
#if defined(_WIN32)
        std::wstring name(32768, L'\0');
        const auto length = GetModuleFileNameW(module.native(), name.data(), static_cast<DWORD>(name.size()));
        if (length == 0 || length >= name.size()) {
            throw Error(ErrorCode::integrity, "Could not identify the loaded plugin module");
        }
        name.resize(length);
        const HANDLE loaded = CreateFileW(name.c_str(), FILE_READ_ATTRIBUTES,
            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (loaded == INVALID_HANDLE_VALUE) {
            throw Error(ErrorCode::integrity, "Could not identify the loaded plugin module");
        }
        BY_HANDLE_FILE_INFORMATION pinned{}, mapped{};
        const bool known = GetFileInformationByHandle(handle_, &pinned) && GetFileInformationByHandle(loaded, &mapped);
        CloseHandle(loaded);
        if (!known || pinned.dwVolumeSerialNumber != mapped.dwVolumeSerialNumber ||
            pinned.nFileIndexHigh != mapped.nFileIndexHigh || pinned.nFileIndexLow != mapped.nFileIndexLow) {
            throw Error(ErrorCode::integrity, "The loaded plugin module is not the verified file");
        }
#elif defined(__unix__) || defined(__APPLE__)
        struct stat named{}, current{};
        if (::stat(path_.c_str(), &named) != 0 || ::fstat(descriptor_, &current) != 0 ||
            named.st_dev != status_.st_dev || named.st_ino != status_.st_ino ||
            current.st_size != status_.st_size || current.st_mtime != status_.st_mtime ||
            current.st_ctime != status_.st_ctime) {
            throw Error(ErrorCode::integrity, "The plugin file changed while it was loading");
        }
#endif
    }

private:
    std::filesystem::path path_;
#if defined(_WIN32)
    HANDLE handle_{INVALID_HANDLE_VALUE};
#elif defined(__unix__) || defined(__APPLE__)
    int descriptor_{-1};
    struct stat status_{};
#endif
};

const Json& field(const Json& object, const char* key) {
    if (!object.is_object()) {
        throw std::runtime_error("Expected a plugin JSON object");
    }
    static const Json null;
    const auto it = object.find(key);
    return it == object.end() ? null : *it;
}

const Json& array_field(const Json& object, const char* key) {
    const auto& value = field(object, key);
    if (!value.is_null() && !value.is_array()) {
        throw std::runtime_error(std::string("Expected an array for ") + key);
    }
    return value;
}

std::string required_text(const Json& object, const char* key) {
    auto value = object.at(key).get<std::string>();
    if (value.empty() || value.find('\0') != std::string::npos) {
        throw std::runtime_error(std::string("Expected nonempty text for ") + key);
    }
    return value;
}

std::uint64_t unsigned_number(const Json& value) {
    if (!value.is_number_unsigned()) {
        if (!value.is_number_integer() || value.get<std::int64_t>() < 0) {
            throw std::runtime_error("Expected a nonnegative integer");
        }
    }
    return value.get<std::uint64_t>();
}

std::int64_t signed_number(const Json& value) {
    if (!value.is_number_integer() || (value.is_number_unsigned() &&
        value.get<std::uint64_t>() > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()))) {
        throw std::runtime_error("Expected an integer within the signed 64-bit range");
    }
    return value.get<std::int64_t>();
}

int int_number(const Json& value) {
    const auto number = signed_number(value);
    if (number < std::numeric_limits<int>::min() || number > std::numeric_limits<int>::max()) {
        throw std::runtime_error("Plugin integer is out of range");
    }
    return static_cast<int>(number);
}

double real_number(const Json& value) {
    if (!value.is_number() || !std::isfinite(value.get<double>())) {
        throw std::runtime_error("Expected a finite plugin measurement");
    }
    return value.get<double>();
}

template<class Read>
auto optional_field(const Json& object, const char* key, Read read) -> std::optional<decltype(read(object))> {
    const auto& value = field(object, key);
    return value.is_null() ? std::nullopt : std::optional(read(value));
}

bool valid_plugin_id(std::string_view id) {
    const auto alnum = [](char ch) { return (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9'); };
    if (id.size() > 128 || id.find('.') == std::string_view::npos) {
        return false;
    }
    for (;;) {
        const auto end = id.find('.');
        const auto part = id.substr(0, end);
        if (part.empty() || !alnum(part.front()) ||
            !std::ranges::all_of(part, [&](char ch) { return alnum(ch) || ch == '-' || ch == '_'; })) {
            return false;
        }
        if (end == std::string_view::npos) return true;
        id.remove_prefix(end + 1);
    }
}

PluginInfo read_manifest(const Json& manifest, std::string digest) {
    PluginInfo info;
    info.id = required_text(manifest, "id");
    if (!valid_plugin_id(info.id)) {
        throw std::runtime_error("Expected a lowercase namespaced plugin ID");
    }
    info.name = required_text(manifest, "name");
    info.version = required_text(manifest, "version");
    info.license_spdx = required_text(manifest, "license");
    info.source_url = required_text(manifest, "source");
    info.binary_sha256 = std::move(digest);
    info.abi_version = CYVIDEOLAB_PLUGIN_ABI_V1;
    std::set<std::pair<std::string, std::string>> seen_models;
    for (const auto& item : array_field(manifest, "models")) {
        ModelSpec model{required_text(item, "id"), required_text(item, "version"),
            required_text(item, "download_url"), required_text(item, "sha256"),
            unsigned_number(item.at("byte_size")), required_text(item, "license"),
            required_text(item, "license_url"), required_text(item, "source")};
        model.sha256 = detail::validate_model_spec(model);
        if (!seen_models.emplace(model.id, model.version).second) {
            throw std::runtime_error("A model ID and version are listed more than once");
        }
        info.models.push_back(std::move(model));
    }
    return info;
}

ReportMoment read_moment(const Json& value) {
    if (value.is_null()) return {};
    ReportMoment moment{optional_field(value, "frame", unsigned_number), optional_field(value, "seconds", real_number), {}};
    if (const auto& pts = field(value, "pts"); !pts.is_null()) {
        const auto& base = pts.at("time_base");
        const Rational time_base{int_number(base.at("numerator")), int_number(base.at("denominator"))};
        if (time_base.numerator <= 0 || time_base.denominator <= 0) {
            throw std::runtime_error("Expected a positive plugin time base");
        }
        moment.pts = Timestamp{signed_number(pts.at("ticks")), time_base};
        const auto seconds = moment.pts->seconds();
        if (moment.seconds && std::abs(*moment.seconds - seconds) > std::max(1e-9, std::abs(seconds) * 1e-12)) {
            throw std::runtime_error("Plugin PTS and seconds disagree");
        }
        moment.seconds = seconds;
    }
    return moment;
}

ReportMetric read_metric(const Json& value) {
    return {required_text(value, "name"),
        optional_field(value, "value", real_number).value_or(std::numeric_limits<double>::quiet_NaN()),
        value.value("unit", std::string{})};
}

std::vector<ReportMetric> read_metrics(const Json& value, const char* key) {
    std::vector<ReportMetric> result;
    for (const auto& metric : array_field(value, key)) result.push_back(read_metric(metric));
    return result;
}

ReportRegion read_region(const Json& value) {
    const ReportRegion region{real_number(value.at("x")), real_number(value.at("y")),
        real_number(value.at("width")), real_number(value.at("height")),
        int_number(value.at("raster_width")), int_number(value.at("raster_height")), unsigned_number(value.at("frame"))};
    if (region.width <= 0 || region.height <= 0 || region.raster_width <= 0 || region.raster_height <= 0) {
        throw std::runtime_error("Expected a positive plugin region and raster size");
    }
    return region;
}

ReportObservation read_observation(const Json& value) {
    ReportObservation observation;
    observation.kind = required_text(value, "kind");
    observation.alert = value.at("alert").get<bool>();
    observation.track_id = optional_field(value, "track_id", unsigned_number);
    observation.start = read_moment(field(value, "start"));
    observation.end = read_moment(field(value, "end"));
    if ((observation.start.seconds && observation.end.seconds && *observation.end.seconds < *observation.start.seconds) ||
        (observation.start.frame && observation.end.frame && *observation.end.frame < *observation.start.frame)) {
        throw std::runtime_error("Plugin observation end precedes its start");
    }
    observation.region = optional_field(value, "region", read_region);
    observation.metrics = read_metrics(value, "metrics");
    for (const auto& evidence : array_field(value, "evidence_frames")) {
        observation.evidence_frames.push_back({read_moment(evidence.at("position")), read_metric(evidence.at("metric"))});
    }
    return observation;
}

AnalysisStatus read_status(std::string_view status) {
    if (status == "completed") return AnalysisStatus::completed;
    if (status == "insufficient_data") return AnalysisStatus::insufficient_data;
    if (status == "unavailable") return AnalysisStatus::unavailable;
    if (status == "failed") return AnalysisStatus::failed;
    throw std::runtime_error("Unrecognized plugin analysis status");
}

std::optional<int> read_stream(const Json& value, const char* key, const MediaInfo& source, StreamKind kind) {
    const auto index = optional_field(value, key, int_number);
    if (index && std::ranges::none_of(source.streams, [&](const StreamInfo& stream) {
        return stream.index == *index && stream.kind == kind && !stream.attached_picture;
    })) {
        throw std::runtime_error(std::string("Unknown source stream for ") + key);
    }
    return index;
}

PluginReport make_report(const PluginInfo& info) {
    PluginReport report;
    report.plugin = info;
    report.method = info.id;
    report.method_version = info.version;
    return report;
}

PluginReport read_result(const Json& value, const PluginInfo& info, const MediaInfo& source) {
    auto report = make_report(info);
    report.status = read_status(required_text(value, "status"));
    report.method = value.value("method", report.method);
    report.method_version = value.value("method_version", report.method_version);
    report.detail = value.value("detail", std::string{});
    report.video_stream = read_stream(value, "video_stream", source, StreamKind::video);
    report.audio_stream = read_stream(value, "audio_stream", source, StreamKind::audio);
    for (const auto& item : array_field(value, "limitations")) {
        report.limitations.push_back(item.get<std::string>());
    }
    report.settings = read_metrics(value, "settings");
    report.summary = read_metrics(value, "summary");
    for (const auto& item : array_field(value, "observations")) {
        report.observations.push_back(read_observation(item));
    }
    return report;
}

struct PluginCall {
    std::stop_token stop;
    std::string json;
    bool rejected{};
};

std::int32_t CYVIDEOLAB_PLUGIN_CALL stop_requested(void* context) noexcept {
    return static_cast<PluginCall*>(context)->stop.stop_requested() ? 1 : 0;
}

std::int32_t CYVIDEOLAB_PLUGIN_CALL publish_result(void* context, const char* json, std::uint32_t size) noexcept {
    auto& call = *static_cast<PluginCall*>(context);
    if (!call.rejected && call.json.empty() && !call.stop.stop_requested() && json && size > 0 && size <= max_result_size) {
        try {
            call.json.assign(json, size);
            return 0;
        } catch (...) {
            // An exception must not cross the C ABI.
        }
    }
    call.rejected = true;
    return 1;
}

} // namespace

struct AnalysisPlugin::Impl {
    explicit Impl(const std::filesystem::path& path) : module(path) {}
    NativeModule module;
    PluginInfo info;
    decltype(CyVideoLabPluginV1::analyze) analyze{};
};

AnalysisPlugin::AnalysisPlugin(std::shared_ptr<const Impl> impl) : impl_(std::move(impl)) {}

AnalysisPlugin AnalysisPlugin::load(const std::filesystem::path& file, std::stop_token stop) {
    check_stop(stop);
    std::error_code error;
    const auto path = std::filesystem::canonical(file, error);
    if (error || !std::filesystem::is_regular_file(path, error)) {
        throw Error(ErrorCode::io, "Expected an existing native plugin file");
    }
    // The file stays pinned until this function returns, after the module is mapped and checked.
    const PinnedFile pinned(path);
    const auto digest = pinned.sha256(stop);
    auto impl = std::make_shared<Impl>(path);
    pinned.check_loaded(impl->module);
    const auto entry = impl->module.entry();
    if (!entry) {
        throw Error(ErrorCode::unsupported, "Plugin is missing the " CYVIDEOLAB_PLUGIN_ENTRY_V1 " export");
    }
    const auto* api = entry();
    if (!api || api->struct_size < sizeof(CyVideoLabPluginV1) || api->abi_version != CYVIDEOLAB_PLUGIN_ABI_V1) {
        throw Error(ErrorCode::unsupported, "Incompatible CyVideoLab plugin ABI");
    }
    if (!api->manifest_json_utf8 || !api->manifest_size || api->manifest_size > max_manifest_size || !api->analyze) {
        throw Error(ErrorCode::invalid_input, "Incomplete CyVideoLab plugin descriptor");
    }
    try {
        impl->info = read_manifest(Json::parse(api->manifest_json_utf8, api->manifest_json_utf8 + api->manifest_size), digest);
    } catch (const std::exception& failure) {
        throw Error(ErrorCode::invalid_input, std::string("Invalid plugin manifest: ") + failure.what());
    }
    check_stop(stop);
    impl->analyze = api->analyze;
    return AnalysisPlugin(std::move(impl));
}

const PluginInfo& AnalysisPlugin::info() const noexcept {
    return impl_->info;
}

std::vector<std::filesystem::path> AnalysisPlugin::download_models(const ModelCache& cache,
    const ModelDownload& transport, std::stop_token stop) const {
    check_stop(stop);
    std::vector<std::filesystem::path> paths;
    paths.reserve(info().models.size());
    for (const auto& model : info().models) paths.push_back(cache.download(model, transport, stop));
    return paths;
}

PluginReport AnalysisPlugin::analyze(const std::filesystem::path& file, const ForensicReport& source,
    const ModelCache* cache, std::stop_token stop) const {
    check_stop(stop);
    auto result = make_report(info());
    try {
        const auto& models = info().models;
        std::vector<std::string> paths;
        paths.reserve(models.size());
        for (const auto& model : models) {
            const auto path = cache ? cache->find(model, stop) : std::nullopt;
            if (!path) {
                result.detail = "Required verified model is unavailable: " + model.id + " " + model.version;
                return result;
            }
            paths.push_back(utf8(*path));
        }
        std::vector<CyVideoLabPluginModelV1> bindings;
        bindings.reserve(models.size());
        for (std::size_t i = 0; i < models.size(); ++i) {
            bindings.push_back({models[i].id.c_str(), models[i].version.c_str(), paths[i].c_str()});
        }
        const auto video_path = utf8(std::filesystem::absolute(file));
        const auto unknown = std::numeric_limits<double>::quiet_NaN();
        PluginCall call{stop, {}, false};
        const CyVideoLabPluginRequestV1 request{sizeof(CyVideoLabPluginRequestV1),
            static_cast<std::uint32_t>(bindings.size()), video_path.c_str(), source.sha256.c_str(), source.file_size,
            source.media.start_seconds.value_or(unknown), source.media.duration_seconds.value_or(unknown),
            bindings.empty() ? nullptr : bindings.data(), &call, stop_requested, publish_result};
        check_stop(stop);
        const auto status = impl_->analyze(&request);
        check_stop(stop);
        if (status != 0 || call.rejected || call.json.empty()) {
            throw std::runtime_error("Plugin did not publish a valid result (return code " + std::to_string(status) + ")");
        }
        auto parsed = read_result(Json::parse(call.json), info(), source.media);
        check_stop(stop);
        return parsed;
    } catch (const std::exception& failure) {
        check_stop(stop);
        result.status = AnalysisStatus::failed;
        result.detail = failure.what();
        return result;
    }
}

} // namespace cyvideolab
