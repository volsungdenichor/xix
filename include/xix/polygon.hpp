#pragma once

#include <xix/types.hpp>
#include <cassert>
#include <memory>
#include <span>
#include <utility>
#include <vector>

namespace xix
{

class polygon_t
{
public:
    auto vertices() const -> std::span<const point_t<float>>
    {
        assert(data_);
        return data_->vertices;
    }

    auto indices() const -> std::span<const int>
    {
        assert(data_);
        return data_->indices;
    }

private:
    friend class drawing_context_t;
    friend auto triangulate_polygon(const std::vector<point_t<float>>&) -> result_t<polygon_t>;

    struct data_t
    {
        std::vector<point_t<float>> vertices;
        std::vector<int> indices;
    };

    polygon_t(std::vector<point_t<float>> vertices, std::vector<int> indices)
        : data_(std::make_shared<data_t>(data_t{ std::move(vertices), std::move(indices) }))
    {
    }

    std::shared_ptr<const data_t> data_;
};

auto triangulate_polygon(const std::vector<point_t<float>>& points) -> result_t<polygon_t>;

}  // namespace xix
