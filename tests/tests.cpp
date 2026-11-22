#include <cyvideolab/cyvideolab.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <iostream>
#include <numbers>
#include <random>

namespace c = cyvideolab;
namespace fs = std::filesystem;

void require(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

template<class Action>
void expect_error(c::ErrorCode code, const Action& action) {
    try {
        action();
    } catch (const c::Error& error) {
        require(error.code() == code, error.what());
        return;
    }
    throw std::runtime_error("Expected a CyVideoLab error");
}

void test_cache(const fs::path& directory) {
    const c::ModelSpec model{"fixture", "1", "https://example.com/fixture",
        "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", 3, "MIT",
        "https://example.com/license", "https://example.com/source"};
    const c::ModelCache cache(directory);
    if (const auto existing = cache.find(model)) {
        fs::remove(*existing);
    }
    require(!cache.find(model), "Model should start absent");
    expect_error(c::ErrorCode::integrity, [&] {
        (void)cache.download(model, [](const auto&, const auto& write, auto) {
            constexpr std::array<std::uint8_t, 3> bytes{'x', 'y', 'z'};
            write(bytes);
        });
    });
    require(!cache.find(model), "A model with an incorrect SHA-256 was published");
    const auto transport = [](const auto&, const auto& write, auto) {
        constexpr std::array<std::uint8_t, 3> bytes{'a', 'b', 'c'};
        write(std::span(bytes).first(1));
        write(std::span(bytes).last(2));
    };
    const auto file = cache.download(model, transport);
    require(cache.find(model) == file && c::sha256_file(file) == model.sha256, "Verified model must be reusable");
    require(cache.download(model, {}) == file, "Cached model should skip the transport");
    std::ofstream(file, std::ios::binary | std::ios::trunc) << "bad";
    require(!cache.find(model), "Cache must detect altered weights");
    require(cache.download(model, transport) == file, "Cache must replace altered weights");
    std::stop_source stop;
    stop.request_stop();
    expect_error(c::ErrorCode::cancelled, [&] { (void)cache.find(model, stop.get_token()); });

    fs::create_directories(directory);
    const auto broken = directory / "invalid.mp4";
    {
        std::ofstream stream(broken, std::ios::binary);
        constexpr std::array<char, 8> bad{'\0', '\0', '\0', 40, 'f', 't', 'y', 'p'};
        stream.write(bad.data(), bad.size());
    }
    expect_error(c::ErrorCode::invalid_input, [&] { (void)c::inspect_container(broken); });
}

void test_signals() {
    constexpr std::array eyes{
        c::SignalSample{0.0, .28}, c::SignalSample{.04, .16}, c::SignalSample{.08, .10},
        c::SignalSample{.12, .25}, c::SignalSample{.16, .14}, c::SignalSample{1.0, .27}
    };
    const auto blinks = c::detect_blinks(eyes);
    require(blinks.size() == 1 && blinks.front().minimum_opening == .10, "Measured blink or gap handling is incorrect");
    std::vector<c::RgbSample> colors;
    std::vector<c::SignalSample> mouth, audio;
    for (int i = 0; i <= 360; ++i) {
        const double t = i / 30.0;
        colors.push_back({t, 125, 100 + 2 * std::sin(2 * std::numbers::pi * 1.25 * t), 85});
    }
    for (int i = 0; i <= 250; ++i) {
        const double t = i / 50.0;
        const double activity = std::sin(6 * t) + std::cos(3.5 * t) + std::sin(1.7 * t);
        mouth.push_back({t, activity});
        audio.push_back({t + .16, activity});
    }
    const auto pulse = c::estimate_pulse(colors);
    require(pulse && std::abs(pulse->bpm - 75) < 2, "Wrong optical frequency for synthetic RGB signal");
    const auto sync = c::estimate_activity_offset(mouth, audio);
    require(sync && std::abs(sync->audio_delay_seconds - .16) < .01 && sync->correlation > .99,
        "Wrong alignment for shifted activity signals");
}

void test_compression() {
    std::vector<c::CompressionSample> original;
    std::vector<c::CompressionSample> edited;
    for (std::uint64_t i = 0; i < 800; ++i) {
        const auto type = i % 91 == 0 ? c::PictureType::i :
            i % 3 == 1 ? c::PictureType::b : c::PictureType::p;
        const double value = 100 + static_cast<double>((i * 73) % 37) * .1;
        original.push_back({i, {}, type, value});
        edited.push_back({i, {}, type, i % 23 == 5 ? value * 4 : value});
    }
    const auto control = c::detect_double_compression(original);
    require(control.status == c::AnalysisStatus::completed && control.candidates.empty(),
        "A single GOP cadence produced a false history");
    const auto result = c::detect_double_compression(edited);
    require(!result.candidates.empty() && result.candidates.front().period_frames == 23 &&
        result.candidates.front().phase_frames == 5, "Displaced historical GOP was not found");
    require(c::detect_double_compression(std::span(original).first(2)).status == c::AnalysisStatus::insufficient_data,
        "A short excerpt should not be classified as single-encoded");
}

#if CYVIDEOLAB_HAS_OPTICAL_FLOW
void test_motion() {
    constexpr int width = 160, height = 120, dx = 7, dy = 3;
    std::vector<std::uint8_t> first(width * height), second(width * height);
    std::mt19937 random(12);
    for (auto& pixel : first) {
        pixel = static_cast<std::uint8_t>(random() % 180U + 30U);
    }
    for (int y = dy; y < height; ++y) {
        for (int x = dx; x < width; ++x) {
            second[y * width + x] = first[(y - dy) * width + x - dx];
        }
    }
    const c::GrayImageView a{width, height, width, first}, b{width, height, width, second};
    const c::MotionOptions options{c::Rect{32, 32, 90, 55}, 1.5F};
    const auto aligned = c::analyze_motion(a, b, options);
    require(aligned.global_translation && std::abs(aligned.global_translation->x - dx) < .5F &&
        std::abs(aligned.global_translation->y - dy) < .5F && aligned.valid_flow_fraction > .7,
        "Known synthetic camera translation was lost");
    for (int y = 40; y < 75; ++y) {
        std::fill_n(second.begin() + y * width + 50, 50, std::uint8_t{0});
    }
    const auto edited = c::analyze_motion(a, b, options);
    require(aligned.region_mean_residual && edited.region_mean_residual &&
        *edited.region_mean_residual > *aligned.region_mean_residual + 20,
        "Localized difference must remain visible after motion compensation");
    constexpr std::array pairs{
        c::ProjectivePair{{20, 0}, {15, 5}},
        c::ProjectivePair{{0, 10}, {5, 10}},
        c::ProjectivePair{{10, 20}, {10, 15}},
        c::ProjectivePair{{0, 0}, {5, 5}},
    };
    const auto fit = c::measure_projective_consistency(pairs);
    require(fit && !fit->at_infinity && fit->rms_error_degrees < 1e-6 &&
        std::abs(fit->convergence.x - 10) < 1e-6 && std::abs(fit->convergence.y - 10) < 1e-6,
        "Known geometric convergence was lost");
    constexpr std::array parallel{
        c::ProjectivePair{{0, 0}, {10, 0}},
        c::ProjectivePair{{0, 10}, {10, 10}},
        c::ProjectivePair{{0, 20}, {10, 20}},
    };
    const auto direction = c::measure_projective_consistency(parallel);
    require(direction && direction->at_infinity && direction->rms_error_degrees < 1e-6,
        "Parallel correspondences must converge at infinity");
}
#endif

void test_media(const fs::path& fixtures) {
    for (const auto* name : {"cut.mp4", "cut.mov", "cut.mkv"}) {
        const auto file = fixtures / name;
        const auto info = c::inspect_media(file);
        const auto structure = c::inspect_container(file);
        require(info.streams.size() == 2 && info.streams[0].width == 160, "Incorrect media stream information");
        require(!structure.elements.empty() && !structure.truncated, "Incomplete container inspection");
        require(c::inspect_container(file, {1}).truncated, "Element limit must be reported");
        const auto software = c::software_traces(info, &structure);
        require(!software.empty(), "Expected an encoder or muxing tag");
        if (structure.kind == c::ContainerKind::matroska) {
            require(std::ranges::any_of(software, [](const auto& tag) { return tag.location.starts_with("MuxingApp@"); }),
                "Matroska muxer information was not found");
        }
        unsigned packets = 0;
        bool separate_pts_dts = false;
        c::visit_packets(file, [&](const c::PacketInfo& packet) {
            ++packets;
            require(packet.stream_index == 0 && packet.byte_size > 0, "Unexpected packet stream");
            separate_pts_dts |= packet.pts && packet.dts && packet.pts->ticks != packet.dts->ticks;
            return true;
        }, 0);
        require(packets == 60 && separate_pts_dts, "Missing packets or presentation versus decoding timestamps");
        bool b_frame = false;
        unsigned frames = 0;
        std::optional<double> previous;
        c::visit_video_frames(file, {0, c::PixelFormat::rgb24, 80}, [&](const c::VideoFrame& frame) {
            require(frame.presentation_time && frame.width == 80 && frame.height == 48 &&
                frame.pixels.size() == 80 * 48 * 3, "Invalid RGB frame or presentation time");
            const double time = frame.presentation_time->seconds();
            require(!previous || time > *previous, "Decoded frames must be in presentation order");
            previous = time;
            b_frame |= frame.picture_type == c::PictureType::b;
            require(c::sample_rgb_region(frame, {8, 8, 10, 10}).has_value(), "Cannot sample an RGB region");
            ++frames;
            return true;
        });
        require(frames == 60 && b_frame, "Video decoder must flush all B-frames");
        unsigned audio_frames = 0;
        c::visit_audio_frames(file, [&](const c::AudioFrame& audio) {
            require(audio.sample_rate == 48000 && audio.channels == 1 && c::audio_rms(audio).has_value(),
                "Decoded audio layout or samples are invalid");
            return ++audio_frames < 3;
        });
        require(audio_frames == 3, "A visitor requesting early stop was ignored");
        std::uint64_t gop_frames = 0;
        c::visit_gops(file, [&](const c::GopInfo& gop) {
            gop_frames += gop.i_frames + gop.p_frames + gop.b_frames + gop.other_frames;
            return true;
        });
        require(gop_frames == 60, "GOP traversal lost frames");
        bool freeze = false, duplicate = false;
        unsigned cuts = 0;
        const auto summary = c::analyze_timeline(file, {}, [&](const c::TimelineEvent& event) {
            if (event.kind == c::TimelineEventKind::scene_change) {
                require(event.end && std::abs(event.end->seconds() - 1.24) < .06,
                    "A cut must follow the image transition, not an unrelated GOP boundary");
                ++cuts;
            }
            freeze |= event.kind == c::TimelineEventKind::freeze;
            duplicate |= event.kind == c::TimelineEventKind::exact_duplicate;
        });
        require(summary.frames_analyzed == 60 && summary.key_frames > 1 && cuts == 1 && freeze && duplicate,
            "Expected one cut, multiple key frames, freezes and identical images");
    }
    bool gap = false;
    (void)c::analyze_timeline(fixtures / "gap.mp4", {}, [&](const c::TimelineEvent& event) {
        gap |= event.kind == c::TimelineEventKind::presentation_gap && event.measurement > .35;
    });
    require(gap, "Expected a time gap in the variable-rate fixture");
    require(c::analyze_double_compression(fixtures / "gap.mp4").status == c::AnalysisStatus::unavailable,
        "Non-H.264 file should report an unavailable double-compression measurement");
    unsigned after_seek = 0;
    std::optional<double> first_seek_time;
    c::visit_video_frames_from(fixtures / "cut.mp4", 1.72, {0, c::PixelFormat::rgb24, 80},
        [&](const c::VideoFrame& frame) {
            require(frame.presentation_time.has_value() && !frame.pixels.empty(), "A sought frame is incomplete");
            const double time = frame.presentation_time->seconds();
            if (!first_seek_time) first_seek_time = time;
            ++after_seek;
            return time < 1.72;
        });
    require(first_seek_time && *first_seek_time > .92 && *first_seek_time <= 1.72 && after_seek < 25,
        "Seeking a GOP must skip the earlier video frames");
    bool audio_seek = false;
    c::visit_audio_frames_from(fixtures / "cut.mp4", 1.5, [&](const c::AudioFrame& frame) {
        audio_seek = frame.pts && frame.pts->seconds() > 1.43 && frame.pts->seconds() < 1.56 &&
            !frame.interleaved_samples.empty();
        return false;
    });
    require(audio_seek, "Audio timestamps must remain on the original presentation clock after seeking");
#if CYVIDEOLAB_HAS_OPTICAL_FLOW
    unsigned pairs = 0;
    c::visit_motion(fixtures / "gap.mp4", {0, 80, {}}, [&](auto previous, const auto& frame, const auto& motion) {
        require(frame.index == previous + 1 && motion.width == frame.width, "Wrong frame pair for motion visit");
        return ++pairs < 2;
    });
    require(pairs == 2, "Motion visitor failed to stop early");
    unsigned removals = 0;
    c::visit_object_removal_candidates(fixtures / "object_present.mkv", {}, [&](const auto&) {
        ++removals;
        return true;
    });
    require(removals == 0, "Continuous movement was misidentified as removal");
    c::visit_object_removal_candidates(fixtures / "object_removed.mkv", {}, [&](const auto& hit) {
        require(hit.first_missing_frame >= 9 && hit.first_missing_frame <= 11 &&
            hit.region.x >= 53 && hit.region.x <= 73 && hit.confirmed_through_frame > hit.first_missing_frame,
            "Incorrect disappearance time, location or confirmation");
        ++removals;
        return true;
    });
    require(removals == 1, "The disappearing object was not located");
#endif
}

int main(int argc, char** argv) try {
    require(argc >= 2, "Expected a test cache directory");
    if (argc == 2) {
        test_cache(argv[1]);
        test_signals();
        test_compression();
#if CYVIDEOLAB_HAS_OPTICAL_FLOW
        test_motion();
#endif
    } else {
        test_media(argv[2]);
    }
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
