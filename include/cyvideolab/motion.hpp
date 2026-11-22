#pragma once

#include <cyvideolab/media.hpp>

namespace cyvideolab {

#if CYVIDEOLAB_HAS_OPTICAL_FLOW
struct GrayImageView {
    int width{};
    int height{};
    std::size_t stride{};
    std::span<const std::uint8_t> pixels;
};

struct FlowVector {
    float x{};
    float y{};
};

struct MotionOptions {
    std::optional<Rect> region;
    float consistency_threshold{1.5F};
};

struct MotionResult {
    int width{};
    int height{};
    std::optional<FlowVector> global_translation;
    std::vector<FlowVector> forward_flow;
    std::vector<std::uint8_t> consistent_flow_mask;
    std::vector<std::uint8_t> translation_residual;
    std::vector<std::uint8_t> translation_valid_mask;
    double valid_flow_fraction{};
    std::optional<double> region_mean_residual;
};

[[nodiscard]] MotionResult analyze_motion(GrayImageView previous, GrayImageView current,
    const MotionOptions& options = {});

struct MotionDecodeOptions {
    std::optional<int> stream_index;
    int analysis_dimension{512};
    MotionOptions motion;
};

using MotionVisitor = std::function<bool(std::uint64_t previous_index, const VideoFrame& current,
    const MotionResult& result)>;
void visit_motion(const std::filesystem::path& file, const MotionDecodeOptions& options,
    const MotionVisitor& visitor, std::stop_token stop = {});

struct Point2d { double x{}, y{}; };

struct ProjectivePair {
    Point2d object;
    Point2d counterpart;
};

struct ProjectiveConsistency {
    // A point in the input coordinate system, or a unit direction if at_infinity is set.
    Point2d convergence;
    bool at_infinity{};
    double rms_error_degrees{};
    std::vector<double> errors_degrees;
};

// Fit a common convergence for correspondences on one planar mirror or from one light source.
[[nodiscard]] std::optional<ProjectiveConsistency> measure_projective_consistency(
    std::span<const ProjectivePair> pairs);
#endif

} // namespace cyvideolab
