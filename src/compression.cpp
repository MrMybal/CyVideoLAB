#include <cyvideolab/compression.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>

namespace cyvideolab {
namespace {

void cancellation_point(std::stop_token stop) {
    if (stop.stop_requested()) {
        throw Error(ErrorCode::cancelled, "Double-compression analysis cancelled");
    }
}

void validate(const DoubleCompressionOptions& options) {
    if (options.minimum_period < 3 || options.neighborhood == 0 ||
        options.neighborhood > (options.minimum_period - 1) / 2U ||
        options.minimum_period > options.maximum_period || options.minimum_peaks < 3 ||
        !std::isfinite(options.minimum_peak_ratio) || options.minimum_peak_ratio <= 1 ||
        !std::isfinite(options.maximum_expected_false_alarms) || options.maximum_expected_false_alarms <= 0 ||
        options.maximum_expected_false_alarms > 1) {
        throw Error(ErrorCode::invalid_input, "Invalid double-compression search parameters");
    }
}

double binomial_tail(unsigned count, unsigned hits, double likelihood) {
    if (hits == 0) {
        return 1;
    }
    if (hits <= static_cast<double>(count) * likelihood) {
        return 1;
    }
    const auto n = static_cast<double>(count);
    const auto k = static_cast<double>(hits);
    const auto log_term = std::lgamma(n + 1) - std::lgamma(k + 1) - std::lgamma(n - k + 1) +
        k * std::log(likelihood) + (n - k) * std::log1p(-likelihood);
    double term = 1;
    double sum = 1;
    for (unsigned i = hits; i < count; ++i) {
        term *= (static_cast<double>(count - i) / (static_cast<double>(i) + 1)) *
            (likelihood / (1 - likelihood));
        sum += term;
        if (term <= sum * 1e-14) {
            break;
        }
    }
    return std::exp(log_term + std::log(sum));
}

struct TestedSample {
    std::size_t sample_index;
    std::uint64_t first;
    std::uint64_t last;
    bool peak;
};

std::vector<TestedSample> peaks_in_p_frames(std::span<const CompressionSample> samples,
    const DoubleCompressionOptions& options, std::stop_token stop) {
    std::vector<TestedSample> tested;
    std::vector<std::size_t> run;
    const auto d = static_cast<std::size_t>(options.neighborhood);
    for (std::size_t i = 0; i < samples.size(); ++i) {
        cancellation_point(stop);
        const auto& sample = samples[i];
        if ((sample.type != PictureType::p && sample.type != PictureType::b) ||
            (i > 0 && sample.frame != samples[i - 1].frame + 1)) {
            run.clear();
        }
        if (sample.type != PictureType::p) {
            continue;
        }
        if (sample.value <= 0) {
            run.clear();
            continue;
        }
        run.push_back(i);
        if (run.size() <= 2 * d) {
            continue;
        }
        const auto first = run.size() - 1 - 2 * d;
        const auto center = run[first + d];
        double max_neighbor = 0;
        for (auto j = first; j < run.size(); ++j) {
            if (run[j] != center) {
                max_neighbor = std::max(max_neighbor, samples[run[j]].value);
            }
        }
        tested.push_back({center, samples[run[first]].frame, sample.frame,
            samples[center].value > max_neighbor * options.minimum_peak_ratio});
    }
    return tested;
}

} // namespace

DoubleCompressionResult detect_double_compression(std::span<const CompressionSample> samples,
    const DoubleCompressionOptions& options, std::stop_token stop) {
    validate(options);
    cancellation_point(stop);
    DoubleCompressionResult result;
    result.signal = "prediction_residual";
    std::optional<std::uint64_t> previous;
    for (const auto& row : samples) {
        if ((previous && row.frame <= *previous) || !std::isfinite(row.value) || row.value < 0) {
            throw Error(ErrorCode::invalid_input, "Expected ordered frames with finite nonnegative compression measurements");
        }
        previous = row.frame;
        result.p_frames += row.type == PictureType::p && row.value > 0;
    }
    if (samples.empty()) {
        return result;
    }
    const auto tested = peaks_in_p_frames(samples, options, stop);
    const auto available = std::min<std::uint64_t>(samples.back().frame - samples.front().frame, samples.size());
    const auto max_period = static_cast<unsigned>(std::min<std::uint64_t>(options.maximum_period,
        available / (options.minimum_peaks - 1U)));
    if (tested.size() < options.minimum_peaks || max_period < options.minimum_period) {
        return result;
    }
    result.status = AnalysisStatus::completed;
    const auto period_count = static_cast<double>(max_period - options.minimum_period) + 1;
    const double likelihood = 1.0 / (2.0 * options.neighborhood + 1);
    std::map<std::uint64_t, unsigned> key_intervals;
    std::optional<std::uint64_t> key_frame;
    unsigned interval_count = 0;
    for (const auto& sample : samples) {
        if (sample.type == PictureType::i) {
            if (key_frame) {
                ++key_intervals[sample.frame - *key_frame];
                ++interval_count;
            }
            key_frame = sample.frame;
        }
    }
    std::uint64_t current_period = 0;
    if (interval_count >= 3) {
        for (const auto& [length, count] : key_intervals) {
            if (count > .8 * interval_count) {
                current_period = length;
            }
        }
    }
    std::map<unsigned, CompressionPeriod> significant;
    for (std::uint64_t period = options.minimum_period; period <= max_period; ++period) {
        cancellation_point(stop);
        if (current_period != 0 && (period % current_period == 0 || current_period % period == 0)) {
            continue;
        }
        std::vector<unsigned> trials(static_cast<std::size_t>(period));
        std::vector<unsigned> hits(static_cast<std::size_t>(period));
        std::vector<std::uint64_t> end_of_last_trial(static_cast<std::size_t>(period));
        std::vector<std::size_t> accepted;
        accepted.reserve(tested.size());
        for (const auto& row : tested) {
            const auto fraction = static_cast<std::size_t>(samples[row.sample_index].frame % period);
            if (trials[fraction] != 0 && row.first <= end_of_last_trial[fraction]) {
                continue;
            }
            ++trials[fraction];
            hits[fraction] += row.peak;
            end_of_last_trial[fraction] = row.last;
            if (row.peak) {
                accepted.push_back(row.sample_index);
            }
        }
        std::optional<CompressionPeriod> strongest;
        for (unsigned phase = 0; phase < period; ++phase) {
            if (hits[phase] < options.minimum_peaks) {
                continue;
            }
            const double nfa = binomial_tail(trials[phase], hits[phase], likelihood) *
                (period_count * static_cast<double>(period));
            if (nfa < options.maximum_expected_false_alarms &&
                (!strongest || nfa < strongest->expected_false_alarms)) {
                strongest = CompressionPeriod{static_cast<unsigned>(period), phase, hits[phase], trials[phase], nfa, {}};
            }
        }
        if (strongest) {
            for (const auto index : accepted) {
                const auto& sample = samples[index];
                if (sample.frame % period == strongest->phase_frames) {
                    strongest->peaks.push_back(sample);
                }
            }
            significant.emplace(static_cast<unsigned>(period), std::move(*strongest));
        }
    }
    for (auto& [period, peak] : significant) {
        const bool harmonic = std::ranges::any_of(significant, [&](const auto& entry) {
            return entry.first < period && period % entry.first == 0 &&
                peak.phase_frames % entry.first == entry.second.phase_frames &&
                entry.second.expected_false_alarms <= peak.expected_false_alarms;
        });
        if (!harmonic) {
            result.candidates.push_back(std::move(peak));
        }
    }
    std::ranges::sort(result.candidates, {}, &CompressionPeriod::expected_false_alarms);
    return result;
}

DoubleCompressionResult analyze_double_compression(const std::filesystem::path& file,
    const DoubleCompressionOptions& options, std::stop_token stop) {
    validate(options);
    const auto info = inspect_media(file, stop);
    const auto stream = std::ranges::find_if(info.streams, [&](const auto& item) {
        return item.kind == StreamKind::video && !item.attached_picture &&
            (!options.stream_index || item.index == *options.stream_index);
    });
    if (stream == info.streams.end()) {
        return {AnalysisStatus::insufficient_data, "h264_coded_p_frame_size", 0, {}};
    }
    if (stream->codec != "h264") {
        return {AnalysisStatus::unavailable, "h264_coded_p_frame_size", 0, {}};
    }
    std::map<std::int64_t, std::uint64_t> packet_sizes;
    visit_packets(file, [&](const PacketInfo& packet) {
        if (packet.pts && !packet.corrupt) {
            packet_sizes[packet.pts->ticks] += packet.byte_size;
        }
        return true;
    }, stream->index, stop);

    std::vector<CompressionSample> features;
    visit_video_frames(file, {stream->index}, [&](const VideoFrame& frame) {
        const auto size = frame.pts ? packet_sizes.find(frame.pts->ticks) : packet_sizes.end();
        features.push_back({frame.index, frame.presentation_time,
            frame.corrupt ? PictureType::unknown : frame.key_frame ? PictureType::i : frame.picture_type,
            size == packet_sizes.end() ? 0.0 : static_cast<double>(size->second)});
        return true;
    }, stop);
    auto result = detect_double_compression(features, options, stop);
    result.signal = "h264_coded_p_frame_size";
    return result;
}

} // namespace cyvideolab
