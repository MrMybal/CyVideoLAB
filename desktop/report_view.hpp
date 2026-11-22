#pragma once

#include <cyvideolab/plugin.hpp>

namespace desktop {

struct ReportDocument {
    std::shared_ptr<const cyvideolab::ForensicReportWithPlugins> report;
    std::string json;
};

[[nodiscard]] std::string utf8(const std::filesystem::path& path);
[[nodiscard]] std::filesystem::path path_from_utf8(std::string_view value);

[[nodiscard]] ReportDocument import_report(const std::filesystem::path& report_file,
    const std::filesystem::path& video_file, std::stop_token stop = {});
void export_report(const std::filesystem::path& target, const std::filesystem::path& video_file,
    const ReportDocument& report);

} // namespace desktop
