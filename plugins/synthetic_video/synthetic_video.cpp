// Synthetic-video indicator for CyVideoLab, after D3 (Zheng et al., "D3: Training-Free AI-Generated
// Video Detection Using Second-Order Features", ICCV 2025, MIT licence). Frames sampled at 8 fps are
// encoded by a frozen vision backbone; generated video moves more smoothly than camera footage, so the
// spread of the second-order differences of consecutive embedding distances is lower.
//
// The backbone is the CLIP ViT-L/14 image encoder of the face-manipulation model CyVideoLab already
// verifies (yermandy/deepfake-detection, MIT). D3 is training-free and works with frozen encoders.

#include <cyvideolab/media.hpp>
#include <cyvideolab/plugin_abi.h>

#include <ATen/ops/from_blob.h>
#include <ATen/ops/stack.h>
#include <c10/core/InferenceMode.h>
#include <torch/csrc/jit/serialization/import.h>

#include <opencv2/imgproc.hpp>
#include <picosha2.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <istream>
#include <limits>
#include <locale>
#include <numeric>
#include <sstream>
#include <streambuf>
#include <string>
#include <string_view>
#include <vector>

namespace {

namespace lab = cyvideolab;

constexpr char model_sha256[] = "55c54d3f4d301ce07f0d08126fc4202572d20ea6952b039bc7a949a43714157d";
constexpr std::uint64_t model_size = 607308240;

constexpr char manifest[] = R"json({
    "id": "org.cyvideolab.synthetic_video",
    "name": "Synthetic video (D3)",
    "version": "1.0.0",
    "license": "MIT",
    "source": "plugins/synthetic_video/synthetic_video.cpp",
    "models": [{
        "id": "clip-face",
        "version": "2024",
        "download_url": "https://huggingface.co/yermandy/deepfake-detection/resolve/9a6857ec642deb57373c5437be803a199468b8c6/model.torchscript",
        "sha256": "55c54d3f4d301ce07f0d08126fc4202572d20ea6952b039bc7a949a43714157d",
        "byte_size": 607308240,
        "license": "MIT",
        "license_url": "https://huggingface.co/yermandy/deepfake-detection/blob/9a6857ec642deb57373c5437be803a199468b8c6/README.md",
        "source": "https://github.com/yermandy/deepfake-detection"
    }]
})json";

constexpr double sample_rate = 8.0;     // frames per second, as in D3
constexpr int window_frames = 16;       // two seconds per window
constexpr int max_windows = 6;
constexpr int input_size = 224;

struct Window {
    double start{}, end{};
    double score{};
};

// A read-only, seekable stream over verified bytes.
class MemoryBuffer final : public std::streambuf {
public:
    MemoryBuffer(const char* data, std::size_t size) {
        auto* begin = const_cast<char*>(data);
        setg(begin, begin, begin + size);
    }

protected:
    pos_type seekoff(off_type offset, std::ios_base::seekdir direction, std::ios_base::openmode which) override {
        if (!(which & std::ios_base::in)) return pos_type(off_type(-1));
        const off_type size = egptr() - eback();
        const off_type origin = direction == std::ios_base::beg ? 0 : direction == std::ios_base::cur ? gptr() - eback() : size;
        if ((offset > 0 && origin > size - offset) || origin + offset < 0) return pos_type(off_type(-1));
        setg(eback(), eback() + origin + offset, egptr());
        return pos_type(origin + offset);
    }
    pos_type seekpos(pos_type position, std::ios_base::openmode which) override {
        return seekoff(off_type(position), std::ios_base::beg, which);
    }
};

std::filesystem::path from_utf8(const char* text) {
    const std::string_view view(text);
    return std::filesystem::path(std::u8string(view.begin(), view.end()));
}

// Reads the weights once and checks that buffer, so the module parsed is the module verified.
torch::jit::Module load_encoder(const std::filesystem::path& file) {
    std::ifstream input(file, std::ios::binary);
    if (!input) throw std::runtime_error("Cannot open the CLIP weights");
    std::vector<char> bytes(static_cast<std::size_t>(model_size));
    input.read(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    if (static_cast<std::uint64_t>(input.gcount()) != model_size || input.peek() != std::char_traits<char>::eof())
        throw std::runtime_error("The CLIP weights have an unexpected size");
    if (picosha2::hash256_hex_string(bytes.begin(), bytes.end()) != model_sha256)
        throw std::runtime_error("The CLIP weights failed SHA-256 verification");
    MemoryBuffer buffer(bytes.data(), bytes.size());
    std::istream stream(&buffer);
    auto model = torch::jit::load(stream, c10::Device(c10::kCPU));
    model.eval();
    return model.attr("feature_extractor").toModule();
}

// Central crop of 90 % of the longer side, resized to 224 x 224, CLIP normalisation, CHW.
at::Tensor preprocess(const lab::VideoFrame& frame) {
    const cv::Mat rgb(frame.height, frame.width, CV_8UC3, const_cast<std::uint8_t*>(frame.pixels.data()), frame.stride);
    const int longer = std::max(frame.width, frame.height);
    const int crop = std::max(1, static_cast<int>(std::lround(longer * .9)));
    const int width = frame.width >= frame.height ? std::min(frame.width, crop) : frame.width;
    const int height = frame.height > frame.width ? std::min(frame.height, crop) : frame.height;
    const cv::Rect region((frame.width - width) / 2, (frame.height - height) / 2, width, height);
    cv::Mat resized;
    cv::resize(rgb(region), resized, {input_size, input_size}, 0, 0, cv::INTER_CUBIC);
    constexpr std::array means{.48145466F, .45782750F, .40821073F};
    constexpr std::array scales{.26862954F, .26130258F, .27577711F};
    std::vector<float> values(3 * input_size * input_size);
    for (int y = 0; y < input_size; ++y) {
        const auto* row = resized.ptr<std::uint8_t>(y);
        for (int x = 0; x < input_size; ++x)
            for (int c = 0; c < 3; ++c)
                values[(static_cast<std::size_t>(c) * input_size + y) * input_size + x] = (row[x * 3 + c] / 255.0F - means[c]) / scales[c];
    }
    return at::from_blob(values.data(), {3, input_size, input_size}, at::kFloat).clone();
}

double window_score(const at::Tensor& embeddings) {
    const auto contiguous = embeddings.contiguous();
    const auto rows = contiguous.size(0);
    const auto width = contiguous.size(1);
    const auto* data = contiguous.data_ptr<double>();
    std::vector<double> distances;
    for (int64_t i = 0; i + 1 < rows; ++i) {
        double sum = 0;
        for (int64_t k = 0; k < width; ++k) {
            const double delta = data[(i + 1) * width + k] - data[i * width + k];
            sum += delta * delta;
        }
        distances.push_back(std::sqrt(sum));
    }
    std::vector<double> second;
    for (std::size_t i = 0; i + 1 < distances.size(); ++i) second.push_back(distances[i + 1] - distances[i]);
    if (second.size() < 2) return std::numeric_limits<double>::quiet_NaN();
    const double mean = std::accumulate(second.begin(), second.end(), 0.0) / static_cast<double>(second.size());
    double variance = 0;
    for (const double value : second) variance += (value - mean) * (value - mean);
    return std::sqrt(variance / static_cast<double>(second.size()));
}

std::string number(double value) {
    std::ostringstream text;
    text.imbue(std::locale::classic());
    text << std::setprecision(std::numeric_limits<double>::max_digits10) << value;
    return text.str();
}

int32_t CYVIDEOLAB_PLUGIN_CALL analyze(const CyVideoLabPluginRequestV1* request) noexcept {
    if (!request || request->struct_size < sizeof(*request)) return 1;
    const auto send = [&](const std::string& json) {
        return request->publish_result(request->host_context, json.data(), static_cast<uint32_t>(json.size()));
    };
    const auto stopped = [&] { return request->stop_requested(request->host_context) != 0; };
    try {
        if (request->model_count < 1 || !request->models[0].path_utf8)
            return send(R"({"status":"unavailable","detail":"A model cache with CLIP weights is required."})");
        const auto video = from_utf8(request->video_path_utf8);
        const double start = std::isfinite(request->source_start_seconds) ? request->source_start_seconds : 0.0;
        const double duration = request->source_duration_seconds;
        if (!std::isfinite(duration) || duration < window_frames / sample_rate)
            return send(R"({"status":"insufficient_data","detail":"The video is shorter than one two-second window."})");
        c10::InferenceMode inference;
        auto encoder = load_encoder(from_utf8(request->models[0].path_utf8));

        const double span = window_frames / sample_rate;
        const int count = std::clamp(static_cast<int>(duration / span), 1, max_windows);
        const double step = count > 1 ? (duration - span) / (count - 1) : 0.0;
        std::vector<Window> windows;
        for (int w = 0; w < count && !stopped(); ++w) {
            const double from = start + step * w;
            std::vector<at::Tensor> frames;
            double next = from, last = from;
            lab::visit_video_frames_from(video, from, {std::nullopt, lab::PixelFormat::rgb24, 448},
                [&](const lab::VideoFrame& frame) {
                    if (stopped()) return false;
                    if (frame.pixels.empty() || frame.corrupt || !frame.presentation_time) return true;
                    const double time = frame.presentation_time->seconds();
                    if (time + 1e-6 < next) return true;
                    frames.push_back(preprocess(frame));
                    last = time;
                    next += 1.0 / sample_rate;
                    return static_cast<int>(frames.size()) < window_frames;
                });
            if (static_cast<int>(frames.size()) == window_frames) {
                const auto embeddings = encoder.forward({at::stack(frames)}).toTensor().to(at::kDouble);
                const double score = window_score(embeddings);
                if (std::isfinite(score)) windows.push_back({from, last, score});
            }
        }
        if (stopped()) return 1;
        if (windows.empty())
            return send(R"({"status":"insufficient_data","detail":"No complete two-second window could be decoded."})");
        std::vector<double> scores;
        for (const auto& window : windows) scores.push_back(window.score);
        std::ranges::sort(scores);
        const double median = scores[scores.size() / 2];

        std::ostringstream json;
        json.imbue(std::locale::classic());
        json << R"({"status":"completed","method":"d3_second_order_clip_vit_l14","method_version":"1",)"
             << R"("detail":"Lower values mean smoother motion between frames, as in generated video.",)"
             << R"("limitations":["Training-free statistic from D3 (ICCV 2025), evaluated on earlier generators; recent generators are not validated.",)"
             << R"("Static shots, slow pans, cuts and strong compression change the measurement.",)"
             << R"("Compare the value with camera footage of similar content; it is never a verdict on its own."],)"
             << R"("settings":[{"name":"sample_rate","value":)" << number(sample_rate) << R"(,"unit":"fps"},)"
             << R"({"name":"window_frames","value":)" << window_frames << R"(,"unit":"frames"}],)"
             << R"("summary":[{"name":"median_temporal_spread","value":)" << number(median) << R"(,"unit":"score"},)"
             << R"({"name":"windows","value":)" << windows.size() << R"(,"unit":"windows"}],"observations":[)";
        for (std::size_t i = 0; i < windows.size(); ++i) {
            const auto& window = windows[i];
            json << (i ? "," : "") << R"({"kind":"temporal_spread_window","alert":false,"start":{"seconds":)" << number(window.start)
                 << R"(},"end":{"seconds":)" << number(window.end) << R"(},"metrics":[{"name":"temporal_spread","value":)"
                 << number(window.score) << R"(,"unit":"score"}]})";
        }
        json << "]}";
        return send(json.str());
    } catch (const std::exception& error) {
        std::string detail = error.what();
        detail = detail.substr(0, detail.find('\n'));
        std::ranges::replace(detail, '"', '\'');
        std::ranges::replace(detail, '\\', '/');
        std::erase_if(detail, [](char ch) { return static_cast<unsigned char>(ch) < 0x20; });
        if (detail.size() > 300) detail.resize(300);
        return send(R"({"status":"failed","detail":")" + detail + "\"}");
    } catch (...) {
        return 1;
    }
}

const CyVideoLabPluginV1 api{sizeof(CyVideoLabPluginV1), CYVIDEOLAB_PLUGIN_ABI_V1, manifest, sizeof(manifest) - 1, analyze};

} // namespace

extern "C" CYVIDEOLAB_PLUGIN_EXPORT const CyVideoLabPluginV1* CYVIDEOLAB_PLUGIN_CALL cyvideolab_plugin_v1(void) {
    return &api;
}
