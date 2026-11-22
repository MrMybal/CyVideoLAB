#pragma once

#include <cyvideolab/faces.hpp>

namespace cyvideolab {

#if CYVIDEOLAB_HAS_FACE_SWAP
struct FaceSwapOptions {
    FaceTrackingOptions tracking;
    double sample_interval_seconds{0.50};
    double score_threshold{0.50};
    int minimum_face_pixels{64};
};

struct FaceSwapObservation {
    std::uint64_t track_id{};
    std::uint64_t frame{};
    Timestamp time;
    FaceBox region;
    int analysis_width{};
    int analysis_height{};
    double model_score{};
    bool exceeds_threshold{};
};

[[nodiscard]] ModelSpec face_swap_model();
using FaceSwapVisitor = std::function<bool(const FaceSwapObservation&)>;
// Scores sampled face crops using the published CLIP face-manipulation classifier.
void visit_face_swap_observations(const std::filesystem::path& file, const ModelCache& cache,
    const FaceSwapOptions& options, const FaceSwapVisitor& visitor, std::stop_token stop = {});
#endif

#if CYVIDEOLAB_HAS_LIP_SYNC
struct LipSyncOptions {
    FaceTrackingOptions tracking;
    std::optional<int> audio_stream_index;
    std::optional<std::uint64_t> track_id;
    double window_seconds{3.0};
    double step_seconds{1.5};
    double maximum_lag_seconds{0.50};
    double minimum_correlation{0.35};
    double alarm_lag_seconds{0.12};
    unsigned minimum_agreeing_windows{2};
    double agreement_tolerance_seconds{0.08};
};

struct LipSyncObservation {
    std::uint64_t track_id{};
    double start_seconds{};
    double end_seconds{};
    double audio_delay_seconds{};
    double correlation{};
    double overlap_seconds{};
    bool delay_detected{};
};

struct LipSyncResult {
    AnalysisStatus status{AnalysisStatus::insufficient_data};
    std::vector<LipSyncObservation> observations;
};

[[nodiscard]] ModelSpec face_landmark_model();
// Positive delay means audio follows the mouth. The measure uses lip motion and audio activity.
[[nodiscard]] LipSyncResult analyze_lip_sync(const std::filesystem::path& file, const ModelCache& cache,
    const LipSyncOptions& options = {}, std::stop_token stop = {});
#endif

} // namespace cyvideolab
