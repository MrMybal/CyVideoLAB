#include <cyvideolab/signals.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <numeric>

namespace cyvideolab {
namespace {

bool positive(double value) {
    return std::isfinite(value) && value > 0;
}

template<class Sample, class Predicate>
void validate(std::span<const Sample> signal, Predicate valid) {
    double previous = -std::numeric_limits<double>::infinity();
    for (const auto& point : signal) {
        if (!std::isfinite(point.time) || point.time <= previous || !valid(point)) {
            throw Error(ErrorCode::invalid_input, "Expected finite signal samples with strictly increasing times");
        }
        previous = point.time;
    }
}

std::size_t step_count(double duration, double sample_rate) {
    const auto count = std::floor(duration * sample_rate);
    if (!std::isfinite(count) || count < 0 || count >= static_cast<double>(std::numeric_limits<std::ptrdiff_t>::max())) {
        throw Error(ErrorCode::invalid_input, "Signal span or sampling rate is out of range");
    }
    return static_cast<std::size_t>(count);
}

template<class Sample>
class Interpolator {
public:
    Interpolator(std::span<const Sample> signal, double max_gap) : signal_(signal), max_gap_(max_gap) {}

    template<class Value>
    auto at(double time, Value value) -> std::optional<decltype(value(Sample{}))> {
        while (left_ + 1 < signal_.size() && signal_[left_ + 1].time <= time) {
            ++left_;
        }
        const auto& first = signal_[left_];
        if (time == first.time) {
            return value(first);
        }
        if (time < first.time || left_ + 1 == signal_.size()) {
            return {};
        }
        const auto& second = signal_[left_ + 1];
        const double dt = second.time - first.time;
        if (dt > max_gap_) {
            return {};
        }
        return std::lerp(value(first), value(second), (time - first.time) / dt);
    }

private:
    std::span<const Sample> signal_;
    double max_gap_;
    std::size_t left_{};
};

struct Correlation {
    std::size_t count{};
    double first_mean{};
    double second_mean{};
    double first_variation{};
    double second_variation{};
    double co_variation{};

    void add(double first, double second) {
        const double first_delta = first - first_mean;
        const double second_delta = second - second_mean;
        ++count;
        first_mean += first_delta / static_cast<double>(count);
        second_mean += second_delta / static_cast<double>(count);
        first_variation += first_delta * (first - first_mean);
        second_variation += second_delta * (second - second_mean);
        co_variation += first_delta * (second - second_mean);
    }

    std::optional<double> value() const {
        if (!(first_variation > 0 && second_variation > 0)) {
            return {};
        }
        const auto coefficient = co_variation / std::sqrt(first_variation) / std::sqrt(second_variation);
        return std::isfinite(coefficient) ? std::optional(std::clamp(coefficient, -1.0, 1.0)) : std::nullopt;
    }
};

} // namespace

std::vector<Blink> detect_blinks(std::span<const SignalSample> eye_opening, const BlinkOptions& options) {
    validate(eye_opening, [](const SignalSample& item) { return std::isfinite(item.value) && item.value >= 0; });
    if (!std::isfinite(options.close_below) || options.close_below < 0 || !positive(options.open_above) ||
        options.close_below >= options.open_above || !positive(options.minimum_seconds) ||
        !positive(options.maximum_seconds) || options.maximum_seconds < options.minimum_seconds ||
        !positive(options.maximum_sample_gap)) {
        throw Error(ErrorCode::invalid_input, "Invalid blink analysis thresholds");
    }
    std::vector<Blink> result;
    std::optional<Blink> current;
    bool observed_open = false;
    double previous_time = -std::numeric_limits<double>::infinity();
    for (const auto& sample : eye_opening) {
        if (sample.time - previous_time > options.maximum_sample_gap) {
            current.reset();
            observed_open = false;
        }
        if (sample.value >= options.open_above) {
            if (current) {
                const double elapsed = sample.time - current->start_seconds;
                if (elapsed >= options.minimum_seconds && elapsed <= options.maximum_seconds) {
                    current->end_seconds = sample.time;
                    result.push_back(*current);
                }
                current.reset();
            }
            observed_open = true;
        } else if (current) {
            current->minimum_opening = std::min(current->minimum_opening, sample.value);
        } else if (observed_open && sample.value <= options.close_below) {
            current = Blink{sample.time, sample.time, sample.value};
        }
        previous_time = sample.time;
    }
    return result;
}

std::optional<RgbSample> sample_rgb_region(const VideoFrame& frame, Rect region) {
    if (frame.pixel_format != PixelFormat::rgb24 || frame.width <= 0 || frame.height <= 0 ||
        static_cast<std::size_t>(frame.width) > std::numeric_limits<std::size_t>::max() / 3 ||
        region.x < 0 || region.y < 0 || region.width <= 0 || region.height <= 0 ||
        region.width > frame.width - region.x || region.height > frame.height - region.y) {
        throw Error(ErrorCode::invalid_input, "Expected an RGB24 frame and a region inside it");
    }
    const auto row_size = static_cast<std::size_t>(frame.width) * 3;
    if (frame.stride < row_size || frame.pixels.size() < row_size ||
        static_cast<std::size_t>(frame.height - 1) > (frame.pixels.size() - row_size) / frame.stride) {
        throw Error(ErrorCode::invalid_input, "RGB24 raster is incomplete");
    }
    if (!frame.presentation_time || frame.corrupt) {
        return {};
    }
    double r = 0, g = 0, b = 0;
    for (int y = region.y; y < region.y + region.height; ++y) {
        const auto row = frame.pixels.subspan(static_cast<std::size_t>(y) * frame.stride);
        for (int x = region.x; x < region.x + region.width; ++x) {
            const auto offset = static_cast<std::size_t>(x) * 3;
            r += row[offset];
            g += row[offset + 1];
            b += row[offset + 2];
        }
    }
    const auto count = static_cast<double>(region.width) * region.height;
    return RgbSample{frame.presentation_time->seconds(), r / count, g / count, b / count};
}

std::optional<SignalSample> audio_rms(const AudioFrame& frame) {
    if (frame.sample_rate <= 0 || frame.channels <= 0 ||
        frame.interleaved_samples.size() % static_cast<std::size_t>(frame.channels) != 0) {
        throw Error(ErrorCode::invalid_input, "Invalid interleaved audio frame");
    }
    if (!frame.pts || frame.interleaved_samples.empty()) {
        return {};
    }
    double power = 0;
    for (const auto sample : frame.interleaved_samples) {
        power += static_cast<double>(sample) * sample;
    }
    if (!std::isfinite(power)) {
        return {};
    }
    const double count = static_cast<double>(frame.interleaved_samples.size());
    const double center = frame.pts->seconds() + count / (2.0 * frame.sample_rate * frame.channels);
    return SignalSample{center, std::sqrt(power / count)};
}

std::optional<PulseMeasurement> estimate_pulse(std::span<const RgbSample> region, const PulseOptions& options) {
    validate(region, [](const RgbSample& item) {
        return std::isfinite(item.red) && item.red >= 0 && std::isfinite(item.green) && item.green >= 0 &&
            std::isfinite(item.blue) && item.blue >= 0;
    });
    if (!positive(options.sample_rate) || !positive(options.minimum_seconds) ||
        !positive(options.maximum_sample_gap) || !positive(options.minimum_bpm) ||
        !positive(options.maximum_bpm) || options.maximum_bpm <= options.minimum_bpm ||
        options.maximum_bpm / 30 >= options.sample_rate) {
        throw Error(ErrorCode::invalid_input, "Invalid pulse analysis settings");
    }
    if (region.size() < 2 || region.back().time - region.front().time < options.minimum_seconds) {
        return {};
    }
    const auto first = region.front().time;
    const auto dt = 1.0 / options.sample_rate;
    const auto count = step_count(region.back().time - first, options.sample_rate) + 1;
    if (count < 3) {
        return {};
    }
    Interpolator red(region, options.maximum_sample_gap);
    Interpolator green(region, options.maximum_sample_gap);
    Interpolator blue(region, options.maximum_sample_gap);
    std::vector<std::array<double, 3>> colors;
    colors.reserve(count);
    std::array<double, 3> mean{};
    for (std::size_t i = 0; i < count; ++i) {
        const double time = std::min(region.back().time, first + static_cast<double>(i) * dt);
        const auto r = red.at(time, [](const RgbSample& item) { return item.red; });
        const auto g = green.at(time, [](const RgbSample& item) { return item.green; });
        const auto b = blue.at(time, [](const RgbSample& item) { return item.blue; });
        if (!r || !g || !b) {
            return {};
        }
        colors.push_back({*r, *g, *b});
        for (std::size_t c = 0; c < mean.size(); ++c) {
            mean[c] += (colors.back()[c] - mean[c]) / static_cast<double>(i + 1);
        }
    }
    if (!std::ranges::all_of(mean, positive)) {
        return {};
    }
    std::vector<double> first_projection;
    std::vector<double> second_projection;
    first_projection.reserve(count);
    second_projection.reserve(count);
    double first_power = 0;
    double second_power = 0;
    for (const auto& [r, g, b] : colors) {
        // CHROM projections in temporally normalized color space.
        const double rn = r / mean[0] - 1;
        const double gn = g / mean[1] - 1;
        const double bn = b / mean[2] - 1;
        first_projection.push_back(3 * rn - 2 * gn);
        second_projection.push_back(1.5 * rn + gn - 1.5 * bn);
        first_power += first_projection.back() * first_projection.back();
        second_power += second_projection.back() * second_projection.back();
    }
    if (!(first_power > 0 && second_power > 0)) {
        return {};
    }
    const double alpha = std::sqrt(first_power / second_power);
    for (std::size_t i = 0; i < count; ++i) {
        const auto phase = 2 * std::numbers::pi * static_cast<double>(i) / static_cast<double>(count - 1);
        first_projection[i] = (first_projection[i] - alpha * second_projection[i]) * (0.5 - 0.5 * std::cos(phase));
    }

    const double bin_width = options.sample_rate / static_cast<double>(count);
    const auto min_bin = static_cast<std::size_t>(std::ceil(options.minimum_bpm / 60 / bin_width));
    const auto max_bin = static_cast<std::size_t>(std::floor(options.maximum_bpm / 60 / bin_width));
    const auto stride = std::max<std::size_t>(1, step_count(1.0 / 60.0, 1 / bin_width));
    double power_sum = 0;
    double best_power = 0;
    std::size_t best_bin = 0;
    for (std::size_t bin = min_bin; bin <= max_bin; bin += stride) {
        const auto angular = 2 * std::numbers::pi * static_cast<double>(bin) / static_cast<double>(count);
        double real = 0;
        double imaginary = 0;
        for (std::size_t i = 0; i < count; ++i) {
            const double angle = angular * static_cast<double>(i);
            real += first_projection[i] * std::cos(angle);
            imaginary += first_projection[i] * std::sin(angle);
        }
        const double power = real * real + imaginary * imaginary;
        power_sum += power;
        if (power > best_power) {
            best_power = power;
            best_bin = bin;
        }
    }
    if (!positive(power_sum)) {
        return {};
    }
    return PulseMeasurement{
        static_cast<double>(best_bin) * bin_width * 60, best_power / power_sum, static_cast<double>(count - 1) * dt
    };
}

std::optional<SyncMeasurement> estimate_activity_offset(std::span<const SignalSample> mouth,
    std::span<const SignalSample> audio, const SyncOptions& options) {
    const auto valid = [](const SignalSample& item) { return std::isfinite(item.value); };
    validate(mouth, valid);
    validate(audio, valid);
    if (!std::isfinite(options.max_offset_seconds) || options.max_offset_seconds < 0 ||
        !positive(options.sample_rate) || !positive(options.minimum_overlap_seconds) ||
        !positive(options.maximum_sample_gap)) {
        throw Error(ErrorCode::invalid_input, "Invalid audio-visual correlation settings");
    }
    if (mouth.size() < 2 || audio.size() < 2) {
        return {};
    }
    const auto lag_steps = static_cast<std::ptrdiff_t>(step_count(options.max_offset_seconds, options.sample_rate));
    const double dt = 1.0 / options.sample_rate;
    std::optional<SyncMeasurement> best;
    for (std::ptrdiff_t step = -lag_steps; step <= lag_steps; ++step) {
        const double lag = static_cast<double>(step) * dt;
        const double first = std::max(mouth.front().time, audio.front().time - lag);
        const double last = std::min(mouth.back().time, audio.back().time - lag);
        if (last - first < options.minimum_overlap_seconds) {
            continue;
        }
        Interpolator mouth_interpolator(mouth, options.maximum_sample_gap);
        Interpolator audio_interpolator(audio, options.maximum_sample_gap);
        Correlation correlation;
        const auto count = step_count(last - first, options.sample_rate) + 1;
        for (std::size_t i = 0; i < count; ++i) {
            const double time = first + static_cast<double>(i) * dt;
            const auto value = [](const SignalSample& sample) { return sample.value; };
            const auto m = mouth_interpolator.at(time, value);
            const auto a = audio_interpolator.at(time + lag, value);
            if (m && a) {
                correlation.add(*m, *a);
            }
        }
        const double overlap = correlation.count > 0 ? static_cast<double>(correlation.count - 1) * dt : 0;
        const auto score = correlation.value();
        if (!score || overlap < options.minimum_overlap_seconds) {
            continue;
        }
        if (!best || *score > best->correlation + 1e-9 ||
            (std::abs(*score - best->correlation) <= 1e-9 && std::abs(lag) < std::abs(best->audio_delay_seconds))) {
            best = SyncMeasurement{lag, *score, overlap};
        }
    }
    return best;
}

} // namespace cyvideolab
