#pragma once

#include <cyvideolab/models.hpp>

namespace cyvideolab {

#if CYVIDEOLAB_HAS_FACE_DETECTION
struct FacePoint { float x{}, y{}; };
struct FaceBox { float x{}, y{}, width{}, height{}; };

struct TrackedFace {
    std::uint64_t track_id{};
    FaceBox box;
    FacePoint right_eye;
    FacePoint left_eye;
    FacePoint nose;
    FacePoint right_mouth_corner;
    FacePoint left_mouth_corner;
    float detection_score{};
};

struct FaceTrackingOptions {
    std::optional<int> stream_index;
    int analysis_dimension{640};
    float score_threshold{0.9F};
    float minimum_track_iou{0.3F};
    unsigned maximum_missed_frames{5};
};

[[nodiscard]] ModelSpec yunet_model();

// Coordinates refer to the decoded analysis raster. A track ID is local to one traversal.
using FaceVisitor = std::function<bool(const VideoFrame&, std::span<const TrackedFace>)>;
void visit_faces(const std::filesystem::path& file, const ModelCache& cache,
    const FaceTrackingOptions& options, const FaceVisitor& visitor, std::stop_token stop = {});
#endif

} // namespace cyvideolab
