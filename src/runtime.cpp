#include <xix/detail/runtime.hpp>
#include <xix/drawing_context.hpp>

#define SDL_MAIN_HANDLED
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <SDL3_ttf/SDL_ttf.h>

#include <algorithm>
#include <atomic>
#include <cassert>
#include <cmath>
#include <limits>
#include <string_view>
#include <utility>

namespace xix
{
namespace
{

template <typename T, auto Destroy>
using sdl_ptr = std::unique_ptr<T, decltype(Destroy)>;

class ttf_lifetime_t
{
public:
    ttf_lifetime_t() = default;
    ttf_lifetime_t(const ttf_lifetime_t&) = delete;
    auto operator=(const ttf_lifetime_t&) -> ttf_lifetime_t& = delete;

    ~ttf_lifetime_t()
    {
        if (initialized_)
        {
            TTF_Quit();
        }
    }

    auto initialize() -> bool
    {
        assert(!initialized_);
        initialized_ = TTF_Init();
        return initialized_;
    }

private:
    bool initialized_{};
};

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

auto current_platform() -> platform_t
{
    return std::string_view{ SDL_GetPlatform() } == "Android" ? platform_t::android : platform_t::desktop;
}

struct drawing_context_t::implementation_t
{
    SDL_Renderer* renderer;
};

struct image_source_t::implementation_t
{
    sdl_ptr<SDL_Surface, SDL_DestroySurface> surface{ nullptr, SDL_DestroySurface };
};

struct font_source_t::implementation_t
{
    sdl_ptr<void, SDL_free> bytes{ nullptr, SDL_free };
    std::size_t size{};
};

auto image_source_t::load(const std::string& path) -> result_t<image_source_t>
{
    auto state = std::make_shared<implementation_t>();
    state->surface.reset(SDL_LoadSurface(path.c_str()));
    if (!state->surface)
    {
        return error(sdl_error("SDL_LoadSurface"));
    }
    return image_source_t{ std::move(state) };
}

auto font_source_t::load(const std::string& path) -> result_t<font_source_t>
{
    auto state = std::make_shared<implementation_t>();
    state->bytes.reset(SDL_LoadFile(path.c_str(), &state->size));
    if (!state->bytes)
    {
        return error(sdl_error("SDL_LoadFile"));
    }
    if (state->size == 0)
    {
        return error(error_t{ "load font source", "Font file is empty" });
    }
    return font_source_t{ std::move(state) };
}

struct texture_t::implementation_t
{
    // Keep the renderer alive until after the texture is destroyed.
    std::shared_ptr<void> renderer_lifetime;
    sdl_ptr<SDL_Texture, SDL_DestroyTexture> texture{ nullptr, SDL_DestroyTexture };
    extent_t<float> extent{};
};

struct font_t::implementation_t
{
    // Reverse destruction order: font, stream, source bytes, then SDL_ttf.
    ttf_lifetime_t ttf_lifetime;
    std::shared_ptr<void> source_lifetime;
    sdl_ptr<SDL_IOStream, SDL_CloseIO> stream{ nullptr, SDL_CloseIO };
    sdl_ptr<TTF_Font, TTF_CloseFont> font{ nullptr, TTF_CloseFont };
};

auto drawing_context_t::clear(color_t color) -> result_t<>
{
    if (!set_color(impl_->renderer, color))
    {
        return error(sdl_error("SDL_SetRenderDrawColor"));
    }
    if (!SDL_RenderClear(impl_->renderer))
    {
        return error(sdl_error("SDL_RenderClear"));
    }
    return {};
}

auto drawing_context_t::fill_rectangle(const rectangle_t<float>& rectangle, color_t color) -> result_t<>
{
    if (!is_valid(rectangle.location) || !is_valid(rectangle.extent))
    {
        return error(error_t{ "fill rectangle", "Rectangle coordinates must be finite and sizes must be nonnegative" });
    }
    if (!set_color(impl_->renderer, color))
    {
        return error(sdl_error("SDL_SetRenderDrawColor"));
    }
    const SDL_FRect bounds = convert(rectangle);
    if (!SDL_RenderFillRect(impl_->renderer, &bounds))
    {
        return error(sdl_error("SDL_RenderFillRect"));
    }
    return {};
}

auto drawing_context_t::fill_polygon(const std::vector<point_t<float>>& points, color_t color) -> result_t<>
{
    const auto polygon = triangulate_polygon(points);
    if (!polygon)
    {
        return forward_error(polygon);
    }
    return fill_polygon(*polygon, color);
}

auto drawing_context_t::fill_polygon(const polygon_t& polygon, color_t color) -> result_t<>
{
    if (!polygon.data_)
    {
        return error(error_t{ "fill polygon", "Polygon handle is empty" });
    }
    const auto outline = polygon.vertices();
    const auto indices = polygon.indices();
    const SDL_FColor vertex_color{ color.red / 255.0F, color.green / 255.0F, color.blue / 255.0F, color.alpha / 255.0F };
    std::vector<SDL_Vertex> vertices;
    vertices.reserve(outline.size());
    for (const auto point : outline)
    {
        vertices.push_back({ { point.x, point.y }, vertex_color, {} });
    }
    if (!SDL_RenderGeometry(
            impl_->renderer,
            nullptr,
            vertices.data(),
            static_cast<int>(vertices.size()),
            indices.data(),
            static_cast<int>(indices.size())))
    {
        return error(sdl_error("SDL_RenderGeometry"));
    }
    return {};
}

auto drawing_context_t::outline_rectangle(const rectangle_t<float>& rectangle, color_t color) -> result_t<>
{
    if (!is_valid(rectangle.location) || !is_valid(rectangle.extent))
    {
        return error(error_t{ "outline rectangle", "Rectangle coordinates must be finite and sizes must be nonnegative" });
    }
    if (!set_color(impl_->renderer, color))
    {
        return error(sdl_error("SDL_SetRenderDrawColor"));
    }
    const SDL_FRect bounds = convert(rectangle);
    if (!SDL_RenderRect(impl_->renderer, &bounds))
    {
        return error(sdl_error("SDL_RenderRect"));
    }
    return {};
}

auto drawing_context_t::draw_point(point_t<float> point, color_t color) -> result_t<>
{
    if (!is_valid(point))
    {
        return error(error_t{ "draw point", "Point coordinates must be finite" });
    }
    if (!set_color(impl_->renderer, color))
    {
        return error(sdl_error("SDL_SetRenderDrawColor"));
    }
    if (!SDL_RenderPoint(impl_->renderer, point.x, point.y))
    {
        return error(sdl_error("SDL_RenderPoint"));
    }
    return {};
}

auto drawing_context_t::draw_line(point_t<float> from, point_t<float> to, color_t color) -> result_t<>
{
    if (!is_valid(from) || !is_valid(to))
    {
        return error(error_t{ "draw line", "Line coordinates must be finite" });
    }
    if (!set_color(impl_->renderer, color))
    {
        return error(sdl_error("SDL_SetRenderDrawColor"));
    }
    if (!SDL_RenderLine(impl_->renderer, from.x, from.y, to.x, to.y))
    {
        return error(sdl_error("SDL_RenderLine"));
    }
    return {};
}

auto font_t::measure(const std::string& text) const -> result_t<extent_t<float>>
{
    if (!impl_)
    {
        return error(error_t{ "measure text", "Font handle is empty" });
    }
    if (text.empty())
    {
        return extent_t<float>{ 0, static_cast<float>(TTF_GetFontHeight(impl_->font.get())) };
    }
    int width{}, height{};
    if (!TTF_GetStringSize(impl_->font.get(), text.c_str(), text.size(), &width, &height))
    {
        return error(sdl_error("TTF_GetStringSize"));
    }
    return extent_t<float>{ static_cast<float>(width), static_cast<float>(height) };
}

auto drawing_context_t::draw_text(const font_t& font, const std::string& text, point_t<float> location, color_t color)
    -> result_t<>
{
    if (!font.impl_)
    {
        return error(error_t{ "draw text", "Font handle is empty" });
    }
    if (!is_valid(location))
    {
        return error(error_t{ "draw text", "Text coordinates must be finite" });
    }
    if (text.empty())
    {
        return {};
    }

    const SDL_Color foreground{ color.red, color.green, color.blue, color.alpha };
    sdl_ptr<SDL_Surface, SDL_DestroySurface> surface{
        TTF_RenderText_Blended(font.impl_->font.get(), text.c_str(), text.size(), foreground), SDL_DestroySurface
    };
    if (!surface)
    {
        return error(sdl_error("TTF_RenderText_Blended"));
    }
    sdl_ptr<SDL_Texture, SDL_DestroyTexture> texture{ SDL_CreateTextureFromSurface(impl_->renderer, surface.get()),
                                                      SDL_DestroyTexture };
    if (!texture)
    {
        return error(sdl_error("SDL_CreateTextureFromSurface"));
    }
    const SDL_FRect destination{ location.x, location.y, static_cast<float>(surface->w), static_cast<float>(surface->h) };
    if (!SDL_RenderTexture(impl_->renderer, texture.get(), nullptr, &destination))
    {
        return error(sdl_error("SDL_RenderTexture"));
    }
    return {};
}

auto drawing_context_t::draw_text_clipped(
    const font_t& font, const std::string& text, point_t<float> location, color_t color, rectangle_t<float> clip)
    -> result_t<>
{
    return with_clip(clip, "draw text clipped", [&] { return draw_text(font, text, location, color); });
}

auto drawing_context_t::draw_clipped(const rectangle_t<float>& clip, const scene_t& scene) -> result_t<>
{
    if (std::any_of(scene.begin(), scene.end(), [](const auto& operation) { return !operation; }))
    {
        return error(error_t{ "draw clipped", "Empty drawing operation" });
    }
    return with_clip(
        clip,
        "draw clipped",
        [&]() -> result_t<>
        {
            for (const auto& operation : scene)
            {
                if (auto result = operation(*this); !result)
                {
                    return result;
                }
            }
            return {};
        });
}

auto drawing_context_t::with_clip(rectangle_t<float> clip, const char* operation, const std::function<result_t<>()>& draw)
    -> result_t<>
{
    // SDL clips to whole pixels; cover every pixel the float rectangle touches.
    const double left = std::floor(static_cast<double>(clip.location.x));
    const double top = std::floor(static_cast<double>(clip.location.y));
    const double right = std::ceil(static_cast<double>(clip.location.x) + clip.extent.width);
    const double bottom = std::ceil(static_cast<double>(clip.location.y) + clip.extent.height);
    const auto representable = [](double value)
    { return std::isfinite(value) && value >= std::numeric_limits<int>::min() && value <= std::numeric_limits<int>::max(); };
    if (!(clip.extent.width >= 0) || !(clip.extent.height >= 0) || !representable(left) || !representable(top)
        || !representable(right) || !representable(bottom) || !representable(right - left) || !representable(bottom - top))
    {
        return error(error_t{ operation, "Clip rectangle must have nonnegative, representable bounds" });
    }

    // Nested clips intersect with the active one, which is restored afterwards.
    const bool had_clip = SDL_RenderClipEnabled(impl_->renderer);
    SDL_Rect previous{};
    if (had_clip && !SDL_GetRenderClipRect(impl_->renderer, &previous))
    {
        return error(sdl_error("SDL_GetRenderClipRect"));
    }
    SDL_Rect bounds{
        static_cast<int>(left), static_cast<int>(top), static_cast<int>(right - left), static_cast<int>(bottom - top)
    };
    if (had_clip)
    {
        SDL_Rect intersection{};
        if (!SDL_GetRectIntersection(&previous, &bounds, &intersection))
        {
            intersection = { 0, 0, 0, 0 };
        }
        bounds = intersection;
    }
    if (!SDL_SetRenderClipRect(impl_->renderer, &bounds))
    {
        return error(sdl_error("SDL_SetRenderClipRect"));
    }
    struct clip_guard_t
    {
        SDL_Renderer* renderer;
        SDL_Rect previous;
        bool had_clip;
        bool active{ true };
        ~clip_guard_t()
        {
            if (active && !SDL_SetRenderClipRect(renderer, had_clip ? &previous : nullptr))
            {
                SDL_LogError(SDL_LOG_CATEGORY_RENDER, "Failed to restore clip rectangle: %s", SDL_GetError());
            }
        }
    } guard{ impl_->renderer, previous, had_clip };
    auto result = draw();
    const bool restored = SDL_SetRenderClipRect(impl_->renderer, had_clip ? &previous : nullptr);
    guard.active = false;
    if (!restored)
    {
        return error(sdl_error("SDL_SetRenderClipRect"));
    }
    return result;
}

auto drawing_context_t::draw_texture(const texture_t& texture, const rectangle_t<float>& destination) -> result_t<>
{
    if (!texture.impl_)
    {
        return error(error_t{ "draw texture", "Texture handle is empty" });
    }
    if (!is_valid(destination.location) || !is_valid(destination.extent))
    {
        return error(error_t{ "draw texture", "Destination coordinates must be finite and sizes must be nonnegative" });
    }
    const SDL_FRect destination_bounds = convert(destination);
    if (!SDL_RenderTexture(impl_->renderer, texture.impl_->texture.get(), nullptr, &destination_bounds))
    {
        return error(sdl_error("SDL_RenderTexture"));
    }
    return {};
}

auto drawing_context_t::draw_texture(
    const texture_t& texture, const rectangle_t<float>& source, const rectangle_t<float>& destination) -> result_t<>
{
    if (!texture.impl_)
    {
        return error(error_t{ "draw texture", "Texture handle is empty" });
    }
    const rectangle_t<float> texture_bounds{ { 0, 0 }, texture.impl_->extent };
    if (!is_valid(source.location) || !is_valid(source.extent) || !contains(texture_bounds, source))
    {
        return error(error_t{ "draw texture", "Source rectangle must be finite and within the texture" });
    }
    if (!is_valid(destination.location) || !is_valid(destination.extent))
    {
        return error(error_t{ "draw texture", "Destination coordinates must be finite and sizes must be nonnegative" });
    }
    const SDL_FRect source_bounds = convert(source);
    const SDL_FRect destination_bounds = convert(destination);
    if (!SDL_RenderTexture(impl_->renderer, texture.impl_->texture.get(), &source_bounds, &destination_bounds))
    {
        return error(sdl_error("SDL_RenderTexture"));
    }
    return {};
}

namespace detail
{

struct runtime_t::implementation_t
{
    bool initialized{ false };
    bool watching_events{ false };
    bool send_initial_size{ true };
    bool send_safe_area{ current_platform() == platform_t::android };
    std::atomic<bool> resumed{ false };
    std::atomic<bool> backgrounded{ false };
    SDL_Window* window{};
    SDL_Renderer* renderer{};

    static auto SDLCALL watch_event(void* userdata, SDL_Event* event) -> bool
    {
        auto* state = static_cast<implementation_t*>(userdata);
        if (event->type == SDL_EVENT_WILL_ENTER_BACKGROUND)
        {
            state->backgrounded.store(true);
        }
        else if (event->type == SDL_EVENT_DID_ENTER_FOREGROUND)
        {
            state->resumed.store(true);
            state->backgrounded.store(false);
        }
        return true;
    }

    ~implementation_t()
    {
        if (watching_events)
        {
            SDL_RemoveEventWatch(watch_event, this);
        }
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
runtime_t& runtime_t::operator=(runtime_t&& other) noexcept
{
    if (this != &other)
    {
        runtime_t old{ std::move(*this) };
        impl_ = std::move(other.impl_);
    }
    return *this;
}
runtime_t::~runtime_t()
{
    if (impl_ && impl_->window && SDL_TextInputActive(impl_->window) && !SDL_StopTextInput(impl_->window))
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "SDL_StopTextInput: %s", SDL_GetError());
    }
}

auto runtime_t::make_asset_loader() -> asset_loader_t
{
    return asset_loader_t{ *this };
}

auto runtime_t::create_texture(const image_source_t& source) -> result_t<texture_t>
{
    if (!source.impl_)
    {
        return error(error_t{ "create texture", "Image source is empty" });
    }

    sdl_ptr<SDL_Texture, SDL_DestroyTexture> native_texture{
        SDL_CreateTextureFromSurface(impl_->renderer, source.impl_->surface.get()), SDL_DestroyTexture
    };
    if (!native_texture)
    {
        return error(sdl_error("SDL_CreateTextureFromSurface"));
    }
    if (!SDL_SetTextureScaleMode(native_texture.get(), SDL_SCALEMODE_NEAREST))
    {
        return error(sdl_error("SDL_SetTextureScaleMode"));
    }

    extent_t<float> extent{};
    if (!SDL_GetTextureSize(native_texture.get(), &extent.width, &extent.height))
    {
        return error(sdl_error("SDL_GetTextureSize"));
    }

    auto texture = std::make_shared<texture_t::implementation_t>();
    texture->texture = std::move(native_texture);
    texture->extent = extent;
    texture->renderer_lifetime = impl_;
    return texture_t{ std::move(texture) };
}

auto runtime_t::create_font(const font_source_t& source, float point_size) -> result_t<font_t>
{
    return font_t::create(source, point_size);
}

}  // namespace detail

auto font_t::create(const font_source_t& source, float point_size) -> result_t<font_t>
{
    if (!source.impl_)
    {
        return error(error_t{ "create font", "Font source is empty" });
    }
    if (!is_valid(point_size) || point_size <= 0)
    {
        return error(error_t{ "create font", "Font point size must be finite and positive" });
    }
    auto state = std::make_shared<font_t::implementation_t>();
    if (!state->ttf_lifetime.initialize())
    {
        return error(sdl_error("TTF_Init"));
    }
    state->source_lifetime = source.impl_;
    state->stream.reset(SDL_IOFromConstMem(source.impl_->bytes.get(), source.impl_->size));
    if (!state->stream)
    {
        return error(sdl_error("SDL_IOFromConstMem"));
    }
    state->font.reset(TTF_OpenFontIO(state->stream.get(), false, point_size));
    if (!state->font)
    {
        return error(sdl_error("TTF_OpenFontIO"));
    }
    return font_t{ std::move(state) };
}

namespace detail
{

auto runtime_t::create(const window_options_t& options) -> result_t<runtime_t>
{
    if (options.extent.width <= 0 || options.extent.height <= 0 || options.frame_interval.count() < 0)
    {
        return error(error_t{ "create window", "Dimensions must be positive and frame interval must be nonnegative" });
    }

    auto state = std::make_shared<implementation_t>();
    SDL_SetMainReady();
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO))
    {
        return error(sdl_error("SDL_InitSubSystem"));
    }
    state->initialized = true;
    if (!SDL_AddEventWatch(implementation_t::watch_event, state.get()))
    {
        return error(sdl_error("SDL_AddEventWatch"));
    }
    state->watching_events = true;

    const SDL_WindowFlags flags = options.resizable ? SDL_WINDOW_RESIZABLE : 0;
    state->window = SDL_CreateWindow(options.title.c_str(), options.extent.width, options.extent.height, flags);
    if (!state->window)
    {
        return error(sdl_error("SDL_CreateWindow"));
    }
    state->renderer = SDL_CreateRenderer(state->window, nullptr);
    if (!state->renderer)
    {
        return error(sdl_error("SDL_CreateRenderer"));
    }
    if (!SDL_SetRenderDrawBlendMode(state->renderer, SDL_BLENDMODE_BLEND))
    {
        return error(sdl_error("SDL_SetRenderDrawBlendMode"));
    }
    if (options.text_input && !SDL_StartTextInput(state->window))
    {
        return error(sdl_error("SDL_StartTextInput"));
    }
    return runtime_t{ std::move(state) };
}

auto runtime_t::set_text_input(bool enabled) -> result_t<>
{
    if (SDL_TextInputActive(impl_->window) == enabled)
    {
        return {};
    }
    if (enabled ? !SDL_StartTextInput(impl_->window) : !SDL_StopTextInput(impl_->window))
    {
        return error(sdl_error(enabled ? "SDL_StartTextInput" : "SDL_StopTextInput"));
    }
    return {};
}

auto runtime_t::poll_event() -> result_t<std::optional<event_t>>
{
    while (true)
    {
        if (impl_->send_initial_size)
        {
            int width{}, height{};
            if (!SDL_GetWindowSize(impl_->window, &width, &height))
            {
                return error(sdl_error("SDL_GetWindowSize"));
            }
            impl_->send_initial_size = false;
            return std::optional<event_t>{ window_resized_t{ { static_cast<float>(width), static_cast<float>(height) } } };
        }
        if (impl_->send_safe_area)
        {
            SDL_Rect area{};
            int width{}, height{}, output_width{}, output_height{};
            if (!SDL_GetWindowSafeArea(impl_->window, &area))
            {
                return error(sdl_error("SDL_GetWindowSafeArea"));
            }
            if (!SDL_GetWindowSize(impl_->window, &width, &height))
            {
                return error(sdl_error("SDL_GetWindowSize"));
            }
            if (!SDL_GetRenderOutputSize(impl_->renderer, &output_width, &output_height))
            {
                return error(sdl_error("SDL_GetRenderOutputSize"));
            }
            if (width <= 0 || height <= 0)
            {
                return error(error_t{ "window safe area", "Window dimensions must be positive" });
            }
            const auto scale_x = static_cast<float>(output_width) / static_cast<float>(width);
            const auto scale_y = static_cast<float>(output_height) / static_cast<float>(height);
            impl_->send_safe_area = false;
            return std::optional<event_t>{ window_safe_area_t{
                { { area.x * scale_x, area.y * scale_y }, { area.w * scale_x, area.h * scale_y } },
                { static_cast<float>(output_width), static_cast<float>(output_height) } } };
        }
        SDL_Event input;
        if (!SDL_PollEvent(&input))
        {
            return std::optional<event_t>{};
        }
        switch (input.type)
        {
            case SDL_EVENT_QUIT:
            case SDL_EVENT_TERMINATING:
            case SDL_EVENT_WINDOW_CLOSE_REQUESTED: return std::optional<event_t>{ quit_requested_t{} };
            case SDL_EVENT_KEY_DOWN:
            case SDL_EVENT_KEY_UP:
                return std::optional<event_t>{ key_changed_t{ input.key.key, input.key.down, input.key.repeat } };
            case SDL_EVENT_MOUSE_MOTION:
                return std::optional<event_t>{ pointer_moved_t{ { input.motion.x, input.motion.y } } };
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
            case SDL_EVENT_MOUSE_BUTTON_UP:
                if (input.button.windowID == SDL_GetWindowID(impl_->window))
                {
                    return std::optional<event_t>{ pointer_button_changed_t{
                        input.button.button, input.button.down, input.button.clicks, { input.button.x, input.button.y } } };
                }
                break;
            case SDL_EVENT_MOUSE_WHEEL:
                if (input.wheel.windowID == SDL_GetWindowID(impl_->window))
                {
                    const float direction = input.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1.F : 1.F;
                    return std::optional<event_t>{ pointer_scrolled_t{
                        { direction * input.wheel.x, direction * input.wheel.y },
                        { input.wheel.mouse_x, input.wheel.mouse_y } } };
                }
                break;
            case SDL_EVENT_TEXT_INPUT:
                if (input.text.windowID == SDL_GetWindowID(impl_->window))
                {
                    if (!input.text.text)
                    {
                        return error(error_t{ "text input", "SDL delivered an event without text" });
                    }
                    return std::optional<event_t>{ text_input_t{ input.text.text } };
                }
                break;
            case SDL_EVENT_TEXT_EDITING:
                if (input.edit.windowID == SDL_GetWindowID(impl_->window))
                {
                    if (!input.edit.text)
                    {
                        return error(error_t{ "text editing", "SDL delivered an event without text" });
                    }
                    return std::optional<event_t>{ text_editing_t{ input.edit.text, input.edit.start, input.edit.length } };
                }
                break;
            case SDL_EVENT_FINGER_DOWN:
            case SDL_EVENT_FINGER_UP:
            case SDL_EVENT_FINGER_MOTION:
            case SDL_EVENT_FINGER_CANCELED:
            {
                const auto phase = input.type == SDL_EVENT_FINGER_DOWN     ? touch_phase_t::down
                                   : input.type == SDL_EVENT_FINGER_UP     ? touch_phase_t::up
                                   : input.type == SDL_EVENT_FINGER_MOTION ? touch_phase_t::moved
                                                                          : touch_phase_t::canceled;
                return std::optional<event_t>{ touch_t{ input.tfinger.touchID, input.tfinger.fingerID, phase,
                                                       { input.tfinger.x, input.tfinger.y }, input.tfinger.pressure } };
            }
            case SDL_EVENT_WINDOW_RESIZED:
                impl_->send_safe_area = true;
                return std::optional<event_t>{ window_resized_t{
                    { static_cast<float>(input.window.data1), static_cast<float>(input.window.data2) } } };
            case SDL_EVENT_WINDOW_FOCUS_GAINED:
            case SDL_EVENT_WINDOW_FOCUS_LOST:
                if (input.window.windowID == SDL_GetWindowID(impl_->window))
                {
                    return std::optional<event_t>{ window_focus_changed_t{ input.type == SDL_EVENT_WINDOW_FOCUS_GAINED } };
                }
                break;
            case SDL_EVENT_WINDOW_SAFE_AREA_CHANGED:
            case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
                impl_->send_safe_area = true;
                break;
            case SDL_EVENT_RENDER_DEVICE_RESET:
            case SDL_EVENT_RENDER_DEVICE_LOST:
                if (input.render.windowID == SDL_GetWindowID(impl_->window))
                {
                    return error(error_t{ "render device", "Renderer was reset or lost; restart the application" });
                }
                break;
            default: break;
        }
    }
}

auto runtime_t::is_resumed() -> bool
{
    return impl_->resumed.exchange(false);
}

auto runtime_t::is_backgrounded() const -> bool
{
    return impl_->backgrounded.load();
}

auto runtime_t::render(const scene_t& scene) -> result_t<>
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
            return error(result.error());
        }
    }
    if (!SDL_RenderPresent(impl_->renderer))
    {
        return error(sdl_error("SDL_RenderPresent"));
    }
    return {};
}

}  // namespace detail

auto asset_loader_t::create_texture(const image_source_t& source) const -> result_t<texture_t>
{
    return runtime_->create_texture(source);
}

auto asset_loader_t::create_font(const font_source_t& source, float point_size) const -> result_t<font_t>
{
    return runtime_->create_font(source, point_size);
}

auto texture_t::extent() const noexcept -> extent_t<float>
{
    assert(impl_ && "Cannot query the extent of a moved-from texture");
    return impl_->extent;
}

}  // namespace xix
