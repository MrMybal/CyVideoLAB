#include <cyvideolab/faces.hpp>

#include <opencv2/imgproc.hpp>
#include <opencv2/objdetect/face.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>

namespace cyvideolab {
namespace {

struct Track {
    std::uint64_t id;
    FaceBox box;
    std::uint64_t observed;
};

float intersection_over_union(const FaceBox& a, const FaceBox& b) {
    const float w = std::max(0.0F, std::min(a.x + a.width, b.x + b.width) - std::max(a.x, b.x));
    const float h = std::max(0.0F, std::min(a.y + a.height, b.y + b.height) - std::max(a.y, b.y));
    const float overlap = w * h;
    return overlap / (a.width * a.height + b.width * b.height - overlap);
}

} // namespace

ModelSpec yunet_model() {
    constexpr auto revision = "f12e12798e8314f7c074a6656816c048dcc95b7a";
    const auto root = std::string("https://github.com/opencv/opencv_zoo/tree/") + revision +
        "/models/face_detection_yunet";
    return {
        "opencv-yunet", "2023mar",
        std::string("https://media.githubusercontent.com/media/opencv/opencv_zoo/") + revision +
            "/models/face_detection_yunet/face_detection_yunet_2023mar.onnx",
        "8f2383e4dd3cfbb4553ea8718107fc0423210dc964f9f4280604804ed2552fa4",
        232589, "MIT",
        std::string("https://github.com/opencv/opencv_zoo/blob/") + revision +
            "/models/face_detection_yunet/LICENSE",
        root
    };
}

void visit_faces(const std::filesystem::path& file, const ModelCache& cache,
    const FaceTrackingOptions& options, const FaceVisitor& visitor, std::stop_token stop) {
    if (options.analysis_dimension <= 0 ||
        !(options.score_threshold > 0 && options.score_threshold <= 1) ||
        !(options.minimum_track_iou > 0 && options.minimum_track_iou <= 1) || !visitor) {
        throw Error(ErrorCode::invalid_input, "Invalid face-tracking options or visitor");
    }
    const auto model = yunet_model();
    const auto model_file = cache.find(model, stop);
    if (!model_file) {
        throw Error(ErrorCode::unsupported, "Download the verified YuNet model before starting face tracking");
    }
    std::ifstream stream(*model_file, std::ios::binary);
    std::vector<unsigned char> weights(static_cast<std::size_t>(model.byte_size));
    if (!stream.read(reinterpret_cast<char*>(weights.data()), static_cast<std::streamsize>(weights.size()))) {
        throw Error(ErrorCode::io, "Reading YuNet model failed");
    }
    std::uint64_t next_track_id = 0;
    std::vector<Track> tracks;
    cv::Size last_size;
    try {
        const auto detector = cv::FaceDetectorYN::create("onnx", weights, {}, cv::Size(320, 320),
            options.score_threshold);
        const VideoDecodeOptions decode_options{options.stream_index, PixelFormat::rgb24, options.analysis_dimension};
        visit_video_frames(file, decode_options, [&](const VideoFrame& frame) {
            const cv::Size input_size(frame.width, frame.height);
            if (input_size != last_size) {
                tracks.clear();
                detector->setInputSize(input_size);
                last_size = input_size;
            }
            std::vector<TrackedFace> faces;
            if (frame.corrupt) {
                return visitor(frame, faces);
            }
            std::erase_if(tracks, [&](const Track& track) {
                return frame.index - track.observed > std::uint64_t{options.maximum_missed_frames} + 1;
            });
            const cv::Mat rgb(frame.height, frame.width, CV_8UC3,
                const_cast<std::uint8_t*>(frame.pixels.data()), frame.stride);
            cv::Mat bgr;
            cv::cvtColor(rgb, bgr, cv::COLOR_RGB2BGR);
            cv::Mat detections;
            detector->detect(bgr, detections);
            for (int i = 0; i < detections.rows; ++i) {
                const auto* row = detections.ptr<float>(i);
                const std::span values(row, 15);
                if (!std::ranges::all_of(values, [](float value) { return std::isfinite(value); })
                    || row[2] <= 0 || row[3] <= 0) {
                    continue;
                }
                const FaceBox box{row[0], row[1], row[2], row[3]};
                auto best = tracks.end();
                float best_overlap = options.minimum_track_iou;
                for (auto candidate = tracks.begin(); candidate != tracks.end(); ++candidate) {
                    if (candidate->observed == frame.index) {
                        continue;
                    }
                    const auto overlap = intersection_over_union(box, candidate->box);
                    if (overlap >= best_overlap) {
                        best = candidate;
                        best_overlap = overlap;
                    }
                }
                std::uint64_t assigned_id{};
                if (best == tracks.end()) {
                    assigned_id = next_track_id++;
                    tracks.push_back({assigned_id, box, frame.index});
                } else {
                    assigned_id = best->id;
                    best->box = box;
                    best->observed = frame.index;
                }
                faces.push_back({assigned_id, box, {row[4], row[5]}, {row[6], row[7]}, {row[8], row[9]},
                    {row[10], row[11]}, {row[12], row[13]}, row[14]});
            }
            return visitor(frame, faces);
        }, stop);
    } catch (const cv::Exception& error) {
        throw Error(ErrorCode::decode, std::string("OpenCV YuNet failed: ") + error.what());
    }
}

} // namespace cyvideolab
