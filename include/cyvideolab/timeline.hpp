#pragma once

#include <cyvideolab/media.hpp>

namespace cyvideolab {

enum class TimelineEventKind { scene_change, exact_duplicate, freeze, presentation_gap };

struct TimelineEvent {
    TimelineEventKind kind{};
    std::uint64_t first_frame{};
    std::uint64_t last_frame{};
    std::optional<Timestamp> start;
    std::optional<Timestamp> end;
    double measurement{};
};

struct TimelineOptions {
    std::optional<int> stream_index;
    int analysis_dimension{512};
    double scene_difference{0.25};
    double freeze_difference{0.003};
    double minimum_freeze_seconds{0.5};
    double timestamp_gap_factor{2.5};
};

struct TimelineSummary {
    std::uint64_t frames_analyzed{};
    int analysis_width{};
    int analysis_height{};
    std::uint64_t key_frames{};
    std::uint64_t events{};
};

// Analysis uses presentation-order luma. A duplicate is exact at the analysis resolution.
using TimelineVisitor = std::function<void(const TimelineEvent&)>;
[[nodiscard]] TimelineSummary analyze_timeline(const std::filesystem::path& file,
    const TimelineOptions& options, const TimelineVisitor& visitor, std::stop_token stop = {});

struct GopInfo {
    std::uint64_t first_frame{};
    std::uint64_t last_frame{};
    std::optional<Timestamp> start;
    std::optional<Timestamp> end;
    bool starts_with_key_frame{};
    std::uint64_t i_frames{};
    std::uint64_t p_frames{};
    std::uint64_t b_frames{};
    std::uint64_t other_frames{};
};

// Groups decoded frames from one marked key frame to the next, in presentation order.
using GopVisitor = std::function<bool(const GopInfo&)>;
void visit_gops(const std::filesystem::path& file, const GopVisitor& visitor,
    std::optional<int> stream_index = {}, std::stop_token stop = {});

} // namespace cyvideolab
