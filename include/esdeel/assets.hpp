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

class image_source_t
{
public:
    static auto load(const std::string& path) -> std::expected<image_source_t, error_t>;

private:
    friend class detail::runtime_t;
    struct implementation_t;
    explicit image_source_t(std::shared_ptr<implementation_t> impl) : impl_(std::move(impl)) { }
    std::shared_ptr<implementation_t> impl_;
};

class font_source_t
{
public:
    static auto load(const std::string& path) -> std::expected<font_source_t, error_t>;

private:
    friend class detail::runtime_t;
    struct implementation_t;
    explicit font_source_t(std::shared_ptr<implementation_t> impl) : impl_(std::move(impl)) { }
    std::shared_ptr<implementation_t> impl_;
};

class texture_t
{
public:
    texture_t(const texture_t&) noexcept = default;
    texture_t& operator=(const texture_t&) noexcept = default;
    texture_t(texture_t&&) noexcept = default;
    texture_t& operator=(texture_t&&) noexcept = default;

    auto extent() const noexcept -> extent_t<float>;

private:
    friend class drawing_context_t;
    friend class detail::runtime_t;
    struct implementation_t;
    explicit texture_t(std::shared_ptr<implementation_t> impl) : impl_(std::move(impl)) { }
    std::shared_ptr<implementation_t> impl_;
};

class font_t
{
public:
    font_t(const font_t&) noexcept = default;
    font_t& operator=(const font_t&) noexcept = default;
    font_t(font_t&&) noexcept = default;
    font_t& operator=(font_t&&) noexcept = default;

private:
    friend class drawing_context_t;
    friend class detail::runtime_t;
    struct implementation_t;
    explicit font_t(std::shared_ptr<implementation_t> impl) : impl_(std::move(impl)) { }
    std::shared_ptr<implementation_t> impl_;
};

class asset_loader_t
{
public:
    asset_loader_t(const asset_loader_t&) = delete;
    asset_loader_t& operator=(const asset_loader_t&) = delete;
    asset_loader_t(asset_loader_t&&) = delete;
    asset_loader_t& operator=(asset_loader_t&&) = delete;

    auto create_texture(const image_source_t& source) const -> std::expected<texture_t, error_t>;
    auto create_font(const font_source_t& source, float point_size) const -> std::expected<font_t, error_t>;

private:
    friend class detail::runtime_t;
    explicit asset_loader_t(detail::runtime_t& runtime) : runtime_(&runtime) { }
    detail::runtime_t* runtime_;
};

}  // namespace esdeel
