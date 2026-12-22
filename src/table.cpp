#include <algorithm>
#include <cmath>
#include <iterator>
#include <numeric>
#include <utility>
#include <xix/table.hpp>

namespace xix
{
namespace
{

auto finite(float value) -> bool
{
    return std::isfinite(value);
}

auto contains(rectangle_t<float> rect, point_t<float> point) -> bool
{
    return point.x >= rect.location.x && point.y >= rect.location.y && point.x < rect.location.x + rect.extent.width
           && point.y < rect.location.y + rect.extent.height;
}

auto valid_rows(const std::vector<table_row_t>& rows, std::size_t columns) -> bool
{
    return std::all_of(rows.begin(), rows.end(), [columns](const auto& row) { return row.size() == columns; });
}

auto valid_bounds(rectangle_t<float> bounds, const table_metrics_t& metrics) -> bool
{
    return finite(bounds.location.x) && finite(bounds.location.y) && finite(bounds.extent.width)
           && finite(bounds.extent.height) && finite(bounds.location.x + bounds.extent.width)
           && finite(bounds.location.y + bounds.extent.height) && bounds.extent.width > metrics.scrollbar_width
           && bounds.extent.height > metrics.header_height;
}

auto valid_metrics(const table_metrics_t& metrics) -> bool
{
    return finite(metrics.header_height) && metrics.header_height >= 0 && finite(metrics.row_height)
           && metrics.row_height > 0 && finite(metrics.scrollbar_width) && metrics.scrollbar_width > 0
           && finite(metrics.wheel_rows) && metrics.wheel_rows > 0;
}

}  // namespace

table_t::table_t(table_options_t options, std::vector<table_row_t> rows)
    : options_(std::move(options))
    , rows_(std::move(rows))
    , order_(rows_.size())
{
    std::iota(order_.begin(), order_.end(), 0);
}

auto table_t::create(table_options_t options, std::vector<table_row_t> rows) -> result_t<table_t>
{
    if (!valid_metrics(options.metrics) || !valid_bounds(options.bounds, options.metrics) || options.columns.empty()
        || std::any_of(
            options.columns.begin(),
            options.columns.end(),
            [](const auto& column) { return !finite(column.width) || column.width <= 0; }))
    {
        return error(error_t{ "create table", "Invalid table bounds, columns, or metrics" });
    }
    if (!valid_rows(rows, options.columns.size()))
    {
        return error(error_t{ "create table", "Every row must have one cell per column" });
    }
    return table_t{ std::move(options), std::move(rows) };
}

auto table_t::set_bounds(rectangle_t<float> bounds) -> result_t<>
{
    if (!valid_bounds(bounds, options_.metrics))
    {
        return error(error_t{ "set table bounds", "Invalid table bounds" });
    }
    options_.bounds = bounds;
    scroll_ = std::min(scroll_, max_scroll());
    drag_offset_.reset();
    return {};
}

auto table_t::set_rows(std::vector<table_row_t> rows) -> result_t<>
{
    if (!valid_rows(rows, options_.columns.size()))
    {
        return error(error_t{ "set table rows", "Every row must have one cell per column" });
    }
    rows_ = std::move(rows);
    order_.resize(rows_.size());
    std::iota(order_.begin(), order_.end(), 0);
    selected_.reset();
    scroll_ = 0;
    drag_offset_.reset();
    sort_rows();
    return {};
}

auto table_t::max_scroll() const -> float
{
    const double height = options_.bounds.extent.height - options_.metrics.header_height;
    return static_cast<float>(std::max(0.0, static_cast<double>(rows_.size()) * options_.metrics.row_height - height));
}

auto table_t::scrollbar_thumb() const -> rectangle_t<float>
{
    const auto& bounds = options_.bounds;
    const auto& metrics = options_.metrics;
    const float height = bounds.extent.height - metrics.header_height;
    const double content = static_cast<double>(rows_.size()) * metrics.row_height;
    const float thumb_height
        = content <= height
              ? height
              : std::min(height, std::max(std::min(height, 12.F), static_cast<float>(height * (height / content))));
    const float travel = height - thumb_height;
    const float offset = max_scroll() == 0 ? 0 : scroll_ / max_scroll() * travel;
    return { { bounds.location.x + bounds.extent.width - metrics.scrollbar_width,
               bounds.location.y + metrics.header_height + offset },
             { metrics.scrollbar_width, thumb_height } };
}

auto table_t::set_selected_row(std::optional<std::size_t> row) -> result_t<>
{
    if (row && *row >= rows_.size())
    {
        return error(error_t{ "select table row", "Row index is out of range" });
    }
    selected_ = row;
    if (row)
    {
        scroll_into_view(static_cast<std::size_t>(std::find(order_.begin(), order_.end(), *row) - order_.begin()));
    }
    return {};
}

void table_t::set_focused(bool focused)
{
    focused_ = focused;
    if (!focused)
    {
        drag_offset_.reset();
    }
}

void table_t::scroll_into_view(std::size_t display_row)
{
    const double body_height = options_.bounds.extent.height - options_.metrics.header_height;
    const double top = static_cast<double>(display_row) * options_.metrics.row_height;
    const double bottom = top + options_.metrics.row_height;
    double scroll = scroll_;
    if (top < scroll)
    {
        scroll = top;
    }
    else if (bottom > scroll + body_height)
    {
        scroll = bottom - body_height;
    }
    scroll_ = std::clamp(static_cast<float>(scroll), 0.F, max_scroll());
}

auto table_t::handle_key(const key_changed_t& key) -> bool
{
    if (!focused_ || !key.pressed || order_.empty())
    {
        return false;
    }
    const auto current = selected_ ? std::optional{ static_cast<std::size_t>(
                                         std::find(order_.begin(), order_.end(), *selected_) - order_.begin()) }
                                   : std::nullopt;
    if (key.keycode == keycodes::enter || key.keycode == keycodes::keypad_enter)
    {
        if (!current)
        {
            return false;
        }
        activated_ = selected_;
        return true;
    }
    const auto last = order_.size() - 1;
    const auto rows_per_page
        = std::floor((options_.bounds.extent.height - options_.metrics.header_height) / options_.metrics.row_height);
    const auto page = static_cast<std::size_t>(std::clamp(rows_per_page, 1.F, static_cast<float>(order_.size())));
    std::size_t target{};
    switch (key.keycode)
    {
        case keycodes::up: target = current && *current > 0 ? *current - 1 : 0; break;
        case keycodes::down: target = current ? std::min(*current + 1, last) : 0; break;
        case keycodes::page_up: target = current && *current > page ? *current - page : 0; break;
        case keycodes::page_down: target = current ? std::min(*current + page, last) : 0; break;
        case keycodes::home: target = 0; break;
        case keycodes::end: target = last; break;
        default: return false;
    }
    selected_ = order_[target];
    scroll_into_view(target);
    return true;
}

void table_t::sort_rows()
{
    if (sort_column_)
    {
        const auto column = *sort_column_;
        std::stable_sort(
            order_.begin(),
            order_.end(),
            [&](std::size_t a, std::size_t b)
            { return ascending_ ? rows_[a][column] < rows_[b][column] : rows_[b][column] < rows_[a][column]; });
    }
}

auto table_t::handle_event(const event_t& event) -> result_t<bool>
{
    activated_.reset();
    if (const auto* key = std::get_if<key_changed_t>(&event))
    {
        return handle_key(*key);
    }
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
        auto layout = *computed;
        // A window can become smaller than the table's fixed chrome; keep the smallest usable table instead of failing.
        layout.extent.width = std::max(layout.extent.width, options_.metrics.scrollbar_width + 1);
        layout.extent.height = std::max(layout.extent.height, options_.metrics.header_height + 1);
        if (auto result = set_bounds(layout); !result)
        {
            return forward_error(result);
        }
        return false;
    }
    const auto& bounds = options_.bounds;
    const auto& metrics = options_.metrics;
    const float body_y = bounds.location.y + metrics.header_height;
    const float body_height = bounds.extent.height - metrics.header_height;
    const float content_right = bounds.location.x + bounds.extent.width - metrics.scrollbar_width;
    const rectangle_t<float> track{ { content_right, body_y }, { metrics.scrollbar_width, body_height } };
    const auto valid_point = [](point_t<float> point) { return finite(point.x) && finite(point.y); };
    const auto drag = [&](float y)
    {
        const auto thumb = scrollbar_thumb();
        const float travel = body_height - thumb.extent.height;
        if (travel > 0)
        {
            scroll_ = std::clamp((y - body_y - *drag_offset_) / travel, 0.F, 1.F) * max_scroll();
        }
    };

    if (const auto* focus = std::get_if<window_focus_changed_t>(&event); focus && !focus->focused)
    {
        drag_offset_.reset();
        return false;
    }
    if (const auto* wheel = std::get_if<pointer_scrolled_t>(&event))
    {
        if (!valid_point(wheel->location) || !valid_point(wheel->delta))
        {
            return error(error_t{ "table event", "Pointer coordinates and scroll delta must be finite" });
        }
        if (!contains(bounds, wheel->location) || wheel->delta.y == 0)
        {
            return false;
        }
        scroll_ = std::clamp(scroll_ - wheel->delta.y * metrics.row_height * metrics.wheel_rows, 0.F, max_scroll());
        return true;
    }
    if (const auto* motion = std::get_if<pointer_moved_t>(&event); motion && drag_offset_)
    {
        if (!valid_point(motion->location))
        {
            return error(error_t{ "table event", "Pointer coordinates must be finite" });
        }
        drag(motion->location.y);
        return true;
    }
    if (const auto* button = std::get_if<pointer_button_changed_t>(&event); button && button->button == 1)
    {
        if (!valid_point(button->location))
        {
            return error(error_t{ "table event", "Pointer coordinates must be finite" });
        }
        if (!button->pressed)
        {
            const bool was_dragging = drag_offset_.has_value();
            drag_offset_.reset();
            return was_dragging;
        }
        if (!contains(bounds, button->location))
        {
            focused_ = false;
            return false;
        }
        focused_ = true;
        if (contains(track, button->location))
        {
            const auto thumb = scrollbar_thumb();
            drag_offset_
                = contains(thumb, button->location) ? button->location.y - thumb.location.y : thumb.extent.height / 2;
            drag(button->location.y);
            return true;
        }
        if (button->location.x >= content_right)
        {
            return true;
        }
        if (button->location.y < body_y)
        {
            float x = bounds.location.x;
            for (std::size_t i = 0; i < options_.columns.size(); ++i)
            {
                x += options_.columns[i].width;
                if (button->location.x < x)
                {
                    if (sort_column_ == i)
                    {
                        ascending_ = !ascending_;
                    }
                    else
                    {
                        sort_column_ = i;
                        ascending_ = true;
                    }
                    sort_rows();
                    scroll_ = 0;
                    break;
                }
                if (x >= content_right)
                {
                    break;
                }
            }
            return true;
        }
        const auto row
            = static_cast<std::size_t>((static_cast<double>(button->location.y) - body_y + scroll_) / metrics.row_height);
        if (row < order_.size())
        {
            selected_ = order_[row];
            if (button->clicks >= 2)
            {
                activated_ = selected_;
            }
        }
        return true;
    }
    return false;
}

auto default_table_skin(font_t font, table_theme_t theme) -> table_skin_t
{
    // Text starts after the padding and is clipped at the cell's right and bottom edges.
    const auto cell_text = [font = std::move(font), theme](std::string text)
    {
        return paint::inset(
            insets_t{ theme.padding, theme.padding, 0, 0 },
            paint::text(font, std::move(text), theme.text, align_t::start, align_t::start));
    };
    const auto solid = [](color_t color) { return [color](const widget_state_t&) { return paint::solid(color); }; };
    return {
        .background = solid(theme.background),
        .header = solid(theme.header_background),
        .header_cell =
            [cell_text](const table_header_cell_t& header)
        {
            const char* marker = header.sort == sort_order_t::ascending    ? " ^"
                                 : header.sort == sort_order_t::descending ? " v"
                                                                           : "";
            return cell_text(header.title + marker);
        },
        .row = [color = theme.selected_background](const table_row_state_t& row)
        { return row.selected ? paint::solid(color) : paint::nothing(); },
        .cell = [cell_text](const table_cell_t& cell) { return cell_text(cell.text); },
        .scrollbar_track = solid(theme.scrollbar_track),
        .scrollbar_thumb = solid(theme.scrollbar_thumb),
        .overlay = [color = theme.focus_outline](const widget_state_t& state)
        { return state.focused ? paint::outline(color) : paint::nothing(); },
    };
}

auto table_t::view(const font_t& font) const -> scene_t
{
    return view(default_table_skin(font));
}

auto table_t::view(const table_skin_t& skin) const -> scene_t
{
    const auto& bounds = options_.bounds;
    const auto& metrics = options_.metrics;
    const auto state = this->state();
    const float body_y = bounds.location.y + metrics.header_height;
    const float body_height = bounds.extent.height - metrics.header_height;
    const float content_width = bounds.extent.width - metrics.scrollbar_width;
    const float content_right = bounds.location.x + content_width;
    const float bottom = bounds.location.y + bounds.extent.height;

    scene_t scene;
    const auto draw = [](scene_t& target, const auto& part, const auto& part_state, rectangle_t<float> box)
    {
        if (!part)
        {
            return;
        }
        if (const auto painted = part(part_state))
        {
            auto operations = painted(box);
            target.insert(
                target.end(), std::make_move_iterator(operations.begin()), std::make_move_iterator(operations.end()));
        }
    };
    // The table does not scroll horizontally, so each column's box ends at the scrollbar.
    const auto for_each_column = [&](const auto& callback)
    {
        float left = bounds.location.x;
        for (std::size_t column = 0; column < options_.columns.size() && left < content_right; ++column)
        {
            const float right = std::min(left + options_.columns[column].width, content_right);
            if (right > left)
            {
                callback(column, left, right - left);
            }
            left += options_.columns[column].width;
        }
    };

    draw(scene, skin.background, state, bounds);
    if (metrics.header_height > 0)
    {
        draw(scene, skin.header, state, { bounds.location, { content_width, metrics.header_height } });
        for_each_column(
            [&](std::size_t column, float left, float width)
            {
                const auto sort = sort_column_ != column ? sort_order_t::none
                                  : ascending_           ? sort_order_t::ascending
                                                         : sort_order_t::descending;
                draw(
                    scene,
                    skin.header_cell,
                    table_header_cell_t{ column, options_.columns[column].title, sort },
                    { { left, bounds.location.y }, { width, metrics.header_height } });
            });
    }

    // Rows keep their full height so partially scrolled rows are drawn in place and clipped to the body.
    scene_t body;
    const auto first = std::min(order_.size(), static_cast<std::size_t>(scroll_ / metrics.row_height));
    for (std::size_t row = first; row < order_.size(); ++row)
    {
        const auto top = static_cast<float>(body_y + (static_cast<double>(row) * metrics.row_height - scroll_));
        if (top >= bottom)
        {
            break;
        }
        const table_row_state_t row_state{ row, order_[row], selected_ == order_[row], focused_ };
        draw(body, skin.row, row_state, { { bounds.location.x, top }, { content_width, metrics.row_height } });
        for_each_column(
            [&](std::size_t column, float left, float width)
            {
                draw(
                    body,
                    skin.cell,
                    table_cell_t{ row_state, column, rows_[order_[row]][column] },
                    { { left, top }, { width, metrics.row_height } });
            });
    }
    if (!body.empty())
    {
        scene.push_back(draw_clipped({ { bounds.location.x, body_y }, { content_width, body_height } }, std::move(body)));
    }

    draw(scene, skin.scrollbar_track, state, { { content_right, body_y }, { metrics.scrollbar_width, body_height } });
    draw(scene, skin.scrollbar_thumb, state, scrollbar_thumb());
    draw(scene, skin.overlay, state, bounds);
    return scene;
}

}  // namespace xix
