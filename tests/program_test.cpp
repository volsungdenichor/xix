#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>

#include <xix/xix.hpp>
#include <filesystem>
#include <iostream>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <type_traits>
#include <utility>

#include "xix/types.hpp"

namespace
{

int failures{};

void check(bool condition, const char* description)
{
    if (!condition)
    {
        std::cerr << "FAIL: " << description << '\n';
        ++failures;
    }
}

using model_t = int;

enum class message_t
{
    advance,
    quit
};

xix::transition_t<model_t> update(model_t model, const message_t& input)
{
    return { model + 1, input == message_t::quit || model >= 2 };
}

xix::scene_t view(model_t model, const std::monostate&)
{
    return { { xix::clear({ 10, 20, 30 }),
               xix::fill_rectangle({ { static_cast<float>(model), 0 }, { 16, 16 } }, { 255, 0, 0, 128 }) } };
}

xix::program_t<model_t, message_t> make_program()
{
    return { model_t{ 0 },
             [](const xix::event_t& input) -> std::optional<message_t>
             {
                 if (std::holds_alternative<xix::tick_t>(input))
                 {
                     return message_t::advance;
                 }
                 return std::nullopt;
             },
             update,
             view,
             {} };
}

bool compare(const xix::color_t& lhs, const xix::color_t& rhs)
{
    const auto close = [](Uint8 actual, Uint8 value)
    { return actual >= static_cast<int>(value) - 1 && actual <= static_cast<int>(value) + 1; };
    return close(lhs.red, rhs.red) && close(lhs.green, rhs.green) && close(lhs.blue, rhs.blue);
}

std::optional<xix::color_t> read_pixel(SDL_Surface* surface, xix::point_t<int> location)
{
    Uint8 red{}, green{}, blue{}, alpha{};
    if (!SDL_ReadSurfacePixel(surface, location.x, location.y, &red, &green, &blue, &alpha))
    {
        std::cerr << "SDL_ReadSurfacePixel: " << SDL_GetError() << '\n';
        return std::nullopt;
    }
    return xix::color_t{ red, green, blue, alpha };
}

void test_mobile_events()
{
    auto backend = xix::detail::runtime_t::create({ .extent = { 100, 80 } });
    check(backend.has_value(), "mobile event test runtime is created");
    if (!backend)
    {
        return;
    }

    SDL_Event background{};
    background.type = SDL_EVENT_WILL_ENTER_BACKGROUND;
    check(SDL_PushEvent(&background), "background event is queued");
    check(backend->is_backgrounded(), "background event stops the runtime");
    SDL_Event foreground{};
    foreground.type = SDL_EVENT_DID_ENTER_FOREGROUND;
    check(SDL_PushEvent(&foreground), "foreground event is queued");
    check(!backend->is_backgrounded() && backend->is_resumed() && !backend->is_resumed(),
          "foreground resumes the runtime and signals one clock reset");

    constexpr SDL_EventType native_phases[]{
        SDL_EVENT_FINGER_DOWN, SDL_EVENT_FINGER_MOTION, SDL_EVENT_FINGER_UP, SDL_EVENT_FINGER_CANCELED
    };
    constexpr xix::touch_phase_t phases[]{
        xix::touch_phase_t::down, xix::touch_phase_t::moved, xix::touch_phase_t::up, xix::touch_phase_t::canceled
    };
    for (auto type : native_phases)
    {
        SDL_Event touch{};
        touch.type = type;
        touch.tfinger.touchID = 3;
        touch.tfinger.fingerID = 7;
        touch.tfinger.x = 0.25F;
        touch.tfinger.y = 0.75F;
        touch.tfinger.pressure = 0.5F;
        check(SDL_PushEvent(&touch), "touch event is queued");
    }
    SDL_Event safe_area{};
    safe_area.type = SDL_EVENT_WINDOW_SAFE_AREA_CHANGED;
    check(SDL_PushEvent(&safe_area), "safe area event is queued");
    std::size_t count = 0;
    bool saw_area = false;
    while (true)
    {
        auto event = backend->poll_event();
        check(event.has_value(), "polling mobile events succeeds");
        if (!event || !*event)
        {
            break;
        }
        if (const auto* touch = std::get_if<xix::touch_t>(&**event))
        {
            check(count < 4 && touch->phase == phases[count] && touch->device == 3 && touch->finger == 7
                      && touch->location.x == 0.25F && touch->location.y == 0.75F && touch->pressure == 0.5F,
                  "touch event preserves its phase, identity and normalized coordinates");
            ++count;
        }
        if (const auto* area = std::get_if<xix::window_safe_area_t>(&**event))
        {
            saw_area = area->window_extent.width == 100 && area->window_extent.height == 80
                       && area->area.extent.width > 0 && area->area.extent.height > 0;
        }
    }
    check(count == 4 && saw_area, "all touch phases and safe area changes are delivered");

    int window_count = 0;
    auto windows = SDL_GetWindows(&window_count);
    if (windows && window_count == 1)
    {
        SDL_Event reset{};
        reset.type = SDL_EVENT_RENDER_DEVICE_RESET;
        reset.render.windowID = SDL_GetWindowID(windows[0]);
        check(SDL_PushEvent(&reset), "renderer reset is queued");
        auto event = backend->poll_event();
        check(!event && event.error().operation == "render device", "renderer reset produces an explicit error");
    }
    else
    {
        check(false, "mobile event test has one window");
    }
    SDL_free(windows);
}

void test_window_focus()
{
    std::vector<bool> focus_changes;
    int renders = 0;
    bool queued = false;
    auto app = make_program();
    app.to_message = [&](const xix::event_t& input) -> std::optional<message_t>
    {
        if (const auto* focus = std::get_if<xix::window_focus_changed_t>(&input); focus && queued)
        {
            focus_changes.push_back(focus->focused);
        }
        if (std::holds_alternative<xix::tick_t>(input))
        {
            return message_t::advance;
        }
        return std::nullopt;
    };
    app.view = [&](model_t model, const std::monostate&)
    {
        if (++renders == 1)
        {
            int count = 0;
            auto windows = SDL_GetWindows(&count);
            check(windows && count == 1, "focus test has one window");
            if (windows && count == 1)
            {
                SDL_Event event{};
                event.type = SDL_EVENT_WINDOW_FOCUS_LOST;
                event.window.windowID = SDL_GetWindowID(windows[0]);
                check(SDL_PushEvent(&event), "focus loss is queued");
                event.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
                check(SDL_PushEvent(&event), "focus gain is queued");
                event.window.windowID = 0;
                check(SDL_PushEvent(&event), "other window focus is queued");
                queued = true;
            }
            SDL_free(windows);
        }
        return view(model, {});
    };
    const auto result = xix::run(std::move(app), { .frame_interval = std::chrono::milliseconds{ 0 } });
    check(result.has_value() && focus_changes == std::vector<bool>{ false, true } && renders == 2,
          "focus changes reach the application in order without pausing rendering");
}

void test_pointer_and_text_events()
{
    auto backend = xix::detail::runtime_t::create({ .extent = { 100, 80 } });
    check(backend.has_value(), "pointer and text test runtime is created");
    if (!backend)
    {
        return;
    }
    int count = 0;
    auto windows = SDL_GetWindows(&count);
    check(windows && count == 1, "pointer and text test has one window");
    if (!windows || count != 1)
    {
        SDL_free(windows);
        return;
    }
    const auto window = SDL_GetWindowID(windows[0]);
    SDL_free(windows);

    SDL_Event button{};
    button.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    button.button.windowID = window;
    button.button.button = SDL_BUTTON_RIGHT;
    button.button.down = true;
    button.button.clicks = 2;
    button.button.x = 14.5F;
    button.button.y = 25.5F;
    check(SDL_PushEvent(&button), "mouse button down is queued");
    button.type = SDL_EVENT_MOUSE_BUTTON_UP;
    button.button.down = false;
    check(SDL_PushEvent(&button), "mouse button up is queued");

    SDL_Event wheel{};
    wheel.type = SDL_EVENT_MOUSE_WHEEL;
    wheel.wheel.windowID = window;
    wheel.wheel.x = 1.5F;
    wheel.wheel.y = -2.5F;
    wheel.wheel.mouse_x = 3.F;
    wheel.wheel.mouse_y = 4.F;
    check(SDL_PushEvent(&wheel), "normal wheel event is queued");
    wheel.wheel.direction = SDL_MOUSEWHEEL_FLIPPED;
    check(SDL_PushEvent(&wheel), "flipped wheel event is queued");

    char committed[]{ "\xc3\xa9" };
    char composing[]{ "\xe6\xbc\xa2" };
    SDL_Event text{};
    text.type = SDL_EVENT_TEXT_INPUT;
    text.text.windowID = window;
    text.text.text = committed;
    check(SDL_PushEvent(&text), "text input is queued");
    SDL_Event edit{};
    edit.type = SDL_EVENT_TEXT_EDITING;
    edit.edit.windowID = window;
    edit.edit.text = composing;
    edit.edit.start = -1;
    edit.edit.length = -1;
    check(SDL_PushEvent(&edit), "composition is queued");
    edit.edit.text = "";
    edit.edit.start = 0;
    edit.edit.length = 0;
    check(SDL_PushEvent(&edit), "empty composition is queued");
    text.text.windowID = 0;
    check(SDL_PushEvent(&text), "other window text is queued");

    std::vector<xix::event_t> received;
    while (true)
    {
        auto event = backend->poll_event();
        check(event.has_value(), "polling pointer and text events succeeds");
        if (!event || !*event)
        {
            break;
        }
        if (std::holds_alternative<xix::pointer_button_changed_t>(**event)
            || std::holds_alternative<xix::pointer_scrolled_t>(**event)
            || std::holds_alternative<xix::text_input_t>(**event)
            || std::holds_alternative<xix::text_editing_t>(**event))
        {
            received.push_back(std::move(**event));
        }
    }
    committed[0] = 'x';
    composing[0] = 'x';
    check(received.size() == 7, "only this window's pointer and text events are delivered");
    if (received.size() != 7)
    {
        return;
    }
    const auto* down = std::get_if<xix::pointer_button_changed_t>(&received[0]);
    const auto* up = std::get_if<xix::pointer_button_changed_t>(&received[1]);
    check(down && up && down->pressed && !up->pressed && down->button == SDL_BUTTON_RIGHT && down->clicks == 2
              && down->location.x == 14.5F && down->location.y == 25.5F,
          "button changes preserve state, button, click count and position");
    const auto* normal = std::get_if<xix::pointer_scrolled_t>(&received[2]);
    const auto* flipped = std::get_if<xix::pointer_scrolled_t>(&received[3]);
    check(normal && flipped && normal->delta.x == 1.5F && normal->delta.y == -2.5F
              && normal->location.x == 3.F && normal->location.y == 4.F && flipped->delta.x == -1.5F
              && flipped->delta.y == 2.5F,
          "wheel changes normalize flipped direction and preserve position");
    const auto* input = std::get_if<xix::text_input_t>(&received[4]);
    const auto* editing = std::get_if<xix::text_editing_t>(&received[5]);
    const auto* cleared = std::get_if<xix::text_editing_t>(&received[6]);
    check(input && editing && cleared && input->text == "\xc3\xa9" && editing->text == "\xe6\xbc\xa2"
              && editing->start == -1 && editing->length == -1 && cleared->text.empty(),
          "text events own UTF-8 data and preserve composition selection and clearing");
}

void test_text_input_control()
{
    {
        auto initial = xix::detail::runtime_t::create({ .text_input = true });
        check(initial.has_value(), "runtime with initial text input is created");
        if (initial)
        {
            int count = 0;
            auto windows = SDL_GetWindows(&count);
            check(windows && count == 1 && SDL_TextInputActive(windows[0]), "initial text input is enabled");
            SDL_free(windows);
        }
    }

    bool states_match = true;
    auto app = make_program();
    app.update = [&](model_t model, const message_t&) -> xix::transition_t<model_t>
    {
        int count = 0;
        auto windows = SDL_GetWindows(&count);
        states_match = states_match && windows && count == 1 && SDL_TextInputActive(windows[0]) == (model == 1);
        SDL_free(windows);
        if (model == 0)
        {
            return { 1, false, true };
        }
        if (model == 1)
        {
            return { 2, false, false };
        }
        return { 3, true };
    };
    const auto result = xix::run(std::move(app), { .frame_interval = std::chrono::milliseconds{ 0 } });
    check(result.has_value() && states_match, "transitions start and stop text input before the next update");
}

void test_drawing()
{
    static_assert(!std::is_copy_constructible_v<xix::drawing_context_t>);
    static_assert(!std::is_move_constructible_v<xix::drawing_context_t>);

    auto backend = xix::detail::runtime_t::create({ .extent = { 8, 8 } });
    check(backend.has_value(), "drawing test runtime is created");
    if (!backend)
    {
        std::cerr << backend.error().operation << ": " << backend.error().message << '\n';
        return;
    }

    xix::rectangle_t<float> rectangle{ { 1, 1 }, { 4, 4 } };
    auto rectangle_operation = xix::fill_rectangle(rectangle, { 255, 0, 0 });

    bool inspected = false;
    xix::scene_t frame{
        { xix::fill_rectangle({ { 0, 0 }, { 8, 8 } }, { 0, 255, 0 }),
          xix::clear({ 10, 20, 30 }),
          rectangle_operation,
          xix::fill_rectangle({ { 2, 2 }, { 1, 1 } }, { 0, 0, 255, 128 }),
          xix::draw_line({ 0, 0 }, { 7, 0 }, { 255, 255, 255 }),
          xix::outline_rectangle({ { 4, 4 }, { 3, 3 } }, { 0, 255, 0 }),
          xix::draw_point({ 6, 1 }, { 255, 255, 0 }),
          [&](xix::drawing_context_t&) -> xix::result_t<>
          {
              int count = 0;
              auto windows = SDL_GetWindows(&count);
              auto renderer = windows && count == 1 ? SDL_GetRenderer(windows[0]) : nullptr;
              SDL_free(windows);
              if (!renderer)
              {
                  return std::unexpected(xix::error_t{ "inspect rendering", SDL_GetError() });
              }
              std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> surface{ SDL_RenderReadPixels(renderer, nullptr),
                                                                                   SDL_DestroySurface };
              if (!surface)
              {
                  return std::unexpected(xix::error_t{ "SDL_RenderReadPixels", SDL_GetError() });
              }
              const auto pixel_matches = [&](int x, int y, xix::color_t expected)
              {
                  const auto actual = read_pixel(surface.get(), { x, y });
                  return actual && compare(expected, *actual);
              };
              check(pixel_matches(7, 7, { 10, 20, 30 }), "clear is ordered and erases earlier drawing");
              check(pixel_matches(1, 1, { 255, 0, 0 }), "rectangle factory captures its geometry and color by value");
              check(pixel_matches(2, 2, { 127, 0, 128 }), "rectangle operations preserve ordering and alpha blending");
              check(pixel_matches(3, 0, { 255, 255, 255 }), "line operations draw through the context");
              check(pixel_matches(4, 4, { 0, 255, 0 }), "outline rectangle draws its border");
              check(pixel_matches(5, 5, { 10, 20, 30 }), "outline rectangle leaves its interior unchanged");
              check(pixel_matches(6, 1, { 255, 255, 0 }), "point operations draw through the context");
              inspected = true;
              return {};
          } }
    };
    const auto rendered = backend->render(frame);
    if (!rendered)
    {
        std::cerr << rendered.error().operation << ": " << rendered.error().message << '\n';
    }
    check(rendered.has_value() && inspected, "custom operations execute alongside built-in operations");

    std::vector<int> order;
    const auto failed = backend->render(
        { { [&](xix::drawing_context_t&) -> xix::result_t<>
            {
                order.push_back(1);
                return {};
            },
            [&](xix::drawing_context_t&) -> xix::result_t<>
            {
                order.push_back(2);
                return std::unexpected(xix::error_t{ "custom drawing", "requested failure" });
            },
            [&](xix::drawing_context_t&) -> xix::result_t<>
            {
                order.push_back(3);
                return {};
            } } });
    check(
        !failed && failed.error().operation == "custom drawing" && failed.error().message == "requested failure"
            && order == std::vector<int>{ 1, 2 },
        "custom failures propagate unchanged and stop later operations");

    bool executed = false;
    const auto empty = backend->render(
        { { [&](xix::drawing_context_t&) -> xix::result_t<>
            {
                executed = true;
                return {};
            },
            xix::drawing_operation_t{} } });
    check(
        !empty && empty.error().operation == "render" && !executed,
        "empty operations are rejected before any operations execute");

    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float infinity = std::numeric_limits<float>::infinity();
    for (const auto invalid : { xix::rectangle_t<float>{ { nan, 0 }, { 1, 1 } },
                                xix::rectangle_t<float>{ { 0, infinity }, { 1, 1 } },
                                xix::rectangle_t<float>{ { 0, 0 }, { -1, 1 } },
                                xix::rectangle_t<float>{ { 0, 0 }, { 1, -1 } },
                                xix::rectangle_t<float>{ { 0, 0 }, { 1, nan } } })
    {
        const auto result = backend->render({ { xix::fill_rectangle(invalid, {}) } });
        check(!result && result.error().operation == "fill rectangle", "invalid rectangle geometry is rejected");
        const auto outline_result = backend->render({ { xix::outline_rectangle(invalid, {}) } });
        check(
            !outline_result && outline_result.error().operation == "outline rectangle",
            "invalid outline rectangle geometry is rejected");
    }
    for (const auto point : { xix::point_t<float>{ nan, 0 }, xix::point_t<float>{ 0, infinity } })
    {
        const auto result = backend->render({ { xix::draw_point(point, {}) } });
        check(!result && result.error().operation == "draw point", "nonfinite point coordinates are rejected");
    }
    for (const auto& operation : { xix::draw_line({ nan, 0 }, { 1, 1 }, {}),
                                   xix::draw_line({ 0, infinity }, { 1, 1 }, {}),
                                   xix::draw_line({ 0, 0 }, { nan, 1 }, {}),
                                   xix::draw_line({ 0, 0 }, { 1, infinity }, {}) })
    {
        const auto result = backend->render({ { operation } });
        check(!result && result.error().operation == "draw line", "nonfinite line coordinates are rejected");
    }
    check(
        backend->render({ { xix::clear({}), xix::fill_rectangle({ { 0, 0 }, { 0, 0 } }, {}) } }).has_value(),
        "zero-sized rectangles remain valid");
    check(backend->render({}).has_value(), "an empty scene is valid");
}

void test_texture_loading()
{
    struct assets_t
    {
        xix::texture_t texture;
    };

    const auto path = std::filesystem::temp_directory_path() / "xix-test-texture.bmp";
    const auto path_string = path.string();
    std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> image{ SDL_CreateSurface(4, 2, SDL_PIXELFORMAT_RGBA32),
                                                                       SDL_DestroySurface };
    check(static_cast<bool>(image), "test texture surface is created");
    if (!image)
    {
        return;
    }
    check(
        SDL_FillSurfaceRect(image.get(), nullptr, SDL_MapSurfaceRGBA(image.get(), 255, 0, 0, 255)),
        "test texture surface background is filled");
    const SDL_Rect green_region{ 0, 0, 2, 2 };
    check(
        SDL_FillSurfaceRect(image.get(), &green_region, SDL_MapSurfaceRGBA(image.get(), 0, 255, 0, 255)),
        "test texture crop region is filled");
    check(SDL_SaveBMP(image.get(), path_string.c_str()), "test texture image is saved");

    auto source = xix::image_source_t::load(path_string);
    check(source.has_value(), "image source loads without a renderer");
    if (!source)
    {
        return;
    }
    check(SDL_WasInit(SDL_INIT_VIDEO) == 0, "image source loading does not initialize video");
    const auto invalid_font_source = xix::font_source_t::load(path_string);
    check(invalid_font_source.has_value(), "font source loading stores bytes without materializing a font");
    check(std::filesystem::remove(path), "image file can be removed before texture creation");

    int load_count = 0;
    int render_count = 0;
    auto app = xix::program_t<model_t, message_t, assets_t>{
        .initial_model = 0,
        .to_message = [](const xix::event_t& input) -> std::optional<message_t>
        {
            if (std::holds_alternative<xix::tick_t>(input))
            {
                return message_t::advance;
            }
            return std::nullopt;
        },
        .update = update,
        .view =
            [&](const model_t&, const assets_t& assets)
        {
            ++render_count;
            return xix::scene_t{
                { xix::clear({}),
                  xix::draw_texture(assets.texture, { { 2, 0 }, { 2, 2 } }, { { 0, 0 }, { 2, 2 } }),
                  [](xix::drawing_context_t&) -> xix::result_t<>
                  {
                      int count = 0;
                      auto windows = SDL_GetWindows(&count);
                      auto renderer = windows && count == 1 ? SDL_GetRenderer(windows[0]) : nullptr;
                      SDL_free(windows);
                      if (!renderer)
                      {
                          return std::unexpected(xix::error_t{ "inspect texture", SDL_GetError() });
                      }
                      std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> pixels{
                          SDL_RenderReadPixels(renderer, nullptr), SDL_DestroySurface
                      };
                      if (!pixels)
                      {
                          return std::unexpected(xix::error_t{ "SDL_RenderReadPixels", SDL_GetError() });
                      }
                      const auto pixel = read_pixel(pixels.get(), { 0, 0 });
                      if (!pixel)
                      {
                          return std::unexpected(xix::error_t{ "SDL_ReadSurfacePixel", SDL_GetError() });
                      }
                      check(compare(*pixel, { 255, 0, 0 }), "selected texture region is drawn to the destination");
                      SDL_Event quit{};
                      quit.type = SDL_EVENT_QUIT;
                      if (!SDL_PushEvent(&quit))
                      {
                          return std::unexpected(xix::error_t{ "SDL_PushEvent", SDL_GetError() });
                      }
                      return {};
                  } }
            };
        },
        .load_assets = [&](xix::asset_loader_t& loader) -> xix::result_t<assets_t>
        {
            ++load_count;
            auto texture = loader.create_texture(*source);
            if (!texture)
            {
                return std::unexpected(texture.error());
            }
            const auto size = texture->extent();
            check(size.width == 4 && size.height == 2, "texture size reports its pixel dimensions");
            return assets_t{ std::move(*texture) };
        }
    };

    const auto result = xix::run(std::move(app), { .frame_interval = std::chrono::milliseconds{ 0 } });
    check(result.has_value(), "texture asset program runs successfully");
    check(load_count == 1 && render_count == 1, "assets load once before the view is rendered");
    check(SDL_WasInit(SDL_INIT_VIDEO) == 0, "texture assets are released before the renderer");
    std::optional<xix::texture_t> retained_texture;
    {
        auto backend = xix::detail::runtime_t::create({});
        check(backend.has_value(), "second renderer can materialize the same source");
        if (backend)
        {
            auto loader = backend->make_asset_loader();
            if (invalid_font_source)
            {
                const auto initial_ttf = TTF_WasInit();
                const auto invalid_font = loader.create_font(*invalid_font_source, 20);
                check(
                    !invalid_font && invalid_font.error().operation == "TTF_OpenFontIO",
                    "invalid font bytes fail during materialization rather than file loading");
                check(TTF_WasInit() == initial_ttf, "failed font materialization releases SDL_ttf initialization");
            }
            const auto texture = loader.create_texture(*source);
            check(texture.has_value(), "image source is reusable after its file is removed");
            if (texture)
            {
                retained_texture.emplace(*texture);
            }
            auto moved_source = std::move(*source);
            const auto empty = loader.create_texture(*source);
            check(!empty && empty.error().operation == "create texture", "moved-from image source is rejected");
            check(loader.create_texture(moved_source).has_value(), "moved image source remains usable");
        }
    }
    if (retained_texture)
    {
        check(SDL_WasInit(SDL_INIT_VIDEO) != 0, "retained texture keeps the runtime alive");
        int window_count = 0;
        auto windows = SDL_GetWindows(&window_count);
        check(windows && window_count == 1 && SDL_GetRenderer(windows[0]), "retained texture keeps its renderer alive");
        SDL_free(windows);
        auto texture_copy = *retained_texture;
        retained_texture.reset();
        check(SDL_WasInit(SDL_INIT_VIDEO) != 0, "texture copy keeps the runtime alive");
        const auto size = texture_copy.extent();
        check(size.width == 4 && size.height == 2, "retained texture copy remains usable");
    }
    check(SDL_WasInit(SDL_INIT_VIDEO) == 0, "last texture copy releases the runtime");

    auto failed_load = xix::program_t<model_t, message_t, assets_t>{
        .initial_model = 0,
        .to_message = [](const xix::event_t&) -> std::optional<message_t> { return std::nullopt; },
        .update = update,
        .view = [](const model_t&, const assets_t&) { return xix::scene_t{}; },
        .load_assets = [](xix::asset_loader_t&) -> xix::result_t<assets_t>
        {
            auto image_source = xix::image_source_t::load("/path/that/does/not/exist.bmp");
            if (!image_source)
            {
                return std::unexpected(image_source.error());
            }
            return std::unexpected(xix::error_t{ "test", "Missing image unexpectedly loaded" });
        }
    };
    const auto load_error = xix::run(std::move(failed_load));
    check(
        !load_error && load_error.error().operation == "SDL_LoadSurface",
        "asset loading errors are returned to the application caller");
    check(SDL_WasInit(SDL_INIT_VIDEO) == 0, "texture loading failures release the renderer");

    std::error_code remove_error;
    std::filesystem::remove(path, remove_error);
    check(!remove_error, "temporary texture file is removed");
}

void test_fonts()
{
    const auto initial_ttf = TTF_WasInit();
    auto source = xix::font_source_t::load(XIX_TEST_FONT);
    check(source.has_value(), "font source loads before SDL_ttf initialization");
    if (!source)
    {
        return;
    }
    check(TTF_WasInit() == initial_ttf, "font source loading does not initialize SDL_ttf");
    std::optional<xix::font_t> retained_font;
    {
        auto backend = xix::detail::runtime_t::create({ .extent = { 128, 64 } });
        check(backend.has_value(), "font test runtime is created");
        if (!backend)
        {
            return;
        }
        auto loader = backend->make_asset_loader();
        for (const auto point_size :
             { 0.0F, -1.0F, std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity() })
        {
            const auto invalid = loader.create_font(*source, point_size);
            check(!invalid && invalid.error().operation == "create font", "invalid font sizes are rejected");
        }
        const auto missing = xix::font_source_t::load("/path/that/does/not/exist.ttf");
        check(!missing && missing.error().operation == "SDL_LoadFile", "missing font source returns the backend error");
        check(TTF_WasInit() == initial_ttf, "failed font loading balances SDL_ttf initialization");

        auto independent_source = xix::font_source_t::load(XIX_TEST_FONT);
        check(independent_source.has_value(), "independent font source loads");
        if (!independent_source)
        {
            return;
        }
        auto loaded = loader.create_font(*independent_source, 20);
        check(loaded.has_value(), "font loads successfully");
        if (!loaded)
        {
            return;
        }
        retained_font.emplace(std::move(*loaded));
        independent_source = std::unexpected(xix::error_t{ "test", "Release source before drawing" });
        {
            auto larger = loader.create_font(*source, 32);
            check(larger.has_value(), "one font source can materialize another point size");
        }
        check(
            !backend->render({ xix::draw_text(*loaded, "text", { 0, 0 }, {}) }),
            "drawing with a moved-from font is rejected");
        check(
            backend->render({ xix::draw_text(*retained_font, "", { 0, 0 }, {}) }).has_value(),
            "empty text is a valid no-op");
        for (const auto location : { xix::point_t<float>{ std::numeric_limits<float>::quiet_NaN(), 0 },
                                     xix::point_t<float>{ 0, std::numeric_limits<float>::infinity() } })
        {
            const auto invalid = backend->render({ xix::draw_text(*retained_font, "text", location, {}) });
            check(!invalid && invalid.error().operation == "draw text", "nonfinite text locations are rejected");
        }

        const std::string expected_text = "Hello \xc3\xa9";
        std::string captured_text = expected_text;
        auto operation = xix::draw_text(*retained_font, captured_text, { 4, 3 }, { 200, 100, 50, 128 });
        captured_text = "changed";
        std::unique_ptr<TTF_Font, decltype(&TTF_CloseFont)> reference_font{ TTF_OpenFont(XIX_TEST_FONT, 20),
                                                                            TTF_CloseFont };
        check(static_cast<bool>(reference_font), "reference font opens");
        if (!reference_font)
        {
            return;
        }
        std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> reference{
            TTF_RenderText_Blended(reference_font.get(), expected_text.c_str(), expected_text.size(), { 200, 100, 50, 128 }),
            SDL_DestroySurface
        };
        check(static_cast<bool>(reference), "reference UTF-8 text rasterizes");
        if (!reference)
        {
            return;
        }
        bool inspected = false;
        const auto result = backend->render(
            { xix::clear({ 0, 0, 0 }),
              operation,
              [&](xix::drawing_context_t&) -> xix::result_t<>
              {
                  int count{};
                  auto windows = SDL_GetWindows(&count);
                  auto renderer = windows && count == 1 ? SDL_GetRenderer(windows[0]) : nullptr;
                  SDL_free(windows);
                  if (!renderer)
                  {
                      return std::unexpected(xix::error_t{ "inspect text", SDL_GetError() });
                  }
                  std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> pixels{
                      SDL_RenderReadPixels(renderer, nullptr), SDL_DestroySurface
                  };
                  if (!pixels)
                  {
                      return std::unexpected(xix::error_t{ "SDL_RenderReadPixels", SDL_GetError() });
                  }
                  int visible_pixels{};
                  bool matches = true;
                  for (int y = 0; y < reference->h; ++y)
                  {
                      for (int x = 0; x < reference->w; ++x)
                      {
                          const auto expected = read_pixel(reference.get(), { x, y });
                          const auto actual = read_pixel(pixels.get(), { x + 4, y + 3 });
                          if (!expected || !actual)
                          {
                              return std::unexpected(xix::error_t{ "SDL_ReadSurfacePixel", SDL_GetError() });
                          }
                          const auto blend = [&](Uint8 channel) -> Uint8
                          { return static_cast<Uint8>(static_cast<unsigned>(channel) * expected->alpha / 255); };
                          matches
                              = matches
                                && compare(*actual, { blend(expected->red), blend(expected->green), blend(expected->blue) });
                          visible_pixels += actual->red != 0;
                      }
                  }
                  check(matches && visible_pixels > 0, "UTF-8 text renders at its location with color and alpha");
                  inspected = true;
                  return {};
              } });
        check(result.has_value() && inspected, "text factory captures the font and text by value");
    }
    check(SDL_WasInit(SDL_INIT_VIDEO) == 0, "fonts do not retain the window or renderer");
    check(TTF_WasInit() == initial_ttf + 1, "retained font keeps SDL_ttf initialized");
    auto font_copy = *retained_font;
    retained_font.reset();
    check(TTF_WasInit() == initial_ttf + 1, "font copy keeps SDL_ttf initialized");
    retained_font.emplace(std::move(font_copy));
    retained_font.reset();
    check(TTF_WasInit() == initial_ttf, "last font handle releases its SDL_ttf reference");

    {
        auto backend = xix::detail::runtime_t::create({});
        if (backend)
        {
            auto loader = backend->make_asset_loader();
            auto moved_source = std::move(*source);
            const auto empty = loader.create_font(*source, 20);
            check(!empty && empty.error().operation == "create font", "moved-from font source is rejected");
            *source = std::move(moved_source);
        }
        else
        {
            check(false, "font source validation runtime is created");
        }
    }

    int load_count{};
    int render_count{};
    auto base = make_program();
    auto app = xix::program_t<model_t, message_t, xix::font_t>{
        .initial_model = 0,
        .to_message = base.to_message,
        .update = update,
        .view =
            [&](const model_t&, const xix::font_t& font)
        {
            ++render_count;
            return xix::scene_t{ xix::clear({}), xix::draw_text(font, "counter", { 0, 0 }, { 255, 255, 255 }) };
        },
        .load_assets =
            [&](xix::asset_loader_t& loader)
        {
            ++load_count;
            return loader.create_font(*source, 20);
        }
    };
    check(TTF_Init(), "external SDL_ttf initialization succeeds");
    const auto run_result = xix::run(app, { .frame_interval = std::chrono::milliseconds{ 0 } });
    check(
        run_result.has_value() && load_count == 1 && render_count == 2,
        "font assets load once and are available to each view");
    check(TTF_WasInit() == initial_ttf + 1, "application preserves external SDL_ttf initialization");
    TTF_Quit();

    app.view
        = [](const model_t&, const xix::font_t&) -> xix::scene_t { throw std::runtime_error("font view exception"); };
    bool caught = false;
    try
    {
        std::ignore = xix::run(std::move(app));
    }
    catch (const std::runtime_error& error)
    {
        caught = std::string{ error.what() } == "font view exception";
    }
    check(
        caught && TTF_WasInit() == initial_ttf && SDL_WasInit(SDL_INIT_VIDEO) == 0,
        "callback exceptions propagate while font assets and application resources are released");

    auto failed = make_program();
    failed.load_assets = [](xix::asset_loader_t&) -> xix::result_t<std::monostate>
    {
        auto font = xix::font_source_t::load("/path/that/does/not/exist.ttf");
        if (!font)
        {
            return std::unexpected(font.error());
        }
        return std::monostate{};
    };
    const auto failure = xix::run(std::move(failed));
    check(
        !failure && failure.error().operation == "SDL_LoadFile",
        "font loading failure propagates through run to application code");
    check(
        SDL_WasInit(SDL_INIT_VIDEO) == 0 && TTF_WasInit() == initial_ttf,
        "font loading failure releases application resources");
}

}  // namespace

int main()
{
    const auto initial = model_t{ 0 };
    const auto next = update(initial, message_t::advance);
    check(initial == 0 && next.model == 1 && !next.quit, "update produces a new model");
    check(view(2, {}).size() == 2, "view produces a scene of drawing operations");

    test_drawing();
    check(SDL_WasInit(SDL_INIT_VIDEO) == 0, "drawing tests release SDL resources");
    test_texture_loading();
    test_fonts();
    test_mobile_events();
    test_window_focus();
    test_pointer_and_text_events();
    test_text_input_control();

    std::thread foreground_thread;
    double resumed_elapsed = -1;
    int mobile_renders = 0;
    bool foreground_pushed = false;
    auto mobile = make_program();
    mobile.update = [&](model_t model, const message_t&) -> xix::transition_t<model_t>
    {
        return { model + 1, model == 1 };
    };
    mobile.to_message = [&](const xix::event_t& input) -> std::optional<message_t>
    {
        if (const auto* tick = std::get_if<xix::tick_t>(&input))
        {
            if (mobile_renders > 0)
            {
                resumed_elapsed = tick->elapsed.count();
            }
            return message_t::advance;
        }
        return std::nullopt;
    };
    mobile.view = [&](model_t model, const std::monostate&)
    {
        ++mobile_renders;
        SDL_Event background{};
        background.type = SDL_EVENT_WILL_ENTER_BACKGROUND;
        check(SDL_PushEvent(&background), "background is sent during the first frame");
        foreground_thread = std::thread{
            [&]
            {
                std::this_thread::sleep_for(std::chrono::milliseconds{ 200 });
                SDL_Event foreground{};
                foreground.type = SDL_EVENT_DID_ENTER_FOREGROUND;
                foreground_pushed = SDL_PushEvent(&foreground);
            }
        };
        return view(model, {});
    };
    const auto mobile_result = xix::run(std::move(mobile), { .frame_interval = std::chrono::milliseconds{ 0 } });
    if (foreground_thread.joinable())
    {
        foreground_thread.join();
    }
    check(foreground_pushed && mobile_result.has_value() && mobile_renders == 1 && resumed_elapsed >= 0
              && resumed_elapsed < 0.1,
          "backgrounding stops rendering and resume excludes paused time from ticks");

    auto missing = make_program();
    missing.update = {};
    const auto missing_result = xix::run(std::move(missing));
    check(!missing_result && missing_result.error().operation == "run", "missing callbacks produce an explicit error");

    const auto invalid_window = xix::run(make_program(), { .extent = { 0, 600 } });
    check(
        !invalid_window && invalid_window.error().operation == "create window",
        "invalid dimensions produce an explicit error");
    const auto invalid_interval = xix::run(make_program(), { .frame_interval = std::chrono::milliseconds{ -1 } });
    check(!invalid_interval, "negative frame interval is rejected");

    int renders = 0;
    auto app = make_program();
    app.view = [&](const int& model, const std::monostate&)
    {
        ++renders;
        return view(model, {});
    };
    const auto result = xix::run(std::move(app), { .frame_interval = std::chrono::milliseconds{ 0 } });
    if (!result)
    {
        std::cerr << result.error().operation << ": " << result.error().message << '\n';
    }
    check(result.has_value() && renders == 2, "loop updates, renders, and stops before quit frame");
    check(SDL_WasInit(SDL_INIT_VIDEO) == 0, "runtime releases its SDL video reference");

    bool saw_key = false;
    bool saw_quit = false;
    int event_renders = 0;
    auto events = make_program();
    events.to_message = [&](const xix::event_t& input) -> std::optional<message_t>
    {
        if (const auto* key = std::get_if<xix::key_changed_t>(&input))
        {
            saw_key = key->keycode == 'x' && key->pressed && !key->repeat;
            return message_t::advance;
        }
        if (std::holds_alternative<xix::quit_requested_t>(input))
        {
            saw_quit = true;
        }
        return std::nullopt;
    };
    events.view = [&](model_t model, const std::monostate&)
    {
        ++event_renders;
        SDL_Event key{};
        key.type = SDL_EVENT_KEY_DOWN;
        key.key.key = 'x';
        key.key.down = true;
        check(SDL_PushEvent(&key), "key event is queued");
        SDL_Event quit{};
        quit.type = SDL_EVENT_QUIT;
        check(SDL_PushEvent(&quit), "quit event is queued");
        return view(model, {});
    };
    const auto event_result = xix::run(std::move(events), { .frame_interval = std::chrono::milliseconds{ 0 } });
    check(
        event_result.has_value() && saw_key && saw_quit && event_renders == 1,
        "SDL input is normalized and unmapped quit still terminates");

    auto invalid_scene = make_program();
    invalid_scene.view = [](model_t, const std::monostate&)
    {
        return xix::scene_t{
            { xix::clear({}), xix::fill_rectangle({ { 0, 0 }, { std::numeric_limits<float>::quiet_NaN(), 1 } }, {}) }
        };
    };
    const auto invalid_render = xix::run(std::move(invalid_scene));
    check(
        !invalid_render && invalid_render.error().operation == "fill rectangle",
        "nonfinite geometry produces an explicit render error");
    check(SDL_WasInit(SDL_INIT_VIDEO) == 0, "error paths release SDL resources");

    auto throwing = make_program();
    throwing.view = [](model_t, const std::monostate&)
    {
        return xix::scene_t{ { [](xix::drawing_context_t&) -> xix::result_t<>
                                  { throw std::runtime_error("drawing exception"); } } };
    };
    bool caught = false;
    try
    {
        std::ignore = xix::run(std::move(throwing));
    }
    catch (const std::runtime_error& error)
    {
        caught = std::string{ error.what() } == "drawing exception";
    }
    check(caught && SDL_WasInit(SDL_INIT_VIDEO) == 0, "drawing exceptions propagate while SDL resources are released");

    check(SDL_InitSubSystem(SDL_INIT_VIDEO), "external SDL initialization succeeds");
    const auto second_run = xix::run(make_program(), { .frame_interval = std::chrono::milliseconds{ 0 } });
    check(second_run.has_value(), "runtime can be created again");
    check(SDL_WasInit(SDL_INIT_VIDEO) != 0, "runtime preserves an external SDL video reference");
    SDL_QuitSubSystem(SDL_INIT_VIDEO);

    return failures == 0 ? 0 : 1;
}
