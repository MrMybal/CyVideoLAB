#pragma once

#include <cstdint>
#include <filesystem>

namespace desktop {

// Writes RGB24 rows as PNG, or as BMP for a .bmp name. The pixels are copied into a surface that
// SDL allocates, so its converters may read past the last pixel safely.
void save_rgb_image(int width, int height, std::size_t stride, const std::uint8_t* pixels, const std::filesystem::path& file);

} // namespace desktop
