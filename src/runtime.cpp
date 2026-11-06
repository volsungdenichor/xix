#include <esdeel/detail/runtime.hpp>
#include <esdeel/drawing_context.hpp>

#define SDL_MAIN_HANDLED
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <cmath>
#include <utility>

namespace esdeel
{
namespace
{

auto sdl_error(const char* operation) -> error_t
{
    return { operation, SDL_GetError() };
}

auto set_color(SDL_Renderer* renderer, color_t value) -> bool
{
    return SDL_SetRenderDrawColor(renderer, value.red, value.green, value.blue, value.alpha);
}

auto convert(const rectangle_t<float>& rectangle) -> SDL_FRect
{
    return SDL_FRect{ rectangle.location.x, rectangle.location.y, rectangle.extent.width, rectangle.extent.height };
}

auto is_valid(float v) -> bool
{
    return std::isfinite(v);
}

auto is_non_negative(float v) -> bool
{
    return is_valid(v) && v >= 0;
}

}  // namespace

struct drawing_context_t::implementation_t
{
    SDL_Renderer* renderer;
};

auto drawing_context_t::clear(color_t color) -> result_t
{
    if (!set_color(impl_->renderer, color))
    {
        return std::unexpected(sdl_error("SDL_SetRenderDrawColor"));
    }
    if (!SDL_RenderClear(impl_->renderer))
    {
        return std::unexpected(sdl_error("SDL_RenderClear"));
    }
    return {};
}

auto drawing_context_t::fill_rectangle(const rectangle_t<float>& rectangle, color_t color) -> result_t
{
    if (!is_valid(rectangle.location.x) || !is_valid(rectangle.location.y) || !is_non_negative(rectangle.extent.width)
        || !is_non_negative(rectangle.extent.height))
    {
        return std::unexpected(
            error_t{ "fill rectangle", "Rectangle coordinates must be finite and sizes must be nonnegative" });
    }
    if (!set_color(impl_->renderer, color))
    {
        return std::unexpected(sdl_error("SDL_SetRenderDrawColor"));
    }
    const SDL_FRect bounds = convert(rectangle);
    if (!SDL_RenderFillRect(impl_->renderer, &bounds))
    {
        return std::unexpected(sdl_error("SDL_RenderFillRect"));
    }
    return {};
}

auto drawing_context_t::outline_rectangle(const rectangle_t<float>& rectangle, color_t color) -> result_t
{
    if (!is_valid(rectangle.location.x) || !is_valid(rectangle.location.y) || !is_non_negative(rectangle.extent.width)
        || !is_non_negative(rectangle.extent.height))
    {
        return std::unexpected(
            error_t{ "outline rectangle", "Rectangle coordinates must be finite and sizes must be nonnegative" });
    }
    if (!set_color(impl_->renderer, color))
    {
        return std::unexpected(sdl_error("SDL_SetRenderDrawColor"));
    }
    const SDL_FRect bounds = convert(rectangle);
    if (!SDL_RenderRect(impl_->renderer, &bounds))
    {
        return std::unexpected(sdl_error("SDL_RenderRect"));
    }
    return {};
}

auto drawing_context_t::draw_point(point_t<float> point, color_t color) -> result_t
{
    if (!is_valid(point.x) || !is_valid(point.y))
    {
        return std::unexpected(error_t{ "draw point", "Point coordinates must be finite" });
    }
    if (!set_color(impl_->renderer, color))
    {
        return std::unexpected(sdl_error("SDL_SetRenderDrawColor"));
    }
    if (!SDL_RenderPoint(impl_->renderer, point.x, point.y))
    {
        return std::unexpected(sdl_error("SDL_RenderPoint"));
    }
    return {};
}

auto drawing_context_t::draw_line(point_t<float> from, point_t<float> to, color_t color) -> result_t
{
    if (!is_valid(from.x) || !is_valid(from.y) || !is_valid(to.x) || !is_valid(to.y))
    {
        return std::unexpected(error_t{ "draw line", "Line coordinates must be finite" });
    }
    if (!set_color(impl_->renderer, color))
    {
        return std::unexpected(sdl_error("SDL_SetRenderDrawColor"));
    }
    if (!SDL_RenderLine(impl_->renderer, from.x, from.y, to.x, to.y))
    {
        return std::unexpected(sdl_error("SDL_RenderLine"));
    }
    return {};
}

namespace detail
{

struct runtime_t::implementation_t
{
    bool initialized{ false };
    SDL_Window* window{};
    SDL_Renderer* renderer{};

    ~implementation_t()
    {
        if (renderer)
        {
            SDL_DestroyRenderer(renderer);
        }
        if (window)
        {
            SDL_DestroyWindow(window);
        }
        if (initialized)
        {
            SDL_QuitSubSystem(SDL_INIT_VIDEO);
        }
    }
};

runtime_t::runtime_t(std::unique_ptr<implementation_t> state) : impl_(std::move(state)) { }
runtime_t::runtime_t(runtime_t&&) noexcept = default;
runtime_t& runtime_t::operator=(runtime_t&&) noexcept = default;
runtime_t::~runtime_t() = default;

auto runtime_t::create(const window_options_t& options) -> std::expected<runtime_t, error_t>
{
    if (options.extent.width <= 0 || options.extent.height <= 0 || options.frame_interval.count() < 0)
    {
        return std::unexpected(
            error_t{ "create window", "Dimensions must be positive and frame interval must be nonnegative" });
    }

    auto state = std::make_unique<implementation_t>();
    SDL_SetMainReady();
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO))
    {
        return std::unexpected(sdl_error("SDL_InitSubSystem"));
    }
    state->initialized = true;

    const SDL_WindowFlags flags = options.resizable ? SDL_WINDOW_RESIZABLE : 0;
    state->window = SDL_CreateWindow(options.title.c_str(), options.extent.width, options.extent.height, flags);
    if (!state->window)
    {
        return std::unexpected(sdl_error("SDL_CreateWindow"));
    }
    state->renderer = SDL_CreateRenderer(state->window, nullptr);
    if (!state->renderer)
    {
        return std::unexpected(sdl_error("SDL_CreateRenderer"));
    }
    if (!SDL_SetRenderDrawBlendMode(state->renderer, SDL_BLENDMODE_BLEND))
    {
        return std::unexpected(sdl_error("SDL_SetRenderDrawBlendMode"));
    }
    return runtime_t{ std::move(state) };
}

auto runtime_t::poll_event() -> std::optional<event_t>
{
    SDL_Event input;
    while (SDL_PollEvent(&input))
    {
        switch (input.type)
        {
            case SDL_EVENT_QUIT:
            case SDL_EVENT_WINDOW_CLOSE_REQUESTED: return quit_requested_t{};
            case SDL_EVENT_KEY_DOWN:
            case SDL_EVENT_KEY_UP: return key_changed_t{ input.key.key, input.key.down, input.key.repeat };
            case SDL_EVENT_MOUSE_MOTION: return pointer_moved_t{ { input.motion.x, input.motion.y } };
            case SDL_EVENT_WINDOW_RESIZED: return window_resized_t{ input.window.data1, input.window.data2 };
            default: break;
        }
    }
    return std::nullopt;
}

auto runtime_t::render(const scene_t& scene) -> std::expected<void, error_t>
{
    for (const auto& operation : scene)
    {
        if (!operation)
        {
            return std::unexpected(error_t{ "render", "Empty drawing operation" });
        }
    }
    drawing_context_t::implementation_t context_state{ impl_->renderer };
    drawing_context_t context{ context_state };
    for (const auto& operation : scene)
    {
        if (auto result = operation(context); !result)
        {
            return std::unexpected(result.error());
        }
    }
    if (!SDL_RenderPresent(impl_->renderer))
    {
        return std::unexpected(sdl_error("SDL_RenderPresent"));
    }
    return {};
}

}  // namespace detail
}  // namespace esdeel
