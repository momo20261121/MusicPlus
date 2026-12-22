#include "rendering/cover_rasterizer.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace music::rendering {
namespace {

constexpr double kGeometryEpsilon = 1.0e-8;

struct Rgb888 {
    int red;
    int green;
    int blue;
};

bool isValid(Rgb565Surface surface)
{
    return surface.pixels != nullptr && surface.width > 0 && surface.height > 0 &&
           surface.stride_pixels >= surface.width;
}

bool isValid(Rgb565ImageView image)
{
    return image.pixels != nullptr && image.width > 0 && image.height > 0 && image.stride_pixels >= image.width;
}

double cross(PointF first, PointF second, PointF third)
{
    return static_cast<double>(second.x - first.x) * static_cast<double>(third.y - second.y) -
           static_cast<double>(second.y - first.y) * static_cast<double>(third.x - second.x);
}

bool isFiniteAndConvex(const ProjectedQuad& quad)
{
    const std::array<PointF, 4> points = {quad.top_left, quad.top_right, quad.bottom_right, quad.bottom_left};
    for (const auto point : points) {
        if (!std::isfinite(point.x) || !std::isfinite(point.y)) {
            return false;
        }
    }

    double orientation = 0.0;
    for (std::size_t index = 0; index < points.size(); ++index) {
        const double value =
            cross(points[index], points[(index + 1) % points.size()], points[(index + 2) % points.size()]);
        if (std::abs(value) <= kGeometryEpsilon) {
            return false;
        }
        if (orientation == 0.0) {
            orientation = value;
        } else if ((value > 0.0) != (orientation > 0.0)) {
            return false;
        }
    }
    return true;
}

bool invertMatrix(const std::array<double, 9>& matrix, std::array<double, 9>& inverse)
{
    const double cofactor_00 = matrix[4] * matrix[8] - matrix[5] * matrix[7];
    const double cofactor_01 = matrix[2] * matrix[7] - matrix[1] * matrix[8];
    const double cofactor_02 = matrix[1] * matrix[5] - matrix[2] * matrix[4];
    const double cofactor_10 = matrix[5] * matrix[6] - matrix[3] * matrix[8];
    const double cofactor_11 = matrix[0] * matrix[8] - matrix[2] * matrix[6];
    const double cofactor_12 = matrix[2] * matrix[3] - matrix[0] * matrix[5];
    const double cofactor_20 = matrix[3] * matrix[7] - matrix[4] * matrix[6];
    const double cofactor_21 = matrix[1] * matrix[6] - matrix[0] * matrix[7];
    const double cofactor_22 = matrix[0] * matrix[4] - matrix[1] * matrix[3];
    const double determinant = matrix[0] * cofactor_00 + matrix[1] * cofactor_10 + matrix[2] * cofactor_20;
    if (!std::isfinite(determinant) || std::abs(determinant) <= kGeometryEpsilon) {
        return false;
    }

    const double reciprocal = 1.0 / determinant;
    inverse = {cofactor_00 * reciprocal, cofactor_01 * reciprocal, cofactor_02 * reciprocal,
               cofactor_10 * reciprocal, cofactor_11 * reciprocal, cofactor_12 * reciprocal,
               cofactor_20 * reciprocal, cofactor_21 * reciprocal, cofactor_22 * reciprocal};
    return true;
}

bool inverseProjection(const ProjectedQuad& quad, std::array<double, 9>& inverse)
{
    const double x0 = quad.top_left.x;
    const double y0 = quad.top_left.y;
    const double x1 = quad.top_right.x;
    const double y1 = quad.top_right.y;
    const double x2 = quad.bottom_right.x;
    const double y2 = quad.bottom_right.y;
    const double x3 = quad.bottom_left.x;
    const double y3 = quad.bottom_left.y;
    const double dx1 = x1 - x2;
    const double dx2 = x3 - x2;
    const double dx3 = x0 - x1 + x2 - x3;
    const double dy1 = y1 - y2;
    const double dy2 = y3 - y2;
    const double dy3 = y0 - y1 + y2 - y3;

    std::array<double, 9> projection{};
    if (std::abs(dx3) <= kGeometryEpsilon && std::abs(dy3) <= kGeometryEpsilon) {
        projection = {x1 - x0, x3 - x0, x0, y1 - y0, y3 - y0, y0, 0.0, 0.0, 1.0};
    } else {
        const double denominator = dx1 * dy2 - dx2 * dy1;
        if (std::abs(denominator) <= kGeometryEpsilon) {
            return false;
        }
        const double projective_x = (dx3 * dy2 - dx2 * dy3) / denominator;
        const double projective_y = (dx1 * dy3 - dx3 * dy1) / denominator;
        projection = {x1 - x0 + projective_x * x1,
                      x3 - x0 + projective_y * x3,
                      x0,
                      y1 - y0 + projective_x * y1,
                      y3 - y0 + projective_y * y3,
                      y0,
                      projective_x,
                      projective_y,
                      1.0};
    }
    return invertMatrix(projection, inverse);
}

Rgb888 unpack(std::uint16_t color)
{
    const int red5 = (color >> 11U) & 0x1fU;
    const int green6 = (color >> 5U) & 0x3fU;
    const int blue5 = color & 0x1fU;
    return {(red5 << 3) | (red5 >> 2), (green6 << 2) | (green6 >> 4), (blue5 << 3) | (blue5 >> 2)};
}

std::uint16_t pack(Rgb888 color)
{
    const int red5 = (std::clamp(color.red, 0, 255) * 31 + 127) / 255;
    const int green6 = (std::clamp(color.green, 0, 255) * 63 + 127) / 255;
    const int blue5 = (std::clamp(color.blue, 0, 255) * 31 + 127) / 255;
    return static_cast<std::uint16_t>((red5 << 11U) | (green6 << 5U) | blue5);
}

Rgb888 sampleNearest(Rgb565ImageView source, float u, float v)
{
    const int x = std::min(static_cast<int>(u * static_cast<float>(source.width)), source.width - 1);
    const int y = std::min(static_cast<int>(v * static_cast<float>(source.height)), source.height - 1);
    return unpack(source.pixels[static_cast<std::size_t>(y) * source.stride_pixels + x]);
}

// u and v are within [0, 1]. Fixed-point weights keep this cheap on the device.
Rgb888 sampleBilinear(Rgb565ImageView source, float u, float v)
{
    const float source_x = u * static_cast<float>(source.width - 1);
    const float source_y = v * static_cast<float>(source.height - 1);
    const int x0 = std::min(static_cast<int>(source_x), source.width - 1);
    const int y0 = std::min(static_cast<int>(source_y), source.height - 1);
    const int x1 = std::min(x0 + 1, source.width - 1);
    const int y1 = std::min(y0 + 1, source.height - 1);
    const int x_weight = static_cast<int>((source_x - static_cast<float>(x0)) * 256.0f + 0.5f);
    const int y_weight = static_cast<int>((source_y - static_cast<float>(y0)) * 256.0f + 0.5f);
    const std::uint16_t* row0 = source.pixels + static_cast<std::size_t>(y0) * source.stride_pixels;
    const std::uint16_t* row1 = source.pixels + static_cast<std::size_t>(y1) * source.stride_pixels;
    const Rgb888 top_left = unpack(row0[x0]);
    const Rgb888 top_right = unpack(row0[x1]);
    const Rgb888 bottom_left = unpack(row1[x0]);
    const Rgb888 bottom_right = unpack(row1[x1]);

    const auto interpolate = [x_weight, y_weight](int value_00, int value_10, int value_01, int value_11) {
        const int top = value_00 * (256 - x_weight) + value_10 * x_weight;
        const int bottom = value_01 * (256 - x_weight) + value_11 * x_weight;
        return (top * (256 - y_weight) + bottom * y_weight + 32768) >> 16;
    };
    return {interpolate(top_left.red, top_right.red, bottom_left.red, bottom_right.red),
            interpolate(top_left.green, top_right.green, bottom_left.green, bottom_right.green),
            interpolate(top_left.blue, top_right.blue, bottom_left.blue, bottom_right.blue)};
}

std::uint8_t multiply(std::uint8_t first, std::uint8_t second)
{
    return static_cast<std::uint8_t>((static_cast<unsigned int>(first) * second + 127U) / 255U);
}

void blendPixel(std::uint16_t& destination, Rgb888 source, std::uint8_t brightness, std::uint8_t alpha)
{
    source.red = (source.red * brightness + 127) / 255;
    source.green = (source.green * brightness + 127) / 255;
    source.blue = (source.blue * brightness + 127) / 255;
    if (alpha == 255) {
        destination = pack(source);
        return;
    }

    const Rgb888 background = unpack(destination);
    const int inverse_alpha = 255 - alpha;
    destination = pack({(source.red * alpha + background.red * inverse_alpha + 127) / 255,
                        (source.green * alpha + background.green * inverse_alpha + 127) / 255,
                        (source.blue * alpha + background.blue * inverse_alpha + 127) / 255});
}

// A quad edge as a line: the signed distance from it, in pixels, is positive inside the quad.
struct Edge {
    double normal_x = 0.0;
    double normal_y = 0.0;
    double offset = 0.0;

    double distance(double x, double y) const { return normal_x * x + normal_y * y + offset; }
};

std::array<Edge, 4> quadEdges(const std::array<PointF, 4>& points)
{
    double center_x = 0.0;
    double center_y = 0.0;
    for (const PointF point : points) {
        center_x += point.x / 4.0;
        center_y += point.y / 4.0;
    }
    std::array<Edge, 4> edges{};
    for (std::size_t index = 0; index < points.size(); ++index) {
        const PointF from = points[index];
        const PointF to = points[(index + 1) % points.size()];
        const double dx = static_cast<double>(to.x) - from.x;
        const double dy = static_cast<double>(to.y) - from.y;
        const double length = std::hypot(dx, dy);
        Edge edge{-dy / length, dx / length, 0.0};
        edge.offset = -(edge.normal_x * from.x + edge.normal_y * from.y);
        if (edge.distance(center_x, center_y) < 0.0) {
            edge = {-edge.normal_x, -edge.normal_y, -edge.offset};
        }
        edges[index] = edge;
    }
    return edges;
}

std::uint8_t opacityAt(const DrawStyle& style, float vertical_position)
{
    const float gradient = static_cast<float>(style.top_opacity) +
                           static_cast<float>(style.bottom_opacity - style.top_opacity) * vertical_position;
    return multiply(style.opacity, static_cast<std::uint8_t>(std::clamp(gradient + 0.5f, 0.0f, 255.0f)));
}

}  // namespace

std::size_t CoverRasterizer::draw(Rgb565Surface destination, Rgb565ImageView source, const ProjectedQuad& quad,
                                  const DrawStyle& style)
{
    if (!isValid(destination) || !isValid(source) || style.opacity == 0 || !isFiniteAndConvex(quad)) {
        return 0;
    }

    std::array<double, 9> inverse{};
    if (!inverseProjection(quad, inverse)) {
        return 0;
    }

    const std::array<PointF, 4> points = {quad.top_left, quad.top_right, quad.bottom_right, quad.bottom_left};
    const std::array<Edge, 4> edges = quadEdges(points);
    const auto [minimum_x, maximum_x] = std::minmax_element(
        points.begin(), points.end(), [](PointF first, PointF second) { return first.x < second.x; });
    const auto [minimum_y, maximum_y] = std::minmax_element(
        points.begin(), points.end(), [](PointF first, PointF second) { return first.y < second.y; });
    const double surface_left = destination.origin_x;
    const double surface_right = static_cast<double>(destination.origin_x) + destination.width;
    const double surface_top = destination.origin_y;
    const double surface_bottom = static_cast<double>(destination.origin_y) + destination.height;
    // Half a pixel of margin takes in the partly covered pixels along the edges.
    const double clipped_left = std::clamp(static_cast<double>(minimum_x->x) - 0.5, surface_left, surface_right);
    const double clipped_right = std::clamp(static_cast<double>(maximum_x->x) + 0.5, surface_left, surface_right);
    const double clipped_top = std::clamp(static_cast<double>(minimum_y->y) - 0.5, surface_top, surface_bottom);
    const double clipped_bottom = std::clamp(static_cast<double>(maximum_y->y) + 0.5, surface_top, surface_bottom);
    const int left = static_cast<int>(std::floor(clipped_left));
    const int right = static_cast<int>(std::ceil(clipped_right));
    const int top = static_cast<int>(std::floor(clipped_top));
    const int bottom = static_cast<int>(std::ceil(clipped_bottom));
    if (left >= right || top >= bottom) {
        return 0;
    }

    const bool fades = style.top_opacity != style.bottom_opacity;
    const std::uint8_t flat_alpha = multiply(style.opacity, style.top_opacity);
    std::size_t pixels_blended = 0;
    for (int y = top; y < bottom; ++y) {
        const double sample_y = y + 0.5;
        // Each edge's distance is linear along the row: normal_x * x + at_row. From it come the
        // row's partly covered span and, inside it, the span the quad covers fully.
        std::array<double, 4> at_row{};
        double cover_from = left + 0.5;
        double cover_to = right - 0.5;
        double solid_from = cover_from;
        double solid_to = cover_to;
        bool empty = false;
        for (std::size_t index = 0; index < edges.size(); ++index) {
            const Edge& edge = edges[index];
            at_row[index] = edge.normal_y * sample_y + edge.offset;
            if (std::abs(edge.normal_x) <= kGeometryEpsilon) {
                empty = empty || at_row[index] <= -0.5;
                if (at_row[index] < 0.5) {
                    solid_to = solid_from - 1.0;
                }
                continue;
            }
            const double partly = (-0.5 - at_row[index]) / edge.normal_x;
            const double fully = (0.5 - at_row[index]) / edge.normal_x;
            if (edge.normal_x > 0.0) {
                cover_from = std::max(cover_from, partly);
                solid_from = std::max(solid_from, fully);
            } else {
                cover_to = std::min(cover_to, partly);
                solid_to = std::min(solid_to, fully);
            }
        }
        if (empty || cover_from > cover_to) {
            continue;
        }
        const int x_begin = std::max(left, static_cast<int>(std::ceil(cover_from - 0.5)));
        const int x_end = std::min(right, static_cast<int>(std::floor(cover_to - 0.5)) + 1);
        const int solid_begin = static_cast<int>(std::ceil(solid_from - 0.5));
        const int solid_end = static_cast<int>(std::floor(solid_to - 0.5)) + 1;

        const double first_x = x_begin + 0.5;
        double u_numerator = inverse[0] * first_x + inverse[1] * sample_y + inverse[2];
        double v_numerator = inverse[3] * first_x + inverse[4] * sample_y + inverse[5];
        double denominator = inverse[6] * first_x + inverse[7] * sample_y + inverse[8];
        std::uint16_t* row =
            destination.pixels + static_cast<std::size_t>(y - destination.origin_y) * destination.stride_pixels;
        for (int x = x_begin; x < x_end;
             ++x, u_numerator += inverse[0], v_numerator += inverse[3], denominator += inverse[6]) {
            // How much of the pixel the quad covers, from the distance to its nearest edge, so
            // edges blend into what is behind them instead of stair-stepping.
            float coverage = 1.0f;
            if (x < solid_begin || x >= solid_end) {
                double nearest = std::numeric_limits<double>::max();
                for (std::size_t index = 0; index < edges.size(); ++index) {
                    nearest = std::min(nearest, edges[index].normal_x * (x + 0.5) + at_row[index]);
                }
                coverage = static_cast<float>(std::clamp(nearest + 0.5, 0.0, 1.0));
                if (coverage <= 0.0f) {
                    continue;
                }
            }
            if (std::abs(denominator) <= kGeometryEpsilon) {
                continue;
            }
            const double reciprocal = 1.0 / denominator;
            const float u = static_cast<float>(u_numerator * reciprocal);
            const float v = static_cast<float>(v_numerator * reciprocal);
            // Edge pixels reach just past the image; this only rejects points far outside it.
            if (!(u > -1.0f && u < 2.0f && v > -1.0f && v < 2.0f)) {
                continue;
            }
            const float clamped_u = std::clamp(u, 0.0f, 1.0f);
            const float clamped_v = std::clamp(v, 0.0f, 1.0f);
            std::uint8_t alpha = fades ? opacityAt(style, clamped_v) : flat_alpha;
            if (coverage < 1.0f) {
                alpha = static_cast<std::uint8_t>(static_cast<float>(alpha) * coverage + 0.5f);
            }
            if (alpha == 0) {
                continue;
            }
            const float texture_u = style.flip_horizontal ? 1.0f - clamped_u : clamped_u;
            const float texture_v = style.flip_vertical ? 1.0f - clamped_v : clamped_v;
            const Rgb888 sampled = style.filter == TextureFilter::Nearest
                                       ? sampleNearest(source, texture_u, texture_v)
                                       : sampleBilinear(source, texture_u, texture_v);
            blendPixel(row[x - destination.origin_x], sampled, style.brightness, alpha);
            ++pixels_blended;
        }
    }
    return pixels_blended;
}

ProjectedQuad CoverRasterizer::reflectedQuad(const ProjectedQuad& quad, float gap, float length)
{
    const PointF reflected_top_left{quad.bottom_left.x, quad.bottom_left.y + gap};
    const PointF reflected_top_right{quad.bottom_right.x, quad.bottom_right.y + gap};
    const PointF reflected_bottom_right{quad.bottom_right.x + (quad.bottom_right.x - quad.top_right.x) * length,
                                        quad.bottom_right.y + gap + (quad.bottom_right.y - quad.top_right.y) * length};
    const PointF reflected_bottom_left{quad.bottom_left.x + (quad.bottom_left.x - quad.top_left.x) * length,
                                       quad.bottom_left.y + gap + (quad.bottom_left.y - quad.top_left.y) * length};
    return {reflected_top_left, reflected_top_right, reflected_bottom_right, reflected_bottom_left};
}

std::size_t CoverRasterizer::drawReflection(Rgb565Surface destination, Rgb565ImageView source,
                                            const ProjectedQuad& quad, const DrawStyle& cover_style,
                                            const ReflectionStyle& reflection)
{
    if (!reflection.enabled || !std::isfinite(reflection.gap) || !std::isfinite(reflection.length) ||
        !std::isfinite(reflection.source_length) || reflection.length <= 0.0f || reflection.source_length <= 0.0f ||
        reflection.source_length > 1.0f || reflection.opacity == 0 || !isValid(source)) {
        return 0;
    }

    const int reflected_rows =
        std::clamp(static_cast<int>(std::lround(source.height * reflection.source_length)), 1, source.height);
    source.pixels += static_cast<std::size_t>(source.height - reflected_rows) * source.stride_pixels;
    source.height = reflected_rows;

    DrawStyle style = cover_style;
    style.brightness = multiply(style.brightness, reflection.brightness);
    style.opacity = multiply(style.opacity, reflection.opacity);
    style.top_opacity = reflection.top_opacity;
    style.bottom_opacity = reflection.bottom_opacity;
    style.flip_vertical = !style.flip_vertical;
    return draw(destination, source, reflectedQuad(quad, reflection.gap, reflection.length), style);
}

std::size_t CoverRasterizer::drawLayers(Rgb565Surface destination, const CoverLayer* layers, std::size_t count)
{
    if (!isValid(destination) || layers == nullptr || count == 0) {
        return 0;
    }

    std::size_t pixels_blended = 0;
    std::size_t previous = count;
    for (std::size_t rendered = 0; rendered < count; ++rendered) {
        std::size_t next = count;
        for (std::size_t index = 0; index < count; ++index) {
            const float depth = std::isfinite(layers[index].depth) ? layers[index].depth : 0.0f;
            if (previous != count) {
                const float previous_depth = std::isfinite(layers[previous].depth) ? layers[previous].depth : 0.0f;
                if (depth < previous_depth || (depth == previous_depth && index <= previous)) {
                    continue;
                }
            }
            if (next == count) {
                next = index;
                continue;
            }
            const float next_depth = std::isfinite(layers[next].depth) ? layers[next].depth : 0.0f;
            if (depth < next_depth || (depth == next_depth && index < next)) {
                next = index;
            }
        }
        if (next == count) {
            break;
        }
        const CoverLayer& layer = layers[next];
        pixels_blended += drawReflection(destination, layer.image, layer.quad, layer.style, layer.reflection);
        pixels_blended += draw(destination, layer.image, layer.quad, layer.style);
        previous = next;
    }
    return pixels_blended;
}

}  // namespace music::rendering
