#include <algorithm>
#include <cmath>
#include <utility>
#include <xix/layout.hpp>
#include <xix/text_field.hpp>

namespace xix
{
namespace
{

auto continuation(char c) -> bool
{
    return (static_cast<unsigned char>(c) & 0xC0) == 0x80;
}

auto next_boundary(const std::string& text, std::size_t i) -> std::size_t
{
    for (++i; i < text.size() && continuation(text[i]); ++i)
    {
    }
    return std::min(i, text.size());
}

auto previous_boundary(const std::string& text, std::size_t i) -> std::size_t
{
    for (--i; i > 0 && continuation(text[i]); --i)
    {
    }
    return i;
}

auto code_points(const std::string& text) -> std::size_t
{
    return static_cast<std::size_t>(std::count_if(text.begin(), text.end(), [](char c) { return !continuation(c); }));
}

// Rejects malformed, overlong and surrogate encodings.
auto valid_utf8(const std::string& text) -> bool
{
    for (std::size_t i = 0; i < text.size();)
    {
        const auto lead = static_cast<unsigned char>(text[i]);
        std::size_t length{};
        char32_t value{};
        if (lead < 0x80)
        {
            ++i;
            continue;
        }
        if ((lead & 0xE0) == 0xC0)
        {
            length = 2;
            value = lead & 0x1F;
        }
        else if ((lead & 0xF0) == 0xE0)
        {
            length = 3;
            value = lead & 0x0F;
        }
        else if ((lead & 0xF8) == 0xF0)
        {
            length = 4;
            value = lead & 0x07;
        }
        else
        {
            return false;
        }
        if (i + length > text.size())
        {
            return false;
        }
        for (std::size_t k = 1; k < length; ++k)
        {
            if (!continuation(text[i + k]))
            {
                return false;
            }
            value = (value << 6) | (static_cast<unsigned char>(text[i + k]) & 0x3F);
        }
        constexpr char32_t minimum[] = { 0, 0, 0x80, 0x800, 0x10000 };
        if (value < minimum[length] || value > 0x10FFFF || (value >= 0xD800 && value <= 0xDFFF))
        {
            return false;
        }
        i += length;
    }
    return true;
}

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

auto nonnegative(float value) -> bool
{
    return std::isfinite(value) && value >= 0;
}

}  // namespace

text_field_t::text_field_t(font_t font, text_field_options_t options, float line_height)
    : font_(std::move(font))
    , options_(std::move(options))
    , line_height_(line_height)
    , text_(std::move(options_.text))
{
}

auto text_field_t::create(font_t font, text_field_options_t options) -> result_t<text_field_t>
{
    const auto& style = options.style;
    if (!valid_bounds(options.bounds) || !nonnegative(style.padding) || !nonnegative(style.caret_width)
        || !nonnegative(style.blink_interval))
    {
        return error(error_t{ "create text field",
                              "Bounds, padding, caret width and blink interval must be finite and nonnegative" });
    }
    if (!valid_utf8(options.text) || !valid_utf8(options.placeholder))
    {
        return error(error_t{ "create text field", "Text must be valid UTF-8" });
    }
    if (options.max_length && code_points(options.text) > *options.max_length)
    {
        return error(error_t{ "create text field", "Text exceeds the maximum length" });
    }
    auto line = font.measure("");
    if (!line)
    {
        return forward_error(std::move(line));
    }
    text_field_t field{ std::move(font), std::move(options), line->height };
    if (auto result = field.set_caret(field.text_.size()); !result)
    {
        return forward_error(std::move(result));
    }
    return field;
}

auto text_field_t::inner() const -> rectangle_t<float>
{
    const auto area = layout::inset(options_.bounds, options_.style.padding);
    return { area.location, { std::max(area.extent.width, 0.F), std::max(area.extent.height, 0.F) } };
}

auto text_field_t::set_bounds(rectangle_t<float> bounds) -> result_t<>
{
    if (!valid_bounds(bounds))
    {
        return error(error_t{ "set text field bounds", "Bounds must be finite and nonnegative" });
    }
    options_.bounds = bounds;
    return set_caret(caret_);
}

auto text_field_t::set_text(std::string text) -> result_t<>
{
    if (!valid_utf8(text))
    {
        return error(error_t{ "set text field text", "Text must be valid UTF-8" });
    }
    if (options_.max_length && code_points(text) > *options_.max_length)
    {
        return error(error_t{ "set text field text", "Text exceeds the maximum length" });
    }
    text_ = std::move(text);
    scroll_ = 0;
    return set_caret(text_.size());
}

void text_field_t::set_focused(bool focused)
{
    focused_ = focused;
    blink_time_ = 0;
}

// Moves the caret and scrolls horizontally so that it stays visible without leaving empty space on the right.
auto text_field_t::set_caret(std::size_t caret) -> result_t<>
{
    auto prefix = font_.measure(text_.substr(0, caret));
    if (!prefix)
    {
        return forward_error(std::move(prefix));
    }
    auto total = font_.measure(text_);
    if (!total)
    {
        return forward_error(std::move(total));
    }
    const float width = inner().extent.width;
    const float caret_width = options_.style.caret_width;
    caret_ = caret;
    caret_x_ = prefix->width;
    const float visible = std::max(width - caret_width, 0.F);
    if (caret_x_ - scroll_ > visible)
    {
        scroll_ = caret_x_ - visible;
    }
    if (caret_x_ < scroll_)
    {
        scroll_ = caret_x_;
    }
    scroll_ = std::clamp(scroll_, 0.F, std::max(total->width + caret_width - width, 0.F));
    blink_time_ = 0;
    return {};
}

auto text_field_t::insert(const std::string& text) -> result_t<>
{
    std::string accepted;
    for (const char c : text)
    {
        const auto byte = static_cast<unsigned char>(c);
        if (byte >= 0x20 && byte != 0x7F)
        {
            accepted.push_back(c);
        }
    }
    if (!valid_utf8(accepted))
    {
        return error(error_t{ "text field input", "Input text must be valid UTF-8" });
    }
    if (options_.max_length)
    {
        const auto used = code_points(text_);
        const auto room = used < *options_.max_length ? *options_.max_length - used : 0;
        std::size_t end = 0;
        for (std::size_t count = 0; end < accepted.size() && count < room; ++count)
        {
            end = next_boundary(accepted, end);
        }
        accepted.resize(end);
    }
    if (accepted.empty())
    {
        return {};
    }
    text_.insert(caret_, accepted);
    changed_ = true;
    return set_caret(caret_ + accepted.size());
}

auto text_field_t::caret_at(float x) const -> result_t<std::size_t>
{
    const float target = x - inner().location.x + scroll_;
    std::size_t best = 0;
    float best_distance = std::abs(target);
    for (std::size_t i = 0; i < text_.size();)
    {
        i = next_boundary(text_, i);
        auto width = font_.measure(text_.substr(0, i));
        if (!width)
        {
            return forward_error(std::move(width));
        }
        const float distance = std::abs(width->width - target);
        if (distance < best_distance)
        {
            best = i;
            best_distance = distance;
        }
        if (width->width > target)
        {
            break;
        }
    }
    return best;
}

auto text_field_t::handle_key(const key_changed_t& key) -> result_t<bool>
{
    if (!focused_ || !key.pressed)
    {
        return false;
    }
    result_t<> result;
    switch (key.keycode)
    {
        case keycodes::left: result = caret_ > 0 ? set_caret(previous_boundary(text_, caret_)) : set_caret(caret_); break;
        case keycodes::right:
            result = caret_ < text_.size() ? set_caret(next_boundary(text_, caret_)) : set_caret(caret_);
            break;
        case keycodes::home: result = set_caret(0); break;
        case keycodes::end: result = set_caret(text_.size()); break;
        case keycodes::backspace:
            if (caret_ > 0)
            {
                const auto start = previous_boundary(text_, caret_);
                text_.erase(start, caret_ - start);
                changed_ = true;
                result = set_caret(start);
            }
            break;
        case keycodes::del:
            if (caret_ < text_.size())
            {
                text_.erase(caret_, next_boundary(text_, caret_) - caret_);
                changed_ = true;
                result = set_caret(caret_);
            }
            break;
        case keycodes::enter:
        case keycodes::keypad_enter: submitted_ = !key.repeat; break;
        default:
            // Character keys also produce text_input_t, so they belong to the field; Escape, Tab and
            // non-character keys (SDL marks them with bit 30) pass through.
            return key.keycode < 0x40000000 && key.keycode != keycodes::escape && key.keycode != keycodes::tab;
    }
    if (!result)
    {
        return forward_error(std::move(result));
    }
    return true;
}

auto text_field_t::handle_event(const event_t& event) -> result_t<bool>
{
    changed_ = false;
    submitted_ = false;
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
    if (const auto* tick = std::get_if<tick_t>(&event))
    {
        blink_time_ += tick->elapsed.count();
        return false;
    }
    if (const auto* key = std::get_if<key_changed_t>(&event))
    {
        return handle_key(*key);
    }
    if (const auto* input = std::get_if<text_input_t>(&event))
    {
        if (!focused_)
        {
            return false;
        }
        if (auto result = insert(input->text); !result)
        {
            return forward_error(std::move(result));
        }
        return true;
    }
    if (const auto* button = std::get_if<pointer_button_changed_t>(&event); button && button->button == 1 && button->pressed)
    {
        if (!finite(button->location))
        {
            return error(error_t{ "text field event", "Pointer coordinates must be finite" });
        }
        if (!layout::contains(options_.bounds, button->location))
        {
            focused_ = false;
            return false;
        }
        focused_ = true;
        auto caret = caret_at(button->location.x);
        if (!caret)
        {
            return forward_error(std::move(caret));
        }
        if (auto result = set_caret(*caret); !result)
        {
            return forward_error(std::move(result));
        }
        return true;
    }
    return false;
}

auto text_field_t::view() const -> scene_t
{
    const auto& style = options_.style;
    const auto area = inner();
    const float text_y = area.location.y + (area.extent.height - line_height_) / 2;
    scene_t scene{ fill_rectangle(options_.bounds, style.background) };
    if (text_.empty())
    {
        if (!options_.placeholder.empty())
        {
            scene.push_back(
                draw_text_clipped(font_, options_.placeholder, { area.location.x, text_y }, style.placeholder, area));
        }
    }
    else
    {
        scene.push_back(draw_text_clipped(font_, text_, { area.location.x - scroll_, text_y }, style.text, area));
    }
    const double interval = style.blink_interval;
    const bool caret_visible = interval <= 0 || std::fmod(blink_time_, 2 * interval) < interval;
    if (focused_ && caret_visible)
    {
        const auto caret = layout::intersect(
            { { area.location.x + caret_x_ - scroll_, text_y }, { style.caret_width, line_height_ } }, area);
        if (caret.extent.width > 0 && caret.extent.height > 0)
        {
            scene.push_back(fill_rectangle(caret, style.caret));
        }
    }
    scene.push_back(outline_rectangle(options_.bounds, focused_ ? style.focus_outline : style.border));
    return scene;
}

}  // namespace xix
