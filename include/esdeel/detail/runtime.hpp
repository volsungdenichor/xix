#pragma once

#include <esdeel/types.hpp>
#include <expected>
#include <memory>
#include <optional>

namespace esdeel::detail
{

class runtime_t
{
public:
    static auto create(const window_options_t& options) -> std::expected<runtime_t, error_t>;

    runtime_t(runtime_t&&) noexcept;
    runtime_t& operator=(runtime_t&&) noexcept;
    ~runtime_t();

    auto poll_event() -> std::optional<event_t>;
    auto render(const scene_t& frame) -> std::expected<void, error_t>;

private:
    struct implementation_t;
    explicit runtime_t(std::unique_ptr<implementation_t> impl);
    std::unique_ptr<implementation_t> impl_;
};

}  // namespace esdeel::detail
