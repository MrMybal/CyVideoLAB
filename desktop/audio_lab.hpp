#pragma once

#include "inspection.hpp"

#include <SDL3/SDL.h>

namespace desktop {

struct Spectrogram {
    int stream{};
    int sample_rate{};
    int channels{};
    int bins{};                  // frequency rows, 0 Hz first
    double start{no_time};       // presentation time of the first column centre
    double column_seconds{};     // time between columns
    std::vector<float> decibels; // columns x bins, column-major
    std::vector<float> rms;      // one level per column, in dBFS
    float peak_db{-120};
    [[nodiscard]] std::size_t columns() const noexcept { return bins ? decibels.size() / static_cast<std::size_t>(bins) : 0; }
};

// Computes a bounded short-time Fourier transform of an audio track in the background and keeps
// it as a texture (time across, frequency up).
class AudioLab {
public:
    explicit AudioLab(SDL_Renderer* renderer);
    ~AudioLab();
    AudioLab(const AudioLab&) = delete;
    AudioLab& operator=(const AudioLab&) = delete;

    void compute(const std::filesystem::path& file, int stream, double duration);
    void poll();
    void close();
    // Rebuilds the texture with a new floor, in dB below the peak.
    void set_range(float decibels);

    [[nodiscard]] bool running() const noexcept { return task_.running(); }
    [[nodiscard]] float progress() const noexcept { return task_.progress(); }
    [[nodiscard]] const std::string& error() const noexcept { return task_.error(); }
    [[nodiscard]] const Spectrogram* result() const noexcept { return task_.result() ? &*task_.result() : nullptr; }
    [[nodiscard]] SDL_Texture* texture() const noexcept { return texture_; }
    [[nodiscard]] float range() const noexcept { return range_; }
    void cancel() { task_.cancel(); }

private:
    void build_texture();

    SDL_Renderer* renderer_;
    Task<Spectrogram> task_;
    SDL_Texture* texture_{};
    float range_{90};
};

} // namespace desktop
