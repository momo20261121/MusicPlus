#include "rendering/cover_image_loader.hpp"

#include "assets/runtime_assets.hpp"

#include <lvgl.h>
#include "src/draw/lv_image_decoder_private.h"
#include "src/misc/cache/instance/lv_image_cache.h"

#include <spdlog/spdlog.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <csetjmp>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <limits>
#include <memory>
#include <string>

#include <jpeglib.h>

namespace music::rendering {
namespace {

constexpr std::uint64_t kMaxBufferedSourcePixels = 1024ULL * 1024ULL;
constexpr std::uint64_t kMaxBaselineJpegSourcePixels = 64ULL * 1024ULL * 1024ULL;
constexpr std::uint64_t kMaxProgressiveJpegSourcePixels = 12ULL * 1024ULL * 1024ULL;

std::string lowerAscii(std::string value)
{
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char character) { return static_cast<char>(std::tolower(character)); });
    return value;
}

struct Rgb {
    std::uint8_t red = 0;
    std::uint8_t green = 0;
    std::uint8_t blue = 0;
};

// Transparent pixels fade to black, the cover background.
Rgb withAlpha(std::uint8_t red, std::uint8_t green, std::uint8_t blue, std::uint8_t alpha)
{
    if (alpha == 255) {
        return {red, green, blue};
    }
    const auto scale = [alpha](std::uint8_t value) {
        return static_cast<std::uint8_t>((static_cast<unsigned int>(value) * alpha + 127U) / 255U);
    };
    return {scale(red), scale(green), scale(blue)};
}

Rgb unpackRgb565(std::uint16_t color)
{
    const unsigned int red = (color >> 11U) & 0x1fU;
    const unsigned int green = (color >> 5U) & 0x3fU;
    const unsigned int blue = color & 0x1fU;
    return {static_cast<std::uint8_t>((red << 3U) | (red >> 2U)),
            static_cast<std::uint8_t>((green << 2U) | (green >> 4U)),
            static_cast<std::uint8_t>((blue << 3U) | (blue >> 2U))};
}

std::optional<Rgb> pixelAt(const lv_draw_buf_t& buffer, int x, int y)
{
    if (x < 0 || y < 0 || x >= static_cast<int>(buffer.header.w) || y >= static_cast<int>(buffer.header.h) ||
        buffer.data == nullptr) {
        return std::nullopt;
    }

    const auto* row = buffer.data + static_cast<std::size_t>(y) * buffer.header.stride;
    switch (static_cast<lv_color_format_t>(buffer.header.cf)) {
        case LV_COLOR_FORMAT_RGB565: {
            std::uint16_t color = 0;
            std::memcpy(&color, row + static_cast<std::size_t>(x) * sizeof(color), sizeof(color));
            return unpackRgb565(color);
        }
        case LV_COLOR_FORMAT_RGB565_SWAPPED: {
            std::uint16_t color = 0;
            std::memcpy(&color, row + static_cast<std::size_t>(x) * sizeof(color), sizeof(color));
            return unpackRgb565(static_cast<std::uint16_t>((color << 8U) | (color >> 8U)));
        }
        case LV_COLOR_FORMAT_RGB565A8: {
            std::uint16_t color = 0;
            std::memcpy(&color, row + static_cast<std::size_t>(x) * sizeof(color), sizeof(color));
            const std::size_t alpha_offset = static_cast<std::size_t>(buffer.header.stride) * buffer.header.h +
                                             static_cast<std::size_t>(y) * buffer.header.w + x;
            const Rgb rgb = unpackRgb565(color);
            return withAlpha(rgb.red, rgb.green, rgb.blue, buffer.data[alpha_offset]);
        }
        case LV_COLOR_FORMAT_RGB888: {
            const auto* pixel = row + static_cast<std::size_t>(x) * 3U;
            return Rgb{pixel[2], pixel[1], pixel[0]};
        }
        case LV_COLOR_FORMAT_XRGB8888:
        case LV_COLOR_FORMAT_ARGB8888:
        case LV_COLOR_FORMAT_ARGB8888_PREMULTIPLIED: {
            const auto* pixel = row + static_cast<std::size_t>(x) * 4U;
            const auto format = static_cast<lv_color_format_t>(buffer.header.cf);
            const std::uint8_t alpha =
                format == LV_COLOR_FORMAT_XRGB8888 || format == LV_COLOR_FORMAT_ARGB8888_PREMULTIPLIED ? 255 : pixel[3];
            return withAlpha(pixel[2], pixel[1], pixel[0], alpha);
        }
        default:
            return std::nullopt;
    }
}

// Shrinks the centered square of an image to output_size by output_size. Shrinking averages every
// source pixel into its output pixel (a box filter), so detail stays smooth instead of being
// skipped; growing repeats the nearest source pixel. Feed it source pixels in any order.
class CoverResampler {
public:
    CoverResampler(int source_width, int source_height, int output_size) : _size(output_size)
    {
        const int side = std::min(source_width, source_height);
        _x = axis((source_width - side) / 2, side, source_width);
        _y = axis((source_height - side) / 2, side, source_height);
        const std::size_t count = static_cast<std::size_t>(output_size) * static_cast<std::size_t>(output_size);
        _sums.assign(count * 3U, 0);
        _counts.assign(count, 0);
    }

    bool usesRow(int y) const { return y >= 0 && y < static_cast<int>(_y.size()) && _y[y].begin < _y[y].end; }

    void add(int x, int y, Rgb color)
    {
        if (x < 0 || x >= static_cast<int>(_x.size()) || !usesRow(y)) {
            return;
        }
        for (int output_y = _y[y].begin; output_y < _y[y].end; ++output_y) {
            for (int output_x = _x[x].begin; output_x < _x[x].end; ++output_x) {
                const std::size_t index = static_cast<std::size_t>(output_y) * _size + output_x;
                _sums[index * 3U] += color.red;
                _sums[index * 3U + 1U] += color.green;
                _sums[index * 3U + 2U] += color.blue;
                ++_counts[index];
            }
        }
    }

    std::size_t filledCount() const
    {
        return static_cast<std::size_t>(std::count_if(_counts.begin(), _counts.end(), [](auto n) { return n > 0; }));
    }

    // RGB565 with ordered dithering, so smooth gradients don't fall into bands.
    CoverImage finish() const
    {
        static constexpr std::array<unsigned int, 16> kBayer = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
        CoverImage image;
        image.width = _size;
        image.height = _size;
        image.pixels.assign(_counts.size(), 0);
        for (int y = 0; y < _size; ++y) {
            for (int x = 0; x < _size; ++x) {
                const std::size_t index = static_cast<std::size_t>(y) * _size + x;
                const std::uint32_t count = std::max<std::uint32_t>(1, _counts[index]);
                const unsigned int threshold = kBayer[static_cast<std::size_t>((y & 3) * 4 + (x & 3))] * 16U + 8U;
                const auto quantize = [&](std::size_t channel, unsigned int levels) {
                    const unsigned int value = (_sums[index * 3U + channel] + count / 2U) / count;
                    return std::min(levels, (value * levels + threshold) / 255U);
                };
                image.pixels[index] =
                    static_cast<std::uint16_t>((quantize(0, 31) << 11U) | (quantize(1, 63) << 5U) | quantize(2, 31));
            }
        }
        return image;
    }

private:
    struct Span {
        int begin = 0;  // output pixels [begin, end) that a source pixel feeds
        int end = 0;
    };

    int _size;
    std::vector<Span> _x;
    std::vector<Span> _y;
    std::vector<std::uint32_t> _sums;
    std::vector<std::uint32_t> _counts;

    std::vector<Span> axis(int crop, int side, int length) const
    {
        std::vector<Span> spans(static_cast<std::size_t>(length));
        if (side >= _size) {
            for (int offset = 0; offset < side; ++offset) {
                const int output = offset * _size / side;
                spans[static_cast<std::size_t>(crop + offset)] = {output, output + 1};
            }
            return spans;
        }
        for (int output = 0; output < _size; ++output) {
            Span& span = spans[static_cast<std::size_t>(crop + (2 * output + 1) * side / (2 * _size))];
            if (span.begin == span.end) {
                span = {output, output + 1};
            } else {
                span.end = output + 1;
            }
        }
        return spans;
    }
};

struct JpegErrorManager {
    jpeg_error_mgr manager{};
    std::jmp_buf jump{};
    std::array<char, JMSG_LENGTH_MAX> message{};
};

struct JpegDecodeContext {
    jpeg_decompress_struct decoder{};
    JpegErrorManager error;
    std::FILE* file = nullptr;
    bool decoder_created = false;
    std::optional<CoverResampler> resampler;
    std::vector<JSAMPLE> row;
};

void jpegErrorExit(j_common_ptr common)
{
    auto* error = reinterpret_cast<JpegErrorManager*>(common->err);
    common->err->format_message(common, error->message.data());
    std::longjmp(error->jump, 1);
}

void closeJpeg(JpegDecodeContext& context)
{
    if (context.decoder_created) {
        jpeg_destroy_decompress(&context.decoder);
        context.decoder_created = false;
    }
    if (context.file) {
        std::fclose(context.file);
        context.file = nullptr;
    }
}

std::optional<CoverImage> loadJpegImage(const std::filesystem::path& path, int output_size)
{
    auto context = std::make_unique<JpegDecodeContext>();
    context->file = std::fopen(path.string().c_str(), "rb");
    if (!context->file) {
        spdlog::warn("Music cover: cannot open JPEG '{}'", path.string());
        return std::nullopt;
    }

    context->decoder.err = jpeg_std_error(&context->error.manager);
    context->error.manager.error_exit = jpegErrorExit;
    if (setjmp(context->error.jump) != 0) {
        const std::string message = context->error.message.data();
        closeJpeg(*context);
        spdlog::warn("Music cover: cannot decode JPEG '{}': {}", path.string(), message);
        return std::nullopt;
    }

    // jpeg_CreateDecompress initializes decoder.mem to null before any
    // allocation, so destroy is also safe when its error handler jumps out.
    context->decoder_created = true;
    jpeg_create_decompress(&context->decoder);
    jpeg_stdio_src(&context->decoder, context->file);
    jpeg_read_header(&context->decoder, TRUE);

    const std::uint64_t header_width = context->decoder.image_width;
    const std::uint64_t header_height = context->decoder.image_height;
    const bool progressive = context->decoder.progressive_mode != FALSE;
    const std::uint64_t maximum_source_pixels =
        progressive ? kMaxProgressiveJpegSourcePixels : kMaxBaselineJpegSourcePixels;
    if (header_width == 0 || header_height == 0 || header_height > maximum_source_pixels / header_width) {
        closeJpeg(*context);
        spdlog::warn("Music cover: {} JPEG '{}' is too large for low-memory decode ({}x{}, limit={} pixels)",
                     progressive ? "progressive" : "baseline", path.string(), header_width, header_height,
                     maximum_source_pixels);
        return std::nullopt;
    }

    unsigned int scale_denominator = 1;
    const unsigned int source_side = std::min(context->decoder.image_width, context->decoder.image_height);
    while (scale_denominator < 8 && source_side / (scale_denominator * 2U) >= static_cast<unsigned int>(output_size)) {
        scale_denominator *= 2;
    }
    context->decoder.scale_num = 1;
    context->decoder.scale_denom = scale_denominator;
    context->decoder.out_color_space = JCS_RGB;
    context->decoder.dct_method = JDCT_IFAST;
    jpeg_start_decompress(&context->decoder);

    const int source_width = static_cast<int>(context->decoder.output_width);
    const int source_height = static_cast<int>(context->decoder.output_height);
    if (source_width <= 0 || source_height <= 0 || context->decoder.output_components != 3) {
        closeJpeg(*context);
        spdlog::warn("Music cover: unsupported JPEG output '{}' ({}x{}, components={})", path.string(), source_width,
                     source_height, context->decoder.output_components);
        return std::nullopt;
    }

    context->resampler.emplace(source_width, source_height, output_size);
    context->row.resize(static_cast<std::size_t>(source_width * context->decoder.output_components));

    while (context->decoder.output_scanline < context->decoder.output_height) {
        const int source_y = static_cast<int>(context->decoder.output_scanline);
        JSAMPROW row = context->row.data();
        if (jpeg_read_scanlines(&context->decoder, &row, 1) != 1) {
            closeJpeg(*context);
            spdlog::warn("Music cover: incomplete JPEG scanline read '{}'", path.string());
            return std::nullopt;
        }
        if (!context->resampler->usesRow(source_y)) {
            continue;
        }
        for (int source_x = 0; source_x < source_width; ++source_x) {
            const JSAMPLE* pixel = context->row.data() + static_cast<std::size_t>(source_x) * 3U;
            context->resampler->add(source_x, source_y, {pixel[0], pixel[1], pixel[2]});
        }
    }
    jpeg_finish_decompress(&context->decoder);

    const std::size_t pixel_count = static_cast<std::size_t>(output_size) * static_cast<std::size_t>(output_size);
    if (context->resampler->filledCount() != pixel_count) {
        closeJpeg(*context);
        spdlog::warn("Music cover: incomplete JPEG sample '{}'", path.string());
        return std::nullopt;
    }
    CoverImage image = context->resampler->finish();
    closeJpeg(*context);
    return image;
}

void sampleArea(const lv_draw_buf_t& decoded, const lv_area_t& decoded_area, CoverResampler& resampler)
{
    for (int y = decoded_area.y1; y <= decoded_area.y2; ++y) {
        if (!resampler.usesRow(y)) {
            continue;
        }
        for (int x = decoded_area.x1; x <= decoded_area.x2; ++x) {
            if (const auto color = pixelAt(decoded, x - decoded_area.x1, y - decoded_area.y1)) {
                resampler.add(x, y, *color);
            }
        }
    }
}

std::optional<CoverImage> loadMosaicImage(const std::filesystem::path& path, int output_size)
{
    std::vector<std::filesystem::path> covers;
    std::ifstream stream(path);
    for (std::string line; covers.size() < 4 && std::getline(stream, line);) {
        if (!line.empty()) {
            covers.emplace_back(line);
        }
    }
    if (covers.empty()) {
        return std::nullopt;
    }
    if (covers.size() == 1) {
        return loadCoverImage(covers.front(), output_size);
    }
    // Two covers sit on the diagonals; three repeat the first in the last corner.
    static constexpr std::size_t kOrder[3][4] = {{0, 1, 1, 0}, {0, 1, 2, 0}, {0, 1, 2, 3}};
    const auto& order = kOrder[covers.size() - 2];
    const int small = output_size / 2;
    const int large = output_size - small;  // an odd size gives the right and bottom tiles a pixel more
    CoverImage mosaic;
    mosaic.width = output_size;
    mosaic.height = output_size;
    mosaic.pixels.assign(static_cast<std::size_t>(output_size) * output_size, 0);
    std::vector<std::optional<CoverImage>> tiles(covers.size());
    for (std::size_t corner = 0; corner < 4; ++corner) {
        auto& tile = tiles[order[corner]];
        if (!tile) {
            tile = loadCoverImageWithFallback(covers[order[corner]], large);
        }
        if (!tile || !tile->valid()) {
            continue;
        }
        const int left = corner % 2 == 0 ? 0 : small;
        const int top = corner < 2 ? 0 : small;
        const int width = corner % 2 == 0 ? small : large;
        const int height = corner < 2 ? small : large;
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                mosaic.pixels[static_cast<std::size_t>(top + y) * output_size + left + x] =
                    tile->pixels[static_cast<std::size_t>(y) * tile->width + x];
            }
        }
    }
    return mosaic;
}

}  // namespace

std::optional<CoverImage> loadCoverImage(const std::filesystem::path& path, int output_size)
{
    if (output_size <= 0 || !std::filesystem::is_regular_file(path)) {
        return std::nullopt;
    }

    const std::string extension = lowerAscii(path.extension().string());
    if (extension == ".jpg" || extension == ".jpeg") {
        return loadJpegImage(path, output_size);
    }
    if (extension == ".mosaic") {
        return loadMosaicImage(path, output_size);
    }

    // Keep the native path here. LVGL's POSIX driver accepts paths without a
    // drive prefix through LV_FS_DEFAULT_DRIVER_LETTER, while LodePNG opens
    // dsc->src directly with the host file API.
    const std::string source = path.string();
    lv_image_header_t header{};
    if (lv_image_decoder_get_info(source.c_str(), &header) != LV_RESULT_OK || header.w == 0 || header.h == 0) {
        spdlog::warn("Music cover: unsupported image '{}'", path.string());
        return std::nullopt;
    }

    const std::uint64_t source_pixels = static_cast<std::uint64_t>(header.w) * header.h;
    if (source_pixels > kMaxBufferedSourcePixels) {
        spdlog::warn("Music cover: '{}' is too large for low-memory decode ({}x{})", path.string(),
                     static_cast<unsigned int>(header.w), static_cast<unsigned int>(header.h));
        return std::nullopt;
    }

    lv_image_decoder_args_t arguments{};
    arguments.no_cache = true;
    lv_image_decoder_dsc_t decoder{};
    if (lv_image_decoder_open(&decoder, source.c_str(), &arguments) != LV_RESULT_OK) {
        spdlog::warn("Music cover: cannot decode '{}'", path.string());
        return std::nullopt;
    }

    CoverResampler resampler(static_cast<int>(header.w), static_cast<int>(header.h), output_size);
    if (decoder.decoded != nullptr) {
        const lv_area_t area{0, 0, static_cast<int32_t>(header.w) - 1, static_cast<int32_t>(header.h) - 1};
        sampleArea(*decoder.decoded, area, resampler);
    } else {
        const lv_area_t full_area{0, 0, static_cast<int32_t>(header.w) - 1, static_cast<int32_t>(header.h) - 1};
        lv_area_t decoded_area{LV_COORD_MIN, LV_COORD_MIN, LV_COORD_MIN, LV_COORD_MIN};
        while (lv_image_decoder_get_area(&decoder, &full_area, &decoded_area) == LV_RESULT_OK) {
            if (decoder.decoded == nullptr) {
                break;
            }
            sampleArea(*decoder.decoded, decoded_area, resampler);
        }
    }
    lv_image_decoder_close(&decoder);

    const std::size_t pixel_count = static_cast<std::size_t>(output_size) * static_cast<std::size_t>(output_size);
    if (resampler.filledCount() != pixel_count) {
        spdlog::warn("Music cover: incomplete decode '{}' ({}/{})", path.string(), resampler.filledCount(),
                     pixel_count);
        return std::nullopt;
    }
    return resampler.finish();
}

std::optional<CoverImage> loadCoverImageWithFallback(const std::filesystem::path& path, int output_size)
{
    const std::filesystem::path display_path = displayCoverPath(path);
    if (auto image = loadCoverImage(display_path, output_size)) {
        return image;
    }

    const std::filesystem::path fallback_path = defaultCoverPath();
    if (display_path != fallback_path) {
        return loadCoverImage(fallback_path, output_size);
    }
    return std::nullopt;
}

void invalidateCoverImageCache(const void* source)
{
    if (source) {
        lv_image_cache_drop(source);
    }
}

}  // namespace music::rendering
