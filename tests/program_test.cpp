#include <SDL3/SDL.h>

#include <esdeel/esdeel.hpp>
#include <filesystem>
#include <iostream>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <type_traits>
#include <utility>

#include "esdeel/types.hpp"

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

esdeel::transition_t<model_t> update(model_t model, const message_t& input)
{
    return { model + 1, input == message_t::quit || model >= 2 };
}

esdeel::scene_t view(model_t model, const std::monostate&)
{
    return { { esdeel::clear({ 10, 20, 30 }),
               esdeel::fill_rectangle({ { static_cast<float>(model), 0 }, { 16, 16 } }, { 255, 0, 0, 128 }) } };
}

esdeel::program_t<model_t, message_t> make_program()
{
    return { model_t{ 0 },
             [](const esdeel::event_t& input) -> std::optional<message_t>
             {
                 if (std::holds_alternative<esdeel::tick_t>(input))
                 {
                     return message_t::advance;
                 }
                 return std::nullopt;
             },
             update,
             view,
             {} };
}

bool compare(const esdeel::color_t& lhs, const esdeel::color_t& rhs)
{
    const auto close = [](Uint8 actual, Uint8 value)
    { return actual >= static_cast<int>(value) - 1 && actual <= static_cast<int>(value) + 1; };
    return close(lhs.red, rhs.red) && close(lhs.green, rhs.green) && close(lhs.blue, rhs.blue);
}

std::optional<esdeel::color_t> read_pixel(SDL_Surface* surface, esdeel::point_t<int> location)
{
    Uint8 red{}, green{}, blue{}, alpha{};
    if (!SDL_ReadSurfacePixel(surface, location.x, location.y, &red, &green, &blue, &alpha))
    {
        std::cerr << "SDL_ReadSurfacePixel: " << SDL_GetError() << '\n';
        return std::nullopt;
    }
    return esdeel::color_t{ red, green, blue, alpha };
}

void test_drawing()
{
    static_assert(!std::is_copy_constructible_v<esdeel::drawing_context_t>);
    static_assert(!std::is_move_constructible_v<esdeel::drawing_context_t>);

    auto backend = esdeel::detail::runtime_t::create({ .extent = { 8, 8 } });
    check(backend.has_value(), "drawing test runtime is created");
    if (!backend)
    {
        std::cerr << backend.error().operation << ": " << backend.error().message << '\n';
        return;
    }

    esdeel::rectangle_t<float> rectangle{ { 1, 1 }, { 4, 4 } };
    auto rectangle_operation = esdeel::fill_rectangle(rectangle, { 255, 0, 0 });

    bool inspected = false;
    esdeel::scene_t frame{
        { esdeel::fill_rectangle({ { 0, 0 }, { 8, 8 } }, { 0, 255, 0 }),
          esdeel::clear({ 10, 20, 30 }),
          rectangle_operation,
          esdeel::fill_rectangle({ { 2, 2 }, { 1, 1 } }, { 0, 0, 255, 128 }),
          esdeel::draw_line({ 0, 0 }, { 7, 0 }, { 255, 255, 255 }),
          esdeel::outline_rectangle({ { 4, 4 }, { 3, 3 } }, { 0, 255, 0 }),
          esdeel::draw_point({ 6, 1 }, { 255, 255, 0 }),
          [&](esdeel::drawing_context_t&) -> std::expected<void, esdeel::error_t>
          {
              int count = 0;
              auto windows = SDL_GetWindows(&count);
              auto renderer = windows && count == 1 ? SDL_GetRenderer(windows[0]) : nullptr;
              SDL_free(windows);
              if (!renderer)
              {
                  return std::unexpected(esdeel::error_t{ "inspect rendering", SDL_GetError() });
              }
              std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> surface{ SDL_RenderReadPixels(renderer, nullptr),
                                                                                   SDL_DestroySurface };
              if (!surface)
              {
                  return std::unexpected(esdeel::error_t{ "SDL_RenderReadPixels", SDL_GetError() });
              }
              const auto pixel_matches = [&](int x, int y, esdeel::color_t expected)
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
        { { [&](esdeel::drawing_context_t&) -> std::expected<void, esdeel::error_t>
            {
                order.push_back(1);
                return {};
            },
            [&](esdeel::drawing_context_t&) -> std::expected<void, esdeel::error_t>
            {
                order.push_back(2);
                return std::unexpected(esdeel::error_t{ "custom drawing", "requested failure" });
            },
            [&](esdeel::drawing_context_t&) -> std::expected<void, esdeel::error_t>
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
        { { [&](esdeel::drawing_context_t&) -> std::expected<void, esdeel::error_t>
            {
                executed = true;
                return {};
            },
            esdeel::drawing_operation_t{} } });
    check(
        !empty && empty.error().operation == "render" && !executed,
        "empty operations are rejected before any operations execute");

    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float infinity = std::numeric_limits<float>::infinity();
    for (const auto invalid : { esdeel::rectangle_t<float>{ { nan, 0 }, { 1, 1 } },
                                esdeel::rectangle_t<float>{ { 0, infinity }, { 1, 1 } },
                                esdeel::rectangle_t<float>{ { 0, 0 }, { -1, 1 } },
                                esdeel::rectangle_t<float>{ { 0, 0 }, { 1, -1 } },
                                esdeel::rectangle_t<float>{ { 0, 0 }, { 1, nan } } })
    {
        const auto result = backend->render({ { esdeel::fill_rectangle(invalid, {}) } });
        check(!result && result.error().operation == "fill rectangle", "invalid rectangle geometry is rejected");
        const auto outline_result = backend->render({ { esdeel::outline_rectangle(invalid, {}) } });
        check(
            !outline_result && outline_result.error().operation == "outline rectangle",
            "invalid outline rectangle geometry is rejected");
    }
    for (const auto point : { esdeel::point_t<float>{ nan, 0 }, esdeel::point_t<float>{ 0, infinity } })
    {
        const auto result = backend->render({ { esdeel::draw_point(point, {}) } });
        check(!result && result.error().operation == "draw point", "nonfinite point coordinates are rejected");
    }
    for (const auto& operation : { esdeel::draw_line({ nan, 0 }, { 1, 1 }, {}),
                                   esdeel::draw_line({ 0, infinity }, { 1, 1 }, {}),
                                   esdeel::draw_line({ 0, 0 }, { nan, 1 }, {}),
                                   esdeel::draw_line({ 0, 0 }, { 1, infinity }, {}) })
    {
        const auto result = backend->render({ { operation } });
        check(!result && result.error().operation == "draw line", "nonfinite line coordinates are rejected");
    }
    check(
        backend->render({ { esdeel::clear({}), esdeel::fill_rectangle({ { 0, 0 }, { 0, 0 } }, {}) } }).has_value(),
        "zero-sized rectangles remain valid");
    check(backend->render({}).has_value(), "an empty scene is valid");
}

void test_texture_loading()
{
    struct assets_t
    {
        esdeel::texture_t texture;
    };

    const auto path = std::filesystem::temp_directory_path() / "esdeel-test-texture.bmp";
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

    int load_count = 0;
    int render_count = 0;
    auto app = esdeel::program_t<model_t, message_t, assets_t>{
        .initial_model = 0,
        .to_message = [](const esdeel::event_t& input) -> std::optional<message_t>
        {
            if (std::holds_alternative<esdeel::tick_t>(input))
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
            return esdeel::scene_t{
                { esdeel::clear({}),
                  esdeel::draw_texture(assets.texture, { { 2, 0 }, { 2, 2 } }, { { 0, 0 }, { 2, 2 } }),
                  [](esdeel::drawing_context_t&) -> std::expected<void, esdeel::error_t>
                  {
                      int count = 0;
                      auto windows = SDL_GetWindows(&count);
                      auto renderer = windows && count == 1 ? SDL_GetRenderer(windows[0]) : nullptr;
                      SDL_free(windows);
                      if (!renderer)
                      {
                          return std::unexpected(esdeel::error_t{ "inspect texture", SDL_GetError() });
                      }
                      std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> pixels{
                          SDL_RenderReadPixels(renderer, nullptr), SDL_DestroySurface
                      };
                      if (!pixels)
                      {
                          return std::unexpected(esdeel::error_t{ "SDL_RenderReadPixels", SDL_GetError() });
                      }
                      const auto pixel = read_pixel(pixels.get(), { 0, 0 });
                      if (!pixel)
                      {
                          return std::unexpected(esdeel::error_t{ "SDL_ReadSurfacePixel", SDL_GetError() });
                      }
                      check(compare(*pixel, { 255, 0, 0 }), "selected texture region is drawn to the destination");
                      SDL_Event quit{};
                      quit.type = SDL_EVENT_QUIT;
                      if (!SDL_PushEvent(&quit))
                      {
                          return std::unexpected(esdeel::error_t{ "SDL_PushEvent", SDL_GetError() });
                      }
                      return {};
                  } }
            };
        },
        .load_assets = [&](esdeel::asset_loader_t& loader) -> std::expected<assets_t, esdeel::error_t>
        {
            ++load_count;
            auto texture = loader.load_texture(path_string);
            if (!texture)
            {
                return std::unexpected(texture.error());
            }
            const auto size = texture->extent();
            if (!size)
            {
                return std::unexpected(size.error());
            }
            check(size->width == 4 && size->height == 2, "texture size reports its pixel dimensions");
            return assets_t{ std::move(*texture) };
        }
    };

    const auto result = esdeel::run(std::move(app), { .frame_interval = std::chrono::milliseconds{ 0 } });
    check(result.has_value(), "texture asset program runs successfully");
    check(load_count == 1 && render_count == 1, "assets load once before the view is rendered");
    check(SDL_WasInit(SDL_INIT_VIDEO) == 0, "texture assets are released before the renderer");

    auto failed_load = esdeel::program_t<model_t, message_t, assets_t>{
        .initial_model = 0,
        .to_message = [](const esdeel::event_t&) -> std::optional<message_t> { return std::nullopt; },
        .update = update,
        .view = [](const model_t&, const assets_t&) { return esdeel::scene_t{}; },
        .load_assets = [](esdeel::asset_loader_t& loader) -> std::expected<assets_t, esdeel::error_t>
        {
            auto texture = loader.load_texture("/path/that/does/not/exist.bmp");
            if (!texture)
            {
                return std::unexpected(texture.error());
            }
            return assets_t{ std::move(*texture) };
        }
    };
    const auto load_error = esdeel::run(std::move(failed_load));
    check(
        !load_error && load_error.error().operation == "SDL_LoadSurface",
        "asset loading errors are returned to the application caller");
    check(SDL_WasInit(SDL_INIT_VIDEO) == 0, "texture loading failures release the renderer");

    std::error_code remove_error;
    std::filesystem::remove(path, remove_error);
    check(!remove_error, "temporary texture file is removed");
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

    auto missing = make_program();
    missing.update = {};
    const auto missing_result = esdeel::run(std::move(missing));
    check(!missing_result && missing_result.error().operation == "run", "missing callbacks produce an explicit error");

    const auto invalid_window = esdeel::run(make_program(), { .extent = { 0, 600 } });
    check(
        !invalid_window && invalid_window.error().operation == "create window",
        "invalid dimensions produce an explicit error");
    const auto invalid_interval = esdeel::run(make_program(), { .frame_interval = std::chrono::milliseconds{ -1 } });
    check(!invalid_interval, "negative frame interval is rejected");

    int renders = 0;
    auto app = make_program();
    app.view = [&](const int& model, const std::monostate&)
    {
        ++renders;
        return view(model, {});
    };
    const auto result = esdeel::run(std::move(app), { .frame_interval = std::chrono::milliseconds{ 0 } });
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
    events.to_message = [&](const esdeel::event_t& input) -> std::optional<message_t>
    {
        if (const auto* key = std::get_if<esdeel::key_changed_t>(&input))
        {
            saw_key = key->keycode == 'x' && key->pressed && !key->repeat;
            return message_t::advance;
        }
        if (std::holds_alternative<esdeel::quit_requested_t>(input))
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
    const auto event_result = esdeel::run(std::move(events), { .frame_interval = std::chrono::milliseconds{ 0 } });
    check(
        event_result.has_value() && saw_key && saw_quit && event_renders == 1,
        "SDL input is normalized and unmapped quit still terminates");

    auto invalid_scene = make_program();
    invalid_scene.view = [](model_t, const std::monostate&)
    {
        return esdeel::scene_t{
            { esdeel::clear({}), esdeel::fill_rectangle({ { 0, 0 }, { std::numeric_limits<float>::quiet_NaN(), 1 } }, {}) }
        };
    };
    const auto invalid_render = esdeel::run(std::move(invalid_scene));
    check(
        !invalid_render && invalid_render.error().operation == "fill rectangle",
        "nonfinite geometry produces an explicit render error");
    check(SDL_WasInit(SDL_INIT_VIDEO) == 0, "error paths release SDL resources");

    auto throwing = make_program();
    throwing.view = [](model_t, const std::monostate&)
    {
        return esdeel::scene_t{ { [](esdeel::drawing_context_t&) -> std::expected<void, esdeel::error_t>
                                  { throw std::runtime_error("drawing exception"); } } };
    };
    bool caught = false;
    try
    {
        std::ignore = esdeel::run(std::move(throwing));
    }
    catch (const std::runtime_error& error)
    {
        caught = std::string{ error.what() } == "drawing exception";
    }
    check(caught && SDL_WasInit(SDL_INIT_VIDEO) == 0, "drawing exceptions propagate while SDL resources are released");

    check(SDL_InitSubSystem(SDL_INIT_VIDEO), "external SDL initialization succeeds");
    const auto second_run = esdeel::run(make_program(), { .frame_interval = std::chrono::milliseconds{ 0 } });
    check(second_run.has_value(), "runtime can be created again");
    check(SDL_WasInit(SDL_INIT_VIDEO) != 0, "runtime preserves an external SDL video reference");
    SDL_QuitSubSystem(SDL_INIT_VIDEO);

    return failures == 0 ? 0 : 1;
}
