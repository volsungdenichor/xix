#include <algorithm>
#include <cmath>
#include <xix/layout.hpp>

namespace xix::layout
{
namespace
{

auto finite(float value) -> bool
{
    return std::isfinite(value);
}

auto valid_area(rect_t area) -> bool
{
    return finite(area.location.x) && finite(area.location.y) && finite(area.extent.width) && finite(area.extent.height)
           && area.extent.width >= 0 && area.extent.height >= 0 && finite(area.location.x + area.extent.width)
           && finite(area.location.y + area.extent.height);
}

auto valid_constraint(const constraint_t& constraint) -> bool
{
    const auto value = constraint.value();
    return finite(value) && (constraint.kind() == constraint_t::kind_t::flex ? value > 0 : value >= 0);
}

auto distribute(float total, std::span<const constraint_t> constraints, float gap) -> std::vector<float>
{
    using kind = constraint_t::kind_t;
    const auto count = constraints.size();
    std::vector<double> sizes(count, 0);
    if (count == 0)
    {
        return {};
    }
    const auto available = std::max(0.0, static_cast<double>(total) - static_cast<double>(gap) * (count - 1));
    double used = 0;
    double flex_weight = 0;
    for (std::size_t i = 0; i < count; ++i)
    {
        const double value = constraints[i].value();
        switch (constraints[i].kind())
        {
            case kind::fixed: sizes[i] = value; break;
            case kind::percent: sizes[i] = std::min(available * value / 100, available); break;
            case kind::min:
                sizes[i] = value;
                flex_weight += 1;
                break;
            case kind::flex: flex_weight += value; break;
        }
        used += sizes[i];
    }

    auto remaining = available - used;
    if (remaining > 0 && flex_weight > 0)
    {
        for (std::size_t i = 0; i < count; ++i)
        {
            const auto type = constraints[i].kind();
            if (type == kind::flex || type == kind::min)
            {
                sizes[i] += remaining * (type == kind::min ? 1.0 : constraints[i].value()) / flex_weight;
            }
        }
    }
    else if (remaining < 0)
    {
        // Overconstrained layouts shrink from the last child backwards.
        for (std::size_t i = count; i-- > 0 && remaining < 0;)
        {
            const auto take = std::min(sizes[i], -remaining);
            sizes[i] -= take;
            remaining += take;
        }
    }
    return { sizes.begin(), sizes.end() };
}

auto split(rect_t area, std::span<const constraint_t> constraints, float gap, bool horizontal)
    -> result_t<std::vector<rect_t>>
{
    if (!valid_area(area) || !finite(gap) || gap < 0)
    {
        return error(error_t{ "split layout", "Area must be finite and nonnegative and gap must be nonnegative" });
    }
    if (!std::all_of(constraints.begin(), constraints.end(), valid_constraint))
    {
        return error(error_t{ "split layout", "Constraints must be finite and nonnegative; flex weights positive" });
    }
    const auto sizes = distribute(horizontal ? area.extent.width : area.extent.height, constraints, gap);
    std::vector<rect_t> result;
    result.reserve(sizes.size());
    // Accumulate in double so long rows do not drift.
    double cursor = horizontal ? area.location.x : area.location.y;
    for (const float size : sizes)
    {
        const auto position = static_cast<float>(cursor);
        if (!finite(position) || !finite(position + size))
        {
            return error(error_t{ "split layout", "Layout coordinates overflow" });
        }
        result.push_back(
            horizontal ? rect_t{ { position, area.location.y }, { size, area.extent.height } }
                       : rect_t{ { area.location.x, position }, { area.extent.width, size } });
        cursor += static_cast<double>(size) + gap;
    }
    return result;
}

auto resolve_node(
    const node_t& node,
    rect_t requested,
    std::vector<std::pair<std::string, rect_t>>& entries,
    std::vector<std::pair<std::string, std::string>>& parents,
    std::vector<std::string>& focusable,
    const std::string& enclosing,
    const rect_t* clip) -> result_t<>
{
    const auto area = clip ? intersect(requested, *clip) : requested;
    const std::string* innermost = &enclosing;
    if (!node.id.empty())
    {
        if (std::any_of(entries.begin(), entries.end(), [&](const auto& entry) { return entry.first == node.id; }))
        {
            return error(error_t{ "resolve layout", "Duplicate area id '" + node.id + "'" });
        }
        entries.emplace_back(node.id, area);
        parents.emplace_back(node.id, enclosing);
        innermost = &node.id;
        if (node.focusable)
        {
            focusable.push_back(node.id);
        }
    }
    const auto recurse = [&](const node_t& child, rect_t child_area, const rect_t* child_clip)
    { return resolve_node(child, child_area, entries, parents, focusable, *innermost, child_clip); };
    switch (node.kind)
    {
        case node_t::kind_t::leaf: return {};
        case node_t::kind_t::inset:
            if (!finite(node.margin) || node.margin < 0)
            {
                return error(error_t{ "resolve layout", "Inset margin must be finite and nonnegative" });
            }
            return node.children.empty() ? result_t<>{}
                                         : recurse(node.children.front().content, inset(area, node.margin), clip);
        case node_t::kind_t::within:
        {
            if (!node.content_area)
            {
                return error(error_t{ "resolve layout", "Content area function is empty" });
            }
            if (node.children.empty())
            {
                return {};
            }
            const auto requested_content = node.content_area(area);
            if (!valid_area(requested_content))
            {
                return error(error_t{ "resolve layout", "Content area must be finite and nonnegative" });
            }
            const auto content = intersect(requested_content, area);
            return recurse(node.children.front().content, content, &content);
        }
        case node_t::kind_t::row:
        case node_t::kind_t::column:
        {
            std::vector<constraint_t> constraints;
            constraints.reserve(node.children.size());
            for (const auto& child : node.children)
            {
                constraints.push_back(child.size);
            }
            auto rects = split(area, constraints, node.gap, node.kind == node_t::kind_t::row);
            if (!rects)
            {
                return forward_error(std::move(rects));
            }
            for (std::size_t i = 0; i < node.children.size(); ++i)
            {
                if (auto result = recurse(node.children[i].content, (*rects)[i], clip); !result)
                {
                    return result;
                }
            }
            return {};
        }
    }
    return {};
}

}  // namespace

auto split_horizontal(rect_t area, std::span<const constraint_t> constraints, float gap) -> result_t<std::vector<rect_t>>
{
    return split(area, constraints, gap, true);
}

auto split_vertical(rect_t area, std::span<const constraint_t> constraints, float gap) -> result_t<std::vector<rect_t>>
{
    return split(area, constraints, gap, false);
}

auto intersect(rect_t lhs, rect_t rhs) -> rect_t
{
    const float x = std::max(lhs.location.x, rhs.location.x);
    const float y = std::max(lhs.location.y, rhs.location.y);
    const float right = std::min(lhs.location.x + lhs.extent.width, rhs.location.x + rhs.extent.width);
    const float bottom = std::min(lhs.location.y + lhs.extent.height, rhs.location.y + rhs.extent.height);
    if (!(right > x) || !(bottom > y))
    {
        return { { x, y }, { 0, 0 } };
    }
    return { { x, y }, { right - x, bottom - y } };
}

auto inset(rect_t area, float left, float top, float right, float bottom) -> rect_t
{
    return { { area.location.x + left, area.location.y + top },
             { std::max(0.F, area.extent.width - left - right), std::max(0.F, area.extent.height - top - bottom) } };
}

auto centered(rect_t area, extent_t<float> extent) -> rect_t
{
    const float width = std::clamp(extent.width, 0.F, std::max(0.F, area.extent.width));
    const float height = std::clamp(extent.height, 0.F, std::max(0.F, area.extent.height));
    return { { area.location.x + (area.extent.width - width) / 2, area.location.y + (area.extent.height - height) / 2 },
             { width, height } };
}

auto contains(rect_t area, point_t<float> point) -> bool
{
    return point.x >= area.location.x && point.y >= area.location.y && point.x < area.location.x + area.extent.width
           && point.y < area.location.y + area.extent.height;
}

auto areas_t::find(const std::string& id) const -> const rect_t*
{
    const auto it = std::find_if(entries_.begin(), entries_.end(), [&](const auto& entry) { return entry.first == id; });
    return it == entries_.end() ? nullptr : &it->second;
}

auto areas_t::get(const std::string& id) const -> result_t<rect_t>
{
    if (const auto* area = find(id))
    {
        return *area;
    }
    return error(error_t{ "layout area", "No area named '" + id + "'" });
}

auto areas_t::hit(point_t<float> point) const -> const std::string*
{
    const std::string* best = nullptr;
    for (const auto& [id, area] : entries_)
    {
        if (contains(area, point))
        {
            best = &id;
        }
    }
    return best;
}

auto areas_t::parent(const std::string& id) const -> const std::string*
{
    const auto it = std::find_if(parents_.begin(), parents_.end(), [&](const auto& entry) { return entry.first == id; });
    return it == parents_.end() || it->second.empty() ? nullptr : &it->second;
}

auto resolve(const node_t& root, rect_t area) -> result_t<areas_t>
{
    if (!valid_area(area))
    {
        return error(error_t{ "resolve layout", "Area must be finite and nonnegative" });
    }
    areas_t result;
    if (auto resolved
        = resolve_node(root, area, result.entries_, result.parents_, result.focusable_, std::string{}, nullptr);
        !resolved)
    {
        return forward_error(std::move(resolved));
    }
    return result;
}

}  // namespace xix::layout
