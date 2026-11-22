#include <cyvideolab/face_forensics.hpp>

#include "face_crop.hpp"

#include <ATen/core/TensorBody.h>
#include <ATen/ops/from_blob.h>
#include <c10/core/InferenceMode.h>
#include <torch/csrc/jit/serialization/import.h>

#include <array>
#include <cmath>
#include <fstream>
#include <map>

namespace cyvideolab {

ModelSpec face_swap_model() {
    constexpr auto root = "https://huggingface.co/yermandy/deepfake-detection";
    constexpr auto revision = "9a6857ec642deb57373c5437be803a199468b8c6";
    return {
        "clip-face", "2024", std::string(root) + "/resolve/" + revision + "/model.torchscript",
        "55c54d3f4d301ce07f0d08126fc4202572d20ea6952b039bc7a949a43714157d", 607308240, "MIT",
        std::string(root) + "/blob/" + revision + "/README.md",
        "https://github.com/yermandy/deepfake-detection"
    };
}

void visit_face_swap_observations(const std::filesystem::path& file, const ModelCache& cache,
    const FaceSwapOptions& options, const FaceSwapVisitor& visitor, std::stop_token stop) {
    if (!visitor || !std::isfinite(options.sample_interval_seconds) || options.sample_interval_seconds <= 0 ||
        !(options.score_threshold >= 0 && options.score_threshold <= 1) || options.minimum_face_pixels <= 0) {
        throw Error(ErrorCode::invalid_input, "Invalid face-swap analysis parameters");
    }
    const auto weights = cache.find(face_swap_model(), stop);
    if (!weights) {
        throw Error(ErrorCode::unsupported, "Download the face-swap model before starting analysis");
    }
    std::ifstream stream(*weights, std::ios::binary);
    if (!stream) {
        throw Error(ErrorCode::io, "Cannot open cached face-swap weights");
    }
    try {
        c10::InferenceMode inference;
        auto detector = torch::jit::load(stream, c10::Device(c10::kCPU));
        detector.eval();
        constexpr int size = 224;
        constexpr std::array means{.48145466F, .45782750F, .40821073F};
        constexpr std::array scales{.26862954F, .26130258F, .27577711F};
        std::vector<float> values(3 * size * size);
        std::map<std::uint64_t, double> last_sample;
        visit_faces(file, cache, options.tracking, [&](const VideoFrame& frame, std::span<const TrackedFace> faces) {
            if (!frame.presentation_time) {
                return true;
            }
            const double time = frame.presentation_time->seconds();
            for (const auto& face : faces) {
                if (stop.stop_requested()) {
                    throw Error(ErrorCode::cancelled, "Face-swap analysis cancelled");
                }
                const auto previous = last_sample.find(face.track_id);
                if (face.box.width < static_cast<float>(options.minimum_face_pixels) ||
                    face.box.height < static_cast<float>(options.minimum_face_pixels) ||
                    (previous != last_sample.end() && time - previous->second < options.sample_interval_seconds - 1e-9)) {
                    continue;
                }
                const auto rgb = detail::crop_face(frame, face, size, 1.30, false);
                for (int y = 0; y < size; ++y) {
                    const auto* row = rgb.ptr<cv::Vec3b>(y);
                    for (int x = 0; x < size; ++x) {
                        for (std::size_t c = 0; c < means.size(); ++c) {
                            const auto i = (c * size + static_cast<std::size_t>(y)) * size + static_cast<std::size_t>(x);
                            values[i] = (static_cast<float>(row[x][static_cast<int>(c)]) / 255 - means[c]) / scales[c];
                        }
                    }
                }
                const auto input = at::from_blob(values.data(), {1, 3, size, size}, at::TensorOptions().dtype(at::kFloat))
                    .to(at::kBFloat16);
                const auto output = detector.forward({input}).toTensor();
                if (output.dim() != 2 || output.size(0) != 1 || output.size(1) != 2) {
                    throw Error(ErrorCode::decode, "Unexpected face-swap model output");
                }
                const double score = output.to(at::kFloat).softmax(1)[0][1].item<double>();
                if (!std::isfinite(score)) {
                    throw Error(ErrorCode::decode, "The face-swap model returned a non-finite score");
                }
                last_sample[face.track_id] = time;
                if (!visitor({face.track_id, frame.index, *frame.presentation_time, face.box,
                    frame.width, frame.height, score, score >= options.score_threshold})) {
                    return false;
                }
            }
            return true;
        }, stop);
    } catch (const c10::Error& error) {
        throw Error(ErrorCode::decode, std::string("Face-swap model inference failed: ") + error.what_without_backtrace());
    } catch (const cv::Exception& error) {
        throw Error(ErrorCode::decode, std::string("Face-swap input preparation failed: ") + error.what());
    }
}

} // namespace cyvideolab
