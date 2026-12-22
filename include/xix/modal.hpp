#pragma once

#include <string>
#include <utility>
#include <xix/drawing_context.hpp>
#include <xix/layout.hpp>
#include <xix/widget.hpp>

namespace xix
{

struct modal_style_t
{
    float title_height{ 28 };
    float padding{ 12 };
    color_t overlay{ 0, 0, 0, 160 };
    color_t background{ 45, 45, 50 };
    color_t title_background{ 60, 60, 70 };
    color_t text{ 255, 255, 255 };
    color_t border{ 90, 150, 230 };
};

struct modal_options_t
{
    std::string title;
    // Frame size, centred in the window and shrunk to fit it.
    extent_t<float> extent{ 400, 240 };
    modal_style_t style;
    bool open{};
};

// Generic modal window frame. It draws a dimming overlay and a titled panel, and tells the application which
// events must not reach the widgets behind it. Content widgets are owned and routed by the application, placed
// with content_layout() or content_bounds().
class modal_t
{
public:
    static auto create(modal_options_t options) -> result_t<modal_t>;

    // Returns true when the event must not reach widgets behind the modal: input events while it is open.
    // Window resizes, focus changes and ticks always pass through.
    auto handle_event(const event_t& event) -> result_t<bool>;
    auto view(const font_t& font) const -> scene_t;

    void open() { open_ = true; }
    void close() { open_ = false; }
    auto is_open() const -> bool { return open_; }
    void set_title(std::string title) { options_.title = std::move(title); }

    // Bounds of the frame and of its content area below the title, for the last window size seen.
    auto bounds() const -> rectangle_t<float> { return frame_for(window_); }
    auto content_bounds() const -> rectangle_t<float> { return content_for(window_); }
    // Layout for a content widget: resolves tree within the content area and selects the area named id.
    auto content_layout(layout::node_t tree, std::string id) const -> widget_layout_t;

private:
    explicit modal_t(modal_options_t options) : options_(std::move(options)), open_(options_.open) { }
    auto frame_for(extent_t<float> window) const -> rectangle_t<float>;
    auto content_for(extent_t<float> window) const -> rectangle_t<float>;

    modal_options_t options_;
    extent_t<float> window_{};
    bool open_{};
};

}  // namespace xix
