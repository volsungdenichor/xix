#include <esdeel/detail/runtime.hpp>
#include <esdeel/drawing_context.hpp>

#define SDL_MAIN_HANDLED
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <SDL3_ttf/SDL_ttf.h>

#include <cmath>
#include <cassert>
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

auto is_valid(const point_t<float>& location) -> bool
{
    return is_valid(location.x) && is_valid(location.y);
}

auto is_valid(const extent_t<float>& extent) -> bool
{
    return is_valid(extent.width) && is_valid(extent.height) && extent.width >= 0 && extent.height >= 0;
}

auto contains(const rectangle_t<float>& outer, const rectangle_t<float>& inner) -> bool
{
    const auto x = inner.location.x - outer.location.x;
    const auto y = inner.location.y - outer.location.y;
    return (x >= 0) && (y >= 0) && (x <= outer.extent.width) && (y <= outer.extent.height)
           && (x + inner.extent.width <= outer.extent.width) && (y + inner.extent.height <= outer.extent.height);
}

}  // namespace

struct drawing_context_t::implementation_t
{
    SDL_Renderer* renderer;
};

struct image_source_t::implementation_t
{
    std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> surface{ nullptr, SDL_DestroySurface };
};

struct font_source_t::implementation_t
{
    std::unique_ptr<void, decltype(&SDL_free)> bytes{ nullptr, SDL_free };
    std::size_t size{};
};

auto image_source_t::load(const std::string& path) -> std::expected<image_source_t, error_t>
{
    auto state = std::make_shared<implementation_t>();
    state->surface.reset(SDL_LoadSurface(path.c_str()));
    if (!state->surface)
    {
        return std::unexpected(sdl_error("SDL_LoadSurface"));
    }
    return image_source_t{ std::move(state) };
}

auto font_source_t::load(const std::string& path) -> std::expected<font_source_t, error_t>
{
    auto state = std::make_shared<implementation_t>();
    state->bytes.reset(SDL_LoadFile(path.c_str(), &state->size));
    if (!state->bytes)
    {
        return std::unexpected(sdl_error("SDL_LoadFile"));
    }
    if (state->size == 0)
    {
        return std::unexpected(error_t{ "load font source", "Font file is empty" });
    }
    return font_source_t{ std::move(state) };
}

struct texture_t::implementation_t
{
    SDL_Texture* texture{};
    extent_t<float> extent{};
    std::shared_ptr<void> renderer_lifetime;

    ~implementation_t()
    {
        if (texture)
        {
            SDL_DestroyTexture(texture);
        }
    }
};

struct font_t::implementation_t
{
    TTF_Font* font{};
    bool initialized{ false };
    std::shared_ptr<void> source_lifetime;
    std::unique_ptr<SDL_IOStream, decltype(&SDL_CloseIO)> stream{ nullptr, SDL_CloseIO };

    ~implementation_t()
    {
        if (font)
        {
            TTF_CloseFont(font);
        }
        if (initialized)
        {
            TTF_Quit();
        }
    }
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
    if (!is_valid(rectangle.location) || !is_valid(rectangle.extent))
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
    if (!is_valid(rectangle.location) || !is_valid(rectangle.extent))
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
    if (!is_valid(point))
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
    if (!is_valid(from) || !is_valid(to))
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

auto drawing_context_t::draw_text(
    const font_t& font, const std::string& text, point_t<float> location, color_t color) -> result_t
{
    if (!font.impl_)
    {
        return std::unexpected(error_t{ "draw text", "Font handle is empty" });
    }
    if (!is_valid(location))
    {
        return std::unexpected(error_t{ "draw text", "Text coordinates must be finite" });
    }
    if (text.empty())
    {
        return {};
    }

    const SDL_Color foreground{ color.red, color.green, color.blue, color.alpha };
    std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> surface{
        TTF_RenderText_Blended(font.impl_->font, text.c_str(), text.size(), foreground), SDL_DestroySurface
    };
    if (!surface)
    {
        return std::unexpected(sdl_error("TTF_RenderText_Blended"));
    }
    std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)> texture{
        SDL_CreateTextureFromSurface(impl_->renderer, surface.get()), SDL_DestroyTexture
    };
    if (!texture)
    {
        return std::unexpected(sdl_error("SDL_CreateTextureFromSurface"));
    }
    const SDL_FRect destination{
        location.x, location.y, static_cast<float>(surface->w), static_cast<float>(surface->h)
    };
    if (!SDL_RenderTexture(impl_->renderer, texture.get(), nullptr, &destination))
    {
        return std::unexpected(sdl_error("SDL_RenderTexture"));
    }
    return {};
}

auto drawing_context_t::draw_texture(const texture_t& texture, const rectangle_t<float>& destination) -> result_t
{
    if (!texture.impl_)
    {
        return std::unexpected(error_t{ "draw texture", "Texture handle is empty" });
    }
    if (!is_valid(destination.location) || !is_valid(destination.extent))
    {
        return std::unexpected(
            error_t{ "draw texture", "Destination coordinates must be finite and sizes must be nonnegative" });
    }
    const SDL_FRect destination_bounds = convert(destination);
    if (!SDL_RenderTexture(impl_->renderer, texture.impl_->texture, nullptr, &destination_bounds))
    {
        return std::unexpected(sdl_error("SDL_RenderTexture"));
    }
    return {};
}

auto drawing_context_t::draw_texture(
    const texture_t& texture, const rectangle_t<float>& source, const rectangle_t<float>& destination) -> result_t
{
    if (!texture.impl_)
    {
        return std::unexpected(error_t{ "draw texture", "Texture handle is empty" });
    }
    const rectangle_t<float> texture_bounds{ { 0, 0 }, texture.impl_->extent };
    if (!is_valid(source.location) || !is_valid(source.extent) || !contains(texture_bounds, source))
    {
        return std::unexpected(error_t{ "draw texture", "Source rectangle must be finite and within the texture" });
    }
    if (!is_valid(destination.location) || !is_valid(destination.extent))
    {
        return std::unexpected(
            error_t{ "draw texture", "Destination coordinates must be finite and sizes must be nonnegative" });
    }
    const SDL_FRect source_bounds = convert(source);
    const SDL_FRect destination_bounds = convert(destination);
    if (!SDL_RenderTexture(impl_->renderer, texture.impl_->texture, &source_bounds, &destination_bounds))
    {
        return std::unexpected(sdl_error("SDL_RenderTexture"));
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

runtime_t::runtime_t(std::shared_ptr<implementation_t> state) : impl_(std::move(state)) { }
runtime_t::runtime_t(runtime_t&&) noexcept = default;
runtime_t& runtime_t::operator=(runtime_t&&) noexcept = default;
runtime_t::~runtime_t() = default;

auto runtime_t::make_asset_loader() -> asset_loader_t
{
    return asset_loader_t{ *this };
}

auto runtime_t::create_texture(const image_source_t& source) -> std::expected<texture_t, error_t>
{
    if (!source.impl_)
    {
        return std::unexpected(error_t{ "create texture", "Image source is empty" });
    }

    std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)> native_texture{
        SDL_CreateTextureFromSurface(impl_->renderer, source.impl_->surface.get()), SDL_DestroyTexture
    };
    if (!native_texture)
    {
        return std::unexpected(sdl_error("SDL_CreateTextureFromSurface"));
    }

    extent_t<float> extent{};
    if (!SDL_GetTextureSize(native_texture.get(), &extent.width, &extent.height))
    {
        return std::unexpected(sdl_error("SDL_GetTextureSize"));
    }

    auto texture = std::make_shared<texture_t::implementation_t>();
    texture->texture = native_texture.release();
    texture->extent = extent;
    texture->renderer_lifetime = impl_;
    return texture_t{ std::move(texture) };
}

auto runtime_t::create_font(const font_source_t& source, float point_size) -> std::expected<font_t, error_t>
{
    if (!source.impl_)
    {
        return std::unexpected(error_t{ "create font", "Font source is empty" });
    }
    if (!is_valid(point_size) || point_size <= 0)
    {
        return std::unexpected(error_t{ "create font", "Font point size must be finite and positive" });
    }
    auto state = std::make_shared<font_t::implementation_t>();
    if (!TTF_Init())
    {
        return std::unexpected(sdl_error("TTF_Init"));
    }
    state->initialized = true;
    state->source_lifetime = source.impl_;
    state->stream.reset(SDL_IOFromConstMem(source.impl_->bytes.get(), source.impl_->size));
    if (!state->stream)
    {
        return std::unexpected(sdl_error("SDL_IOFromConstMem"));
    }
    state->font = TTF_OpenFontIO(state->stream.get(), false, point_size);
    if (!state->font)
    {
        return std::unexpected(sdl_error("TTF_OpenFontIO"));
    }
    return font_t{ std::move(state) };
}

auto runtime_t::create(const window_options_t& options) -> std::expected<runtime_t, error_t>
{
    if (options.extent.width <= 0 || options.extent.height <= 0 || options.frame_interval.count() < 0)
    {
        return std::unexpected(
            error_t{ "create window", "Dimensions must be positive and frame interval must be nonnegative" });
    }

    auto state = std::make_shared<implementation_t>();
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

auto asset_loader_t::create_texture(const image_source_t& source) const -> std::expected<texture_t, error_t>
{
    return runtime_->create_texture(source);
}

auto asset_loader_t::create_font(const font_source_t& source, float point_size) const -> std::expected<font_t, error_t>
{
    return runtime_->create_font(source, point_size);
}

auto texture_t::extent() const noexcept -> extent_t<float>
{
    assert(impl_ && "Cannot query the extent of a moved-from texture");
    return impl_->extent;
}

}  // namespace esdeel
