#pragma once

#include <cyvideolab/media.hpp>

namespace cyvideolab {

// Times share the media presentation clock, expressed in seconds.
struct SignalSample {
    double time{};
    double value{};
};

struct BlinkOptions {
    double close_below{0.18};
    double open_above{0.22};
    double minimum_seconds{0.06};
    double maximum_seconds{0.50};
    double maximum_sample_gap{0.15};
};

struct Blink {
    double start_seconds{};
    double end_seconds{};
    double minimum_opening{};
};

[[nodiscard]] std::vector<Blink> detect_blinks(std::span<const SignalSample> eye_opening,
    const BlinkOptions& options = {});

struct RgbSample {
    double time{};
    double red{};
    double green{};
    double blue{};
};

[[nodiscard]] std::optional<RgbSample> sample_rgb_region(const VideoFrame& frame, Rect region);
[[nodiscard]] std::optional<SignalSample> audio_rms(const AudioFrame& frame);

struct PulseOptions {
    double sample_rate{30.0};
    double minimum_seconds{8.0};
    double maximum_sample_gap{0.2};
    double minimum_bpm{45.0};
    double maximum_bpm{180.0};
};

struct PulseMeasurement {
    double bpm{};
    double peak_power_fraction{};
    double observed_seconds{};
};

// Estimates an optical periodic component from a tracked skin region.
[[nodiscard]] std::optional<PulseMeasurement> estimate_pulse(
    std::span<const RgbSample> region, const PulseOptions& options = {});

struct SyncOptions {
    double max_offset_seconds{0.50};
    double sample_rate{50.0};
    double minimum_overlap_seconds{1.0};
    double maximum_sample_gap{0.12};
};

struct SyncMeasurement {
    double audio_delay_seconds{};
    double correlation{};
    double overlap_seconds{};
};

// A positive value means audio activity follows mouth activity.
[[nodiscard]] std::optional<SyncMeasurement> estimate_activity_offset(
    std::span<const SignalSample> mouth, std::span<const SignalSample> audio,
    const SyncOptions& options = {});

} // namespace cyvideolab
