#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <xix/drawing_context.hpp>
#include <xix/widget.hpp>

namespace xix
{

struct text_field_style_t
{
    float padding{ 6 };
    float caret_width{ 1 };
    // Seconds the caret stays visible and hidden; zero disables blinking.
    float blink_interval{ 0.5F };
    color_t background{ 25, 25, 28 };
    color_t text{ 255, 255, 255 };
    color_t placeholder{ 130, 130, 130 };
    color_t caret{ 255, 255, 255 };
    color_t border{ 80, 80, 80 };
    color_t focus_outline{ 90, 150, 230 };
};

struct text_field_options_t
{
    rectangle_t<float> bounds;
    std::string text;
    std::string placeholder;
    // Maximum number of Unicode code points.
    std::optional<std::size_t> max_length;
    text_field_style_t style;
    widget_layout_t layout;
};

// Single-line UTF-8 text field. The font is required up front because handling events (placing the caret on
// click, scrolling it into view) measures text; create it with font_t::create before run().
class text_field_t
{
public:
    static auto create(font_t font, text_field_options_t options) -> result_t<text_field_t>;

    auto set_bounds(rectangle_t<float> bounds) -> result_t<>;
    // Replaces the text and moves the caret to its end. Invalid UTF-8 or text over max_length is rejected.
    auto set_text(std::string text) -> result_t<>;
    auto handle_event(const event_t& event) -> result_t<bool>;
    auto view() const -> scene_t;

    auto text() const -> const std::string& { return text_; }
    // Caret position as a byte offset into text(), always on a code point boundary.
    auto caret() const -> std::size_t { return caret_; }
    // True after the handle_event call that edited the text; cleared by the next call.
    auto changed() const -> bool { return changed_; }
    // True after the handle_event call in which Enter was pressed; cleared by the next call.
    auto submitted() const -> bool { return submitted_; }
    auto focused() const -> bool { return focused_; }
    void set_focused(bool focused);
    // Whether SDL text input should be enabled; pass it on with transition_t::text_input.
    auto wants_text_input() const -> bool { return focused_; }
    auto bounds() const -> rectangle_t<float> { return options_.bounds; }

private:
    text_field_t(font_t font, text_field_options_t options, float line_height);
    auto inner() const -> rectangle_t<float>;
    auto set_caret(std::size_t caret) -> result_t<>;
    auto insert(const std::string& text) -> result_t<>;
    auto caret_at(float x) const -> result_t<std::size_t>;
    auto handle_key(const key_changed_t& key) -> result_t<bool>;

    font_t font_;
    text_field_options_t options_;
    float line_height_{};
    std::string text_;
    std::size_t caret_{};
    float caret_x_{};
    float scroll_{};
    double blink_time_{};
    bool focused_{};
    bool changed_{};
    bool submitted_{};
};

}  // namespace xix
