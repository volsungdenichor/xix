#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>

#include <xix/xix.hpp>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <type_traits>
#include <utility>

#include "xix/types.hpp"

static_assert(xix::keycodes::backspace == SDLK_BACKSPACE && xix::keycodes::tab == SDLK_TAB
              && xix::keycodes::escape == SDLK_ESCAPE && xix::keycodes::del == SDLK_DELETE);
static_assert(xix::keycodes::enter == SDLK_RETURN && xix::keycodes::space == SDLK_SPACE && xix::keycodes::keypad_enter == SDLK_KP_ENTER
              && xix::keycodes::home == SDLK_HOME && xix::keycodes::end == SDLK_END
              && xix::keycodes::page_up == SDLK_PAGEUP && xix::keycodes::page_down == SDLK_PAGEDOWN
              && xix::keycodes::up == SDLK_UP && xix::keycodes::down == SDLK_DOWN && xix::keycodes::left == SDLK_LEFT
              && xix::keycodes::right == SDLK_RIGHT);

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

    auto initial = backend->poll_event();
    const auto* initial_size
        = initial && *initial ? std::get_if<xix::window_resized_t>(&**initial) : nullptr;
    check(initial_size && initial_size->extent.width == 100 && initial_size->extent.height == 80,
          "the first polled event reports the initial window size");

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

void test_filled_polygons()
{
    auto backend = xix::detail::runtime_t::create({ .extent = { 32, 32 } });
    check(backend.has_value(), "polygon test runtime is created");
    if (!backend)
    {
        return;
    }

    std::vector<xix::point_t<float>> points{
        { 2, 2 }, { 14, 2 }, { 14, 2 }, { 14, 6 }, { 6, 6 }, { 6, 14 }, { 2, 14 }
    };
    auto model = xix::triangulate_polygon(points);
    check(model.has_value(), "polygon model is created before rendering");
    if (!model)
    {
        return;
    }
    auto polygon = xix::fill_polygon(*model, { 255, 0, 0, 128 });
    points.clear();
    bool inspected = false;
    xix::scene_t frame{
        xix::clear({ 0, 0, 0 }),
        polygon,
        [](xix::drawing_context_t& context)
        {
            return context.fill_polygon(
                { { 18, 14 }, { 22, 14 }, { 22, 6 }, { 30, 6 }, { 30, 2 }, { 24, 2 }, { 18, 2 }, { 18, 14 } },
                { 0, 255, 0 });
        },
        xix::fill_polygon({ { -4, 18 }, { 10, 18 }, { 0, 30 } }, { 0, 0, 255 }),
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
            const auto matches = [&](int x, int y, xix::color_t expected)
            {
                const auto actual = read_pixel(surface.get(), { x, y });
                return actual && compare(*actual, expected);
            };
            check(matches(4, 10, { 128, 0, 0 }) && matches(10, 4, { 128, 0, 0 }),
                  "concave polygon fills both arms with alpha and captures points by value");
            check(matches(10, 10, { 0, 0, 0 }), "concave polygon leaves its notch unfilled");
            check(matches(20, 10, { 0, 255, 0 }) && matches(28, 4, { 0, 255, 0 })
                      && matches(26, 10, { 0, 0, 0 }),
                  "opposite winding, a closing point, and collinear vertices are supported");
            check(matches(0, 20, { 0, 0, 255 }) && matches(10, 28, { 0, 0, 0 }),
                  "triangles are filled and clipped to the window");
            inspected = true;
            return {};
        }
    };
    const auto rendered = backend->render(frame);
    if (!rendered)
    {
        std::cerr << rendered.error() << '\n';
    }
    check(rendered.has_value() && inspected, "filled polygons render through factories and custom operations");
    inspected = false;
    check(backend->render(frame).has_value() && inspected, "a triangulated polygon can be rendered in multiple frames");

    auto moved_model = std::move(*model);
    const auto moved_from = backend->render({ xix::fill_polygon(*model, {}) });
    check(!moved_from && moved_from.error().operation == "fill polygon", "moved-from polygon models are rejected");
    check(backend->render({ xix::fill_polygon(moved_model, {}) }).has_value(), "moved polygon models remain usable");
    check(backend->render({ [&](xix::drawing_context_t& context) { return context.fill_polygon(moved_model, {}); } })
              .has_value(),
          "custom drawing operations render triangulated models");

    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float infinity = std::numeric_limits<float>::infinity();
    const std::vector<std::vector<xix::point_t<float>>> invalid{
        {}, { { 0, 0 }, { 1, 1 } }, { { 0, 0 }, { nan, 1 }, { 1, 0 } },
        { { 0, 0 }, { 1, infinity }, { 1, 0 } }, { { 0, 0 }, { 1, 1 }, { 2, 2 } },
        { { 0, 0 }, { 4, 4 }, { 0, 4 }, { 4, 0 } },
        { { 0, 0 }, { 5, 5 }, { 0, 4 }, { 4, 0 } },
        { { 0, 0 }, { 4, 0 }, { 4, 4 }, { 0, 0 }, { 0, 4 } },
        { { 0, 0 }, { 4, 0 }, { 2, 0 }, { 2, 4 }, { 0, 4 } }
    };
    for (const auto& outline : invalid)
    {
        const auto result = backend->render({ xix::fill_polygon(outline, {}) });
        check(!result && result.error().operation == "fill polygon", "invalid polygon geometry is rejected");
    }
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
                auto button = xix::button_t::create({ .bounds = { { 30, 0 }, { 10, 10 } } });
                if (button)
                {
                    button->set_focused(true);
                    const xix::button_skin_t skin = [](const xix::widget_state_t& state, const std::string&)
                    { return xix::paint::solid(state.focused ? xix::color_t{ 0, 255, 0 } : xix::color_t{ 255, 0, 0 }); };
                    auto frame = xix::paint::layers({ xix::paint::solid({ 0, 0, 255 }),
                                                      xix::paint::inset(4, xix::paint::image(*texture, xix::fit_t::contain)),
                                                      xix::paint::outline({ 255, 255, 255 }, 2) })({ { 0, 0 }, { 20, 20 } });
                    frame.insert(frame.begin(), xix::clear({}));
                    auto button_scene = button->view(skin);
                    frame.insert(frame.end(), button_scene.begin(), button_scene.end());
                    auto table = xix::table_t::create(
                        { .bounds = { { 50, 20 }, { 40, 30 } },
                          .columns = { { "A", 100 } },
                          .metrics = { .header_height = 10, .row_height = 8, .scrollbar_width = 4 } },
                        std::vector<xix::table_row_t>(5, xix::table_row_t{ "x" }));
                    check(table && table->set_selected_row(4).has_value() && table->scroll_offset() == 20,
                          "skinned table scrolls so its top row is cut by the header");
                    if (table)
                    {
                        const auto solid = [](xix::color_t color)
                        { return [color](const auto&) { return xix::paint::solid(color); }; };
                        const xix::table_skin_t table_skin{
                            .background = solid({ 0, 0, 128 }),
                            .header = solid({ 255, 255, 255 }),
                            .row = [](const xix::table_row_state_t& row)
                            {
                                return xix::paint::solid(row.selected              ? xix::color_t{ 0, 255, 0 }
                                                         : row.display_row % 2 == 0 ? xix::color_t{ 255, 0, 0 }
                                                                                    : xix::color_t{ 0, 0, 255 });
                            },
                            .scrollbar_track = solid({ 100, 100, 100 }),
                            .scrollbar_thumb = solid({ 255, 255, 0 }),
                        };
                        auto table_scene = table->view(table_skin);
                        frame.insert(frame.end(), table_scene.begin(), table_scene.end());
                    }
                    frame.push_back(xix::draw_clipped(
                        { { 100, 0 }, { 10, 10 } },
                        { xix::draw_clipped({ { 0, 0 }, { 105, 5 } },
                                            { xix::fill_rectangle({ { 0, 0 }, { 200, 200 } }, { 255, 0, 255 }) }) }));
                    bool inspected = false;
                    frame.push_back([&](xix::drawing_context_t&) -> xix::result_t<>
                    {
                        int count{};
                        auto windows = SDL_GetWindows(&count);
                        auto renderer = windows && count == 1 ? SDL_GetRenderer(windows[0]) : nullptr;
                        SDL_free(windows);
                        std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> pixels{
                            renderer ? SDL_RenderReadPixels(renderer, nullptr) : nullptr, SDL_DestroySurface
                        };
                        if (!pixels)
                        {
                            return xix::error({ "inspect paints", SDL_GetError() });
                        }
                        const auto is = [&](int x, int y, xix::color_t color)
                        {
                            const auto pixel = read_pixel(pixels.get(), { x, y });
                            return pixel && compare(*pixel, color);
                        };
                        check(is(5, 8, { 0, 255, 0 }) && is(14, 8, { 255, 0, 0 }) && is(8, 5, { 0, 0, 255 }),
                              "contained image is letterboxed inside the inset over the background layer");
                        check(is(1, 10, { 255, 255, 255 }) && is(2, 10, { 0, 0, 255 }), "outline width is respected");
                        check(is(35, 5, { 0, 255, 0 }), "custom button skins are styled from the widget state");
                        check(is(60, 27, { 255, 255, 255 }) && is(60, 32, { 255, 0, 0 }),
                              "partially scrolled rows are clipped to the table body");
                        check(is(60, 38, { 0, 0, 255 }) && is(60, 46, { 0, 255, 0 }),
                              "table row paints are chosen from the row state");
                        check(is(88, 32, { 100, 100, 100 }) && is(88, 45, { 255, 255, 0 }),
                              "scrollbar parts are painted after the body clip is restored");
                        check(is(102, 2, { 255, 0, 255 }) && !is(102, 7, { 255, 0, 255 }) && !is(107, 2, { 255, 0, 255 })
                                  && !is(98, 2, { 255, 0, 255 }),
                              "nested clips intersect");
                        inspected = true;
                        return {};
                    });
                    check(backend->render(frame).has_value() && inspected, "composed paints render");
                    const auto empty_skin = backend->render(button->view(xix::button_skin_t{}));
                    check(!empty_skin && empty_skin.error().operation == "draw button", "empty button skins are reported");
                }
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

void test_table_logic()
{
    xix::table_options_t options{ .bounds = { { 4, 4 }, { 100, 80 } },
                                  .columns = { { "Name", 45 }, { "Value", 45 } },
                                  .metrics = { .header_height = 20, .row_height = 20, .scrollbar_width = 10 } };
    auto table = xix::table_t::create(
        options, { { "z", "0" }, { "b", "1" }, { "a", "2" }, { "c", "3" }, { "e", "4" }, { "d", "5" } });
    check(table.has_value(), "table is created without a renderer");
    if (!table)
    {
        return;
    }
    const auto click = [&](float x, float y)
    { return table->handle_event(xix::pointer_button_changed_t{ 1, true, 1, { x, y } }); };
    check(click(8, 25).value_or(false) && table->selected_row() == 0, "row clicks select the original row index");
    check(click(8, 8).value_or(false) && table->sort_column() == 0 && table->sort_ascending(),
          "header click sorts ascending");
    check(table->selected_row() == 0, "sorting preserves the selected source row");
    check(click(8, 25).value_or(false) && table->selected_row() == 2, "selection maps sorted rows to source indices");
    check(click(8, 8).value_or(false) && !table->sort_ascending(), "clicking the same header reverses sorting");
    check(click(8, 25).value_or(false) && table->selected_row() == 0, "descending order changes the displayed row");

    check(!table->handle_event(xix::pointer_scrolled_t{ { 0, -1 }, { 200, 200 } }).value_or(true)
              && table->scroll_offset() == 0,
          "wheel events outside the table are not consumed");
    check(table->handle_event(xix::pointer_scrolled_t{ { 0, -1 }, { 8, 30 } }).value_or(false)
              && table->scroll_offset() == 60,
          "wheel scrolling clamps to the last row");
    check(click(8, 25).value_or(false) && table->selected_row() == 3, "selection accounts for the scroll offset");
    check(table->set_bounds({ { 4, 4 }, { 100, 100 } }).has_value() && table->scroll_offset() == 40,
          "resizing clamps the scroll offset to the new viewport");
    check(!table->set_bounds({ { 4, 4 }, { 10, 80 } }) && table->scroll_offset() == 40,
          "invalid bounds leave table state unchanged");
    check(table->set_bounds(options.bounds).has_value(), "table bounds can be restored");
    std::ignore = table->handle_event(xix::pointer_scrolled_t{ { 0, -1 }, { 8, 30 } });
    check(click(99, 80).value_or(false), "scrollbar thumb can be pressed");
    check(table->handle_event(xix::pointer_moved_t{ { 99, 24 } }).value_or(false) && table->scroll_offset() == 0,
          "dragging the scrollbar reaches the top");
    check(table->handle_event(xix::pointer_button_changed_t{ 1, false, 1, { 200, 200 } }).value_or(false),
          "scrollbar drag ends on release outside the table");
    check(!table->handle_event(xix::pointer_moved_t{ { 99, 80 } }).value_or(true),
          "pointer motion is not consumed after release");
    check(!table->handle_event(xix::pointer_scrolled_t{
              { 0, std::numeric_limits<float>::quiet_NaN() }, { 8, 30 } }),
          "nonfinite scroll input returns an error");

    check(!table->set_rows({ { "incomplete" } }) && table->selected_row() == 3,
          "invalid replacement rows leave the table unchanged");
    check(table->set_rows({ { "b", "1" }, { "a", "2" } }).has_value() && !table->selected_row()
              && table->scroll_offset() == 0,
          "replacing rows resets selection and scrolling");

    check(!table->handle_event(xix::window_resized_t{ { 300, 200 } }).value_or(true)
              && table->bounds().extent.width == 100,
          "tables without a layout ignore window resizing");
    options.layout = xix::fill_window(5, 6, 7, 8);
    auto resizable = xix::table_t::create(options, { { "a", "1" }, { "b", "2" }, { "c", "3" }, { "d", "4" } });
    check(resizable.has_value(), "table with a layout is created");
    if (resizable)
    {
        std::ignore = resizable->handle_event(xix::pointer_scrolled_t{ { 0, -1 }, { 8, 30 } });
        const auto scrolled = resizable->scroll_offset();
        const auto bounds = resizable->bounds();
        check(scrolled == 20 && !resizable->handle_event(xix::window_resized_t{ { 300, 200 } }).value_or(true)
                  && bounds.location.x == 4 && resizable->bounds().location.x == 5
                  && resizable->bounds().location.y == 6 && resizable->bounds().extent.width == 288
                  && resizable->bounds().extent.height == 186 && resizable->scroll_offset() == 0,
              "window resizing applies the layout without consuming the event and clamps scrolling");
        check(resizable->handle_event(xix::window_resized_t{ { 1, 1 } }).has_value()
                  && resizable->bounds().extent.width == 11 && resizable->bounds().extent.height == 21,
              "tiny windows clamp the table to its minimum usable size");
    }
    check(click(8, 25).value_or(false) && table->selected_row() == 0,
          "replacement rows retain the descending sort");
    check(table->set_rows({}).has_value() && click(8, 25).value_or(false) && !table->selected_row(),
          "empty tables accept row clicks without selecting");
    auto keyed = xix::table_t::create(
        options, { { "a", "" }, { "b", "" }, { "c", "" }, { "d", "" }, { "e", "" }, { "f", "" } });
    check(keyed.has_value(), "keyboard table is created");
    if (keyed)
    {
        const auto key = [&](std::uint32_t keycode, bool pressed = true)
        { return keyed->handle_event(xix::key_changed_t{ keycode, pressed, false }).value_or(false); };
        const auto press = [&](float y, std::uint8_t clicks = 1)
        { return keyed->handle_event(xix::pointer_button_changed_t{ 1, true, clicks, { 8, y } }).value_or(false); };
        check(!key(xix::keycodes::down) && !keyed->selected_row(), "unfocused tables ignore keys");
        check(press(25) && keyed->focused() && keyed->selected_row() == 0, "clicking a row focuses the table");
        check(key(xix::keycodes::down) && keyed->selected_row() == 1, "Down selects the next row");
        check(key(xix::keycodes::end) && keyed->selected_row() == 5 && keyed->scroll_offset() == 60,
              "End selects the last row and scrolls it into view");
        check(key(xix::keycodes::home) && keyed->selected_row() == 0 && keyed->scroll_offset() == 0,
              "Home selects the first row and scrolls it into view");
        check(key(xix::keycodes::page_down) && keyed->selected_row() == 3 && keyed->scroll_offset() == 20,
              "PageDown moves by the visible row count and keeps the row visible");
        check(key(xix::keycodes::page_up) && keyed->selected_row() == 0 && keyed->scroll_offset() == 0,
              "PageUp moves back by a page");
        check(key(xix::keycodes::up) && keyed->selected_row() == 0, "Up stops at the first row");
        check(!key(xix::keycodes::down, false) && !key('a'), "releases and unrelated keys are not consumed");
        check(key(xix::keycodes::enter) && keyed->activated_row() == 0, "Enter activates the selected row");
        check(key(xix::keycodes::down) && !keyed->activated_row(), "activation lasts for a single event");
        check(press(65, 2) && keyed->selected_row() == 2 && keyed->activated_row() == 2,
              "double clicking a row activates it");
        check(!keyed->handle_event(xix::pointer_button_changed_t{ 1, true, 1, { 200, 200 } }).value_or(true)
                  && !keyed->focused() && !key(xix::keycodes::down) && keyed->selected_row() == 2,
              "clicking outside removes keyboard focus");
        keyed->set_focused(true);
        check(key(xix::keycodes::keypad_enter) && keyed->activated_row() == 2, "focus can be set by the application");
        check(keyed->set_rows({}).has_value() && !key(xix::keycodes::down) && !key(xix::keycodes::enter),
              "empty tables do not consume navigation keys");
    }
    check(!xix::table_t::create(options, { { "missing cell" } }), "row lengths must match the column count");
    options.metrics.row_height = 0;
    check(!xix::table_t::create(options, {}), "invalid table geometry is rejected");
}

void test_button_logic()
{
    using xix::key_changed_t;
    using xix::pointer_button_changed_t;
    namespace keys = xix::keycodes;
    check(!xix::button_t::create({ .bounds = { { 0, 0 }, { -1, 10 } } }), "negative button extent is rejected");
    auto button = xix::button_t::create({ .bounds = { { 10, 10 }, { 40, 20 } }, .label = "OK" });
    check(button.has_value(), "button is created without a renderer");
    if (!button)
    {
        return;
    }
    const auto handle = [&](const xix::event_t& event) { return button->handle_event(event).value_or(false); };
    const auto press = [&](float x, float y, bool pressed)
    { return handle(pointer_button_changed_t{ 1, pressed, 1, { x, y } }); };
    const auto key = [&](std::uint32_t code, bool pressed, bool repeat = false)
    { return handle(key_changed_t{ code, pressed, repeat }); };

    check(!key(keys::enter, true) && !button->clicked(), "unfocused buttons ignore keys");
    check(press(20, 20, true) && button->focused() && button->pressed() && !button->clicked(),
          "pressing inside focuses and arms the button");
    check(press(20, 20, false) && button->clicked() && !button->pressed(), "releasing inside clicks");
    check(!handle(xix::pointer_moved_t{ { 0, 0 } }) && !button->clicked(), "clicked lasts for a single event");

    check(press(20, 20, true), "second press is consumed");
    check(handle(xix::pointer_moved_t{ { 100, 100 } }) && !button->hovered() && !button->pressed(),
          "dragging away is captured and shows the button as released");
    check(press(100, 100, false) && !button->clicked(), "releasing outside cancels the click");

    check(key(keys::space, true) && button->pressed() && !button->clicked(), "space arms a focused button");
    check(key(keys::space, true, true) && !button->clicked(), "space repeats are consumed without clicking");
    check(key(keys::space, false) && button->clicked(), "releasing space clicks");
    check(!key(keys::space, false) && !button->clicked(), "a stray space release does nothing");
    check(key(keys::enter, true) && button->clicked(), "enter clicks on press");
    check(key(keys::keypad_enter, true, true) && !button->clicked(), "enter repeats do not click");
    check(!key(keys::left, true), "unrelated keys are not consumed");

    check(key(keys::space, true) && !handle(xix::window_focus_changed_t{ false }) && !button->pressed(),
          "losing window focus cancels a press");
    check(!key(keys::space, false) && !button->clicked(), "a cancelled space press does not click");

    check(!press(100, 100, true) && !button->focused(), "pressing outside removes focus");
    check(!key(keys::enter, true) && !button->clicked(), "keys are ignored after focus is lost");
    button->set_focused(true);
    check(key(keys::space, true), "set_focused enables keyboard handling");
    button->set_focused(false);
    check(!button->pressed() && !key(keys::space, false) && !button->clicked(), "unfocusing cancels a key press");

    auto laid_out = xix::button_t::create(
        { .layout = [](xix::extent_t<float> window) -> xix::result_t<xix::rectangle_t<float>>
        { return xix::rectangle_t<float>{ { window.width - 50, window.height - 30 }, { 40, 20 } }; } });
    check(laid_out.has_value(), "button with layout is created");
    if (laid_out)
    {
        const auto resized = laid_out->handle_event(xix::window_resized_t{ { 200, 100 } });
        check(resized.has_value() && !*resized && laid_out->bounds().location.x == 150
                  && laid_out->bounds().location.y == 70,
              "button layout is applied on resize without consuming the event");
    }
}

void test_list_box_and_modal()
{
    check(
        !xix::list_box_t::create({ .bounds = { { 0, 0 }, { 100, 60 } }, .items = { "a" }, .selected = 1 }),
        "list box rejects an out-of-range initial selection");
    auto list = xix::list_box_t::create(
        { .bounds = { { 0, 0 }, { 100, 60 } }, .items = { "red", "green", "blue", "cyan" }, .metrics = { .row_height = 20 } });
    check(list.has_value(), "list box is created without a renderer");
    if (list)
    {
        const auto handle = [&](const xix::event_t& event) { return list->handle_event(event).value_or(false); };
        check(
            handle(xix::pointer_button_changed_t{ 1, true, 1, { 5, 25 } }) && list->selected() == 1
                && list->selection_changed() && list->focused() && *list->selected_item() == "green",
            "clicking the first rows selects items without a header");
        check(
            handle(xix::key_changed_t{ xix::keycodes::down, true }) && list->selected() == 2 && list->selection_changed(),
            "keyboard navigation changes the selection");
        check(
            handle(xix::key_changed_t{ xix::keycodes::enter, true }) && list->chosen() == 2 && !list->selection_changed(),
            "enter chooses the selected item");
        check(!handle(xix::tick_t{}) && !list->chosen(), "chosen lasts for a single event");
        check(
            list->set_selected(3).has_value() && list->selected() == 3 && list->bounds().extent.height == 60,
            "set_selected selects programmatically");
        check(!list->set_selected(4), "set_selected rejects out-of-range indices");
        check(
            list->set_items({ "x" }).has_value() && !list->selected() && list->items().size() == 1,
            "set_items replaces items and clears the selection");
    }

    check(!xix::modal_t::create({ .extent = { -1, 10 } }), "modal rejects negative extents");
    auto modal = xix::modal_t::create(
        { .title = "Dialog", .extent = { 200, 100 }, .style = { .title_height = 20, .padding = 10 } });
    check(modal.has_value(), "modal is created");
    if (!modal)
    {
        return;
    }
    const auto handle = [&](const xix::event_t& event) { return modal->handle_event(event).value_or(true); };
    check(!handle(xix::window_resized_t{ { 400, 300 } }), "modal never blocks resizes");
    const auto frame = modal->bounds();
    const auto content = modal->content_bounds();
    check(
        frame.location.x == 100 && frame.location.y == 100 && frame.extent.width == 200,
        "modal frame is centred in the window");
    check(
        content.location.x == 110 && content.location.y == 130 && content.extent.width == 180 && content.extent.height == 60,
        "modal content excludes the title bar and padding");
    check(
        !handle(xix::key_changed_t{ xix::keycodes::space, true })
            && modal->view(xix::font_t::create(*xix::font_source_t::load(XIX_TEST_FONT), 12).value()).empty(),
        "a closed modal passes input through and draws nothing");
    modal->open();
    check(
        handle(xix::key_changed_t{ xix::keycodes::space, true }) && handle(xix::pointer_moved_t{ { 0, 0 } })
            && handle(xix::text_input_t{ "a" }) && !handle(xix::tick_t{}) && !handle(xix::window_focus_changed_t{ false }),
        "an open modal blocks input but not ticks or focus changes");
    auto layout = modal->content_layout(
        xix::layout::row({ xix::layout::flex(xix::layout::leaf("a")), xix::layout::flex(xix::layout::leaf("b")) }), "b");
    const auto placed = layout({ 400, 300 });
    check(
        placed && placed->location.x == 200 && placed->location.y == 130 && placed->extent.width == 90,
        "content_layout resolves a tree inside the content area");
    modal->close();
    check(!modal->is_open() && !handle(xix::key_changed_t{ xix::keycodes::space, true }), "a closed modal stops blocking");
}

void test_text_field()
{
    auto source = xix::font_source_t::load(XIX_TEST_FONT);
    auto font = source ? xix::font_t::create(*source, 16) : std::unexpected(source.error());
    check(font.has_value(), "fonts can be created without a window");
    if (!font)
    {
        return;
    }
    check(!xix::text_field_t::create(*font, { .text = "\xC0\x80" }), "text field rejects invalid UTF-8");
    check(!xix::text_field_t::create(*font, { .text = "abc", .max_length = 2 }), "text field rejects text over max length");
    auto field = xix::text_field_t::create(*font, { .bounds = { { 0, 0 }, { 60, 30 } }, .max_length = 12 });
    check(field.has_value(), "text field is created");
    if (!field)
    {
        return;
    }
    const auto handle = [&](const xix::event_t& event) { return field->handle_event(event).value_or(false); };
    const auto key
        = [&](std::uint32_t code, bool repeat = false) { return handle(xix::key_changed_t{ code, true, repeat }); };
    check(
        !handle(xix::text_input_t{ "x" }) && field->text().empty() && !field->wants_text_input(),
        "unfocused text fields ignore text input");
    check(
        handle(xix::pointer_button_changed_t{ 1, true, 1, { 10, 10 } }) && field->focused() && field->wants_text_input(),
        "clicking focuses the text field");
    check(
        handle(xix::text_input_t{ "a\u00e9\n" }) && field->text() == "a\u00e9" && field->changed() && field->caret() == 3,
        "text input inserts UTF-8 and drops control characters");
    check(key(xix::keycodes::left) && field->caret() == 1 && !field->changed(), "left moves over a whole code point");
    check(key(xix::keycodes::del) && field->text() == "a" && field->changed(), "delete removes the next code point");
    check(
        key(xix::keycodes::home) && field->caret() == 0 && handle(xix::text_input_t{ "b" }) && field->text() == "ba",
        "typing inserts at the caret");
    check(
        key(xix::keycodes::end) && key(xix::keycodes::backspace) && field->text() == "b",
        "backspace removes before the caret");
    check(
        key('q') && !key(xix::keycodes::escape) && !key(xix::keycodes::tab) && !key(xix::keycodes::up),
        "character keys are consumed, navigation keys outside the field are not");
    check(key(xix::keycodes::enter) && field->submitted(), "enter submits");
    check(key(xix::keycodes::enter, true) && !field->submitted(), "enter repeats do not submit");
    check(
        handle(xix::text_input_t{ "0123456789abcdef" }) && field->text() == "b0123456789a",
        "input is truncated to the maximum length");
    const auto inner_right = 60.F - 6;
    check(field->caret() == field->text().size(), "caret stays at the end after inserting");
    const auto end_width = font->measure(field->text())->width;
    check(end_width > inner_right, "test text is wider than the field");
    check(
        handle(xix::pointer_button_changed_t{ 1, true, 1, { 59, 10 } }) && field->caret() == field->text().size(),
        "clicking the right edge of scrolled text keeps the caret at the end");
    check(
        handle(xix::pointer_button_changed_t{ 1, true, 1, { 6, 10 } }) && field->caret() > 0
            && field->caret() < field->text().size(),
        "clicking the left edge of scrolled text places the caret in the middle");
    check(
        key(xix::keycodes::home) && handle(xix::pointer_button_changed_t{ 1, true, 1, { 6, 10 } }) && field->caret() == 0,
        "home scrolls back so clicks map to the start");
    check(
        !handle(xix::pointer_button_changed_t{ 1, true, 1, { 100, 10 } }) && !field->focused() && !key(xix::keycodes::left),
        "clicking outside removes focus and keys are ignored");
    check(
        field->set_text("hello").has_value() && field->caret() == 5 && !field->changed(),
        "set_text replaces the text without reporting an edit");
    check(!field->set_text("0123456789abc"), "set_text enforces the maximum length");

    field->set_focused(true);
    const auto caret_drawn = [&] { return field->view().size() == 4; };
    check(caret_drawn(), "focused field draws a caret");
    std::ignore = handle(xix::tick_t{ std::chrono::milliseconds{ 600 } });
    check(!caret_drawn(), "caret blinks off after the blink interval");
    check(key(xix::keycodes::left) && caret_drawn(), "editing restarts the blink");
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

        xix::table_options_t table_options{ .bounds = { { 0, 0 }, { 80, 50 } },
                                            .columns = { { "", 35 }, { "", 33 } },
                                            .metrics = { .header_height = 16,
                                                         .row_height = 14,
                                                         .scrollbar_width = 12,
                                                         .wheel_rows = 0.5F } };
        const xix::table_theme_t table_theme{ .padding = 0,
                                              .background = { 10, 20, 30 },
                                              .header_background = { 40, 50, 60 } };
        auto table = xix::table_t::create(table_options, { { "WWWWWWWW", "" }, { "", "" }, { "", "" }, { "", "" } });
        check(table.has_value(), "rendering table is created");
        if (table)
        {
            std::ignore = table->handle_event(xix::pointer_scrolled_t{ { 0, -1 }, { 5, 20 } });
            auto frame = table->view(xix::default_table_skin(*retained_font, table_theme));
            frame.insert(frame.begin(), xix::clear({ 80, 0, 80 }));
            frame.push_back(xix::draw_point({ 90, 40 }, { 255, 0, 0 }));
            bool inspected_table = false;
            frame.push_back([&](xix::drawing_context_t&) -> xix::result_t<>
            {
                int count{};
                auto windows = SDL_GetWindows(&count);
                auto renderer = windows && count == 1 ? SDL_GetRenderer(windows[0]) : nullptr;
                SDL_free(windows);
                if (!renderer)
                {
                    return xix::error({ "inspect table", SDL_GetError() });
                }
                std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> pixels{
                    SDL_RenderReadPixels(renderer, nullptr), SDL_DestroySurface
                };
                if (!pixels)
                {
                    return xix::error({ "SDL_RenderReadPixels", SDL_GetError() });
                }
                bool header_clean = true;
                bool next_cell_clean = true;
                bool has_text = false;
                for (int y = 0; y < 16; ++y)
                {
                    for (int x = 0; x < 68; ++x)
                    {
                        const auto pixel = read_pixel(pixels.get(), { x, y });
                        header_clean = header_clean && pixel && compare(*pixel, { 40, 50, 60 });
                    }
                }
                for (int y = 16; y < 30; ++y)
                {
                    for (int x = 0; x < 35; ++x)
                    {
                        const auto pixel = read_pixel(pixels.get(), { x, y });
                        has_text = has_text || (pixel && pixel->red > 100);
                    }
                    for (int x = 35; x < 68; ++x)
                    {
                        const auto pixel = read_pixel(pixels.get(), { x, y });
                        next_cell_clean = next_cell_clean && pixel && compare(*pixel, { 10, 20, 30 });
                    }
                }
                const auto outside = read_pixel(pixels.get(), { 85, 40 });
                const auto point = read_pixel(pixels.get(), { 90, 40 });
                check(header_clean && next_cell_clean && has_text,
                      "partially scrolled text renders and is clipped to its row and column");
                check(outside && compare(*outside, { 80, 0, 80 }) && point && compare(*point, { 255, 0, 0 }),
                      "table stays within its bounds and restores clipping for later operations");
                inspected_table = true;
                return {};
            });
            const auto rendered_table = backend->render(frame);
            check(rendered_table.has_value() && inspected_table, "table view renders with a loaded font");
        }
        check(!loaded->measure("text"), "measuring with a moved-from font is rejected");
        const auto measured = retained_font->measure("text");
        const auto empty_measure = retained_font->measure("");
        check(measured && measured->width > 0 && measured->height > 0 && empty_measure
                  && empty_measure->width == 0 && empty_measure->height == measured->height,
              "font measures text extents");
        auto button = xix::button_t::create({ .bounds = { { 0, 0 }, { 60, 30 } }, .label = "WW" });
        const xix::button_theme_t button_theme{ .background = { 10, 20, 30 },
                                                .text = { 255, 255, 255 },
                                                .focus_outline = { 0, 255, 0 } };
        if (button)
        {
            button->set_focused(true);
            auto frame = button->view(xix::default_button_skin(*retained_font, button_theme));
            bool inspected_button = false;
            frame.push_back([&](xix::drawing_context_t&) -> xix::result_t<>
            {
                int count{};
                auto windows = SDL_GetWindows(&count);
                auto renderer = windows && count == 1 ? SDL_GetRenderer(windows[0]) : nullptr;
                SDL_free(windows);
                if (!renderer)
                {
                    return xix::error({ "inspect button", SDL_GetError() });
                }
                std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> pixels{
                    SDL_RenderReadPixels(renderer, nullptr), SDL_DestroySurface
                };
                if (!pixels)
                {
                    return xix::error({ "SDL_RenderReadPixels", SDL_GetError() });
                }
                float sum_x = 0;
                int text_pixels = 0;
                for (int y = 1; y < 29; ++y)
                {
                    for (int x = 1; x < 59; ++x)
                    {
                        const auto pixel = read_pixel(pixels.get(), { x, y });
                        if (pixel && pixel->red > 128)
                        {
                            sum_x += static_cast<float>(x);
                            ++text_pixels;
                        }
                    }
                }
                const auto outline = read_pixel(pixels.get(), { 0, 15 });
                const auto centre = text_pixels > 0 ? sum_x / static_cast<float>(text_pixels) : 0;
                check(text_pixels > 0 && std::abs(centre - 30) < 4, "button label renders centred");
                check(outline && compare(*outline, { 0, 255, 0 }), "focused button draws its outline");
                inspected_button = true;
                return {};
            });
            check(backend->render(frame).has_value() && inspected_button, "button view renders with a loaded font");
        }
        else
        {
            check(false, "rendering button is created");
        }
        auto modal = xix::modal_t::create({ .title = "Title",
                                            .extent = { 60, 40 },
                                            .style = { .overlay = { 0, 0, 0, 255 }, .background = { 0, 0, 200 } } });
        auto field = xix::text_field_t::create(*retained_font, { .bounds = { { 40, 30 }, { 40, 20 } }, .text = "abc" });
        if (modal && field)
        {
            modal->open();
            std::ignore = modal->handle_event(xix::window_resized_t{ { 128, 64 } });
            xix::scene_t frame{ xix::clear({ 255, 255, 255 }) };
            for (auto part : { modal->view(*retained_font), field->view() })
            {
                frame.insert(frame.end(), part.begin(), part.end());
            }
            bool inspected_modal = false;
            frame.push_back(
                [&](xix::drawing_context_t&) -> xix::result_t<>
                {
                    int count{};
                    auto windows = SDL_GetWindows(&count);
                    auto renderer = windows && count == 1 ? SDL_GetRenderer(windows[0]) : nullptr;
                    SDL_free(windows);
                    std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> pixels{
                        renderer ? SDL_RenderReadPixels(renderer, nullptr) : nullptr, SDL_DestroySurface
                    };
                    if (!pixels)
                    {
                        return xix::error({ "inspect modal", SDL_GetError() });
                    }
                    const auto overlay = read_pixel(pixels.get(), { 2, 2 });
                    const auto panel = read_pixel(pixels.get(), { 36, 45 });
                    check(
                        overlay && compare(*overlay, { 0, 0, 0 }) && panel && compare(*panel, { 0, 0, 200 }),
                        "open modal dims the window and draws its panel");
                    inspected_modal = true;
                    return {};
                });
            check(backend->render(frame).has_value() && inspected_modal, "modal and text field render");
        }
        else
        {
            check(false, "rendering modal and text field are created");
        }
        bool clip_restored = false;
        const auto clip_test = backend->render({ [&](xix::drawing_context_t& context) -> xix::result_t<>
        {
            int count{};
            auto windows = SDL_GetWindows(&count);
            auto renderer = windows && count == 1 ? SDL_GetRenderer(windows[0]) : nullptr;
            SDL_free(windows);
            if (!renderer)
            {
                return xix::error({ "inspect clipping", SDL_GetError() });
            }
            const SDL_Rect original{ 20, 20, 5, 5 };
            if (!SDL_SetRenderClipRect(renderer, &original))
            {
                return xix::error({ "SDL_SetRenderClipRect", SDL_GetError() });
            }
            const auto clipped = context.draw_text_clipped(*loaded, "invalid font", { 0, 0 }, {}, { { 0, 0 }, { 5, 5 } });
            SDL_Rect current{};
            const bool read = SDL_GetRenderClipRect(renderer, &current);
            clip_restored = !clipped && read && SDL_RenderClipEnabled(renderer) && current.x == original.x
                            && current.y == original.y && current.w == original.w && current.h == original.h;
            if (!SDL_SetRenderClipRect(renderer, nullptr))
            {
                return xix::error({ "SDL_SetRenderClipRect", SDL_GetError() });
            }
            return {};
        } });
        check(clip_test.has_value() && clip_restored, "clipped text restores an existing clip after drawing fails");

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
    test_filled_polygons();
    test_table_logic();
    test_button_logic();
    test_list_box_and_modal();
    test_text_field();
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
