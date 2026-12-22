#include <algorithm>
#include <utility>
#include <xix/layout.hpp>
#include <xix/paint.hpp>

namespace xix
{
namespace
{

auto aligned(float start, float available, float size, align_t align) -> float
{
    switch (align)
    {
        case align_t::start: return start;
        case align_t::center: return start + (available - size) / 2;
        case align_t::end: return start + available - size;
    }
    return start;
}

}  // namespace

auto fit_image(rectangle_t<float> source, rectangle_t<float> box, fit_t fit) -> std::optional<image_placement_t>
{
    if (!(source.extent.width > 0 && source.extent.height > 0 && box.extent.width > 0 && box.extent.height > 0))
    {
        return std::nullopt;
    }
    float scale_x = box.extent.width / source.extent.width;
    float scale_y = box.extent.height / source.extent.height;
    switch (fit)
    {
        case fit_t::stretch: break;
        case fit_t::contain: scale_x = scale_y = std::min(scale_x, scale_y); break;
        case fit_t::cover: scale_x = scale_y = std::max(scale_x, scale_y); break;
        case fit_t::none: scale_x = scale_y = 1; break;
    }
    const extent_t<float> size{ source.extent.width * scale_x, source.extent.height * scale_y };
    const rectangle_t<float> full{ { aligned(box.location.x, box.extent.width, size.width, align_t::center),
                                     aligned(box.location.y, box.extent.height, size.height, align_t::center) },
                                   size };
    // Crop the scaled image to the box and map the visible part back to source coordinates.
    const auto visible = layout::intersect(full, box);
    if (!(visible.extent.width > 0 && visible.extent.height > 0))
    {
        return std::nullopt;
    }
    const rectangle_t<float> mapped{ { source.location.x + (visible.location.x - full.location.x) / scale_x,
                                       source.location.y + (visible.location.y - full.location.y) / scale_y },
                                     { visible.extent.width / scale_x, visible.extent.height / scale_y } };
    // Mapping back can round slightly outside the source, which draw_texture rejects.
    const auto cropped = layout::intersect(mapped, source);
    if (!(cropped.extent.width > 0 && cropped.extent.height > 0))
    {
        return std::nullopt;
    }
    return image_placement_t{ cropped, visible };
}

namespace paint
{

auto nothing() -> paint_t
{
    return [](rectangle_t<float>) { return scene_t{}; };
}

auto solid(color_t color) -> paint_t
{
    return [color](rectangle_t<float> box) { return scene_t{ fill_rectangle(box, color) }; };
}

auto outline(color_t color, float width) -> paint_t
{
    return [color, width](rectangle_t<float> box)
    {
        const auto [x, y] = box.location;
        const auto [w, h] = box.extent;
        const float horizontal = std::min(width, h / 2);
        const float vertical = std::min(width, w / 2);
        scene_t scene;
        for (const rectangle_t<float> edge :
             { rectangle_t<float>{ { x, y }, { w, horizontal } },
               rectangle_t<float>{ { x, y + h - horizontal }, { w, horizontal } },
               rectangle_t<float>{ { x, y + horizontal }, { vertical, h - 2 * horizontal } },
               rectangle_t<float>{ { x + w - vertical, y + horizontal }, { vertical, h - 2 * horizontal } } })
        {
            // Skips empty edges; a non-finite width still reaches fill_rectangle, which reports it.
            if (!(edge.extent.width <= 0 || edge.extent.height <= 0))
            {
                scene.push_back(fill_rectangle(edge, color));
            }
        }
        return scene;
    };
}

auto layers(std::vector<paint_t> layers) -> paint_t
{
    return [layers = std::move(layers)](rectangle_t<float> box)
    {
        scene_t scene;
        for (const auto& layer : layers)
        {
            if (layer)
            {
                auto part = layer(box);
                scene.insert(scene.end(), std::make_move_iterator(part.begin()), std::make_move_iterator(part.end()));
            }
        }
        return scene;
    };
}

auto inset(insets_t insets, paint_t content) -> paint_t
{
    return [insets, content = std::move(content)](rectangle_t<float> box)
    { return content ? content(layout::inset(box, insets.left, insets.top, insets.right, insets.bottom)) : scene_t{}; };
}

auto inset(float all, paint_t content) -> paint_t
{
    return inset(insets_t{ all, all, all, all }, std::move(content));
}

auto text(font_t font, std::string text, color_t color, align_t align_x, align_t align_y) -> paint_t
{
    return [font = std::move(font), text = std::move(text), color, align_x, align_y](rectangle_t<float> box)
    {
        if (text.empty())
        {
            return scene_t{};
        }
        // Measuring needs the font at render time, so placement happens inside the drawing operation.
        return scene_t{ [=](drawing_context_t& context) -> result_t<>
                        {
                            auto size = font.measure(text);
                            if (!size)
                            {
                                return forward_error(std::move(size));
                            }
                            const point_t<float> location{
                                std::max(box.location.x, aligned(box.location.x, box.extent.width, size->width, align_x)),
                                aligned(box.location.y, box.extent.height, size->height, align_y)
                            };
                            return context.draw_text_clipped(font, text, location, color, box);
                        } };
    };
}

auto image(texture_t texture, rectangle_t<float> source, fit_t fit) -> paint_t
{
    return [texture = std::move(texture), source, fit](rectangle_t<float> box)
    {
        const auto placement = fit_image(source, box, fit);
        return placement ? scene_t{ draw_texture(texture, placement->source, placement->destination) } : scene_t{};
    };
}

auto image(texture_t texture, fit_t fit) -> paint_t
{
    const rectangle_t<float> source{ { 0, 0 }, texture.extent() };
    return image(std::move(texture), source, fit);
}

}  // namespace paint

}  // namespace xix
