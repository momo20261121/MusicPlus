#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <vector>

namespace music::rendering {

struct CoverImage {
    int width = 0;
    int height = 0;
    std::vector<std::uint16_t> pixels;

    bool valid() const noexcept
    {
        return width > 0 && height > 0 && pixels.size() == static_cast<std::size_t>(width * height);
    }
};

// Loads a cover scaled to `output_size` square. A ".mosaic" file, a list of up to four cover paths
// one per line, loads as those covers in a 2x2 grid, as a playlist shows its albums.
std::optional<CoverImage> loadCoverImage(const std::filesystem::path& path, int output_size);
std::optional<CoverImage> loadCoverImageWithFallback(const std::filesystem::path& path, int output_size);
void invalidateCoverImageCache(const void* source);

}  // namespace music::rendering
