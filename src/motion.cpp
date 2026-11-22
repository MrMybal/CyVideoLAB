#include <cyvideolab/motion.hpp>

#include <opencv2/core.hpp>
#include <opencv2/imgproc.hpp>
#include <opencv2/video/tracking.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace cyvideolab {
namespace {

void validate(const GrayImageView& image) {
    if (image.width < 16 || image.height < 16 || image.stride < static_cast<std::size_t>(image.width) ||
        static_cast<std::size_t>(image.height - 1) >
            (std::numeric_limits<std::size_t>::max() - static_cast<std::size_t>(image.width)) / image.stride ||
        image.pixels.size() < static_cast<std::size_t>(image.height - 1) * image.stride +
            static_cast<std::size_t>(image.width)) {
        throw Error(ErrorCode::invalid_input, "Invalid luma raster for optical flow");
    }
}

float median(std::vector<float>& values) {
    const auto middle = values.begin() + static_cast<std::ptrdiff_t>(values.size() / 2);
    std::nth_element(values.begin(), middle, values.end());
    return *middle;
}

cv::Vec2f interpolate(const cv::Mat& flow, float x, float y) {
    const int left = static_cast<int>(x);
    const int top = static_cast<int>(y);
    const auto dx = x - static_cast<float>(left);
    const auto dy = y - static_cast<float>(top);
    const auto* a = flow.ptr<cv::Vec2f>(top) + left;
    const auto* b = flow.ptr<cv::Vec2f>(top + 1) + left;
    return (a[0] * (1 - dx) + a[1] * dx) * (1 - dy) + (b[0] * (1 - dx) + b[1] * dx) * dy;
}

} // namespace

MotionResult analyze_motion(GrayImageView previous, GrayImageView current, const MotionOptions& options) {
    validate(previous);
    validate(current);
    const int width = previous.width;
    const int height = previous.height;
    if (current.width != width || current.height != height ||
        !std::isfinite(options.consistency_threshold) || options.consistency_threshold <= 0) {
        throw Error(ErrorCode::invalid_input, "Optical flow requires equal dimensions and a positive threshold");
    }
    const auto region = options.region.value_or(Rect{0, 0, width, height});
    if (region.x < 0 || region.y < 0 || region.width <= 0 || region.height <= 0 ||
        region.width > width - region.x || region.height > height - region.y) {
        throw Error(ErrorCode::invalid_input, "Optical-flow region is outside the frame");
    }
    const auto count = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    const float max_x = static_cast<float>(width - 1);
    const float max_y = static_cast<float>(height - 1);
    const cv::Mat first(height, width, CV_8UC1, const_cast<std::uint8_t*>(previous.pixels.data()), previous.stride);
    const cv::Mat second(height, width, CV_8UC1, const_cast<std::uint8_t*>(current.pixels.data()), current.stride);
    try {
        const auto flow_engine = cv::DISOpticalFlow::create(cv::DISOpticalFlow::PRESET_MEDIUM);
        cv::Mat forward, backward;
        flow_engine->calc(first, second, forward);
        flow_engine->calc(second, first, backward);
        MotionResult output;
        output.width = width;
        output.height = height;
        output.forward_flow.resize(count);
        output.consistent_flow_mask.resize(count);
        std::vector<float> xs, ys;
        for (int y = 0; y < height; ++y) {
            const auto* row = forward.ptr<cv::Vec2f>(y);
            for (int x = 0; x < width; ++x) {
                const auto i = static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
                    static_cast<std::size_t>(x);
                const auto vector = row[x];
                output.forward_flow[i] = {vector[0], vector[1]};
                const auto u = static_cast<float>(x) + vector[0];
                const auto v = static_cast<float>(y) + vector[1];
                if (!(u >= 0 && v >= 0 && u < max_x && v < max_y)) {
                    continue;
                }
                const auto residual = vector + interpolate(backward, u, v);
                if (std::hypot(residual[0], residual[1]) <= options.consistency_threshold) {
                    output.consistent_flow_mask[i] = 1;
                    xs.push_back(vector[0]);
                    ys.push_back(vector[1]);
                }
            }
        }
        output.valid_flow_fraction = static_cast<double>(xs.size()) / static_cast<double>(count);
        if (xs.empty()) {
            return output;
        }
        output.global_translation = FlowVector{median(xs), median(ys)};
        const auto shift = *output.global_translation;
        const cv::Matx23f mapping{1, 0, shift.x, 0, 1, shift.y};
        cv::Mat aligned, residual;
        cv::warpAffine(second, aligned, mapping, first.size(), cv::INTER_LINEAR | cv::WARP_INVERSE_MAP);
        cv::absdiff(first, aligned, residual);
        output.translation_residual.resize(count);
        output.translation_valid_mask.resize(count);
        std::uint64_t sum = 0;
        std::size_t valid = 0;
        for (int y = 0; y < height; ++y) {
            const auto* row = residual.ptr<std::uint8_t>(y);
            for (int x = 0; x < width; ++x) {
                const auto i = static_cast<std::size_t>(y) * static_cast<std::size_t>(width) +
                    static_cast<std::size_t>(x);
                const float u = static_cast<float>(x) + shift.x;
                const float v = static_cast<float>(y) + shift.y;
                if (u >= 0 && v >= 0 && u <= max_x && v <= max_y) {
                    output.translation_valid_mask[i] = 1;
                    output.translation_residual[i] = row[x];
                    if (x >= region.x && y >= region.y && x < region.x + region.width && y < region.y + region.height) {
                        sum += row[x];
                        ++valid;
                    }
                }
            }
        }
        if (valid > 0) {
            output.region_mean_residual = static_cast<double>(sum) / static_cast<double>(valid);
        }
        return output;
    } catch (const cv::Exception& error) {
        throw Error(ErrorCode::decode, std::string("OpenCV optical flow failed: ") + error.what());
    }
}

void visit_motion(const std::filesystem::path& file, const MotionDecodeOptions& options,
    const MotionVisitor& visitor, std::stop_token stop) {
    if (options.analysis_dimension <= 0 || !visitor) {
        throw Error(ErrorCode::invalid_input, "Invalid motion decode options or visitor");
    }
    VideoFrame last;
    std::vector<std::uint8_t> pixels;
    const VideoDecodeOptions decode_options{options.stream_index, PixelFormat::gray8, options.analysis_dimension};
    visit_video_frames(file, decode_options, [&](const VideoFrame& frame) {
        if (frame.corrupt || frame.width < 16 || frame.height < 16) {
            pixels.clear();
            return true;
        }
        if (!pixels.empty() && frame.width == last.width && frame.height == last.height) {
            const GrayImageView previous{last.width, last.height, last.stride, pixels};
            const GrayImageView current{frame.width, frame.height, frame.stride, frame.pixels};
            const auto result = analyze_motion(previous, current, options.motion);
            if (!visitor(last.index, frame, result)) {
                return false;
            }
        }
        last = frame;
        last.pixels = {};
        pixels.assign(frame.pixels.begin(), frame.pixels.end());
        return true;
    }, stop);
}

std::optional<ProjectiveConsistency> measure_projective_consistency(std::span<const ProjectivePair> pairs) {
    if (pairs.size() < 3) {
        return {};
    }
    if (pairs.size() > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
        throw Error(ErrorCode::invalid_input, "Too many projective correspondences");
    }
    double scale = 0;
    for (const auto& pair : pairs) {
        for (const auto& [x, y] : {pair.object, pair.counterpart}) {
            if (!std::isfinite(x) || !std::isfinite(y)) {
                throw Error(ErrorCode::invalid_input, "Projective correspondence coordinates must be finite");
            }
            scale = std::max({scale, std::abs(x), std::abs(y)});
        }
    }
    if (scale == 0) {
        return {};
    }
    cv::Mat lines(static_cast<int>(pairs.size()), 3, CV_64F);
    std::vector<cv::Vec3d> midpoints;
    midpoints.reserve(pairs.size());
    for (std::size_t i = 0; i < pairs.size(); ++i) {
        const auto& p = pairs[i];
        const cv::Vec3d first(p.object.x / scale, p.object.y / scale, 1);
        const cv::Vec3d second(p.counterpart.x / scale, p.counterpart.y / scale, 1);
        const auto line = first.cross(second);
        const auto norm = std::hypot(line[0], line[1]);
        if (norm <= 1e-12) {
            throw Error(ErrorCode::invalid_input, "The points of a projective correspondence coincide");
        }
        auto* row = lines.ptr<double>(static_cast<int>(i));
        row[0] = line[0] / norm;
        row[1] = line[1] / norm;
        row[2] = line[2] / norm;
        midpoints.push_back((first + second) * 0.5);
    }
    cv::Mat singular, left, right;
    cv::SVD::compute(lines, singular, left, right);
    if (singular.at<double>(1) <= singular.at<double>(0) * 1e-10) {
        return {};
    }
    const auto* fit = right.ptr<double>(2);
    ProjectiveConsistency result;
    result.at_infinity = std::abs(fit[2]) < 1e-10;
    result.convergence = result.at_infinity ? Point2d{fit[0], fit[1]} :
        Point2d{fit[0] / fit[2] * scale, fit[1] / fit[2] * scale};
    result.errors_degrees.reserve(pairs.size());
    double sum = 0;
    for (std::size_t i = 0; i < pairs.size(); ++i) {
        const auto* line = lines.ptr<double>(static_cast<int>(i));
        const auto& midpoint = midpoints[i];
        const double x = fit[0] - fit[2] * midpoint[0];
        const double y = fit[1] - fit[2] * midpoint[1];
        const double cross = std::abs(line[0] * x + line[1] * y);
        const double dot = std::abs(line[1] * x - line[0] * y);
        const double error = std::atan2(cross, dot) * 180 / std::numbers::pi;
        result.errors_degrees.push_back(error);
        sum += error * error;
    }
    result.rms_error_degrees = std::sqrt(sum / static_cast<double>(pairs.size()));
    return result;
}

} // namespace cyvideolab
