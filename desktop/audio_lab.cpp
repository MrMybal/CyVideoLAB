#include "audio_lab.hpp"

#include <cyui/modules/Plots.h>

#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>

namespace desktop {

namespace fs = std::filesystem;
namespace lab = cyvideolab;

namespace {

constexpr std::size_t window_size = 1024;
constexpr std::size_t max_columns = 4000;

void fft(std::vector<std::complex<float>>& data) {
    const auto n = data.size();
    for (std::size_t i = 1, j = 0; i < n; ++i) {
        auto bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(data[i], data[j]);
    }
    for (std::size_t length = 2; length <= n; length <<= 1) {
        const float angle = -2 * std::numbers::pi_v<float> / static_cast<float>(length);
        const std::complex<float> step(std::cos(angle), std::sin(angle));
        for (std::size_t i = 0; i < n; i += length) {
            std::complex<float> w(1);
            for (std::size_t k = 0; k < length / 2; ++k) {
                const auto u = data[i + k];
                const auto v = data[i + k + length / 2] * w;
                data[i + k] = u + v;
                data[i + k + length / 2] = u - v;
                w *= step;
            }
        }
    }
}

} // namespace

AudioLab::AudioLab(SDL_Renderer* renderer) : renderer_(renderer) {}

AudioLab::~AudioLab() {
    task_.cancel();
    SDL_DestroyTexture(texture_);
}

void AudioLab::compute(const fs::path& file, int stream, double duration) {
    SDL_DestroyTexture(texture_);
    texture_ = nullptr;
    task_.start([file, stream, duration](std::stop_token stop, std::atomic<float>& progress) {
        Spectrogram result;
        result.stream = stream;
        result.bins = static_cast<int>(window_size / 2);
        std::vector<float> window(window_size);
        for (std::size_t i = 0; i < window_size; ++i)
            window[i] = .5f - .5f * std::cos(2 * std::numbers::pi_v<float> * static_cast<float>(i) / (window_size - 1));
        std::vector<std::complex<float>> spectrum(window_size);
        std::vector<float> pending;          // mono samples not yet consumed
        std::uint64_t pending_start = 0;     // absolute index of pending[0]
        std::uint64_t next_window = 0;       // absolute index of the next window start
        std::uint64_t hop = window_size / 4;
        double first_time = no_time;
        lab::visit_audio_frames(file, [&](const lab::AudioFrame& frame) {
            if (stop.stop_requested()) return false;
            if (frame.channels <= 0 || frame.sample_rate <= 0 || frame.interleaved_samples.empty()) return true;
            if (!result.sample_rate) {
                result.sample_rate = frame.sample_rate;
                result.channels = frame.channels;
                first_time = frame.pts ? frame.pts->seconds() : 0.0;
                // Bound the column count so long recordings stay displayable.
                const double total = duration > 0 ? duration * frame.sample_rate : 0.0;
                hop = std::max<std::uint64_t>(window_size / 4,
                    static_cast<std::uint64_t>(std::ceil(total / static_cast<double>(max_columns))));
                result.column_seconds = static_cast<double>(hop) / frame.sample_rate;
                result.start = first_time + static_cast<double>(window_size) / 2 / frame.sample_rate;
            }
            if (frame.sample_rate != result.sample_rate) return true;
            const auto channels = static_cast<std::size_t>(frame.channels);
            const auto samples = frame.interleaved_samples;
            for (std::size_t i = 0; i + channels <= samples.size(); i += channels) {
                float sum = 0;
                for (std::size_t c = 0; c < channels; ++c) sum += samples[i + c];
                pending.push_back(sum / static_cast<float>(channels));
            }
            while (next_window + window_size <= pending_start + pending.size()) {
                const auto offset = static_cast<std::size_t>(next_window - pending_start);
                float energy = 0;
                for (std::size_t i = 0; i < window_size; ++i) {
                    const float sample = pending[offset + i];
                    energy += sample * sample;
                    spectrum[i] = {sample * window[i], 0};
                }
                fft(spectrum);
                for (int b = 0; b < result.bins; ++b) {
                    const float power = std::norm(spectrum[static_cast<std::size_t>(b)]) / (window_size * window_size / 4.0f);
                    const float db = 10 * std::log10(power + 1e-12f);
                    result.decibels.push_back(db);
                    result.peak_db = std::max(result.peak_db, db);
                }
                result.rms.push_back(10 * std::log10(energy / window_size + 1e-12f));
                next_window += hop;
            }
            if (next_window > pending_start) {
                const auto drop = static_cast<std::size_t>(std::min<std::uint64_t>(next_window - pending_start, pending.size()));
                pending.erase(pending.begin(), pending.begin() + static_cast<std::ptrdiff_t>(drop));
                pending_start += drop;
            }
            if (duration > 0 && frame.pts) progress = static_cast<float>(std::clamp((frame.pts->seconds() - first_time) / duration, 0.0, 1.0));
            return result.columns() < max_columns * 2;
        }, stream, stop);
        if (stop.stop_requested()) throw lab::Error(lab::ErrorCode::cancelled, "Spectrogram cancelled");
        if (!result.columns()) throw lab::Error(lab::ErrorCode::decode, "The audio track gave no samples");
        return result;
    });
}

void AudioLab::poll() {
    if (task_.poll() && task_.result()) build_texture();
}

void AudioLab::close() {
    task_.reset();
    SDL_DestroyTexture(texture_);
    texture_ = nullptr;
}

void AudioLab::set_range(float decibels) {
    range_ = std::clamp(decibels, 30.0f, 140.0f);
    build_texture();
}

void AudioLab::build_texture() {
    const auto* data = result();
    if (!data) return;
    const auto columns = static_cast<int>(data->columns());
    const int rows = data->bins;
    SDL_DestroyTexture(texture_);
    texture_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, columns, rows);
    if (!texture_) return;
    std::vector<std::uint32_t> pixels(static_cast<std::size_t>(columns) * static_cast<std::size_t>(rows));
    const cyui::ColorRamp ramp{cyui::RampStyle::intensity, {}};
    const float floor = data->peak_db - range_;
    for (int x = 0; x < columns; ++x) {
        for (int b = 0; b < rows; ++b) {
            const float db = data->decibels[static_cast<std::size_t>(x) * rows + b];
            const double fraction = std::clamp((db - floor) / range_, 0.0f, 1.0f);
            // Row 0 is the top of the texture: highest frequency first.
            pixels[static_cast<std::size_t>(rows - 1 - b) * columns + x] = cyui::sampleRamp(ramp, fraction);
        }
    }
    SDL_UpdateTexture(texture_, nullptr, pixels.data(), columns * 4);
}

} // namespace desktop
