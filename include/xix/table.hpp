#pragma once

#include <optional>
#include <string>
#include <vector>
#include <xix/drawing_context.hpp>
#include <xix/widget.hpp>

namespace xix
{

struct table_column_t
{
    std::string title;
    float width{};
};

using table_layout_t = widget_layout_t;

struct table_style_t
{
    // Zero hides the header (and with it sorting by clicking).
    float header_height{ 28 };
    float row_height{ 24 };
    float padding{ 4 };
    float scrollbar_width{ 12 };
    float wheel_rows{ 3 };
    color_t background{ 30, 30, 30 };
    color_t header_background{ 55, 55, 55 };
    color_t selected_background{ 50, 90, 150 };
    color_t text{ 255, 255, 255 };
    color_t scrollbar_track{ 50, 50, 50 };
    color_t scrollbar_thumb{ 150, 150, 150 };
    color_t focus_outline{ 90, 150, 230 };
};

struct table_options_t
{
    rectangle_t<float> bounds;
    std::vector<table_column_t> columns;
    table_style_t style;
    table_layout_t layout;
};

using table_row_t = std::vector<std::string>;

class table_t
{
public:
    static auto create(table_options_t options, std::vector<table_row_t> rows) -> result_t<table_t>;

    auto set_bounds(rectangle_t<float> bounds) -> result_t<>;
    auto set_rows(std::vector<table_row_t> rows) -> result_t<>;
    auto handle_event(const event_t& event) -> result_t<bool>;
    auto view(const font_t& font) const -> scene_t;

    auto selected_row() const -> std::optional<std::size_t> { return selected_; }
    // Selects a source row (or clears the selection) and scrolls it into view.
    auto set_selected_row(std::optional<std::size_t> row) -> result_t<>;
    // Source row activated by Enter or a double click during the last handle_event call.
    auto activated_row() const -> std::optional<std::size_t> { return activated_; }
    auto focused() const -> bool { return focused_; }
    void set_focused(bool focused);
    auto bounds() const -> rectangle_t<float> { return options_.bounds; }
    auto scroll_offset() const -> float { return scroll_; }
    auto sort_column() const -> std::optional<std::size_t> { return sort_column_; }
    auto sort_ascending() const -> bool { return ascending_; }

private:
    table_t(table_options_t options, std::vector<table_row_t> rows);
    auto max_scroll() const -> float;
    auto scrollbar_thumb() const -> rectangle_t<float>;
    void sort_rows();
    auto handle_key(const key_changed_t& key) -> bool;
    void scroll_into_view(std::size_t display_row);

    table_options_t options_;
    std::vector<table_row_t> rows_;
    std::vector<std::size_t> order_;
    std::optional<std::size_t> selected_;
    std::optional<std::size_t> sort_column_;
    bool ascending_{ true };
    float scroll_{};
    std::optional<float> drag_offset_;
    std::optional<std::size_t> activated_;
    bool focused_{};
};

}  // namespace xix
