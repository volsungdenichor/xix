#include <algorithm>
#include <charconv>
#include <cmath>
#include <iostream>
#include <optional>
#include <ranges>
#include <stdexcept>
#include <string_view>
#include <variant>
#include <vector>
#include <xix/xix.hpp>

#include "xix/drawing_context.hpp"

namespace
{

struct model_t
{
    int count{};
    xix::sprite_animation_t animation;
    bool up{};
    bool down{};
    bool left{};
    bool right{};
};

struct assets_t
{
    xix::texture_t lenna;
    xix::font_t font;
    xix::texture_t sprites;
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

using message_t = std::variant<increment_t, decrement_t, quit_t, arrow_changed_t, xix::tick_t>;

auto to_message(const xix::event_t& input) -> std::optional<message_t>
{
    if (const auto* tick = std::get_if<xix::tick_t>(&input))
    {
        return *tick;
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
            constexpr std::string_view directions[3][3]{ { "walk.northwest", "walk.north", "walk.northeast" },
                                                         { "walk.west", "walk.south", "walk.east" },
                                                         { "walk.southwest", "walk.south", "walk.southeast" } };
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
    xix::extent_t<float> expected_sheet_extent) -> std::expected<assets_t, xix::error_t>
{
    auto texture = loader.create_texture(image);
    if (!texture)
    {
        return forward_error(texture);
    }
    auto font = loader.create_font(font_source, 12.F);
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
        return xix::error({ "load spritesheet", "Expected four 48x48 frames in each of eight direction rows" });
    }
    return assets_t{ std::move(*texture), std::move(*font), std::move(*sprites) };
}

auto view(const model_t& model, const assets_t& assets) -> xix::scene_t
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
    scene.push_back(xix::draw_texture(assets.sprites, *source, { { 350, 100 }, { 48, 48 } }));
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

auto make_walk_animations(double frames_per_second) -> xix::result_t<xix::sprite_animation_t>
{
    if (!std::isfinite(frames_per_second) || frames_per_second <= 0)
    {
        return xix::error({ "create walk animations", "Frame rate must be finite and positive" });
    }
    constexpr std::string_view names[]{ "walk.south", "walk.southwest", "walk.west", "walk.northwest",
                                        "walk.north", "walk.northeast", "walk.east", "walk.southeast" };
    const auto duration = std::chrono::duration<double>{ 1.0 / frames_per_second };
    xix::sprite_animation_t animation;
    for (int row = 0; row < 8; ++row)
    {
        if (auto result = animation.register_animation(
                std::string{ names[row] },
                std::views::iota(0, 4)
                    | std::views::transform(
                        [&](int column)
                        { return xix::sprite_frame_t{ { { column * 48.0F, row * 48.0F }, { 48, 48 } }, duration }; })
                    | std::ranges::to<std::vector>());
            !result)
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
    double frames_per_second = 10;
    if (argc > 2)
    {
        std::cerr << "Usage: xix_counter [animation-fps]\n";
        return 1;
    }
    if (argc == 2)
    {
        const std::string_view argument{ argv[1] };
        const auto parsed = std::from_chars(argument.data(), argument.data() + argument.size(), frames_per_second);
        if (parsed.ec != std::errc{} || parsed.ptr != argument.data() + argument.size())
        {
            std::cerr << "Animation frame rate must be a positive number\n";
            return 1;
        }
    }
    auto animation = make_walk_animations(frames_per_second);
    if (!animation)
    {
        std::cerr << animation.error() << '\n';
        return 1;
    }
    auto sprites = xix::image_source_t::load("/home/krzysiek/Anim.bmp");
    if (!sprites)
    {
        std::cerr << sprites.error() << '\n';
        return 1;
    }
    auto image = xix::image_source_t::load("/home/krzysiek/lenna.bmp");
    if (!image)
    {
        std::cerr << image.error() << '\n';
        return 1;
    }
    auto font = xix::font_source_t::load("/usr/share/fonts/truetype/dejavu/DejaVuSerif.ttf");
    if (!font)
    {
        std::cerr << font.error() << '\n';
        return 1;
    }
    auto app = xix::program_t<model_t, message_t, assets_t>{
        .initial_model = { 0, *animation },
        .to_message = to_message,
        .update = update,
        .view = view,
        .load_assets = [image = std::move(*image), font = std::move(*font), sprites = std::move(*sprites)](
                           xix::asset_loader_t& loader) { return create_assets(loader, image, font, sprites, { 192, 384 }); }
    };
    const auto result
        = xix::run(std::move(app), { .title = "xix counter: Arrows direction / Space + / Backspace - / Escape quit" });
    if (!result)
    {
        std::cerr << result.error() << '\n';
        return 1;
    }
}
