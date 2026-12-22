#include <algorithm>
#include <cmath>
#include <utility>
#include <xix/modal.hpp>

namespace xix
{
namespace
{

auto valid(float value) -> bool
{
    return std::isfinite(value) && value >= 0;
}

auto is_input(const event_t& event) -> bool
{
    return std::holds_alternative<key_changed_t>(event) || std::holds_alternative<pointer_moved_t>(event)
           || std::holds_alternative<pointer_button_changed_t>(event) || std::holds_alternative<pointer_scrolled_t>(event)
           || std::holds_alternative<text_input_t>(event) || std::holds_alternative<text_editing_t>(event)
           || std::holds_alternative<touch_t>(event);
}

}  // namespace

auto modal_t::create(modal_options_t options) -> result_t<modal_t>
{
    const auto& style = options.style;
    if (!valid(options.extent.width) || !valid(options.extent.height) || !valid(style.title_height) || !valid(style.padding))
    {
        return error(error_t{ "create modal", "Extent, title height and padding must be finite and nonnegative" });
    }
    return modal_t{ std::move(options) };
}

auto modal_t::frame_for(extent_t<float> window) const -> rectangle_t<float>
{
    return layout::centered({ { 0, 0 }, window }, options_.extent);
}

auto modal_t::content_for(extent_t<float> window) const -> rectangle_t<float>
{
    const auto& style = options_.style;
    const auto content
        = layout::inset(frame_for(window), style.padding, style.title_height + style.padding, style.padding, style.padding);
    return { content.location, { std::max(content.extent.width, 0.F), std::max(content.extent.height, 0.F) } };
}

auto modal_t::content_layout(layout::node_t tree, std::string id) const -> widget_layout_t
{
    return
        [frame = *this, tree = std::move(tree), id = std::move(id)](extent_t<float> window) -> result_t<rectangle_t<float>>
    { return layout::resolve(tree, frame.content_for(window)).and_then([&](const auto& areas) { return areas.get(id); }); };
}

auto modal_t::handle_event(const event_t& event) -> result_t<bool>
{
    if (const auto* resized = std::get_if<window_resized_t>(&event))
    {
        if (!valid(resized->extent.width) || !valid(resized->extent.height))
        {
            return error(error_t{ "modal event", "Window extent must be finite and nonnegative" });
        }
        window_ = resized->extent;
        return false;
    }
    return open_ && is_input(event);
}

auto modal_t::view(const font_t& font) const -> scene_t
{
    if (!open_)
    {
        return {};
    }
    const auto& style = options_.style;
    const auto frame = bounds();
    const rectangle_t<float> title_bar{ frame.location,
                                        { frame.extent.width, std::min(style.title_height, frame.extent.height) } };
    const auto title_clip = layout::inset(title_bar, style.padding, 0, style.padding, 0);
    scene_t scene{ fill_rectangle({ { 0, 0 }, window_ }, style.overlay),
                   fill_rectangle(frame, style.background),
                   fill_rectangle(title_bar, style.title_background) };
    if (!options_.title.empty())
    {
        scene.push_back(
            [font, title = options_.title, title_clip, color = style.text](drawing_context_t& context) -> result_t<>
            {
                auto size = font.measure(title);
                if (!size)
                {
                    return forward_error(std::move(size));
                }
                const point_t<float> location{ title_clip.location.x,
                                               title_clip.location.y + (title_clip.extent.height - size->height) / 2 };
                return context.draw_text_clipped(font, title, location, color, title_clip);
            });
    }
    scene.push_back(outline_rectangle(frame, style.border));
    return scene;
}

}  // namespace xix
