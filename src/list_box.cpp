#include <limits>
#include <utility>
#include <xix/list_box.hpp>

namespace xix
{
namespace
{

auto to_rows(const std::vector<std::string>& items) -> std::vector<table_row_t>
{
    std::vector<table_row_t> rows;
    rows.reserve(items.size());
    for (const auto& item : items)
    {
        rows.push_back({ item });
    }
    return rows;
}

}  // namespace

list_box_t::list_box_t(table_t table, std::vector<std::string> items)
    : table_(std::move(table))
    , items_(std::move(items)) { }

auto list_box_t::create(list_box_options_t options) -> result_t<list_box_t>
{
    const auto& style = options.style;
    // The table clips cells to its content area, so an unbounded column always spans the full width.
    auto table = table_t::create(
        { .bounds = options.bounds,
          .columns = { { "", std::numeric_limits<float>::max() } },
          .style = { .header_height = 0,
                     .row_height = style.row_height,
                     .padding = style.padding,
                     .scrollbar_width = style.scrollbar_width,
                     .wheel_rows = style.wheel_rows,
                     .background = style.background,
                     .selected_background = style.selected_background,
                     .text = style.text,
                     .scrollbar_track = style.scrollbar_track,
                     .scrollbar_thumb = style.scrollbar_thumb,
                     .focus_outline = style.focus_outline },
          .layout = std::move(options.layout) },
        to_rows(options.items));
    if (!table)
    {
        return error(error_t{ "create list box", table.error().message });
    }
    if (auto selected = table->set_selected_row(options.selected); !selected)
    {
        return error(error_t{ "create list box", selected.error().message });
    }
    return list_box_t{ std::move(*table), std::move(options.items) };
}

auto list_box_t::set_items(std::vector<std::string> items) -> result_t<>
{
    if (auto result = table_.set_rows(to_rows(items)); !result)
    {
        return result;
    }
    items_ = std::move(items);
    return {};
}

auto list_box_t::handle_event(const event_t& event) -> result_t<bool>
{
    const auto previous = table_.selected_row();
    auto result = table_.handle_event(event);
    selection_changed_ = result && table_.selected_row() != previous;
    return result;
}

auto list_box_t::selected_item() const -> const std::string*
{
    const auto index = selected();
    return index ? &items_[*index] : nullptr;
}

}  // namespace xix
