#pragma once

#include <cyvideolab/motion.hpp>

namespace cyvideolab {

#if CYVIDEOLAB_HAS_OPTICAL_FLOW
struct ObjectRemovalOptions {
    std::optional<int> stream_index;
    int analysis_dimension{384};
    unsigned confirmation_frames{2};
    int search_radius{40};
    double minimum_area_fraction{0.002};
    double maximum_area_fraction{0.20};
    double minimum_luma_change{0.14};
    double maximum_patch_distance{0.18};
    double maximum_scene_change{0.27};
    double maximum_frame_gap_seconds{0.50};
};

struct ObjectRemovalCandidate {
    std::uint64_t last_visible_frame{};
    std::uint64_t first_missing_frame{};
    std::uint64_t confirmed_through_frame{};
    std::optional<Timestamp> onset;
    std::optional<Timestamp> confirmed_through;
    Rect region;
    int analysis_width{};
    int analysis_height{};
    double mean_luma_change{};
    double best_patch_distance{};
};

struct ObjectRemovalSummary {
    std::uint64_t frames{};
    std::uint64_t usable_pairs{};
};

using ObjectRemovalVisitor = std::function<bool(const ObjectRemovalCandidate&)>;
[[nodiscard]] ObjectRemovalSummary analyze_object_removals(const std::filesystem::path& file,
    const ObjectRemovalOptions& options, const ObjectRemovalVisitor& visitor, std::stop_token stop = {});
void visit_object_removal_candidates(const std::filesystem::path& file, const ObjectRemovalOptions& options,
    const ObjectRemovalVisitor& visitor, std::stop_token stop = {});
#endif

} // namespace cyvideolab
