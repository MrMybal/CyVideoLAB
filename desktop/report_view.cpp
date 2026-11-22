#include "report_view.hpp"

#include <atomic>
#include <chrono>
#include <fstream>

namespace desktop {

namespace fs = std::filesystem;
namespace lab = cyvideolab;

std::string utf8(const fs::path& path) {
    const auto bytes = path.u8string();
    return {bytes.begin(), bytes.end()};
}

fs::path path_from_utf8(std::string_view value) {
    return fs::path(std::u8string(value.begin(), value.end()));
}

ReportDocument import_report(const fs::path& report_file, const fs::path& video_file, std::stop_token stop) {
    const auto size = fs::file_size(report_file);
    if (size > 128ULL * 1024 * 1024) {
        throw lab::Error(lab::ErrorCode::invalid_input, "This report exceeds 128 MB");
    }
    std::ifstream source(report_file, std::ios::binary);
    std::string json(static_cast<std::size_t>(size), '\0');
    if (!source.read(json.data(), static_cast<std::streamsize>(json.size()))) {
        throw lab::Error(lab::ErrorCode::io, "Cannot read the JSON report");
    }
    auto report = lab::parse_forensic_report_json(json);
    if (fs::file_size(video_file) != report.base.file_size || lab::sha256_file(video_file, stop) != report.base.sha256) {
        throw lab::Error(lab::ErrorCode::integrity, "The JSON report belongs to a different video (SHA-256 mismatch)");
    }
    return {std::make_shared<const lab::ForensicReportWithPlugins>(std::move(report)), std::move(json)};
}

void export_report(const fs::path& requested, const fs::path& video_file, const ReportDocument& report) {
    auto target = fs::absolute(requested);
    if (!target.has_extension()) {
        target += ".json";
    }
    std::error_code error;
    if (fs::equivalent(target, video_file, error) || fs::weakly_canonical(target) == fs::weakly_canonical(video_file)) {
        throw std::runtime_error("The report destination would overwrite the video");
    }
    static std::atomic<unsigned> sequence{};
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto stage = target.parent_path() / (".cyvideo-report-" + std::to_string(stamp) + "-" + std::to_string(sequence++));
    if (!fs::create_directory(stage)) {
        throw std::runtime_error("Cannot stage the JSON report");
    }
    struct Cleanup {
        const fs::path& folder;
        ~Cleanup() {
            std::error_code ignored;
            fs::remove(folder / "report.json", ignored);
            fs::remove(folder, ignored);
        }
    } cleanup{stage};
    const auto temporary = stage / "report.json";
    std::ofstream stream(temporary, std::ios::binary);
    stream << report.json;
    stream.close();
    if (!stream) {
        throw std::runtime_error("Cannot save the JSON report");
    }
    fs::rename(temporary, target);
}

} // namespace desktop
