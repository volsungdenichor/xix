#include <SDL3/SDL_main.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <iostream>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include <xix/xix.hpp>

namespace
{

constexpr std::array labels{ "Default", "Ghost", "Bevel", "Stripes" };
constexpr std::array fits{ std::pair{ xix::fit_t::stretch, "stretch" },
                           std::pair{ xix::fit_t::contain, "contain" },
                           std::pair{ xix::fit_t::cover, "cover" },
                           std::pair{ xix::fit_t::none, "none" } };

const std::vector<xix::table_row_t> catalogue{
    { "nothing", "primitive", "0" },        { "solid", "primitive", "1" },         { "outline", "primitive", "4" },
    { "text", "primitive", "1" },           { "image", "primitive", "1" },         { "layers", "combinator", "n" },
    { "inset", "combinator", "n" },         { "stripes", "custom", "n" },          { "bottom_border", "custom", "1" },
    { "default_button_skin", "skin", "3" }, { "default_table_skin", "skin", "n" }, { "zebra table skin", "skin", "n" },
};

struct model_t
{
    std::vector<xix::button_t> buttons;
    std::optional<xix::table_t> table;
    xix::layout::areas_t areas;
    std::string status{ "Click a button or the table; use Space/Enter and the arrow keys when focused" };
};

struct assets_t
{
    xix::font_t font;
    std::optional<xix::texture_t> image;
    std::vector<xix::button_skin_t> skins;
    xix::table_skin_t table_skin;
};

auto screen_layout() -> xix::layout::node_t
{
    using namespace xix::layout;
    const auto cells = [](const char* prefix)
    {
        const auto id = [&](int i) { return leaf(prefix + std::to_string(i)); };
        return row({ flex(id(0)), flex(id(1)), flex(id(2)), flex(id(3)) }, 12);
    };
    return inset(
        20,
        column(
            { fixed(28, leaf("title")),
              fixed(48, cells("button")),
              fixed(28, leaf("status")),
              flex(cells("fit")),
              flex(leaf("table")) },
            12));
}

// A paint the library knows nothing about: vertical stripes.
auto stripes(xix::color_t base, xix::color_t stripe, float width) -> xix::paint_t
{
    return [=](xix::rectangle_t<float> box)
    {
        xix::scene_t scene{ xix::fill_rectangle(box, base) };
        const float right = box.location.x + box.extent.width;
        for (float x = box.location.x + width; x < right; x += 2 * width)
        {
            scene.push_back(
                xix::fill_rectangle({ { x, box.location.y }, { std::min(width, right - x), box.extent.height } }, stripe));
        }
        return scene;
    };
}

// Another custom paint: a line along the bottom edge of the box.
auto bottom_border(xix::color_t color, float width) -> xix::paint_t
{
    return [=](xix::rectangle_t<float> box)
    {
        const float height = std::min(width, box.extent.height);
        return xix::scene_t{ xix::fill_rectangle(
            { { box.location.x, box.location.y + box.extent.height - height }, { box.extent.width, height } }, color) };
    };
}

// Starts from the default table skin and replaces some parts, like overriding a few CSS rules.
auto make_table_skin(const xix::font_t& font) -> xix::table_skin_t
{
    using namespace xix::paint;
    const xix::color_t accent{ 120, 190, 255 };
    const xix::color_t ink{ 225, 230, 240 };
    auto skin = xix::default_table_skin(font, {});
    skin.background = [](const xix::widget_state_t&) { return solid({ 26, 30, 38 }); };
    skin.header = [=](const xix::widget_state_t&) { return layers({ solid({ 40, 46, 58 }), bottom_border(accent, 2) }); };
    skin.header_cell = [=](const xix::table_header_cell_t& header)
    {
        const char* marker = header.sort == xix::sort_order_t::ascending    ? " \u25B2"
                             : header.sort == xix::sort_order_t::descending ? " \u25BC"
                                                                            : "";
        return inset(xix::insets_t{ 8, 0, 8, 0 }, text(font, header.title + marker, accent, xix::align_t::start));
    };
    skin.row = [=](const xix::table_row_state_t& row)
    {
        if (row.selected)
        {
            const xix::color_t fill{ 120, 190, 255, static_cast<std::uint8_t>(row.focused ? 90 : 45) };
            return layers({ solid(fill), row.focused ? outline(accent) : nothing() });
        }
        return row.display_row % 2 == 1 ? solid({ 255, 255, 255, 10 }) : nothing();
    };
    // The last column holds counts, so it is right-aligned like numbers in a spreadsheet.
    skin.cell = [=](const xix::table_cell_t& cell)
    {
        const auto align = cell.column == 2 ? xix::align_t::end : xix::align_t::start;
        return inset(xix::insets_t{ 8, 0, 8, 0 }, text(font, cell.text, ink, align));
    };
    skin.scrollbar_track = [](const xix::widget_state_t&) { return solid({ 32, 36, 46 }); };
    skin.scrollbar_thumb = [=](const xix::widget_state_t& state)
    { return inset(3, solid(state.pressed ? accent : xix::color_t{ 90, 100, 120 })); };
    skin.overlay
        = [=](const xix::widget_state_t& state) { return state.focused ? outline(accent, 2) : outline({ 50, 56, 70 }); };
    return skin;
}

auto make_skins(const xix::font_t& font) -> std::vector<xix::button_skin_t>
{
    using namespace xix::paint;
    const xix::color_t accent{ 120, 190, 255 };
    const auto ghost = [=](const xix::widget_state_t& state, const std::string& label)
    {
        return layers({ state.pressed   ? solid({ 120, 190, 255, 70 })
                        : state.hovered ? solid({ 255, 255, 255, 25 })
                                        : nothing(),
                        outline(accent, state.focused ? 2 : 1),
                        inset(8, text(font, label, accent)) });
    };
    // Pressing shifts the face into its shadow.
    const auto bevel = [=](const xix::widget_state_t& state, const std::string& label)
    {
        const xix::insets_t face = state.pressed ? xix::insets_t{ 3, 3, 0, 0 } : xix::insets_t{ 0, 0, 3, 3 };
        return layers({ solid({ 10, 10, 10 }),
                        inset(
                            face,
                            layers({ solid(state.hovered ? xix::color_t{ 230, 170, 60 } : xix::color_t{ 210, 150, 40 }),
                                     inset(8, text(font, label, { 30, 20, 0 })) })),
                        state.focused ? outline({ 255, 255, 255 }) : nothing() });
    };
    const auto striped = [=](const xix::widget_state_t& state, const std::string& label)
    {
        return layers({ stripes(
                            state.pressed ? xix::color_t{ 40, 90, 60 } : xix::color_t{ 50, 120, 80 },
                            state.hovered ? xix::color_t{ 80, 170, 110 } : xix::color_t{ 60, 140, 90 },
                            8),
                        inset(8, text(font, label, { 255, 255, 255 })),
                        state.focused ? outline({ 255, 255, 255 }, 2) : nothing() });
    };
    return { xix::default_button_skin(font), ghost, bevel, striped };
}

}  // namespace

int main(int argc, char** argv)
{
    if (argc < 2 || argc > 3)
    {
        std::cerr << "Usage: xix_paints /path/to/font.ttf [/path/to/image.png]\n";
        return 1;
    }
    auto font = xix::font_source_t::load(argv[1]);
    if (!font)
    {
        std::cerr << font.error() << '\n';
        return 1;
    }
    std::optional<xix::image_source_t> image_source;
    if (argc == 3)
    {
        auto loaded = xix::image_source_t::load(argv[2]);
        if (!loaded)
        {
            std::cerr << loaded.error() << '\n';
            return 1;
        }
        image_source = std::move(*loaded);
    }
    model_t model;
    for (std::size_t i = 0; i < labels.size(); ++i)
    {
        auto button = xix::button_t::create(
            { .label = labels[i], .layout = xix::layout::area_of(screen_layout(), "button" + std::to_string(i)) });
        if (!button)
        {
            std::cerr << button.error() << '\n';
            return 1;
        }
        model.buttons.push_back(std::move(*button));
    }
    auto table = xix::table_t::create(
        { .bounds = { { 20, 20 }, { 500, 200 } },
          .columns = { { "Name", 260 }, { "Kind", 200 }, { "Layers", 120 } },
          .layout = xix::layout::area_of(screen_layout(), "table") },
        catalogue);
    if (!table)
    {
        std::cerr << table.error() << '\n';
        return 1;
    }
    model.table = std::move(*table);

    xix::program_t<model_t, xix::event_t, assets_t> app{
        .initial_model = std::move(model),
        .to_message = [](const xix::event_t& event) -> std::optional<xix::event_t> { return event; },
        .update = [](model_t model, const xix::event_t& event) -> xix::transition_t<model_t>
        {
            if (const auto* resized = std::get_if<xix::window_resized_t>(&event))
            {
                if (auto areas = xix::layout::resolve(screen_layout(), resized->extent))
                {
                    model.areas = std::move(*areas);
                }
            }
            if (const auto handled = model.table->handle_event(event); !handled)
            {
                model.status = handled.error().operation + ": " + handled.error().message;
            }
            if (const auto row = model.table->activated_row())
            {
                model.status = "Activated " + catalogue[*row][0];
            }
            for (auto& button : model.buttons)
            {
                if (const auto handled = button.handle_event(event); !handled)
                {
                    model.status = handled.error().operation + ": " + handled.error().message;
                }
                if (button.clicked())
                {
                    model.status = "Clicked " + button.label();
                }
            }
            return { std::move(model) };
        },
        .view =
            [](const model_t& model, const assets_t& assets)
        {
            using namespace xix::paint;
            xix::scene_t scene{ xix::clear({ 18, 22, 28 }) };
            const auto draw = [&](const std::string& id, const xix::paint_t& paint)
            {
                if (const auto* area = model.areas.find(id))
                {
                    auto part = paint(*area);
                    scene.insert(scene.end(), part.begin(), part.end());
                }
            };
            draw("title", text(assets.font, "xix paints and skins", { 220, 220, 220 }, xix::align_t::start));
            draw("status", text(assets.font, model.status, { 160, 200, 240 }, xix::align_t::start));
            for (std::size_t i = 0; i < model.buttons.size(); ++i)
            {
                auto part = model.buttons[i].view(assets.skins[i]);
                scene.insert(scene.end(), part.begin(), part.end());
            }
            for (std::size_t i = 0; i < fits.size(); ++i)
            {
                const auto& [fit, name] = fits[i];
                draw(
                    "fit" + std::to_string(i),
                    layers({ solid({ 40, 46, 56 }),
                             assets.image ? image(*assets.image, fit) : nothing(),
                             inset(
                                 6,
                                 text(
                                     assets.font,
                                     assets.image ? name : "no image given",
                                     { 255, 255, 255 },
                                     xix::align_t::start,
                                     xix::align_t::end)),
                             outline({ 70, 80, 95 }) }));
            }
            auto table = model.table->view(assets.table_skin);
            scene.insert(scene.end(), table.begin(), table.end());
            return scene;
        },
        .load_assets = [source = std::move(*font),
                        image_source = std::move(image_source)](xix::asset_loader_t& loader) -> xix::result_t<assets_t>
        {
            auto font = loader.create_font(source, 16);
            if (!font)
            {
                return std::unexpected(font.error());
            }
            std::optional<xix::texture_t> texture;
            if (image_source)
            {
                auto created = loader.create_texture(*image_source);
                if (!created)
                {
                    return std::unexpected(created.error());
                }
                texture = std::move(*created);
            }
            auto skins = make_skins(*font);
            auto table_skin = make_table_skin(*font);
            return assets_t{ std::move(*font), std::move(texture), std::move(skins), std::move(table_skin) };
        }
    };
    const auto result = xix::run(std::move(app), { .title = "xix paints", .extent = { 760, 600 } });
    if (!result)
    {
        std::cerr << result.error() << '\n';
        return 1;
    }
}
