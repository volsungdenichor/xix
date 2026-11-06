#pragma once

#include <esdeel/assets.hpp>
#include <esdeel/types.hpp>
#include <string>
#include <utility>

namespace esdeel
{
namespace detail
{
class runtime_t;
}

class drawing_context_t
{
public:
    using result_t = std::expected<void, error_t>;
    drawing_context_t(const drawing_context_t&) = delete;
    drawing_context_t& operator=(const drawing_context_t&) = delete;
    drawing_context_t(drawing_context_t&&) = delete;
    drawing_context_t& operator=(drawing_context_t&&) = delete;

    auto clear(color_t color) -> result_t;
    auto fill_rectangle(const rectangle_t<float>& rectangle, color_t color) -> result_t;
    auto outline_rectangle(const rectangle_t<float>& rectangle, color_t color) -> result_t;
    auto draw_point(point_t<float> point, color_t color) -> result_t;
    auto draw_line(point_t<float> from, point_t<float> to, color_t color) -> result_t;
    auto draw_text(const font_t& font, const std::string& text, point_t<float> location, color_t color) -> result_t;
    auto draw_texture(const texture_t& texture, const rectangle_t<float>& destination) -> result_t;
    auto draw_texture(const texture_t& texture, const rectangle_t<float>& source, const rectangle_t<float>& destination)
        -> result_t;

private:
    friend class detail::runtime_t;
    struct implementation_t;
    explicit drawing_context_t(implementation_t& impl) : impl_(&impl) { }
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

}  // namespace esdeel
