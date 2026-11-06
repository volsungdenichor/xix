#pragma once

#include <esdeel/assets.hpp>
#include <esdeel/types.hpp>
#include <expected>
#include <memory>
#include <optional>
#include <string>

namespace esdeel::detail
{

class runtime_t
{
public:
    static auto create(const window_options_t& options) -> std::expected<runtime_t, error_t>;

    runtime_t(runtime_t&&) noexcept;
    runtime_t& operator=(runtime_t&&) noexcept;
    runtime_t(const runtime_t&) = delete;
    runtime_t& operator=(const runtime_t&) = delete;
    ~runtime_t();

    auto make_asset_loader() -> asset_loader_t;
    auto poll_event() -> std::optional<event_t>;
    auto render(const scene_t& frame) -> std::expected<void, error_t>;

private:
    friend class esdeel::asset_loader_t;
    struct implementation_t;
    explicit runtime_t(std::shared_ptr<implementation_t> impl);
    auto create_texture(const image_source_t& source) -> std::expected<texture_t, error_t>;
    auto create_font(const font_source_t& source, float point_size) -> std::expected<font_t, error_t>;
    std::shared_ptr<implementation_t> impl_;
};

}  // namespace esdeel::detail
