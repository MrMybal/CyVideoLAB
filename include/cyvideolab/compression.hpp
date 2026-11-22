#pragma once

#include <cyvideolab/models.hpp>

namespace cyvideolab {

struct CompressionSample {
    std::uint64_t frame{};
    std::optional<Timestamp> time;
    PictureType type{PictureType::unknown};
    // Positive prediction residual, or positive coded packet size for the built-in H.264 adapter.
    double value{};
};

struct DoubleCompressionOptions {
    std::optional<int> stream_index;
    unsigned minimum_period{8};
    unsigned maximum_period{180};
    unsigned neighborhood{3};
    unsigned minimum_peaks{5};
    double minimum_peak_ratio{1.10};
    double maximum_expected_false_alarms{0.05};
};

struct CompressionPeriod {
    unsigned period_frames{};
    unsigned phase_frames{};
    unsigned peak_count{};
    unsigned usable_positions{};
    double expected_false_alarms{};
    std::vector<CompressionSample> peaks;
};

struct DoubleCompressionResult {
    AnalysisStatus status{AnalysisStatus::insufficient_data};
    std::string signal;
    std::size_t p_frames{};
    std::vector<CompressionPeriod> candidates;
};

// Searches for regularly spaced anomalous peaks among P-frames, keeping absolute frame indices.
[[nodiscard]] DoubleCompressionResult detect_double_compression(
    std::span<const CompressionSample> samples, const DoubleCompressionOptions& options = {},
    std::stop_token stop = {});

// Blind H.264 detector for a previous fixed GOP which is displaced relative to the current GOP.
// Uses the size of each coded P-frame as a proxy for its prediction residual.
[[nodiscard]] DoubleCompressionResult analyze_double_compression(const std::filesystem::path& file,
    const DoubleCompressionOptions& options = {}, std::stop_token stop = {});

} // namespace cyvideolab
