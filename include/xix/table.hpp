#pragma once

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <vector>
#include <xix/drawing_context.hpp>
#include <xix/paint.hpp>
#include <xix/widget.hpp>

namespace xix
{

struct table_column_t
{
    std::string title;
    float width{};
};

using table_layout_t = widget_layout_t;

// Geometry used for hit testing and scrolling as well as drawing, so skins cannot change it.
struct table_metrics_t
{
    // Zero hides the header (and with it sorting by clicking).
    float header_height{ 28 };
    float row_height{ 24 };
    float scrollbar_width{ 12 };
    float wheel_rows{ 3 };
};

// Parameters of default_table_skin; the table itself does not use them.
struct table_theme_t
{
    float padding{ 4 };
    color_t background{ 30, 30, 30 };
    color_t header_background{ 55, 55, 55 };
    color_t selected_background{ 50, 90, 150 };
    color_t text{ 255, 255, 255 };
    color_t scrollbar_track{ 50, 50, 50 };
    color_t scrollbar_thumb{ 150, 150, 150 };
    color_t focus_outline{ 90, 150, 230 };
};

enum class sort_order_t
{
    none,
    ascending,
    descending
};

struct table_header_cell_t
{
    std::size_t column{};
    std::string title;
    sort_order_t sort{};
};

struct table_row_state_t
{
    // Position in the sorted order, e.g. for striping.
    std::size_t display_row{};
    // Index in the rows given to the table.
    std::size_t source_row{};
    bool selected{};
    // Whether the table has keyboard focus.
    bool focused{};
};

struct table_cell_t
{
    table_row_state_t row;
    std::size_t column{};
    std::string text;
};

// The table's look as one paint per part, like CSS rules for the parts of a widget. Each paint fills the part's
// box; an empty function draws nothing. widget_state_t::pressed means the scrollbar thumb is being dragged.
struct table_skin_t
{
    // The whole table bounds, drawn first.
    std::function<paint_t(const widget_state_t&)> background;
    // The header strip above the columns, excluding the scrollbar.
    std::function<paint_t(const widget_state_t&)> header;
    std::function<paint_t(const table_header_cell_t&)> header_cell;
    // A full row, excluding the scrollbar, drawn below its cells.
    std::function<paint_t(const table_row_state_t&)> row;
    std::function<paint_t(const table_cell_t&)> cell;
    std::function<paint_t(const widget_state_t&)> scrollbar_track;
    std::function<paint_t(const widget_state_t&)> scrollbar_thumb;
    // The whole table bounds, drawn last, e.g. a focus outline.
    std::function<paint_t(const widget_state_t&)> overlay;
};

// Solid backgrounds, top-left aligned padded text with a sort marker in the header, and a focus outline.
auto default_table_skin(font_t font, table_theme_t theme = {}) -> table_skin_t;

struct table_options_t
{
    rectangle_t<float> bounds;
    std::vector<table_column_t> columns;
    table_metrics_t metrics;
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
    // Draws with default_table_skin(font).
    auto view(const font_t& font) const -> scene_t;
    // Rows are clipped to the area below the header; the last visible column is cut at the scrollbar.
    auto view(const table_skin_t& skin) const -> scene_t;

    auto selected_row() const -> std::optional<std::size_t> { return selected_; }
    // Selects a source row (or clears the selection) and scrolls it into view.
    auto set_selected_row(std::optional<std::size_t> row) -> result_t<>;
    // Source row activated by Enter or a double click during the last handle_event call.
    auto activated_row() const -> std::optional<std::size_t> { return activated_; }
    auto focused() const -> bool { return focused_; }
    // Hovering is not tracked; pressed means the scrollbar thumb is being dragged.
    auto state() const -> widget_state_t { return { .pressed = drag_offset_.has_value(), .focused = focused_ }; }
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
