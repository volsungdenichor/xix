#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>
#include <xix/assets.hpp>
#include <xix/drawing_context.hpp>
#include <xix/types.hpp>

namespace xix
{

// Anything that can fill a box: a colour, an image, text, or a composition of those. Like a CSS <image>, a paint
// has no position of its own; the box comes from layout. An empty paint_t draws nothing.
using paint_t = std::function<scene_t(rectangle_t<float> box)>;

struct insets_t
{
    float left{};
    float top{};
    float right{};
    float bottom{};
};

enum class align_t
{
    start,
    center,
    end
};

// How an image fills a box, like CSS object-fit.
enum class fit_t
{
    stretch,  // fill, ignoring the aspect ratio
    contain,  // largest size that fits, centred
    cover,    // smallest size that fills, centred and cropped
    none      // natural size, centred and cropped
};

struct image_placement_t
{
    rectangle_t<float> source;
    rectangle_t<float> destination;
};

// Source and destination rectangles drawing source into box with fit; std::nullopt when nothing is visible.
auto fit_image(rectangle_t<float> source, rectangle_t<float> box, fit_t fit) -> std::optional<image_placement_t>;

namespace paint
{

auto nothing() -> paint_t;
auto solid(color_t color) -> paint_t;
// Border drawn inside the box.
auto outline(color_t color, float width = 1) -> paint_t;
// Paints the layers in order, so later layers are drawn on top.
auto layers(std::vector<paint_t> layers) -> paint_t;
auto inset(insets_t insets, paint_t content) -> paint_t;
auto inset(float all, paint_t content) -> paint_t;
// One line of text aligned in the box and clipped to it. When the text is wider than the box, its start stays visible.
auto text(font_t font, std::string text, color_t color, align_t align_x = align_t::center, align_t align_y = align_t::center)
    -> paint_t;
auto image(texture_t texture, fit_t fit = fit_t::stretch) -> paint_t;
// Draws a region of the texture, e.g. one icon from an atlas.
auto image(texture_t texture, rectangle_t<float> source, fit_t fit = fit_t::stretch) -> paint_t;

}  // namespace paint

}  // namespace xix
