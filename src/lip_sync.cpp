#include <cyvideolab/face_forensics.hpp>
#include <cyvideolab/signals.hpp>

#include "face_crop.hpp"

#include <opencv2/dnn.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <map>
#include <ranges>

namespace cyvideolab {
namespace {

std::span<const SignalSample> between(std::span<const SignalSample> input, double first, double last) {
    const auto begin = std::ranges::lower_bound(input, first, {}, &SignalSample::time);
    return {begin, std::ranges::upper_bound(begin, input.end(), last, {}, &SignalSample::time)};
}

double range(std::span<const SignalSample> signal) {
    if (signal.empty()) {
        return 0;
    }
    const auto [low, high] = std::ranges::minmax_element(signal, {}, &SignalSample::value);
    return high->value - low->value;
}

void mark_consistent_delays(std::span<LipSyncObservation> track, const LipSyncOptions& options) {
    std::size_t first = 0;
    while (first < track.size()) {
        const double lag = track[first].audio_delay_seconds;
        if (std::abs(lag) < options.alarm_lag_seconds) {
            ++first;
            continue;
        }
        std::size_t last = first + 1;
        while (last < track.size() &&
            track[last].start_seconds - track[last - 1].start_seconds <= options.step_seconds + 1e-8 &&
            std::abs(track[last].audio_delay_seconds) >= options.alarm_lag_seconds &&
            std::signbit(lag) == std::signbit(track[last].audio_delay_seconds) &&
            std::abs(track[last].audio_delay_seconds - lag) <= options.agreement_tolerance_seconds + 1e-8) {
            ++last;
        }
        if (last - first >= options.minimum_agreeing_windows) {
            for (auto& window : track.subspan(first, last - first)) {
                window.delay_detected = true;
            }
        }
        first = last;
    }
}

std::optional<double> mouth_opening(cv::dnn::Net& network, const cv::Mat& rgb) {
    constexpr int size = 256;
    cv::Mat scaled;
    rgb.convertTo(scaled, CV_32F, 1.0 / 255);
    const int shape[]{1, size, size, 3};
    const cv::Mat tensor(4, shape, CV_32F, scaled.ptr<float>());
    std::vector<cv::Mat> outputs;
    const std::vector<cv::String> names{"Identity", "Identity_1"};
    network.setInput(tensor);
    network.forward(outputs, names);
    if (outputs.size() != 2 || outputs[0].total() != 1434 || outputs[1].total() != 1 ||
        outputs[0].type() != CV_32F || outputs[1].type() != CV_32F || !outputs[0].isContinuous()) {
        throw Error(ErrorCode::decode, "Unexpected Face Mesh output shapes");
    }
    const auto presence_logit = outputs[1].ptr<float>()[0];
    if (!(presence_logit >= 0)) {
        return {};
    }
    const auto* landmarks = outputs[0].ptr<float>();
    const auto distance = [&](std::size_t a, std::size_t b) {
        return std::hypot(static_cast<double>(landmarks[3*a] - landmarks[3*b]),
                          static_cast<double>(landmarks[3*a+1] - landmarks[3*b+1]));
    };
    const double width = distance(78, 308);
    const double opening = distance(13, 14) / width;
    return width > 10 && std::isfinite(opening) && opening <= 1.5 ? std::optional(opening) : std::nullopt;
}

} // namespace

ModelSpec face_landmark_model() {
    constexpr auto root = "https://huggingface.co/naklitechie/face-landmarks-onnx";
    constexpr auto revision = "575c33816c840c5b156398adb485e4f8d138adc2";
    return {
        "mediapipe-face-mesh", "v2", std::string(root) + "/resolve/" + revision + "/face_landmarks.onnx",
        "f38c3321ceffbc9e95103480ad38cc3f52e7e1bde2bcee7cd9355d0b9138ac0c", 4920995, "Apache-2.0",
        std::string(root) + "/blob/" + revision + "/LICENSE",
        "https://github.com/google-ai-edge/mediapipe"
    };
}

LipSyncResult analyze_lip_sync(const std::filesystem::path& file, const ModelCache& cache,
    const LipSyncOptions& options, std::stop_token stop) {
    if (!std::isfinite(options.window_seconds) || options.window_seconds < 1 ||
        !std::isfinite(options.step_seconds) || options.step_seconds <= 0 || options.step_seconds > options.window_seconds ||
        !std::isfinite(options.maximum_lag_seconds) || options.maximum_lag_seconds <= 0 ||
        options.maximum_lag_seconds >= options.window_seconds / 2 ||
        !(options.minimum_correlation > 0 && options.minimum_correlation <= 1) ||
        !(options.alarm_lag_seconds > 0 && options.alarm_lag_seconds <= options.maximum_lag_seconds) ||
        options.minimum_agreeing_windows == 0 ||
        !(options.agreement_tolerance_seconds > 0 && options.agreement_tolerance_seconds <= options.maximum_lag_seconds)) {
        throw Error(ErrorCode::invalid_input, "Invalid lip-sync analysis parameters");
    }
    const auto model = face_landmark_model();
    const auto weights = cache.find(model, stop);
    if (!weights) {
        return {AnalysisStatus::unavailable, {}};
    }
    const auto media = inspect_media(file, stop);
    if (!std::ranges::any_of(media.streams, [](const auto& stream) { return stream.kind == StreamKind::audio; })) {
        return {};
    }
    std::vector<SignalSample> audio;
    visit_audio_frames(file, [&](const AudioFrame& frame) {
        if (auto envelope = audio_rms(frame); envelope && (audio.empty() || envelope->time > audio.back().time)) {
            envelope->value = std::log1p(envelope->value * 100);
            audio.push_back(*envelope);
        }
        return true;
    }, options.audio_stream_index, stop);
    if (audio.size() < 2 || range(audio) < .1) {
        return {};
    }
    std::ifstream stream(*weights, std::ios::binary);
    std::vector<char> bytes(static_cast<std::size_t>(model.byte_size));
    if (!stream.read(bytes.data(), static_cast<std::streamsize>(bytes.size()))) {
        throw Error(ErrorCode::io, "Cannot read cached Face Mesh weights");
    }
    std::map<std::uint64_t, std::vector<SignalSample>> apertures;
    try {
        auto network = cv::dnn::readNetFromONNX(bytes.data(), bytes.size());
        visit_faces(file, cache, options.tracking, [&](const VideoFrame& frame, std::span<const TrackedFace> faces) {
            if (!frame.presentation_time) {
                return true;
            }
            const double time = frame.presentation_time->seconds();
            for (const auto& face : faces) {
                if (stop.stop_requested()) {
                    throw Error(ErrorCode::cancelled, "Lip-sync analysis cancelled");
                }
                if ((options.track_id && *options.track_id != face.track_id) ||
                    face.box.width < 48 || face.box.height < 48) {
                    continue;
                }
                const auto opening = mouth_opening(network, detail::crop_face(frame, face, 256, 1.25, true));
                if (opening) {
                    auto& track = apertures[face.track_id];
                    if (track.empty() || track.back().time < time) {
                        track.push_back({time, *opening});
                    }
                }
            }
            return true;
        }, stop);
    } catch (const cv::Exception& error) {
        throw Error(ErrorCode::decode, std::string("Face Mesh inference failed: ") + error.what());
    }

    LipSyncResult result;
    SyncOptions settings;
    settings.max_offset_seconds = options.maximum_lag_seconds;
    settings.minimum_overlap_seconds = options.window_seconds * .65;
    for (const auto& [id, mouth] : apertures) {
        const auto track_start = result.observations.size();
        for (double first = mouth.front().time; first + options.window_seconds <= mouth.back().time + 1e-9;) {
            if (stop.stop_requested()) {
                throw Error(ErrorCode::cancelled, "Lip-sync analysis cancelled");
            }
            const double last = first + options.window_seconds;
            const auto window = between(mouth, first, last);
            const auto sound = between(audio, first - options.maximum_lag_seconds, last + options.maximum_lag_seconds);
            if (range(window) >= .025 && range(sound) >= .10) {
                const auto measurement = estimate_activity_offset(window, sound, settings);
                if (measurement && measurement->correlation >= options.minimum_correlation) {
                    result.observations.push_back({id, first, last, measurement->audio_delay_seconds,
                        measurement->correlation, measurement->overlap_seconds, false});
                }
            }
            const double next = first + options.step_seconds;
            if (next <= first) {
                break;
            }
            first = next;
        }
        mark_consistent_delays(std::span(result.observations).subspan(track_start), options);
    }
    if (!result.observations.empty()) {
        result.status = AnalysisStatus::completed;
    }
    return result;
}

} // namespace cyvideolab
