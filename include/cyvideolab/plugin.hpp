#pragma once

#include <memory>

#include <cyvideolab/report.hpp>

namespace cyvideolab {

struct PluginInfo {
    std::string id;
    std::string name;
    std::string version;
    std::string license_spdx;
    std::string source_url;
    std::string binary_sha256;
    std::uint32_t abi_version{};
    std::vector<ModelSpec> models;
};

struct PluginReport {
    PluginInfo plugin;
    AnalysisStatus status{AnalysisStatus::unavailable};
    std::string method;
    std::string method_version;
    std::string detail;
    std::optional<int> video_stream;
    std::optional<int> audio_stream;
    std::vector<std::string> limitations;
    std::vector<ReportMetric> settings;
    std::vector<ReportMetric> summary;
    std::vector<ReportObservation> observations;
};

struct ForensicReportWithPlugins {
    ForensicReport base;
    std::vector<PluginReport> plugins;
};

class AnalysisPlugin {
public:
    // Explicitly loads a trusted native module. Copies keep the same module loaded.
    [[nodiscard]] static AnalysisPlugin load(const std::filesystem::path& file, std::stop_token stop = {});
    AnalysisPlugin(const AnalysisPlugin&) = default;
    AnalysisPlugin& operator=(const AnalysisPlugin&) = default;
    [[nodiscard]] const PluginInfo& info() const noexcept;
    [[nodiscard]] std::vector<std::filesystem::path> download_models(const ModelCache& cache,
        const ModelDownload& transport, std::stop_token stop = {}) const;

private:
    struct Impl;
    explicit AnalysisPlugin(std::shared_ptr<const Impl> impl);
    [[nodiscard]] PluginReport analyze(const std::filesystem::path& file, const ForensicReport& report,
        const ModelCache* cache, std::stop_token stop) const;

    friend ForensicReportWithPlugins build_forensic_report_with_plugins(const std::filesystem::path&,
        std::span<const AnalysisPlugin>, const ReportOptions&, const ModelCache*, std::stop_token);
    std::shared_ptr<const Impl> impl_;
};

// Pass empty options.detectors for a report containing only plugin results.
[[nodiscard]] ForensicReportWithPlugins build_forensic_report_with_plugins(const std::filesystem::path& file,
    std::span<const AnalysisPlugin> plugins, const ReportOptions& options = {},
    const ModelCache* cache = nullptr, std::stop_token stop = {});

[[nodiscard]] std::string forensic_report_with_plugins_json(const ForensicReportWithPlugins& report, int indent = 2);
// Reads the v1 report, including optional plugin results. The caller binds it to the source media.
[[nodiscard]] ForensicReportWithPlugins parse_forensic_report_json(std::string_view json);

} // namespace cyvideolab
