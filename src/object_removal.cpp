#include <cyvideolab/object_removal.hpp>

#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <cmath>

namespace cyvideolab {
namespace {

struct Pending {
    ObjectRemovalCandidate observation;
    cv::Rect current_region;
    unsigned stable_frames{};
};

cv::Mat as_luma(const VideoFrame& frame) {
    return {frame.height, frame.width, CV_8UC1, const_cast<std::uint8_t*>(frame.pixels.data()), frame.stride};
}

cv::Rect translated(cv::Rect region, FlowVector shift) {
    region.x += cvRound(shift.x);
    region.y += cvRound(shift.y);
    return region;
}

double matching_distance(const cv::Mat& before, const cv::Mat& after,
                         cv::Rect region, cv::Rect projected, int radius) {
    const int horizontal = std::min(radius, after.cols);
    const int vertical = std::min(radius, after.rows);
    const cv::Rect bounds(0, 0, after.cols, after.rows);
    const cv::Rect search = cv::Rect(projected.x - horizontal, projected.y - vertical,
        projected.width + 2 * horizontal, projected.height + 2 * vertical) & bounds;
    if (search.width < region.width || search.height < region.height) {
        return 0;
    }
    cv::Mat results;
    cv::matchTemplate(after(search), before(region), results, cv::TM_SQDIFF);
    double best = 0;
    cv::minMaxLoc(results, &best);
    return std::sqrt(std::max(0.0, best) / static_cast<double>(region.area())) / 255.0;
}

bool fraction(double value) { return std::isfinite(value) && value > 0 && value < 1; }

} // namespace

ObjectRemovalSummary analyze_object_removals(const std::filesystem::path& file, const ObjectRemovalOptions& options,
    const ObjectRemovalVisitor& visitor, std::stop_token stop) {
    if (!visitor || options.analysis_dimension < 32 || options.analysis_dimension > 4096 ||
        options.confirmation_frames == 0 || options.search_radius <= 0 ||
        !fraction(options.minimum_area_fraction) || !fraction(options.maximum_area_fraction) ||
        options.minimum_area_fraction >= options.maximum_area_fraction ||
        !fraction(options.minimum_luma_change) || !fraction(options.maximum_patch_distance) ||
        !fraction(options.maximum_scene_change) || !std::isfinite(options.maximum_frame_gap_seconds) ||
        options.maximum_frame_gap_seconds <= 0) {
        throw Error(ErrorCode::invalid_input, "Invalid object-removal analysis parameters");
    }
    const VideoDecodeOptions decode_options{options.stream_index, PixelFormat::gray8, options.analysis_dimension};
    cv::Mat previous;
    cv::Mat previous_activity;
    std::vector<Pending> pending;
    std::uint64_t previous_index = 0;
    std::optional<Timestamp> previous_time;
    const int pixel_threshold = cvRound(options.minimum_luma_change * 255);
    ObjectRemovalSummary summary;
    try {
        visit_video_frames(file, decode_options, [&](const VideoFrame& frame) {
            ++summary.frames;
            if (frame.corrupt || frame.width < 16 || frame.height < 16) {
                previous.release();
                previous_time.reset();
                previous_activity.release();
                pending.clear();
                return true;
            }
            const auto image = as_luma(frame);
            if (previous.size() != image.size() || previous.empty() ||
                (previous_time && frame.presentation_time &&
                    frame.presentation_time->seconds() - previous_time->seconds() > options.maximum_frame_gap_seconds)) {
                image.copyTo(previous);
                previous_index = frame.index;
                previous_time = frame.presentation_time;
                previous_activity.release();
                pending.clear();
                return true;
            }
            const auto previous_bytes = static_cast<std::size_t>(previous.dataend - previous.data);
            const auto flow = analyze_motion(
                {frame.width, frame.height, previous.step, {previous.data, previous_bytes}},
                {frame.width, frame.height, frame.stride, frame.pixels});
            const cv::Rect bounds(0, 0, frame.width, frame.height);
            const double frame_area = static_cast<double>(bounds.area());
            if (!flow.global_translation || flow.valid_flow_fraction < .25 ||
                !flow.region_mean_residual || *flow.region_mean_residual > 255 * options.maximum_scene_change) {
                previous_activity.release();
                pending.clear();
            } else {
                ++summary.usable_pairs;
                const auto shift = *flow.global_translation;
                const cv::Mat residual(frame.height, frame.width, CV_8UC1,
                    const_cast<std::uint8_t*>(flow.translation_residual.data()));
                const cv::Mat valid(frame.height, frame.width, CV_8UC1,
                    const_cast<std::uint8_t*>(flow.translation_valid_mask.data()));
                for (auto item = pending.begin(); item != pending.end();) {
                    const auto old_region = item->current_region & bounds;
                    const auto new_region = translated(old_region, shift);
                    if (old_region.empty() || (new_region & bounds) != new_region ||
                        cv::countNonZero(valid(old_region)) < .9 * old_region.area() ||
                        cv::mean(residual(old_region))[0] > pixel_threshold * .60) {
                        item = pending.erase(item);
                        continue;
                    }
                    item->current_region = new_region;
                    if (++item->stable_frames >= options.confirmation_frames) {
                        item->observation.confirmed_through_frame = frame.index;
                        item->observation.confirmed_through = frame.presentation_time;
                        if (!visitor(item->observation)) {
                            return false;
                        }
                        item = pending.erase(item);
                    } else {
                        ++item;
                    }
                }

                cv::Mat activity = residual >= pixel_threshold;
                cv::Mat labels, stats, centers;
                const auto kernel = cv::getStructuringElement(cv::MORPH_RECT, {3, 3});
                cv::morphologyEx(activity, activity, cv::MORPH_CLOSE, kernel);
                const int components = cv::connectedComponentsWithStats(activity, labels, stats, centers);
                if (!previous_activity.empty() && cv::countNonZero(activity) < options.maximum_scene_change * frame_area) {
                    for (int i = 1; i < components; ++i) {
                        const int* row = stats.ptr<int>(i);
                        const cv::Rect region(row[cv::CC_STAT_LEFT], row[cv::CC_STAT_TOP],
                            row[cv::CC_STAT_WIDTH], row[cv::CC_STAT_HEIGHT]);
                        const int margin = 3;
                        const int area = row[cv::CC_STAT_AREA];
                        const auto projected = translated(region, shift);
                        if (area < options.minimum_area_fraction * frame_area ||
                            region.area() > options.maximum_area_fraction * frame_area ||
                            region.width < 6 || region.height < 6 ||
                            region.x < margin || region.y < margin ||
                            region.br().x > frame.width - margin || region.br().y > frame.height - margin ||
                            (projected & bounds) != projected ||
                            cv::countNonZero(previous_activity(region)) < .10 * region.area()) {
                            continue;
                        }
                        const double distance = matching_distance(previous, image, region, projected, options.search_radius);
                        if (distance <= options.maximum_patch_distance) {
                            continue;
                        }
                        ObjectRemovalCandidate observation{previous_index, frame.index, frame.index,
                            frame.presentation_time, frame.presentation_time,
                            {region.x, region.y, region.width, region.height}, frame.width, frame.height,
                            cv::mean(residual(region))[0] / 255.0, distance};
                        if (options.confirmation_frames == 1) {
                            if (!visitor(observation)) {
                                return false;
                            }
                        } else {
                            pending.push_back({observation, projected, 1});
                        }
                    }
                }
                const cv::Matx23f translation{1, 0, shift.x, 0, 1, shift.y};
                cv::warpAffine(activity, previous_activity, translation, image.size(), cv::INTER_NEAREST);
            }
            image.copyTo(previous);
            previous_index = frame.index;
            previous_time = frame.presentation_time;
            return true;
        }, stop);
    } catch (const cv::Exception& error) {
        throw Error(ErrorCode::decode, std::string("Object-removal analysis failed: ") + error.what());
    }
    return summary;
}

void visit_object_removal_candidates(const std::filesystem::path& file, const ObjectRemovalOptions& options,
    const ObjectRemovalVisitor& visitor, std::stop_token stop) {
    (void)analyze_object_removals(file, options, visitor, stop);
}

} // namespace cyvideolab
