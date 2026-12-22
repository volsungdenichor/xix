#pragma once

#include <cstddef>
#include <functional>
#include <initializer_list>
#include <span>
#include <string>
#include <utility>
#include <vector>
#include <xix/types.hpp>

namespace xix::layout
{

using rect_t = rectangle_t<float>;

class constraint_t
{
public:
    enum class kind_t
    {
        fixed,
        percent,
        flex,
        min
    };

    static auto fixed(float pixels) -> constraint_t { return { kind_t::fixed, pixels }; }
    static auto percent(float value) -> constraint_t { return { kind_t::percent, value }; }
    static auto flex(float weight = 1) -> constraint_t { return { kind_t::flex, weight }; }
    static auto min(float pixels) -> constraint_t { return { kind_t::min, pixels }; }

    auto kind() const -> kind_t { return kind_; }
    auto value() const -> float { return value_; }

private:
    constraint_t(kind_t kind, float value) : kind_{ kind }, value_{ value } { }

    kind_t kind_;
    float value_;
};

auto split_horizontal(rect_t area, std::span<const constraint_t> constraints, float gap = 0)
    -> result_t<std::vector<rect_t>>;
auto split_vertical(rect_t area, std::span<const constraint_t> constraints, float gap = 0) -> result_t<std::vector<rect_t>>;

auto intersect(rect_t lhs, rect_t rhs) -> rect_t;
auto inset(rect_t area, float left, float top, float right, float bottom) -> rect_t;
inline auto inset(rect_t area, float margin) -> rect_t
{
    return inset(area, margin, margin, margin, margin);
}
auto centered(rect_t area, extent_t<float> extent) -> rect_t;
auto contains(rect_t area, point_t<float> point) -> bool;

struct child_t;

struct node_t
{
    enum class kind_t
    {
        leaf,
        row,
        column,
        inset,
        within
    };

    kind_t kind = kind_t::leaf;
    std::string id;
    bool focusable = false;
    std::vector<child_t> children;
    float gap = 0;
    float margin = 0;
    std::function<rect_t(rect_t)> content_area;
};

struct child_t
{
    constraint_t size;
    node_t content;
};

inline auto leaf(std::string id) -> node_t
{
    node_t node;
    node.id = std::move(id);
    return node;
}

inline auto focusable(node_t content) -> node_t
{
    content.focusable = true;
    return content;
}

inline auto focusable(std::string id) -> node_t
{
    return focusable(leaf(std::move(id)));
}

inline auto space() -> node_t
{
    return {};
}

inline auto named(std::string id, node_t content) -> node_t
{
    content.id = std::move(id);
    return content;
}

inline auto inset(float margin, node_t content) -> node_t
{
    node_t node;
    node.kind = node_t::kind_t::inset;
    node.margin = margin;
    node.children.push_back({ constraint_t::flex(), std::move(content) });
    return node;
}

// Lays out content inside content_area(area), clipping all descendants to it.
inline auto within(std::function<rect_t(rect_t)> content_area, node_t content) -> node_t
{
    node_t node;
    node.kind = node_t::kind_t::within;
    node.content_area = std::move(content_area);
    node.children.push_back({ constraint_t::flex(), std::move(content) });
    return node;
}

inline auto row(std::initializer_list<child_t> children, float gap = 0) -> node_t
{
    node_t node;
    node.kind = node_t::kind_t::row;
    node.children = children;
    node.gap = gap;
    return node;
}

inline auto column(std::initializer_list<child_t> children, float gap = 0) -> node_t
{
    node_t node;
    node.kind = node_t::kind_t::column;
    node.children = children;
    node.gap = gap;
    return node;
}

inline auto fixed(float pixels, node_t content) -> child_t
{
    return { constraint_t::fixed(pixels), std::move(content) };
}
inline auto percent(float value, node_t content) -> child_t
{
    return { constraint_t::percent(value), std::move(content) };
}
inline auto flex(node_t content, float weight = 1) -> child_t
{
    return { constraint_t::flex(weight), std::move(content) };
}
inline auto min(float pixels, node_t content) -> child_t
{
    return { constraint_t::min(pixels), std::move(content) };
}

class areas_t
{
public:
    using value_type = std::pair<std::string, rect_t>;
    using const_iterator = std::vector<value_type>::const_iterator;

    auto find(const std::string& id) const -> const rect_t*;
    auto get(const std::string& id) const -> result_t<rect_t>;
    // Returns the deepest named area containing the point, or nullptr.
    auto hit(point_t<float> point) const -> const std::string*;
    // Returns the innermost named ancestor of id, or nullptr at the root.
    auto parent(const std::string& id) const -> const std::string*;
    auto focus_order() const -> std::span<const std::string> { return focusable_; }

    auto size() const -> std::size_t { return entries_.size(); }
    auto empty() const -> bool { return entries_.empty(); }
    auto begin() const -> const_iterator { return entries_.begin(); }
    auto end() const -> const_iterator { return entries_.end(); }

private:
    friend auto resolve(const node_t& root, rect_t area) -> result_t<areas_t>;

    std::vector<value_type> entries_;
    std::vector<std::pair<std::string, std::string>> parents_;
    std::vector<std::string> focusable_;
};

// Resolves named areas in declaration (pre-order) order.
auto resolve(const node_t& root, rect_t area) -> result_t<areas_t>;

inline auto resolve(const node_t& root, extent_t<float> window) -> result_t<areas_t>
{
    return resolve(root, rect_t{ { 0, 0 }, window });
}

// Returns a function resolving root against a window extent and selecting the area named id.
inline auto area_of(node_t root, std::string id) -> std::function<result_t<rect_t>(extent_t<float>)>
{
    return [root = std::move(root), id = std::move(id)](extent_t<float> window) -> result_t<rect_t>
    { return resolve(root, window).and_then([&](const areas_t& areas) { return areas.get(id); }); };
}

}  // namespace xix::layout
