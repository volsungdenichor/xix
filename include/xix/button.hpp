#pragma once

#include <string>
#include <utility>
#include <xix/drawing_context.hpp>
#include <xix/widget.hpp>

namespace xix
{

struct button_style_t
{
    float padding{ 8 };
    color_t background{ 60, 60, 60 };
    color_t hovered_background{ 80, 80, 80 };
    color_t pressed_background{ 40, 70, 120 };
    color_t text{ 255, 255, 255 };
    color_t focus_outline{ 90, 150, 230 };
};

struct button_options_t
{
    rectangle_t<float> bounds;
    std::string label;
    button_style_t style;
    widget_layout_t layout;
};

class button_t
{
public:
    static auto create(button_options_t options) -> result_t<button_t>;

    auto set_bounds(rectangle_t<float> bounds) -> result_t<>;
    void set_label(std::string label) { options_.label = std::move(label); }
    auto handle_event(const event_t& event) -> result_t<bool>;
    auto view(const font_t& font) const -> scene_t;

    // True after the handle_event call that clicked the button; cleared by the next call.
    auto clicked() const -> bool { return clicked_; }
    auto focused() const -> bool { return focused_; }
    void set_focused(bool focused);
    auto hovered() const -> bool { return hovered_; }
    auto pressed() const -> bool { return (pointer_pressed_ && hovered_) || key_pressed_; }
    auto bounds() const -> rectangle_t<float> { return options_.bounds; }
    auto label() const -> const std::string& { return options_.label; }

private:
    explicit button_t(button_options_t options);
    auto handle_key(const key_changed_t& key) -> bool;

    button_options_t options_;
    bool clicked_{};
    bool focused_{};
    bool hovered_{};
    bool pointer_pressed_{};
    bool key_pressed_{};
};

}  // namespace xix
