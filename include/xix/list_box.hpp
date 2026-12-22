#pragma once

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <vector>
#include <xix/drawing_context.hpp>
#include <xix/table.hpp>
#include <xix/widget.hpp>

namespace xix
{

// The table metrics without a header. The look comes from a table_skin_t, e.g. default_table_skin(font, theme).
struct list_box_metrics_t
{
    float row_height{ 24 };
    float scrollbar_width{ 12 };
    float wheel_rows{ 3 };
};

struct list_box_options_t
{
    rectangle_t<float> bounds;
    std::vector<std::string> items;
    std::optional<std::size_t> selected;
    list_box_metrics_t metrics;
    widget_layout_t layout;
};

// Single-choice list of options: a one-column table_t without a header.
class list_box_t
{
public:
    static auto create(list_box_options_t options) -> result_t<list_box_t>;

    auto set_bounds(rectangle_t<float> bounds) -> result_t<> { return table_.set_bounds(bounds); }
    // Replaces the items and clears the selection.
    auto set_items(std::vector<std::string> items) -> result_t<>;
    auto handle_event(const event_t& event) -> result_t<bool>;
    auto view(const font_t& font) const -> scene_t { return table_.view(font); }
    // The list is a headerless table, so the header parts of the skin are not drawn.
    auto view(const table_skin_t& skin) const -> scene_t { return table_.view(skin); }

    auto items() const -> std::span<const std::string> { return items_; }
    auto selected() const -> std::optional<std::size_t> { return table_.selected_row(); }
    auto selected_item() const -> const std::string*;
    auto set_selected(std::optional<std::size_t> index) -> result_t<> { return table_.set_selected_row(index); }
    // True after the handle_event call that changed the selection; cleared by the next call.
    auto selection_changed() const -> bool { return selection_changed_; }
    // Item confirmed by Enter or a double click during the last handle_event call.
    auto chosen() const -> std::optional<std::size_t> { return table_.activated_row(); }
    auto focused() const -> bool { return table_.focused(); }
    void set_focused(bool focused) { table_.set_focused(focused); }
    auto bounds() const -> rectangle_t<float> { return table_.bounds(); }

private:
    list_box_t(table_t table, std::vector<std::string> items);

    table_t table_;
    std::vector<std::string> items_;
    bool selection_changed_{};
};

}  // namespace xix
