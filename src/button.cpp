#include <algorithm>
#include <cmath>
#include <utility>
#include <xix/button.hpp>
#include <xix/layout.hpp>

namespace xix
{
namespace
{

auto finite(point_t<float> point) -> bool
{
    return std::isfinite(point.x) && std::isfinite(point.y);
}

auto valid_bounds(rectangle_t<float> bounds) -> bool
{
    return finite(bounds.location) && std::isfinite(bounds.extent.width) && std::isfinite(bounds.extent.height)
           && bounds.extent.width >= 0 && bounds.extent.height >= 0 && std::isfinite(bounds.location.x + bounds.extent.width)
           && std::isfinite(bounds.location.y + bounds.extent.height);
}

}  // namespace

button_t::button_t(button_options_t options) : options_(std::move(options)) { }

auto button_t::create(button_options_t options) -> result_t<button_t>
{
    if (!valid_bounds(options.bounds))
    {
        return error(error_t{ "create button", "Bounds must be finite and nonnegative" });
    }
    return button_t{ std::move(options) };
}

auto button_t::set_bounds(rectangle_t<float> bounds) -> result_t<>
{
    if (!valid_bounds(bounds))
    {
        return error(error_t{ "set button bounds", "Bounds must be finite and nonnegative" });
    }
    options_.bounds = bounds;
    return {};
}

void button_t::set_focused(bool focused)
{
    focused_ = focused;
    if (!focused)
    {
        key_pressed_ = false;
    }
}

auto button_t::handle_key(const key_changed_t& key) -> bool
{
    const bool space = key.keycode == keycodes::space;
    const bool enter = key.keycode == keycodes::enter || key.keycode == keycodes::keypad_enter;
    if (!focused_ || (!space && !enter))
    {
        return false;
    }
    if (enter)
    {
        // Enter clicks immediately; repeats are consumed without clicking again.
        clicked_ = key.pressed && !key.repeat;
        return key.pressed;
    }
    // Space clicks on release, like desktop toolkits, so the press can be seen.
    if (key.pressed)
    {
        key_pressed_ = true;
        return true;
    }
    if (!key_pressed_)
    {
        return false;
    }
    key_pressed_ = false;
    clicked_ = true;
    return true;
}

auto button_t::handle_event(const event_t& event) -> result_t<bool>
{
    clicked_ = false;
    if (const auto* resized = std::get_if<window_resized_t>(&event))
    {
        if (!options_.layout)
        {
            return false;
        }
        auto computed = options_.layout(resized->extent);
        if (!computed)
        {
            return forward_error(std::move(computed));
        }
        computed->extent.width = std::max(computed->extent.width, 0.F);
        computed->extent.height = std::max(computed->extent.height, 0.F);
        if (auto result = set_bounds(*computed); !result)
        {
            return forward_error(std::move(result));
        }
        return false;
    }
    if (const auto* focus = std::get_if<window_focus_changed_t>(&event); focus && !focus->focused)
    {
        pointer_pressed_ = false;
        key_pressed_ = false;
        return false;
    }
    if (const auto* key = std::get_if<key_changed_t>(&event))
    {
        return handle_key(*key);
    }
    if (const auto* motion = std::get_if<pointer_moved_t>(&event))
    {
        if (!finite(motion->location))
        {
            return error(error_t{ "button event", "Pointer coordinates must be finite" });
        }
        hovered_ = layout::contains(options_.bounds, motion->location);
        return pointer_pressed_;
    }
    if (const auto* button = std::get_if<pointer_button_changed_t>(&event); button && button->button == 1)
    {
        if (!finite(button->location))
        {
            return error(error_t{ "button event", "Pointer coordinates must be finite" });
        }
        hovered_ = layout::contains(options_.bounds, button->location);
        if (button->pressed)
        {
            focused_ = hovered_;
            if (!hovered_)
            {
                key_pressed_ = false;
            }
            pointer_pressed_ = hovered_;
            return hovered_;
        }
        if (!pointer_pressed_)
        {
            return false;
        }
        pointer_pressed_ = false;
        // Releasing outside cancels the click, so a press can be aborted by dragging away.
        clicked_ = hovered_;
        return true;
    }
    return false;
}

auto default_button_skin(font_t font, button_theme_t theme) -> button_skin_t
{
    return [font = std::move(font), theme](const widget_state_t& state, const std::string& label) -> paint_t
    {
        const auto background = state.pressed   ? theme.pressed_background
                                : state.hovered ? theme.hovered_background
                                                : theme.background;
        return paint::layers({ paint::solid(background),
                               paint::inset(theme.padding, paint::text(font, label, theme.text)),
                               state.focused ? paint::outline(theme.focus_outline) : paint::nothing() });
    };
}

auto button_t::view(const font_t& font) const -> scene_t
{
    return view(default_button_skin(font));
}

auto button_t::view(const button_skin_t& skin) const -> scene_t
{
    if (!skin)
    {
        return { [](drawing_context_t&) -> result_t<> { return error(error_t{ "draw button", "Button skin is empty" }); } };
    }
    const auto paint = skin(state(), options_.label);
    return paint ? paint(options_.bounds) : scene_t{};
}

}  // namespace xix
