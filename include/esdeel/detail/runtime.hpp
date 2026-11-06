#pragma once

#include <esdeel/assets.hpp>
#include <esdeel/types.hpp>
#include <memory>
#include <optional>

namespace esdeel::detail
{

class runtime_t
{
public:
    static auto create(const window_options_t& options) -> result_t<runtime_t>;

    runtime_t(runtime_t&&) noexcept;
    runtime_t& operator=(runtime_t&&) noexcept;
    runtime_t(const runtime_t&) = delete;
    runtime_t& operator=(const runtime_t&) = delete;
    ~runtime_t();

    auto make_asset_loader() -> asset_loader_t;
    auto poll_event() -> std::optional<event_t>;
    auto render(const scene_t& frame) -> result_t<>;

private:
    friend class esdeel::asset_loader_t;
    struct implementation_t;
    explicit runtime_t(std::shared_ptr<implementation_t> impl);
    auto create_texture(const image_source_t& source) -> result_t<texture_t>;
    auto create_font(const font_source_t& source, float point_size) -> result_t<font_t>;
    std::shared_ptr<implementation_t> impl_;
};

}  // namespace esdeel::detail
