#include <xix/polygon.hpp>

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <type_traits>
#include <utility>
#include <vector>

static_assert(std::is_same_v<decltype(std::declval<const xix::polygon_t&>().vertices()),
                             std::span<const xix::point_t<float>>>);
static_assert(std::is_same_v<decltype(std::declval<const xix::polygon_t&>().indices()), std::span<const int>>);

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

void check_concave(const std::vector<xix::point_t<float>>& points)
{
    auto model = xix::triangulate_polygon(points);
    check(model.has_value(), "concave outline is triangulated");
    if (!model)
    {
        return;
    }
    const auto vertices = model->vertices();
    const auto indices = model->indices();
    check(vertices.size() == 6 && indices.size() == 12, "model contains normalized vertices and four triangles");
    double area = 0;
    for (std::size_t i = 0; i + 2 < indices.size(); i += 3)
    {
        const auto valid_index = [&](int index) { return index >= 0 && static_cast<std::size_t>(index) < vertices.size(); };
        if (!valid_index(indices[i]) || !valid_index(indices[i + 1]) || !valid_index(indices[i + 2]))
        {
            check(false, "triangle indices reference model vertices");
            return;
        }
        const auto a = vertices[indices[i]];
        const auto b = vertices[indices[i + 1]];
        const auto c = vertices[indices[i + 2]];
        const double triangle_area = std::abs((b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x)) / 2.0;
        const auto center_x = (a.x + b.x + c.x) / 3;
        const auto center_y = (a.y + b.y + c.y) / 3;
        check(triangle_area > 0 && (center_x <= 4 || center_y <= 4), "triangles lie inside the concave outline");
        area += triangle_area;
    }
    check(area == 64, "triangles cover the polygon without excess area");

    auto copy = *model;
    check(copy.vertices().data() == model->vertices().data() && copy.indices().data() == model->indices().data(),
          "model copies share immutable geometry");
}

}  // namespace

int main()
{
    std::vector<xix::point_t<float>> points{
        { 0, 0 }, { 5, 0 }, { 10, 0 }, { 10, 0 }, { 10, 4 }, { 4, 4 }, { 4, 10 }, { 0, 10 }, { 0, 0 }
    };
    check_concave(points);
    std::reverse(points.begin(), points.end());
    check_concave(points);

    const float nan = std::numeric_limits<float>::quiet_NaN();
    for (const auto& invalid : std::vector<std::vector<xix::point_t<float>>>{
             {}, { { 0, 0 }, { 1, 0 } }, { { 0, 0 }, { 1, nan }, { 0, 1 } },
             { { 0, 0 }, { 1, 1 }, { 2, 2 } }, { { 0, 0 }, { 4, 4 }, { 0, 4 }, { 4, 0 } } })
    {
        const auto result = xix::triangulate_polygon(invalid);
        check(!result && result.error().operation == "fill polygon", "invalid outlines return an error without a renderer");
    }
    return failures == 0 ? 0 : 1;
}
