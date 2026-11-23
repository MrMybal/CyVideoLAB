#include "frame_lab.hpp"

#include <algorithm>
#include <cmath>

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

RgbImage copy_frame(const lab::VideoFrame& frame, double fallback) {
    RgbImage image;
    image.width = frame.width;
    image.height = frame.height;
    image.time = frame.presentation_time ? frame.presentation_time->seconds() : fallback;
    image.type = picture_letter(frame.picture_type);
    image.key = frame.key_frame;
    const auto row = static_cast<std::size_t>(frame.width) * 3;
    image.pixels.reserve(row * static_cast<std::size_t>(frame.height) + 64);
    image.pixels.resize(row * static_cast<std::size_t>(frame.height));
    for (int y = 0; y < frame.height; ++y) {
        const auto* source = frame.pixels.data() + static_cast<std::size_t>(y) * frame.stride;
        std::copy_n(source, row, image.pixels.data() + static_cast<std::size_t>(y) * row);
    }
    return image;
}

inline std::uint8_t clamp_byte(float value) {
    return static_cast<std::uint8_t>(std::clamp(value, 0.0f, 255.0f));
}

inline float luma(const std::uint8_t* pixel) {
    return .299f * pixel[0] + .587f * pixel[1] + .114f * pixel[2];
}

} // namespace

float default_gain(FrameView view) noexcept {
    switch (view) {
    case FrameView::previous_difference:
    case FrameView::reference_difference: return 4;
    case FrameView::noise: return 10;
    case FrameView::edges: return 1;
    default: return 1;
    }
}

FrameLab::FrameLab(SDL_Renderer* renderer) : renderer_(renderer) {}

FrameLab::~FrameLab() {
    decode_.cancel();
    SDL_DestroyTexture(texture_);
    SDL_DestroyTexture(reference_texture_);
}

void FrameLab::request(const fs::path& file, int stream, double presentation_seconds) {
    requested_ = presentation_seconds;
    decode_.start([file, stream, presentation_seconds](std::stop_token stop, std::atomic<float>&) {
        FramePair pair;
        pair.stream = stream;
        pair.requested = presentation_seconds;
        double fallback = presentation_seconds;
        // Decode from the preceding key frame and keep the last two frames at or before the target.
        lab::visit_video_frames_from(file, presentation_seconds, {stream, lab::PixelFormat::rgb24, 0},
            [&](const lab::VideoFrame& frame) {
                if (stop.stop_requested()) return false;
                if (frame.pixels.empty()) return true;
                const double time = frame.presentation_time ? frame.presentation_time->seconds() : fallback;
                fallback = time + 1e-3;
                if (time > presentation_seconds + 1e-6) {
                    if (pair.current.empty()) pair.current = copy_frame(frame, time);
                    return false;
                }
                pair.previous = std::move(pair.current);
                pair.current = copy_frame(frame, time);
                return true;
            }, stop);
        if (stop.stop_requested()) throw lab::Error(lab::ErrorCode::cancelled, "Frame decoding cancelled");
        if (pair.current.empty()) throw lab::Error(lab::ErrorCode::decode, "No frame could be decoded at this time");
        return pair;
    });
}

void FrameLab::poll() {
    if (decode_.poll() && decode_.result()) {
        const bool resized = !frames_ || frames_->current.width != decode_.result()->current.width ||
            frames_->current.height != decode_.result()->current.height;
        frames_ = decode_.result();
        if (resized) ++layout_revision_;
        dirty_ = true;
    }
    if (dirty_) {
        dirty_ = false;
        render();
    }
}

void FrameLab::close() {
    decode_.reset();
    frames_.reset();
    reference_.reset();
    requested_.reset();
    rendered_ = {};
    view_problem_.clear();
    histogram_.fill(0);
}

void FrameLab::pin_reference() {
    if (!frames_) return;
    reference_ = frames_->current;
    upload(reference_texture_, reference_width_, reference_height_, *reference_);
    dirty_ = true;
}

void FrameLab::clear_reference() {
    reference_.reset();
    if (view_ == FrameView::reference_difference || view_ == FrameView::side_by_side) view_ = FrameView::original;
    dirty_ = true;
}

void FrameLab::set_view(FrameView view) {
    if (view == view_) return;
    view_ = view;
    gain_ = default_gain(view);
    dirty_ = true;
    ++layout_revision_;
}

void FrameLab::set_gain(float gain) {
    gain_ = std::clamp(gain, .25f, 64.0f);
    dirty_ = true;
}

void FrameLab::upload(SDL_Texture*& texture, int& width, int& height, const RgbImage& image) {
    if (image.empty()) return;
    if (!texture || width != image.width || height != image.height) {
        SDL_DestroyTexture(texture);
        texture = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGB24, SDL_TEXTUREACCESS_STATIC, image.width, image.height);
        width = image.width;
        height = image.height;
    }
    if (!texture) return;
    // Row converters may read a few bytes past the last pixel: upload from a padded copy.
    std::vector<std::uint8_t> padded;
    padded.reserve(image.pixels.size() + 64);
    padded.assign(image.pixels.begin(), image.pixels.end());
    padded.resize(image.pixels.size() + 64);
    SDL_UpdateTexture(texture, nullptr, padded.data(), image.width * 3);
}

void FrameLab::render() {
    view_problem_.clear();
    histogram_.fill(0);
    if (!frames_) return;
    const auto& current = frames_->current;
    RgbImage out;
    out.width = current.width;
    out.height = current.height;
    out.time = current.time;
    out.type = current.type;
    out.key = current.key;
    out.pixels.reserve(current.pixels.size() + 64);
    out.pixels.resize(current.pixels.size());
    const auto count = static_cast<std::size_t>(current.width) * static_cast<std::size_t>(current.height);
    const auto* source = current.pixels.data();
    auto* target = out.pixels.data();
    const float gain = gain_;
    const auto difference = [&](const RgbImage& other) {
        const auto* base = other.pixels.data();
        for (std::size_t i = 0; i < count * 3; ++i)
            target[i] = clamp_byte(std::abs(static_cast<float>(source[i]) - base[i]) * gain);
    };
    const auto at = [&](int x, int y) {
        x = std::clamp(x, 0, current.width - 1);
        y = std::clamp(y, 0, current.height - 1);
        return source + (static_cast<std::size_t>(y) * current.width + x) * 3;
    };
    switch (view_) {
    case FrameView::original:
    case FrameView::side_by_side:
        std::copy(current.pixels.begin(), current.pixels.end(), out.pixels.begin());
        if (view_ == FrameView::side_by_side && !reference_) view_problem_ = "Pin a reference frame first.";
        break;
    case FrameView::previous_difference:
        if (frames_->previous.empty() || frames_->previous.width != current.width || frames_->previous.height != current.height) {
            view_problem_ = "No earlier frame with the same size is available.";
            std::copy(current.pixels.begin(), current.pixels.end(), out.pixels.begin());
        } else {
            difference(frames_->previous);
        }
        break;
    case FrameView::reference_difference:
        if (!reference_ || reference_->width != current.width || reference_->height != current.height) {
            view_problem_ = reference_ ? "The reference frame has another size." : "Pin a reference frame first.";
            std::copy(current.pixels.begin(), current.pixels.end(), out.pixels.begin());
        } else {
            difference(*reference_);
        }
        break;
    case FrameView::noise:
        // High-pass residual: the frame minus its 3 x 3 mean. Sensor noise, compression blocks and
        // pasted or regenerated areas show different textures here.
        for (int y = 0; y < current.height; ++y) {
            for (int x = 0; x < current.width; ++x) {
                for (int c = 0; c < 3; ++c) {
                    float sum = 0;
                    for (int dy = -1; dy <= 1; ++dy)
                        for (int dx = -1; dx <= 1; ++dx) sum += at(x + dx, y + dy)[c];
                    const float residual = at(x, y)[c] - sum / 9.0f;
                    target[(static_cast<std::size_t>(y) * current.width + x) * 3 + c] = clamp_byte(128 + residual * gain);
                }
            }
        }
        break;
    case FrameView::edges:
        for (int y = 0; y < current.height; ++y) {
            for (int x = 0; x < current.width; ++x) {
                const float gx = -luma(at(x - 1, y - 1)) - 2 * luma(at(x - 1, y)) - luma(at(x - 1, y + 1)) +
                    luma(at(x + 1, y - 1)) + 2 * luma(at(x + 1, y)) + luma(at(x + 1, y + 1));
                const float gy = -luma(at(x - 1, y - 1)) - 2 * luma(at(x, y - 1)) - luma(at(x + 1, y - 1)) +
                    luma(at(x - 1, y + 1)) + 2 * luma(at(x, y + 1)) + luma(at(x + 1, y + 1));
                const auto value = clamp_byte(std::sqrt(gx * gx + gy * gy) * .25f * gain);
                auto* pixel = target + (static_cast<std::size_t>(y) * current.width + x) * 3;
                pixel[0] = pixel[1] = pixel[2] = value;
            }
        }
        break;
    case FrameView::luma:
    case FrameView::red:
    case FrameView::green:
    case FrameView::blue:
        for (std::size_t i = 0; i < count; ++i) {
            const auto* pixel = source + i * 3;
            const float value = view_ == FrameView::luma ? luma(pixel) : pixel[view_ == FrameView::red ? 0 : view_ == FrameView::green ? 1 : 2];
            target[i * 3] = target[i * 3 + 1] = target[i * 3 + 2] = clamp_byte(value * gain);
        }
        break;
    }
    for (std::size_t i = 0; i < count; ++i) ++histogram_[static_cast<std::size_t>(luma(out.pixels.data() + i * 3) + .5f) & 255];
    rendered_ = std::move(out);
    upload(texture_, texture_width_, texture_height_, rendered_);
}

} // namespace desktop
