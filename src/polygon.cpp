#include <xix/polygon.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>

namespace xix
{
namespace
{

auto cross(point_t<float> a, point_t<float> b, point_t<float> c) -> double
{
    return (static_cast<double>(b.x) - a.x) * (static_cast<double>(c.y) - a.y)
           - (static_cast<double>(b.y) - a.y) * (static_cast<double>(c.x) - a.x);
}

auto on_segment(point_t<float> a, point_t<float> b, point_t<float> point) -> bool
{
    return cross(a, b, point) == 0 && point.x >= std::min(a.x, b.x) && point.x <= std::max(a.x, b.x)
           && point.y >= std::min(a.y, b.y) && point.y <= std::max(a.y, b.y);
}

auto intersects(point_t<float> a, point_t<float> b, point_t<float> c, point_t<float> d) -> bool
{
    const auto ab_c = cross(a, b, c);
    const auto ab_d = cross(a, b, d);
    const auto cd_a = cross(c, d, a);
    const auto cd_b = cross(c, d, b);
    return (((ab_c > 0 && ab_d < 0) || (ab_c < 0 && ab_d > 0))
            && ((cd_a > 0 && cd_b < 0) || (cd_a < 0 && cd_b > 0)))
           || (ab_c == 0 && on_segment(a, b, c)) || (ab_d == 0 && on_segment(a, b, d))
           || (cd_a == 0 && on_segment(c, d, a)) || (cd_b == 0 && on_segment(c, d, b));
}

}  // namespace

auto triangulate_polygon(const std::vector<point_t<float>>& points) -> result_t<polygon_t>
{
    const auto invalid = [] { return error(error_t{ "fill polygon", "Polygon must be a finite, nondegenerate simple outline" }); };
    if (points.size() < 3 || points.size() > static_cast<std::size_t>(std::numeric_limits<int>::max() / 3))
    {
        return invalid();
    }

    std::vector<point_t<float>> outline;
    outline.reserve(points.size());
    for (const auto point : points)
    {
        if (!std::isfinite(point.x) || !std::isfinite(point.y))
        {
            return invalid();
        }
        if (outline.empty() || point.x != outline.back().x || point.y != outline.back().y)
        {
            outline.push_back(point);
        }
    }
    if (outline.size() > 1 && outline.front().x == outline.back().x && outline.front().y == outline.back().y)
    {
        outline.pop_back();
    }

    // Remove redundant points on straight edges, but reject edges that double back.
    bool removed = true;
    while (removed && outline.size() >= 3)
    {
        removed = false;
        for (std::size_t i = 0; i < outline.size(); ++i)
        {
            const auto previous = outline[(i + outline.size() - 1) % outline.size()];
            const auto next = outline[(i + 1) % outline.size()];
            if (cross(previous, outline[i], next) == 0)
            {
                if (!on_segment(previous, next, outline[i]))
                {
                    return invalid();
                }
                outline.erase(outline.begin() + i);
                removed = true;
                break;
            }
        }
    }
    if (outline.size() < 3)
    {
        return invalid();
    }
    for (std::size_t i = 0; i < outline.size(); ++i)
    {
        const auto next_i = (i + 1) % outline.size();
        for (std::size_t j = i + 1; j < outline.size(); ++j)
        {
            const auto next_j = (j + 1) % outline.size();
            if (next_i != j && next_j != i && intersects(outline[i], outline[next_i], outline[j], outline[next_j]))
            {
                return invalid();
            }
        }
    }

    double area = 0;
    for (std::size_t i = 1; i + 1 < outline.size(); ++i)
    {
        area += cross(outline[0], outline[i], outline[i + 1]);
    }
    if (area == 0)
    {
        return invalid();
    }
    const double winding = area > 0 ? 1 : -1;
    std::vector<int> remaining(outline.size());
    std::iota(remaining.begin(), remaining.end(), 0);
    std::vector<int> indices;
    indices.reserve((outline.size() - 2) * 3);
    while (remaining.size() > 3)
    {
        bool clipped = false;
        for (std::size_t i = 0; i < remaining.size(); ++i)
        {
            const int a = remaining[(i + remaining.size() - 1) % remaining.size()];
            const int b = remaining[i];
            const int c = remaining[(i + 1) % remaining.size()];
            if (winding * cross(outline[a], outline[b], outline[c]) <= 0)
            {
                continue;
            }
            bool contains_point = false;
            for (const int index : remaining)
            {
                if (index != a && index != b && index != c
                    && winding * cross(outline[a], outline[b], outline[index]) >= 0
                    && winding * cross(outline[b], outline[c], outline[index]) >= 0
                    && winding * cross(outline[c], outline[a], outline[index]) >= 0)
                {
                    contains_point = true;
                    break;
                }
            }
            if (!contains_point)
            {
                indices.insert(indices.end(), { a, b, c });
                remaining.erase(remaining.begin() + i);
                clipped = true;
                break;
            }
        }
        if (!clipped)
        {
            return invalid();
        }
    }
    indices.insert(indices.end(), remaining.begin(), remaining.end());
    return polygon_t{ std::move(outline), std::move(indices) };
}

}  // namespace xix
