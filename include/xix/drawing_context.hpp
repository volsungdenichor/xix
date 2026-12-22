#pragma once

#include <xix/assets.hpp>
#include <xix/polygon.hpp>
#include <xix/types.hpp>
#include <functional>
#include <string>
#include <utility>

namespace xix
{
namespace detail
{
class runtime_t;
}

class drawing_context_t
{
public:
    drawing_context_t(const drawing_context_t&) = delete;
    drawing_context_t& operator=(const drawing_context_t&) = delete;
    drawing_context_t(drawing_context_t&&) = delete;
    drawing_context_t& operator=(drawing_context_t&&) = delete;

    auto clear(color_t color) -> result_t<>;
    auto fill_rectangle(const rectangle_t<float>& rectangle, color_t color) -> result_t<>;
    auto fill_polygon(const std::vector<point_t<float>>& points, color_t color) -> result_t<>;
    auto fill_polygon(const polygon_t& polygon, color_t color) -> result_t<>;
    auto outline_rectangle(const rectangle_t<float>& rectangle, color_t color) -> result_t<>;
    auto draw_point(point_t<float> point, color_t color) -> result_t<>;
    auto draw_line(point_t<float> from, point_t<float> to, color_t color) -> result_t<>;
    auto draw_text(const font_t& font, const std::string& text, point_t<float> location, color_t color) -> result_t<>;
    auto draw_text_clipped(
        const font_t& font, const std::string& text, point_t<float> location, color_t color, rectangle_t<float> clip)
        -> result_t<>;
    // Draws the scene with drawing limited to clip, intersected with any enclosing clip.
    auto draw_clipped(const rectangle_t<float>& clip, const scene_t& scene) -> result_t<>;
    auto draw_texture(const texture_t& texture, const rectangle_t<float>& destination) -> result_t<>;
    auto draw_texture(const texture_t& texture, const rectangle_t<float>& source, const rectangle_t<float>& destination)
        -> result_t<>;

private:
    friend class detail::runtime_t;
    struct implementation_t;
    explicit drawing_context_t(implementation_t& impl) : impl_(&impl) { }
    auto with_clip(rectangle_t<float> clip, const char* operation, const std::function<result_t<>()>& draw) -> result_t<>;
    implementation_t* impl_;
};

inline auto clear(color_t color) -> drawing_operation_t
{
    return [color](drawing_context_t& context) { return context.clear(color); };
}

inline auto fill_rectangle(rectangle_t<float> rectangle, color_t color) -> drawing_operation_t
{
    return [rectangle, color](drawing_context_t& context) { return context.fill_rectangle(rectangle, color); };
}

inline auto fill_polygon(std::vector<point_t<float>> points, color_t color) -> drawing_operation_t
{
    return [points = std::move(points), color](drawing_context_t& context) { return context.fill_polygon(points, color); };
}

inline auto fill_polygon(polygon_t polygon, color_t color) -> drawing_operation_t
{
    return [polygon = std::move(polygon), color](drawing_context_t& context)
    { return context.fill_polygon(polygon, color); };
}

inline auto outline_rectangle(rectangle_t<float> rectangle, color_t color) -> drawing_operation_t
{
    return [rectangle, color](drawing_context_t& context) { return context.outline_rectangle(rectangle, color); };
}

inline auto draw_point(point_t<float> point, color_t color) -> drawing_operation_t
{
    return [point, color](drawing_context_t& context) { return context.draw_point(point, color); };
}

inline auto draw_line(point_t<float> from, point_t<float> to, color_t color) -> drawing_operation_t
{
    return [from, to, color](drawing_context_t& context) { return context.draw_line(from, to, color); };
}

inline auto draw_text(font_t font, std::string text, point_t<float> location, color_t color) -> drawing_operation_t
{
    return [font = std::move(font), text = std::move(text), location, color](drawing_context_t& context)
    { return context.draw_text(font, text, location, color); };
}

inline auto draw_text_clipped(font_t font, std::string text, point_t<float> location, color_t color, rectangle_t<float> clip)
    -> drawing_operation_t
{
    return [font = std::move(font), text = std::move(text), location, color, clip](drawing_context_t& context)
    { return context.draw_text_clipped(font, text, location, color, clip); };
}

inline auto draw_clipped(rectangle_t<float> clip, scene_t scene) -> drawing_operation_t
{
    return [clip, scene = std::move(scene)](drawing_context_t& context) { return context.draw_clipped(clip, scene); };
}

inline auto draw_texture(texture_t texture, rectangle_t<float> destination) -> drawing_operation_t
{
    return [texture = std::move(texture), destination](drawing_context_t& context)
    { return context.draw_texture(texture, destination); };
}

inline auto draw_texture(texture_t texture, rectangle_t<float> source, rectangle_t<float> destination) -> drawing_operation_t
{
    return [texture = std::move(texture), source, destination](drawing_context_t& context)
    { return context.draw_texture(texture, source, destination); };
}

}  // namespace xix
