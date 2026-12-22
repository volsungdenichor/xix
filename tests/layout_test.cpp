#include <cmath>
#include <iostream>
#include <limits>
#include <string>
#include <vector>
#include <xix/layout.hpp>
#include <xix/table.hpp>

namespace
{

int failures{};

void check(bool condition, const char* description)
{
    if (!condition)
    {
        std::cerr << "FAIL: " << description << '\n';
        ++failures;
    }
}

auto rect(float x, float y, float width, float height) -> xix::layout::rect_t
{
    return { { x, y }, { width, height } };
}

auto same(const xix::layout::rect_t& lhs, const xix::layout::rect_t& rhs) -> bool
{
    const auto near = [](float a, float b) { return std::abs(a - b) < 1e-3F; };
    return near(lhs.location.x, rhs.location.x) && near(lhs.location.y, rhs.location.y)
           && near(lhs.extent.width, rhs.extent.width) && near(lhs.extent.height, rhs.extent.height);
}

auto area_is(const xix::layout::areas_t& areas, const std::string& id, xix::layout::rect_t expected) -> bool
{
    const auto* area = areas.find(id);
    return area && same(*area, expected);
}

auto sample_tree() -> xix::layout::node_t
{
    using namespace xix::layout;
    return column({
        fixed(
            7,
            named(
                "header",
                inset(
                    2,
                    column({
                        fixed(1, row({ flex(leaf("title")), fixed(14, leaf("spinner")) })),
                        flex(space()),
                        fixed(1, focusable("tabs")),
                    })))),
        flex(row(
            {
                percent(
                    42, named("navigation", inset(2, column({ fixed(6, focusable("menu")), flex(leaf("players")) }, 1)))),
                flex(named(
                    "components",
                    inset(
                        2,
                        column(
                            { fixed(1, leaf("progress")),
                              fixed(4, focusable("table")),
                              fixed(5, named("input-box", inset(1, focusable("input")))) },
                            1)))),
            },
            1)),
        fixed(1, leaf("footer")),
    });
}

void test_split()
{
    using xix::layout::constraint_t;
    const std::vector constraints{
        constraint_t::fixed(10), constraint_t::flex(1), constraint_t::flex(3), constraint_t::percent(10)
    };
    const auto rects = xix::layout::split_horizontal(rect(5, 6, 106, 20), constraints, 2);
    check(
        rects && rects->size() == 4 && same((*rects)[0], rect(5, 6, 10, 20)) && same((*rects)[1], rect(17, 6, 20, 20))
            && same((*rects)[2], rect(39, 6, 60, 20)) && same((*rects)[3], rect(101, 6, 10, 20)),
        "fixed, percent and weighted flex sizes share the area after gaps");
    const std::vector thirds{ constraint_t::flex(), constraint_t::flex(), constraint_t::flex() };
    const auto fractional = xix::layout::split_horizontal(rect(0, 0, 100, 1), thirds);
    check(
        fractional && same((*fractional)[1], rect(100.F / 3, 0, 100.F / 3, 1))
            && same((*fractional)[2], rect(200.F / 3, 0, 100.F / 3, 1)),
        "flex splits are fractional instead of rounded");
    const std::vector tight{ constraint_t::fixed(8), constraint_t::fixed(8) };
    const auto shrunk = xix::layout::split_vertical(rect(0, 0, 4, 10), tight);
    check(
        shrunk && same((*shrunk)[0], rect(0, 0, 4, 8)) && same((*shrunk)[1], rect(0, 8, 4, 2)),
        "overconstrained layouts shrink from the last child");
    const std::vector minimum{ constraint_t::min(5), constraint_t::flex() };
    const auto grown = xix::layout::split_horizontal(rect(0, 0, 15, 1), minimum);
    check(
        grown && same((*grown)[0], rect(0, 0, 10, 1)) && same((*grown)[1], rect(10, 0, 5, 1)),
        "min constraints keep their size and share the remainder");
    check(!xix::layout::split_horizontal(rect(0, 0, 10, 10), constraints, -1), "negative gaps are rejected");
    check(!xix::layout::split_horizontal(rect(0, 0, -1, 10), constraints), "negative extents are rejected");
    check(
        !xix::layout::split_horizontal(rect(0, 0, std::numeric_limits<float>::infinity(), 10), constraints),
        "nonfinite areas are rejected");
    const std::vector zero_weight{ constraint_t::flex(0) };
    const std::vector negative{ constraint_t::fixed(-1) };
    const std::vector not_a_number{ constraint_t::percent(std::numeric_limits<float>::quiet_NaN()) };
    check(
        !xix::layout::split_horizontal(rect(0, 0, 10, 10), zero_weight)
            && !xix::layout::split_horizontal(rect(0, 0, 10, 10), negative)
            && !xix::layout::split_horizontal(rect(0, 0, 10, 10), not_a_number),
        "invalid constraint values are rejected");
}

void test_tree()
{
    auto areas = xix::layout::resolve(sample_tree(), rect(0, 0, 80, 24));
    check(areas.has_value(), "sample tree resolves");
    if (!areas)
    {
        return;
    }
    // 42% of the 79 pixels left after the gap is 33.18.
    check(
        area_is(*areas, "header", rect(0, 0, 80, 7)) && area_is(*areas, "title", rect(2, 2, 62, 1))
            && area_is(*areas, "spinner", rect(64, 2, 14, 1)) && area_is(*areas, "tabs", rect(2, 4, 76, 1))
            && area_is(*areas, "navigation", rect(0, 7, 33.18F, 16)) && area_is(*areas, "menu", rect(2, 9, 29.18F, 6))
            && area_is(*areas, "players", rect(2, 16, 29.18F, 5))
            && area_is(*areas, "components", rect(34.18F, 7, 45.82F, 16))
            && area_is(*areas, "progress", rect(36.18F, 9, 41.82F, 1))
            && area_is(*areas, "table", rect(36.18F, 11, 41.82F, 4))
            && area_is(*areas, "input-box", rect(36.18F, 16, 41.82F, 5))
            && area_is(*areas, "input", rect(37.18F, 17, 39.82F, 3)) && area_is(*areas, "footer", rect(0, 23, 80, 1)),
        "resolved tree matches hand-computed splits");

    const auto* menu = areas->hit({ 5.5F, 10.5F });
    const auto* input = areas->hit({ 40, 18 });
    check(
        menu && *menu == "menu" && input && *input == "input" && !areas->hit({ 33.5F, 10 }),
        "hit returns the deepest named area containing the point");
    const auto* parent = areas->parent("input");
    check(
        parent && *parent == "input-box" && !areas->parent("header") && !areas->parent("missing"),
        "parent reports the enclosing named area");
    const auto order = areas->focus_order();
    check(
        order.size() == 4 && order[0] == "tabs" && order[1] == "menu" && order[2] == "table" && order[3] == "input",
        "focusable ids follow declaration order");
    check(!areas->get("missing") && areas->get("footer").has_value(), "get reports missing areas as errors");

    auto moved = xix::layout::resolve(sample_tree(), rect(4, 3, 40, 20));
    check(
        moved && area_is(*moved, "header", rect(4, 3, 40, 7)) && area_is(*moved, "footer", rect(4, 22, 40, 1)),
        "resolution follows the given area");
}

void test_within_and_errors()
{
    using namespace xix::layout;
    const auto shifted = [](rect_t area) { return rect(area.location.x + 5, area.location.y, area.extent.width, 4); };
    auto clipped = resolve(named("box", within(shifted, row({ fixed(20, leaf("wide")) }))), xix::extent_t<float>{ 10, 10 });
    check(
        clipped && area_is(*clipped, "wide", rect(5, 0, 5, 4)), "within lays out in the content area and clips descendants");
    check(!resolve(within({}, leaf("x")), rect(0, 0, 10, 10)), "empty content area functions are rejected");
    check(!resolve(column({ fixed(1, leaf("x")), fixed(1, leaf("x")) }), rect(0, 0, 10, 10)), "duplicate ids are rejected");
    check(!resolve(inset(-1, leaf("x")), rect(0, 0, 10, 10)), "negative margins are rejected");
    check(!resolve(row({ flex(leaf("x")) }, -2), rect(0, 0, 10, 10)), "negative gaps in trees are rejected");
    check(
        !resolve(within([](rect_t) { return rect(0, 0, -1, 1); }, leaf("x")), rect(0, 0, 10, 10)),
        "invalid content areas are rejected");
    check(same(centered(rect(10, 10, 20, 10), { 6, 40 }), rect(17, 10, 6, 10)), "centered clamps to the area");
}

void test_table_layout()
{
    using namespace xix::layout;
    const auto tree = inset(10, column({ fixed(30, leaf("title")), flex(leaf("table")) }));
    auto table = xix::table_t::create(
        { .bounds = { { 0, 0 }, { 100, 100 } }, .columns = { { "Name", 50 } }, .layout = area_of(tree, "table") }, {});
    check(table.has_value(), "table with a layout tree is created");
    if (!table)
    {
        return;
    }
    check(
        !table->handle_event(xix::window_resized_t{ { 200, 150 } }).value_or(true)
            && same(table->bounds(), rect(10, 40, 180, 100)),
        "table bounds follow the named area of the layout tree");
    auto missing = xix::table_t::create(
        { .bounds = { { 0, 0 }, { 100, 100 } }, .columns = { { "Name", 50 } }, .layout = area_of(tree, "missing") }, {});
    check(
        missing && !missing->handle_event(xix::window_resized_t{ { 200, 150 } })
            && same(missing->bounds(), rect(0, 0, 100, 100)),
        "layout errors are returned and leave the table unchanged");
}

}  // namespace

int main()
{
    test_split();
    test_tree();
    test_within_and_errors();
    test_table_layout();
    return failures == 0 ? 0 : 1;
}
