#include "image_io.hpp"

#include <cyvideolab/media.hpp>

#include <SDL3/SDL.h>

#include <algorithm>
#include <cctype>
#include <cstring>
#include <memory>

namespace desktop {

void save_rgb_image(int width, int height, std::size_t stride, const std::uint8_t* pixels, const std::filesystem::path& file) {
    namespace lab = cyvideolab;
    if (width <= 0 || height <= 0 || !pixels || stride < static_cast<std::size_t>(width) * 3)
        throw lab::Error(lab::ErrorCode::invalid_input, "No image to export");
    const std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> surface(
        SDL_CreateSurface(width, height, SDL_PIXELFORMAT_RGB24), SDL_DestroySurface);
    if (!surface) throw lab::Error(lab::ErrorCode::io, SDL_GetError());
    const auto row = static_cast<std::size_t>(width) * 3;
    for (int y = 0; y < height; ++y) {
        std::memcpy(static_cast<std::uint8_t*>(surface->pixels) + static_cast<std::size_t>(y) * surface->pitch,
            pixels + static_cast<std::size_t>(y) * stride, row);
    }
    const auto bytes = file.u8string();
    const auto* name = reinterpret_cast<const char*>(bytes.c_str());
    auto extension = file.extension().u8string();
    std::ranges::transform(extension, extension.begin(), [](char8_t ch) {
        return static_cast<char8_t>(std::tolower(static_cast<unsigned char>(ch)));
    });
    const bool saved = extension == u8".bmp" ? SDL_SaveBMP(surface.get(), name) : SDL_SavePNG(surface.get(), name);
    if (!saved) throw lab::Error(lab::ErrorCode::io, SDL_GetError());
}

} // namespace desktop
