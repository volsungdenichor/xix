#include <algorithm>
#include <esdeel/esdeel.hpp>
#include <iostream>
#include <optional>
#include <variant>

#include "esdeel/drawing_context.hpp"

namespace
{

struct model_t
{
    int count{};
};

struct assets_t
{
    esdeel::texture_t lenna;
    esdeel::font_t font;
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

using message_t = std::variant<increment_t, decrement_t, quit_t>;

auto to_message(const esdeel::event_t& input) -> std::optional<message_t>
{
    if (const auto* key = std::get_if<esdeel::key_changed_t>(&input); key && key->pressed)
    {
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
    model_t current;

    auto operator()(const increment_t&) const -> esdeel::transition_t<model_t>
    {
        return { { .count = std::min(current.count + 1, 20) } };
    }

    auto operator()(const decrement_t&) const -> esdeel::transition_t<model_t>
    {
        return { { .count = std::max(current.count - 1, 0) } };
    }

    auto operator()(const quit_t&) const -> esdeel::transition_t<model_t> { return { current, true }; }
};

auto update(model_t current, const message_t& input) -> esdeel::transition_t<model_t>
{
    return std::visit(update_t{ std::move(current) }, input);
}

auto create_assets(
    esdeel::asset_loader_t& loader, const esdeel::image_source_t& image, const esdeel::font_source_t& font_source)
    -> std::expected<assets_t, esdeel::error_t>
{
    auto texture = loader.create_texture(image);
    if (!texture)
    {
        return std::unexpected(texture.error());
    }
    auto font = loader.create_font(font_source, 12.F);
    if (!font)
    {
        return std::unexpected(font.error());
    }
    return assets_t{ std::move(*texture), std::move(*font) };
}

auto view(const model_t& current, const assets_t& assets) -> esdeel::scene_t
{
    const auto lenna_size = assets.lenna.extent();
    const auto scale = std::min(160.0F / lenna_size.width, 160.0F / lenna_size.height);
    const esdeel::extent_t<float> display_size{ lenna_size.width * scale, lenna_size.height * scale };
    esdeel::scene_t scene{ esdeel::clear(esdeel::color_t{ 24, 28, 36 }) };
    scene.push_back(esdeel::draw_texture(assets.lenna, { { -40, 20 }, display_size }));
    for (int i = 0; i < current.count; ++i)
    {
        scene.push_back(
            esdeel::fill_rectangle(
                { { 20.0F + static_cast<float>(i % 10) * 75.0F, 220.0F + i / 10.F * 75.0F }, { 60.0F, 60.0F } },
                esdeel::color_t{ 80, 180, 240 }));
    }
    scene.push_back(
        esdeel::draw_text(
            assets.font, "Count: " + std::to_string(current.count), { 220.0F, 20.0F }, esdeel::color_t{ 255, 255, 63 }));
    return scene;
}

}  // namespace

int main()
{
    auto image = esdeel::image_source_t::load("/home/krzysiek/lenna.bmp");
    if (!image)
    {
        std::cerr << image.error().operation << ": " << image.error().message << '\n';
        return 1;
    }
    auto font = esdeel::font_source_t::load("/usr/share/fonts/truetype/dejavu/DejaVuSerif.ttf");
    if (!font)
    {
        std::cerr << font.error().operation << ": " << font.error().message << '\n';
        return 1;
    }
    auto app = esdeel::program_t<model_t, message_t, assets_t>{
        .initial_model = {},
        .to_message = to_message,
        .update = update,
        .view = view,
        .load_assets = [image = std::move(*image), font = std::move(*font)](esdeel::asset_loader_t& loader)
        { return create_assets(loader, image, font); }
    };
    const auto result = esdeel::run(std::move(app), { .title = "esdeel counter: Space + / Backspace - / Escape quit" });
    if (!result)
    {
        std::cerr << result.error().operation << ": " << result.error().message << '\n';
        return 1;
    }
}
