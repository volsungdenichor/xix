#pragma once

#include <functional>
#include <string>
#include <utility>
#include <xix/drawing_context.hpp>
#include <xix/paint.hpp>
#include <xix/widget.hpp>

namespace xix
{

// Parameters of default_button_skin; the button itself does not use them.
struct button_theme_t
{
    float padding{ 8 };
    color_t background{ 60, 60, 60 };
    color_t hovered_background{ 80, 80, 80 };
    color_t pressed_background{ 40, 70, 120 };
    color_t text{ 255, 255, 255 };
    color_t focus_outline{ 90, 150, 230 };
};

// Decides the button's look from its state and label; the result fills the button bounds.
using button_skin_t = std::function<paint_t(const widget_state_t& state, const std::string& label)>;

// A state-dependent background, a centred padded label and a focus outline.
auto default_button_skin(font_t font, button_theme_t theme = {}) -> button_skin_t;

struct button_options_t
{
    rectangle_t<float> bounds;
    std::string label;
    widget_layout_t layout;
};

class button_t
{
public:
    static auto create(button_options_t options) -> result_t<button_t>;

    auto set_bounds(rectangle_t<float> bounds) -> result_t<>;
    void set_label(std::string label) { options_.label = std::move(label); }
    auto handle_event(const event_t& event) -> result_t<bool>;
    // Draws with default_button_skin(font).
    auto view(const font_t& font) const -> scene_t;
    auto view(const button_skin_t& skin) const -> scene_t;

    // True after the handle_event call that clicked the button; cleared by the next call.
    auto clicked() const -> bool { return clicked_; }
    auto focused() const -> bool { return focused_; }
    void set_focused(bool focused);
    auto hovered() const -> bool { return hovered_; }
    auto state() const -> widget_state_t { return { .hovered = hovered_, .pressed = pressed(), .focused = focused_ }; }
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
