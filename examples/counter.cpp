#include <SDL3/SDL_log.h>
#include <SDL3/SDL_main.h>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <iostream>
#include <optional>
#include <ranges>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>
#include <vector>
#include <xix/xix.hpp>

#include "xix/drawing_context.hpp"

namespace
{

void report_desktop_error(const std::string& message)
{
    std::cerr << message << '\n';
}

void report_android_error(const std::string& message)
{
    SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "%s", message.c_str());
}

struct model_t
{
    int count{};
    xix::sprite_animation_t animation;
    bool up{};
    bool down{};
    bool left{};
    bool right{};
    xix::window_safe_area_t viewport{};
};

struct assets_t
{
    xix::texture_t lenna;
    xix::font_t font;
    xix::texture_t sprites;
};

struct platform_t
{
    using log_error_fn = void (*)(const std::string&);
    using view_fn = xix::scene_t (*)(const model_t&, const assets_t&);

    std::string image_path;
    std::string sprite_path;
    std::string font_path;
    float font_size;
    log_error_fn log_error;
    view_fn view;

    void report_error(const std::string& message) const { log_error(message); }

    void report_error(const xix::error_t& error) const { log_error(error.operation + ": " + error.message); }
};

enum class arrow_t : std::uint32_t
{
    right = 0x4000004f,
    left = 0x40000050,
    down = 0x40000051,
    up = 0x40000052
};

struct arrow_changed_t
{
    arrow_t arrow;
    bool pressed;
};

struct increment_t
{
};

struct decrement_t
{
};

struct quit_t
{
};

using message_t
    = std::variant<increment_t, decrement_t, quit_t, arrow_changed_t, xix::tick_t, xix::touch_t, xix::window_safe_area_t>;

auto to_message(const xix::event_t& input) -> std::optional<message_t>
{
    if (const auto* tick = std::get_if<xix::tick_t>(&input))
    {
        return *tick;
    }
    if (const auto* area = std::get_if<xix::window_safe_area_t>(&input))
    {
        return *area;
    }
    if (const auto* touch = std::get_if<xix::touch_t>(&input); touch && touch->phase == xix::touch_phase_t::down)
    {
        return *touch;
    }
    if (const auto* key = std::get_if<xix::key_changed_t>(&input))
    {
        switch (key->keycode)
        {
            case static_cast<std::uint32_t>(arrow_t::up):
            case static_cast<std::uint32_t>(arrow_t::down):
            case static_cast<std::uint32_t>(arrow_t::left):
            case static_cast<std::uint32_t>(arrow_t::right):
                return arrow_changed_t{ static_cast<arrow_t>(key->keycode), key->pressed };
            default: break;
        }
        if (!key->pressed)
        {
            return std::nullopt;
        }
        switch (key->keycode)
        {
            case ' ': return increment_t{};
            case '\b': return decrement_t{};
            case '\x1b': return quit_t{};
            default: break;
        }
    }
    return std::nullopt;
}

struct update_t
{
    model_t model;

    auto operator()(const increment_t&) -> xix::transition_t<model_t>
    {
        model.count = std::min(model.count + 1, 20);
        return { std::move(model) };
    }

    auto operator()(const decrement_t&) -> xix::transition_t<model_t>
    {
        model.count = std::max(model.count - 1, 0);
        return { std::move(model) };
    }

    auto operator()(const quit_t&) const -> xix::transition_t<model_t> { return { model, true }; }

    auto operator()(const xix::tick_t& tick) -> xix::transition_t<model_t>
    {
        if (auto result = model.animation.advance(tick.elapsed); !result)
        {
            throw std::runtime_error(result.error().operation + ": " + result.error().message);
        }
        return { std::move(model) };
    }

    auto operator()(const xix::window_safe_area_t& area) -> xix::transition_t<model_t>
    {
        model.viewport = area;
        return { std::move(model) };
    }

    auto operator()(const xix::touch_t& touch) -> xix::transition_t<model_t>
    {
        const auto& viewport = model.viewport;
        const auto& area = viewport.area;
        if (area.extent.width <= 0 || area.extent.height <= 0)
        {
            return { std::move(model) };
        }
        const auto x = (touch.location.x * viewport.window_extent.width - area.location.x) / area.extent.width;
        const auto y = (touch.location.y * viewport.window_extent.height - area.location.y) / area.extent.height;
        if (!std::isfinite(x) || !std::isfinite(y))
        {
            throw std::runtime_error("Touch coordinates must be finite");
        }
        if (x < 0 || x >= 1 || y < 0 || y >= 1)
        {
            return { std::move(model) };
        }
        if (y >= 0.84F)
        {
            model.count = std::clamp(model.count + (x < 0.5F ? -1 : 1), 0, 20);
        }
        else if (y >= 0.68F)
        {
            constexpr std::string_view names[]{ "walk.west", "walk.north", "walk.south", "walk.east" };
            const auto index = static_cast<std::size_t>(x * 4);
            if (auto result = model.animation.play(names[index]); !result)
            {
                throw std::runtime_error(result.error().operation + ": " + result.error().message);
            }
        }
        return { std::move(model) };
    }

    auto operator()(const arrow_changed_t& input) -> xix::transition_t<model_t>
    {
        switch (input.arrow)
        {
            case arrow_t::up: model.up = input.pressed; break;
            case arrow_t::down: model.down = input.pressed; break;
            case arrow_t::left: model.left = input.pressed; break;
            case arrow_t::right: model.right = input.pressed; break;
        }
        const int x = static_cast<int>(model.right) - static_cast<int>(model.left);
        const int y = static_cast<int>(model.down) - static_cast<int>(model.up);
        if (x != 0 || y != 0)
        {
            constexpr std::string_view directions[3][3]{ { "walk.west", "walk.north", "walk.east" },
                                                         { "walk.west", "walk.south", "walk.east" },
                                                         { "walk.west", "walk.south", "walk.east" } };
            if (auto result = model.animation.play(directions[y + 1][x + 1]); !result)
            {
                throw std::runtime_error(result.error().operation + ": " + result.error().message);
            }
        }
        return { std::move(model) };
    }
};

auto update(model_t model, const message_t& input) -> xix::transition_t<model_t>
{
    return std::visit(update_t{ std::move(model) }, input);
}

auto create_assets(
    xix::asset_loader_t& loader,
    const xix::image_source_t& image,
    const xix::font_source_t& font_source,
    const xix::image_source_t& sprite_source,
    xix::extent_t<float> expected_sheet_extent,
    float font_size) -> std::expected<assets_t, xix::error_t>
{
    auto texture = loader.create_texture(image);
    if (!texture)
    {
        return forward_error(texture);
    }
    auto font = loader.create_font(font_source, font_size);
    if (!font)
    {
        return forward_error(font);
    }
    auto sprites = loader.create_texture(sprite_source);
    if (!sprites)
    {
        return forward_error(sprites);
    }
    const auto extent = sprites->extent();
    if (extent.width != expected_sheet_extent.width || extent.height != expected_sheet_extent.height)
    {
        return xix::error({ "load spritesheet", "Expected four 32x32 frames in each of four direction rows" });
    }
    return assets_t{ std::move(*texture), std::move(*font), std::move(*sprites) };
}

auto android_view(const model_t& model, const assets_t& assets) -> xix::scene_t
{
    const auto& area = model.viewport.area;
    const auto width = area.extent.width;
    const auto height = area.extent.height;
    xix::scene_t scene{ xix::clear({ 24, 28, 36 }) };
    if (width <= 0 || height <= 0)
    {
        return scene;
    }
    const auto x = area.location.x;
    const auto y = area.location.y;
    const auto size = std::min(width * 0.30F, height * 0.35F);
    const auto image_size = assets.lenna.extent();
    const auto image_scale = std::min(size / image_size.width, size / image_size.height);
    scene.push_back(
        xix::draw_texture(assets.lenna, { { x, y }, { image_size.width * image_scale, image_size.height * image_scale } }));
    const auto source = model.animation.source_rectangle();
    if (!source)
    {
        throw std::runtime_error(source.error().operation + ": " + source.error().message);
    }
    scene.push_back(
        xix::draw_texture(assets.sprites, *source, { { x + (width - size) / 2, y + height * 0.2F }, { size, size } }));
    scene.push_back(
        xix::draw_text(
            assets.font,
            "Count: " + std::to_string(model.count),
            { x + width * 0.35F, y + height * 0.05F },
            { 255, 255, 63 }));
    constexpr const char* labels[]{ "Left", "Up", "Down", "Right", "-", "+" };
    for (int i = 0; i < 6; ++i)
    {
        const bool direction = i < 4;
        const auto columns = direction ? 4.F : 2.F;
        const auto column = direction ? i : i - 4;
        const auto button_width = width / columns;
        const auto button_y = y + height * (direction ? 0.68F : 0.84F);
        const auto button_x = x + button_width * column;
        scene.push_back(
            xix::fill_rectangle(
                { { button_x + 2, button_y + 2 }, { std::max(0.F, button_width - 4), std::max(0.F, height * 0.16F - 4) } },
                { 55, 85, 110 }));
        scene.push_back(xix::draw_text(assets.font, labels[i], { button_x + 8, button_y + 8 }, { 255, 255, 255 }));
    }
    return scene;
}

auto desktop_view(const model_t& model, const assets_t& assets) -> xix::scene_t
{
    const auto lenna_size = assets.lenna.extent();
    const auto scale = std::min(160.0F / lenna_size.width, 160.0F / lenna_size.height);
    const xix::extent_t<float> display_size{ lenna_size.width * scale, lenna_size.height * scale };
    xix::scene_t scene{ xix::clear(xix::color_t{ 24, 28, 36 }) };
    scene.push_back(xix::draw_texture(assets.lenna, { { -40, 20 }, display_size }));
    const auto source = model.animation.source_rectangle();
    if (!source)
    {
        throw std::runtime_error(source.error().operation + ": " + source.error().message);
    }
    scene.push_back(xix::draw_texture(assets.sprites, *source, { { 10, 10 }, { 128, 128 } }));
    for (auto item : std::views::iota(0, model.count)
                         | std::views::transform(
                             [](int i)
                             {
                                 return xix::rectangle_t<float>{ { 20.0F + static_cast<float>(i % 10) * 75.0F,
                                                                   220.0F + i / 10.F * 75.0F },
                                                                 { 60.0F, 60.0F } };
                             })
                         | std::views::transform([](const auto& rect)
                                                 { return xix::fill_rectangle(rect, xix::color_t{ 80, 180, 240 }); }))
    {
        scene.push_back(item);
    }
    scene.push_back(
        xix::draw_text(
            assets.font, "Count: " + std::to_string(model.count), { 220.0F, 20.0F }, xix::color_t{ 255, 255, 63 }));
    return scene;
}

auto platform_for(xix::platform_t platform) -> platform_t
{
    if (platform == xix::platform_t::android)
    {
        return { "lenna.bmp", "walk.png", "font.ttf", 32.F, report_android_error, android_view };
    }
    return { "/home/krzysiek/lenna.bmp",
             "/home/krzysiek/walk.png",
             "/usr/share/fonts/truetype/dejavu/DejaVuSerif.ttf",
             12.F,
             report_desktop_error,
             desktop_view };
}

auto make_walk_animations(double frames_per_second) -> xix::result_t<xix::sprite_animation_t>
{
    if (!std::isfinite(frames_per_second) || frames_per_second <= 0)
    {
        return xix::error({ "create walk animations", "Frame rate must be finite and positive" });
    }
    constexpr std::string_view names[]{ "walk.south", "walk.east", "walk.north", "walk.west" };
    const auto duration = std::chrono::duration<double>{ 1.0 / frames_per_second };
    xix::sprite_animation_t animation;
    for (int row = 0; row < 4; ++row)
    {
        std::vector<xix::sprite_frame_t> frames;
        for (int column = 0; column < 4; ++column)
        {
            frames.push_back({ { { column * 32.0F, row * 32.0F }, { 32, 32 } }, duration });
        }
        if (auto result = animation.register_animation(std::string{ names[row] }, std::move(frames)); !result)
        {
            return xix::forward_error(result);
        }
    }
    if (auto result = animation.play("walk.south"); !result)
    {
        return xix::forward_error(result);
    }
    return animation;
}

}  // namespace

int main(int argc, char** argv)
{
    const auto platform = platform_for(xix::current_platform());
    double frames_per_second = 10;
    if (argc > 2)
    {
        platform.report_error("Usage: xix_counter [animation-fps]");
        return 1;
    }
    if (argc == 2)
    {
        const std::string_view argument{ argv[1] };
        const auto parsed = std::from_chars(argument.data(), argument.data() + argument.size(), frames_per_second);
        if (parsed.ec != std::errc{} || parsed.ptr != argument.data() + argument.size())
        {
            platform.report_error("Animation frame rate must be a positive number");
            return 1;
        }
    }
    auto animation = make_walk_animations(frames_per_second);
    if (!animation)
    {
        platform.report_error(animation.error());
        return 1;
    }
    auto sprites = xix::image_source_t::load(platform.sprite_path);
    if (!sprites)
    {
        platform.report_error(sprites.error());
        return 1;
    }
    auto image = xix::image_source_t::load(platform.image_path);
    if (!image)
    {
        platform.report_error(image.error());
        return 1;
    }
    auto font = xix::font_source_t::load(platform.font_path);
    if (!font)
    {
        platform.report_error(font.error());
        return 1;
    }
    auto app = xix::program_t<model_t, message_t, assets_t>{
        .initial_model = { 0, *animation },
        .to_message = to_message,
        .update = update,
        .view = platform.view,
        .load_assets = [image = std::move(*image),
                        font = std::move(*font),
                        sprites = std::move(*sprites),
                        font_size = platform.font_size](xix::asset_loader_t& loader)
        { return create_assets(loader, image, font, sprites, { 128, 128 }, font_size); }
    };
    const auto result
        = xix::run(std::move(app), { .title = "xix counter: Arrows direction / Space + / Backspace - / Escape quit" });
    if (!result)
    {
        platform.report_error(result.error());
        return 1;
    }
}
