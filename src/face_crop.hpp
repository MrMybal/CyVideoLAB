#pragma once

#include <cyvideolab/faces.hpp>

#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace cyvideolab::detail {

inline cv::Mat crop_face(const VideoFrame& frame, const TrackedFace& face, int size, double padding,
                         bool align_eyes) {
    const cv::Mat input(frame.height, frame.width, CV_8UC3,
        const_cast<std::uint8_t*>(frame.pixels.data()), frame.stride);
    const cv::Point2f center(face.box.x + face.box.width * .5F, face.box.y + face.box.height * .5F);
    const double angle = align_eyes ? std::atan2(
        static_cast<double>(face.left_eye.y - face.right_eye.y),
        static_cast<double>(face.left_eye.x - face.right_eye.x)) * 180 / std::numbers::pi : 0;
    const double scale = size / (std::max(face.box.width, face.box.height) * padding);
    cv::Mat transform = cv::getRotationMatrix2D(center, angle, scale);
    transform.at<double>(0, 2) += size * .5 - static_cast<double>(center.x);
    transform.at<double>(1, 2) += size * .5 - static_cast<double>(center.y);
    cv::Mat crop;
    cv::warpAffine(input, crop, transform, {size, size}, cv::INTER_CUBIC, cv::BORDER_REPLICATE);
    return crop;
}

} // namespace cyvideolab::detail
