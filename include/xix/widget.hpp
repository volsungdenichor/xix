#pragma once

#include <functional>
#include <xix/types.hpp>

namespace xix
{

// Interaction state a skin can style, like the CSS :hover, :active and :focus pseudo-classes.
struct widget_state_t
{
    bool hovered{};
    bool pressed{};
    bool focused{};
};

// Maps the window extent reported by window_resized_t to widget bounds.
using widget_layout_t = std::function<result_t<rectangle_t<float>>(extent_t<float> window)>;

inline auto fill_window(float left, float top, float right, float bottom) -> widget_layout_t
{
    return [=](extent_t<float> window) -> result_t<rectangle_t<float>>
    { return rectangle_t<float>{ { left, top }, { window.width - left - right, window.height - top - bottom } }; };
}

inline auto fill_window(float margin = 0) -> widget_layout_t
{
    return fill_window(margin, margin, margin, margin);
}

}  // namespace xix
