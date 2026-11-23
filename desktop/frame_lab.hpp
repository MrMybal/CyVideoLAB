#pragma once

#include "inspection.hpp"

#include <SDL3/SDL.h>
#include <cyui/modules/Canvas.h>

#include <array>

namespace desktop {

// A tightly packed RGB24 frame at its decoded resolution.
struct RgbImage {
    int width{}, height{};
    std::vector<std::uint8_t> pixels;
    double time{no_time};
    char type{'?'};
    bool key{};
    [[nodiscard]] bool empty() const noexcept { return pixels.empty(); }
};

struct FramePair {
    int stream{};
    double requested{no_time};
    RgbImage previous, current;
};

enum class FrameView { original, previous_difference, noise, edges, luma, red, green, blue, reference_difference, side_by_side };

// Full-resolution frame examination: the displayed frame, the one before it, derived views and a
// pinned reference frame. Decoding runs in the background; views are computed on demand.
class FrameLab {
public:
    explicit FrameLab(SDL_Renderer* renderer);
    ~FrameLab();
    FrameLab(const FrameLab&) = delete;
    FrameLab& operator=(const FrameLab&) = delete;

    void request(const std::filesystem::path& file, int stream, double presentation_seconds);
    void poll();
    void close();
    void pin_reference();
    void clear_reference();
    void set_view(FrameView view);
    void set_gain(float gain);

    [[nodiscard]] bool loading() const noexcept { return decode_.running(); }
    [[nodiscard]] const std::string& error() const noexcept { return decode_.error(); }
    [[nodiscard]] const FramePair* frames() const noexcept { return frames_ ? &*frames_ : nullptr; }
    [[nodiscard]] const RgbImage* reference() const noexcept { return reference_ ? &*reference_ : nullptr; }
    [[nodiscard]] const RgbImage& rendered() const noexcept { return rendered_; }
    [[nodiscard]] SDL_Texture* texture() const noexcept { return texture_; }
    [[nodiscard]] SDL_Texture* reference_texture() const noexcept { return reference_texture_; }
    [[nodiscard]] FrameView view() const noexcept { return view_; }
    [[nodiscard]] float gain() const noexcept { return gain_; }
    [[nodiscard]] const std::array<std::uint32_t, 256>& histogram() const noexcept { return histogram_; }
    // Why the current view cannot be shown, or empty.
    [[nodiscard]] const std::string& view_problem() const noexcept { return view_problem_; }
    [[nodiscard]] std::optional<double> requested_time() const noexcept { return requested_; }
    // Bumped whenever a new image size is shown, so the host can refit its canvas.
    [[nodiscard]] std::uint64_t layout_revision() const noexcept { return layout_revision_; }

    cyui::CanvasState canvas;

private:
    void render();
    void upload(SDL_Texture*& texture, int& width, int& height, const RgbImage& image);

    SDL_Renderer* renderer_;
    Task<FramePair> decode_;
    std::optional<FramePair> frames_;
    std::optional<RgbImage> reference_;
    std::optional<double> requested_;
    RgbImage rendered_;
    SDL_Texture* texture_{};
    SDL_Texture* reference_texture_{};
    int texture_width_{}, texture_height_{}, reference_width_{}, reference_height_{};
    FrameView view_{FrameView::original};
    float gain_{1};
    bool dirty_{};
    std::string view_problem_;
    std::array<std::uint32_t, 256> histogram_{};
    std::uint64_t layout_revision_{};
};

[[nodiscard]] float default_gain(FrameView view) noexcept;

} // namespace desktop
