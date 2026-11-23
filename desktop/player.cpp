#include "player.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>

namespace desktop {

namespace fs = std::filesystem;
namespace lab = cyvideolab;

namespace {

char picture_letter(lab::PictureType type) {
    switch (type) {
    case lab::PictureType::i: return 'I';
    case lab::PictureType::p: return 'P';
    case lab::PictureType::b: return 'B';
    case lab::PictureType::other: return 'S';
    case lab::PictureType::unknown: break;
    }
    return '?';
}

} // namespace

Player::Player(SDL_Renderer* renderer, bool audio_available)
    : renderer_(renderer), audio_available_(audio_available) {}

Player::~Player() {
    video_worker_.request_stop();
    audio_worker_.request_stop();
    stop_video();
    stop_audio();
    SDL_DestroyTexture(texture_);
}

void Player::stop_video() {
    video_worker_.request_stop();
    if (video_worker_.joinable()) {
        video_worker_.join();
    }
    video_queue_.reset();
}

void Player::stop_audio() {
    audio_worker_.request_stop();
    if (audio_worker_.joinable()) {
        audio_worker_.join();
    }
    audio_queue_.reset();
    pending_audio_.reset();
    if (audio_output_) {
        SDL_DestroyAudioStream(audio_output_);
        audio_output_ = nullptr;
    }
    audio_resumed_ = false;
}

void Player::open(fs::path file, lab::MediaInfo media) {
    const auto found = std::ranges::find_if(media.streams, [](const lab::StreamInfo& stream) {
        return stream.kind == lab::StreamKind::video && !stream.attached_picture;
    });
    if (found == media.streams.end()) {
        throw lab::Error(lab::ErrorCode::unsupported, "No timed video stream");
    }
    const int video = found->index;
    const auto audio = std::ranges::find(media.streams, lab::StreamKind::audio, &lab::StreamInfo::kind);
    audio_index_ = audio == media.streams.end() ? std::nullopt : std::optional(audio->index);
    playing_ = false;
    position_ = 0;
    file_ = std::move(file);
    media_ = std::move(media);
    video_index_ = -1;
    origin_ = media_.start_seconds.value_or(0);
    select_video(video);
}

bool Player::select_video(int index) {
    if (index == video_index_) {
        return true;
    }
    const auto item = std::ranges::find(media_.streams, index, &lab::StreamInfo::index);
    if (item == media_.streams.end() || item->kind != lab::StreamKind::video || item->attached_picture) {
        throw lab::Error(lab::ErrorCode::invalid_input, "The selected video track is absent");
    }
    video_index_ = index;
    duration_ = media_.duration_seconds.value_or(item->duration ? item->duration->seconds() : 0);
    if (item->start && item->duration) {
        const auto stream_end = item->start->seconds() + item->duration->seconds() - origin_;
        if (std::isfinite(stream_end)) {
            duration_ = std::max(duration_, stream_end);
        }
    }
    if (!std::isfinite(duration_) || duration_ < 0) {
        duration_ = 0;
    }
    const auto fps = item->average_frame_rate.value();
    nominal_frame_duration_ = fps > 0 ? 1 / fps : .04;
    seek(position_);
    return true;
}

void Player::seek(double seconds) {
    if (video_index_ < 0 || !std::isfinite(seconds)) {
        return;
    }
    stop_video();
    stop_audio();
    video_error_.clear();
    audio_error_.clear();
    frame_time_.reset();
    waiting_ = true;
    step_forward_ = false;
    snap_to_frame_ = false;
    position_ = std::clamp(seconds, 0.0, duration_);
    const auto target = origin_ + position_;
    const auto video = video_index_;
    const auto interval = nominal_frame_duration_;
    video_worker_ = std::jthread([this, file = file_, target, video, interval](std::stop_token stop) {
        try {
            std::optional<Image> preroll;
            bool sent_first = false;
            double fallback = target;
            lab::visit_video_frames_from(file, target, {video, lab::PixelFormat::rgb24, 1280},
                [&](const lab::VideoFrame& frame) {
                    if (frame.corrupt || frame.pixels.empty() || stop.stop_requested()) {
                        return !stop.stop_requested();
                    }
                    const double time = frame.presentation_time ? frame.presentation_time->seconds() : fallback;
                    fallback = time + interval;
                    Image image{time, frame.width, frame.height, static_cast<int>(frame.stride),
                        picture_letter(frame.picture_type), frame.key_frame, {frame.pixels.begin(), frame.pixels.end()}};
                    if (!sent_first && time <= target + 1e-10) {
                        preroll = std::move(image);
                        return true;
                    }
                    if (preroll && !video_queue_.push(std::move(*preroll), stop)) {
                        return false;
                    }
                    preroll.reset();
                    sent_first = true;
                    return video_queue_.push(std::move(image), stop);
                }, stop);
            if (preroll) {
                (void)video_queue_.push(std::move(*preroll), stop);
            }
            video_queue_.finish();
        } catch (const std::exception& error) {
            video_queue_.finish(stop.stop_requested() ? "" : error.what());
        }
    });
    if (playing_) {
        synchronize_audio();
    }
}

void Player::start_audio(double target) {
    if (!audio_available_ || !audio_index_ || muted_) {
        return;
    }
    audio_cursor_ = target;
    const auto track = audio_index_;
    audio_worker_ = std::jthread([this, file = file_, target, track](std::stop_token stop) {
        try {
            double fallback = target;
            lab::visit_audio_frames_from(file, target, [&](const lab::AudioFrame& frame) {
                if (frame.channels <= 0 || frame.sample_rate <= 0) {
                    return !stop.stop_requested();
                }
                const double time = frame.pts ? frame.pts->seconds() : fallback;
                const double duration = static_cast<double>(frame.interleaved_samples.size()) / frame.channels / frame.sample_rate;
                fallback = time + duration;
                if (fallback <= target || frame.interleaved_samples.empty()) {
                    return !stop.stop_requested();
                }
                return audio_queue_.push({time, frame.sample_rate, frame.channels,
                    {frame.interleaved_samples.begin(), frame.interleaved_samples.end()}}, stop);
            }, track, stop);
            audio_queue_.finish();
        } catch (const std::exception& error) {
            audio_queue_.finish(stop.stop_requested() ? "" : error.what());
        }
    });
}

void Player::synchronize_audio() {
    stop_audio();
    audio_error_.clear();
    start_audio(origin_ + position_);
}

void Player::pump_audio() {
    if (!audio_available_ || !audio_index_ || muted_ || !audio_error_.empty()) {
        return;
    }
    if (const auto error = audio_queue_.error(); !error.empty()) {
        audio_error_ = error;
        stop_audio();
        return;
    }
    const auto position = origin_ + position_;
    while (audio_cursor_ < position + .18) {
        if (!pending_audio_) {
            pending_audio_ = audio_queue_.take(std::numeric_limits<double>::infinity());
        }
        if (!pending_audio_) {
            break;
        }
        const auto& audio = *pending_audio_;
        const auto count = audio.samples.size() / static_cast<std::size_t>(audio.channels);
        if (audio.time + static_cast<double>(count) / audio.rate <= std::max(audio_cursor_, position - .035)) {
            pending_audio_.reset();
            continue;
        }
        if (!audio_output_ || audio_rate_ != audio.rate || audio_channels_ != audio.channels) {
            if (audio_output_) {
                SDL_DestroyAudioStream(audio_output_);
            }
            const SDL_AudioSpec spec{SDL_AUDIO_F32, audio.channels, audio.rate};
            audio_output_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
            if (!audio_output_) {
                audio_error_ = SDL_GetError();
                stop_audio();
                return;
            }
            audio_rate_ = audio.rate;
            audio_channels_ = audio.channels;
            audio_resumed_ = false;
            SDL_SetAudioStreamGain(audio_output_, volume_);
        }
        if (audio_cursor_ < position - .10) {
            SDL_ClearAudioStream(audio_output_);
            audio_cursor_ = position;
        }
        if (audio.time - audio_cursor_ > 1.0 / audio.rate) {
            const auto n = static_cast<std::size_t>(std::min(audio.time - audio_cursor_, .18) * audio.rate);
            const std::vector<float> silence(n * static_cast<std::size_t>(audio.channels), 0);
            if (!SDL_PutAudioStreamData(audio_output_, silence.data(), static_cast<int>(silence.size() * sizeof(float)))) {
                audio_error_ = SDL_GetError();
                stop_audio();
                return;
            }
            audio_cursor_ += static_cast<double>(n) / audio.rate;
            continue;
        }
        const auto drop = static_cast<std::size_t>(std::clamp(
            std::round((audio_cursor_ - audio.time) * audio.rate), 0.0, static_cast<double>(count)));
        const auto first = drop * static_cast<std::size_t>(audio.channels);
        const auto bytes = (audio.samples.size() - first) * sizeof(float);
        if (bytes > 0 && (bytes > static_cast<std::size_t>(std::numeric_limits<int>::max()) ||
            !SDL_PutAudioStreamData(audio_output_, audio.samples.data() + first, static_cast<int>(bytes)))) {
            audio_error_ = SDL_GetError();
            stop_audio();
            return;
        }
        audio_cursor_ = std::max(audio_cursor_, audio.time + static_cast<double>(count) / audio.rate);
        pending_audio_.reset();
    }
    if (audio_output_ && !audio_resumed_) {
        audio_resumed_ = SDL_ResumeAudioStreamDevice(audio_output_);
    }
}

void Player::show(Image image) {
    if (!texture_ || frame_width_ != image.width || frame_height_ != image.height) {
        SDL_DestroyTexture(texture_);
        texture_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGB24, SDL_TEXTUREACCESS_STREAMING, image.width, image.height);
        frame_width_ = image.width;
        frame_height_ = image.height;
    }
    if (!texture_ || !SDL_UpdateTexture(texture_, nullptr, image.pixels.data(), image.stride)) {
        video_error_ = SDL_GetError();
        playing_ = false;
        return;
    }
    frame_time_ = image.time;
    frame_type_ = image.type;
    frame_key_ = image.key;
    waiting_ = false;
    last_image_ = std::move(image);
}

void Player::tick(double seconds) {
    if (waiting_) {
        if (auto frame = video_queue_.take(std::numeric_limits<double>::infinity())) {
            show(std::move(*frame));
            if (frame_time_ && (snap_to_frame_ || (playing_ && *frame_time_ > origin_ + position_))) {
                position_ = std::max(0.0, *frame_time_ - origin_);
                if (playing_) synchronize_audio();
            }
        } else if (video_queue_.drained()) {
            waiting_ = false;
            playing_ = false;
        }
    } else if (step_forward_) {
        if (auto frame = video_queue_.take(std::numeric_limits<double>::infinity())) {
            position_ = std::max(0.0, frame->time - origin_);
            show(std::move(*frame));
            step_forward_ = false;
        } else if (video_queue_.drained()) {
            step_forward_ = false;
        }
    } else if (playing_) {
        position_ += std::max(0.0, seconds);
        if (duration_ > 0) {
            position_ = std::min(position_, duration_);
        }
        std::optional<Image> latest;
        while (auto image = video_queue_.take(origin_ + position_ + 1e-8)) {
            latest = std::move(*image);
        }
        if (latest) {
            show(std::move(*latest));
        }
        if ((duration_ > 0 && position_ >= duration_) || (duration_ <= 0 && video_queue_.drained())) {
            play(false);
        } else {
            pump_audio();
        }
    }
    if (const auto error = video_queue_.error(); !error.empty() && video_error_.empty()) {
        video_error_ = error;
        play(false);
    }
}

void Player::play(bool value) {
    if (value == playing_ || video_index_ < 0) {
        return;
    }
    playing_ = value;
    step_forward_ = false;
    if (!value) {
        stop_audio();
    } else if (duration_ > 0 && position_ >= duration_) {
        seek(0);
    } else {
        synchronize_audio();
    }
}

void Player::step(int direction) {
    if (waiting_ || !frame_time_) {
        return;
    }
    play(false);
    if (direction > 0) {
        step_forward_ = true;
    } else {
        show_frame_before(*frame_time_);
    }
}

void Player::jump_to_presentation(double seconds) {
    seek(seconds - origin_);
}

void Player::show_frame_before(double presentation) {
    jump_to_presentation(presentation - 1e-7);
    snap_to_frame_ = true;
}

void Player::volume(float value) {
    volume_ = std::clamp(value, 0.0F, 1.0F);
    if (audio_output_) {
        SDL_SetAudioStreamGain(audio_output_, volume_);
    }
}

void Player::mute(bool value) {
    muted_ = value;
    if (value) {
        stop_audio();
    } else if (playing_) {
        synchronize_audio();
    }
}

void Player::seek_relative(double seconds) {
    if (video_index_ < 0) {
        return;
    }
    play(false);
    seek(std::max(0.0, position_ + seconds));
}

std::string Player::frame_details() const {
    if (!frame_time_) {
        return {};
    }
    std::string text = cyui::tr("Frame") + " " + std::string(1, frame_type_);
    if (frame_key_) {
        text += " · " + cyui::tr("key");
    }
    return text;
}

void Player::save_frame(const fs::path& file) const {
    if (!frame_time_ || last_image_.pixels.empty()) {
        throw lab::Error(lab::ErrorCode::invalid_input, "No decoded frame is displayed");
    }
    const std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> surface(SDL_CreateSurfaceFrom(
        last_image_.width, last_image_.height, SDL_PIXELFORMAT_RGB24,
        const_cast<std::uint8_t*>(last_image_.pixels.data()), last_image_.stride), SDL_DestroySurface);
    const auto bytes = file.u8string();
    if (!surface || !SDL_SaveBMP(surface.get(), reinterpret_cast<const char*>(bytes.c_str()))) {
        throw lab::Error(lab::ErrorCode::io, SDL_GetError());
    }
}

cyui::MediaSnapshot Player::snapshot() const {
    cyui::MediaSnapshot data;
    if (!waiting_ && frame_time_ && texture_) {
        data.frame = {static_cast<ImTextureID>(reinterpret_cast<std::intptr_t>(texture_)), frame_width_, frame_height_};
    }
    data.ready = video_index_ >= 0;
    data.position = position_;
    data.duration = duration_;
    data.playing = playing_;
    data.muted = muted_;
    data.seekable = data.ready && duration_ > 0;
    data.volume = volume_;
    data.error = video_error_;
    return data;
}

} // namespace desktop
