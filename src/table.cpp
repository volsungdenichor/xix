#include <algorithm>
#include <cmath>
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

auto valid_bounds(rectangle_t<float> bounds, const table_style_t& style) -> bool
{
    return finite(bounds.location.x) && finite(bounds.location.y) && finite(bounds.extent.width)
           && finite(bounds.extent.height) && finite(bounds.location.x + bounds.extent.width)
           && finite(bounds.location.y + bounds.extent.height) && bounds.extent.width > style.scrollbar_width
           && bounds.extent.height > style.header_height;
}

auto valid_style(const table_style_t& style) -> bool
{
    return finite(style.header_height) && style.header_height >= 0 && finite(style.row_height) && style.row_height > 0
           && finite(style.padding) && style.padding >= 0 && finite(style.scrollbar_width) && style.scrollbar_width > 0
           && finite(style.wheel_rows) && style.wheel_rows > 0;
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
    if (!valid_style(options.style) || !valid_bounds(options.bounds, options.style) || options.columns.empty()
        || std::any_of(
            options.columns.begin(),
            options.columns.end(),
            [](const auto& column) { return !finite(column.width) || column.width <= 0; }))
    {
        return error(error_t{ "create table", "Invalid table bounds, columns, or style" });
    }
    if (!valid_rows(rows, options.columns.size()))
    {
        return error(error_t{ "create table", "Every row must have one cell per column" });
    }
    return table_t{ std::move(options), std::move(rows) };
}

auto table_t::set_bounds(rectangle_t<float> bounds) -> result_t<>
{
    if (!valid_bounds(bounds, options_.style))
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
    const double height = options_.bounds.extent.height - options_.style.header_height;
    return static_cast<float>(std::max(0.0, static_cast<double>(rows_.size()) * options_.style.row_height - height));
}

auto table_t::scrollbar_thumb() const -> rectangle_t<float>
{
    const auto& bounds = options_.bounds;
    const auto& style = options_.style;
    const float height = bounds.extent.height - style.header_height;
    const double content = static_cast<double>(rows_.size()) * style.row_height;
    const float thumb_height
        = content <= height
              ? height
              : std::min(height, std::max(std::min(height, 12.F), static_cast<float>(height * (height / content))));
    const float travel = height - thumb_height;
    const float offset = max_scroll() == 0 ? 0 : scroll_ / max_scroll() * travel;
    return { { bounds.location.x + bounds.extent.width - style.scrollbar_width,
               bounds.location.y + style.header_height + offset },
             { style.scrollbar_width, thumb_height } };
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
    const double body_height = options_.bounds.extent.height - options_.style.header_height;
    const double top = static_cast<double>(display_row) * options_.style.row_height;
    const double bottom = top + options_.style.row_height;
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
        = std::floor((options_.bounds.extent.height - options_.style.header_height) / options_.style.row_height);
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
        layout.extent.width = std::max(layout.extent.width, options_.style.scrollbar_width + 1);
        layout.extent.height = std::max(layout.extent.height, options_.style.header_height + 1);
        if (auto result = set_bounds(layout); !result)
        {
            return forward_error(result);
        }
        return false;
    }
    const auto& bounds = options_.bounds;
    const auto& style = options_.style;
    const float body_y = bounds.location.y + style.header_height;
    const float body_height = bounds.extent.height - style.header_height;
    const float content_right = bounds.location.x + bounds.extent.width - style.scrollbar_width;
    const rectangle_t<float> track{ { content_right, body_y }, { style.scrollbar_width, body_height } };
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
        scroll_ = std::clamp(scroll_ - wheel->delta.y * style.row_height * style.wheel_rows, 0.F, max_scroll());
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
            = static_cast<std::size_t>((static_cast<double>(button->location.y) - body_y + scroll_) / style.row_height);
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

auto table_t::view(const font_t& font) const -> scene_t
{
    const auto& bounds = options_.bounds;
    const auto& style = options_.style;
    const float body_y = bounds.location.y + style.header_height;
    const float body_height = bounds.extent.height - style.header_height;
    const float content_width = bounds.extent.width - style.scrollbar_width;
    const float content_right = bounds.location.x + content_width;
    const float bottom = bounds.location.y + bounds.extent.height;
    scene_t scene{ fill_rectangle(bounds, style.background),
                   fill_rectangle({ bounds.location, { content_width, style.header_height } }, style.header_background) };

    const auto add_cells = [&](float top, float height, bool header, const auto& cell_text)
    {
        const float clip_top = std::max(top, header ? bounds.location.y : body_y);
        const float clip_bottom = std::min(top + height, header ? body_y : bottom);
        float left = bounds.location.x;
        for (std::size_t column = 0; column < options_.columns.size() && left < content_right; ++column)
        {
            const float right = std::min(left + options_.columns[column].width, content_right);
            if (clip_bottom > clip_top && right > left)
            {
                scene.push_back(draw_text_clipped(
                    font,
                    cell_text(column),
                    { left + style.padding, top + style.padding },
                    style.text,
                    { { left, clip_top }, { right - left, clip_bottom - clip_top } }));
            }
            left += options_.columns[column].width;
        }
    };
    add_cells(
        bounds.location.y,
        style.header_height,
        true,
        [&](std::size_t column)
        { return options_.columns[column].title + (sort_column_ == column ? (ascending_ ? " ^" : " v") : ""); });
    const auto first = std::min(order_.size(), static_cast<std::size_t>(scroll_ / style.row_height));
    for (std::size_t row = first; row < order_.size(); ++row)
    {
        const auto top = static_cast<float>(body_y + (static_cast<double>(row) * style.row_height - scroll_));
        if (top >= bottom)
        {
            break;
        }
        const float visible_top = std::max(top, body_y);
        const float visible_bottom = std::min(top + style.row_height, bottom);
        if (selected_ == order_[row] && visible_bottom > visible_top)
        {
            scene.push_back(fill_rectangle(
                { { bounds.location.x, visible_top }, { content_width, visible_bottom - visible_top } },
                style.selected_background));
        }
        add_cells(top, style.row_height, false, [&](std::size_t column) { return rows_[order_[row]][column]; });
    }
    scene.push_back(
        fill_rectangle({ { content_right, body_y }, { style.scrollbar_width, body_height } }, style.scrollbar_track));
    scene.push_back(fill_rectangle(scrollbar_thumb(), style.scrollbar_thumb));
    if (focused_)
    {
        scene.push_back(outline_rectangle(bounds, style.focus_outline));
    }
    return scene;
}

}  // namespace xix
