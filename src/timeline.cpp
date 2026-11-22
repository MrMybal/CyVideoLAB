#include <cyvideolab/timeline.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace cyvideolab {
namespace {

double difference(std::span<const std::uint8_t> first, std::span<const std::uint8_t> second) {
    std::uint64_t sum = 0;
    for (std::size_t i = 0; i < first.size(); ++i) {
        sum += static_cast<unsigned>(std::abs(int{first[i]} - int{second[i]}));
    }
    return static_cast<double>(sum) / (255.0 * static_cast<double>(first.size()));
}

std::optional<double> interval(const VideoFrame& before, const VideoFrame& after) {
    if (!before.presentation_time || !after.presentation_time) {
        return {};
    }
    return after.presentation_time->seconds() - before.presentation_time->seconds();
}

} // namespace

TimelineSummary analyze_timeline(const std::filesystem::path& file, const TimelineOptions& options,
                                 const TimelineVisitor& visitor, std::stop_token stop) {
    if (options.analysis_dimension <= 0 || !std::isfinite(options.scene_difference) ||
        !std::isfinite(options.freeze_difference) || !std::isfinite(options.minimum_freeze_seconds) ||
        !std::isfinite(options.timestamp_gap_factor) || options.freeze_difference < 0 ||
        options.scene_difference <= options.freeze_difference || options.scene_difference > 1 ||
        options.minimum_freeze_seconds <= 0 || options.timestamp_gap_factor <= 1) {
        throw Error(ErrorCode::invalid_input, "Invalid timeline analysis thresholds");
    }
    TimelineSummary summary;
    VideoFrame previous;
    std::vector<std::uint8_t> previous_pixels;
    std::array<double, 15> intervals{};
    std::size_t interval_count = 0;
    std::size_t interval_slot = 0;
    std::optional<TimelineEvent> freeze;
    std::optional<TimelineEvent> duplicate;
    auto emit = [&](const TimelineEvent& event) {
        ++summary.events;
        if (visitor) {
            visitor(event);
        }
    };
    auto close_duplicate = [&] {
        if (duplicate) {
            emit(*duplicate);
            duplicate.reset();
        }
    };
    auto close_freeze = [&] {
        if (freeze && freeze->measurement >= options.minimum_freeze_seconds) {
            emit(*freeze);
        }
        freeze.reset();
    };

    const VideoDecodeOptions decode_options{options.stream_index, PixelFormat::gray8, options.analysis_dimension};
    visit_video_frames(file, decode_options, [&](const VideoFrame& frame) {
        ++summary.frames_analyzed;
        summary.analysis_width = frame.width;
        summary.analysis_height = frame.height;
        summary.key_frames += frame.key_frame ? 1U : 0U;
        if (frame.corrupt || previous_pixels.empty() || frame.width != previous.width ||
            frame.height != previous.height) {
            close_duplicate();
            close_freeze();
        } else {
            const auto gap = interval(previous, frame);
            bool timing_gap = false;
            if (gap && *gap > 0) {
                double nominal = previous.duration ? previous.duration->seconds() : 0;
                if (interval_count >= 3) {
                    auto sorted = intervals;
                    const auto median = sorted.begin() + static_cast<std::ptrdiff_t>(interval_count / 2);
                    std::nth_element(sorted.begin(), median,
                        sorted.begin() + static_cast<std::ptrdiff_t>(interval_count));
                    nominal = *median;
                }
                timing_gap = nominal > 0 && *gap > nominal * options.timestamp_gap_factor;
                if (timing_gap) {
                    emit({TimelineEventKind::presentation_gap, previous.index, frame.index,
                        previous.presentation_time, frame.presentation_time, *gap});
                } else {
                    intervals[interval_slot] = *gap;
                    interval_slot = (interval_slot + 1) % intervals.size();
                    interval_count = std::min(interval_count + 1, intervals.size());
                }
            }
            const double delta = difference(previous_pixels, frame.pixels);
            if (delta >= options.scene_difference) {
                emit({TimelineEventKind::scene_change, previous.index, frame.index,
                    previous.presentation_time, frame.presentation_time, delta});
            }
            if (delta == 0 && !timing_gap) {
                if (!duplicate) {
                    duplicate = TimelineEvent{TimelineEventKind::exact_duplicate, previous.index,
                                              frame.index, previous.presentation_time, frame.presentation_time, 1};
                } else {
                    duplicate->last_frame = frame.index;
                    duplicate->end = frame.presentation_time;
                    ++duplicate->measurement;
                }
            } else {
                close_duplicate();
            }
            if (gap && *gap > 0 && !timing_gap && delta <= options.freeze_difference) {
                if (!freeze) {
                    freeze = TimelineEvent{TimelineEventKind::freeze, previous.index, frame.index,
                                           previous.presentation_time, frame.presentation_time, *gap};
                } else {
                    freeze->last_frame = frame.index;
                    freeze->end = frame.presentation_time;
                    freeze->measurement += *gap;
                }
            } else {
                close_freeze();
            }
        }
        previous = frame;
        previous.pixels = {};
        if (frame.corrupt) {
            previous_pixels.clear();
        } else {
            previous_pixels.assign(frame.pixels.begin(), frame.pixels.end());
        }
        return true;
    }, stop);
    close_duplicate();
    close_freeze();
    return summary;
}

void visit_gops(const std::filesystem::path& file, const GopVisitor& visitor,
                 std::optional<int> stream_index, std::stop_token stop) {
    if (!visitor) {
        throw Error(ErrorCode::invalid_input, "A GOP visitor is required");
    }
    std::optional<GopInfo> current;
    visit_video_frames(file, {stream_index}, [&](const VideoFrame& frame) {
        if (current && frame.key_frame) {
            if (!visitor(*current)) {
                current.reset();
                return false;
            }
            current.reset();
        }
        if (!current) {
            current.emplace();
            current->first_frame = frame.index;
            current->start = frame.presentation_time;
            current->starts_with_key_frame = frame.key_frame;
        }
        current->last_frame = frame.index;
        current->end = frame.presentation_time;
        switch (frame.picture_type) {
        case PictureType::i: ++current->i_frames; break;
        case PictureType::p: ++current->p_frames; break;
        case PictureType::b: ++current->b_frames; break;
        default: ++current->other_frames; break;
        }
        return true;
    }, stop);
    if (current) {
        visitor(*current);
    }
}

} // namespace cyvideolab
