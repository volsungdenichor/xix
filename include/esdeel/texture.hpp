#pragma once

#include <expected>
#include <memory>
#include <string>
#include <utility>

#include <esdeel/types.hpp>

namespace esdeel
{
namespace detail
{
class runtime_t;
}

class drawing_context_t;

class texture_t
{
public:
    texture_t(const texture_t&) noexcept = default;
    texture_t& operator=(const texture_t&) noexcept = default;
    texture_t(texture_t&&) noexcept = default;
    texture_t& operator=(texture_t&&) noexcept = default;

    auto extent() const -> std::expected<extent_t<float>, error_t>;

private:
    friend class drawing_context_t;
    friend class detail::runtime_t;
    struct implementation_t;
    explicit texture_t(std::shared_ptr<implementation_t> impl) : impl_(std::move(impl)) { }
    std::shared_ptr<implementation_t> impl_;
};

class asset_loader_t
{
public:
    asset_loader_t(const asset_loader_t&) = delete;
    asset_loader_t& operator=(const asset_loader_t&) = delete;
    asset_loader_t(asset_loader_t&&) = delete;
    asset_loader_t& operator=(asset_loader_t&&) = delete;

    auto load_texture(const std::string& path) const -> std::expected<texture_t, error_t>;

private:
    friend class detail::runtime_t;
    explicit asset_loader_t(detail::runtime_t& runtime) : runtime_(&runtime) { }
    detail::runtime_t* runtime_;
};

}  // namespace esdeel
