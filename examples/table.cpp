#include <SDL3/SDL_main.h>

#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>
#include <vector>
#include <xix/xix.hpp>

namespace
{

struct model_t
{
    xix::table_t table;
    xix::button_t clear;
    xix::layout::areas_t areas;
    std::optional<std::size_t> activated;
};

auto screen_layout() -> xix::layout::node_t
{
    using namespace xix::layout;
    return inset(
        20,
        column(
            { fixed(24, leaf("title")),
              flex(leaf("table")),
              fixed(28, row({ flex(leaf("status")), fixed(100, leaf("clear")) }, 8)) },
            8));
}

}  // namespace

int main(int argc, char** argv)
{
    if (argc != 2)
    {
        std::cerr << "Usage: xix_table /path/to/font.ttf\n";
        return 1;
    }
    auto font = xix::font_source_t::load(argv[1]);
    if (!font)
    {
        std::cerr << font.error() << '\n';
        return 1;
    }
    std::vector<xix::table_row_t> rows;
    for (int i = 0; i < 100; ++i)
    {
        rows.push_back({ "Item " + std::to_string(i + 1), std::to_string((i * 37) % 100) });
    }
    auto table = xix::table_t::create(
        { .bounds = { { 20, 20 }, { 500, 400 } },
          .columns = { { "Name", 300 }, { "Value", 188 } },
          .layout = xix::layout::area_of(screen_layout(), "table") },
        std::move(rows));
    if (!table)
    {
        std::cerr << table.error() << '\n';
        return 1;
    }
    auto clear = xix::button_t::create({ .label = "Clear", .layout = xix::layout::area_of(screen_layout(), "clear") });
    if (!clear)
    {
        std::cerr << clear.error() << '\n';
        return 1;
    }
    xix::program_t<model_t, xix::event_t, xix::font_t> app{
        .initial_model = { .table = std::move(*table), .clear = std::move(*clear), .areas = {}, .activated = {} },
        .to_message = [](const xix::event_t& event) -> std::optional<xix::event_t> { return event; },
        .update = [](model_t model, const xix::event_t& event) -> xix::transition_t<model_t>
        {
            const auto check = [](const auto& result)
            {
                if (!result)
                {
                    throw std::runtime_error(result.error().operation + ": " + result.error().message);
                }
            };
            if (const auto* resized = std::get_if<xix::window_resized_t>(&event))
            {
                auto areas = xix::layout::resolve(screen_layout(), resized->extent);
                check(areas);
                model.areas = std::move(*areas);
            }
            const auto consumed = model.clear.handle_event(event);
            check(consumed);
            if (!*consumed)
            {
                check(model.table.handle_event(event));
            }
            if (model.clear.clicked())
            {
                model.activated.reset();
            }
            if (const auto activated = model.table.activated_row())
            {
                model.activated = activated;
            }
            return { std::move(model) };
        },
        .view =
            [](const model_t& model, const xix::font_t& font)
        {
            xix::scene_t scene{ xix::clear({ 18, 22, 28 }) };
            const auto text = [&](const std::string& id, std::string value)
            {
                if (const auto* area = model.areas.find(id))
                {
                    scene.push_back(xix::fill_rectangle(*area, { 40, 46, 56 }));
                    scene.push_back(
                        xix::draw_text_clipped(font, std::move(value), area->location, { 220, 220, 220 }, *area));
                }
            };
            text("title", "xix table");
            const auto selected = model.table.selected_row();
            std::string status = selected ? "Selected item " + std::to_string(*selected + 1) : "No selection";
            if (model.activated)
            {
                status += ", opened item " + std::to_string(*model.activated + 1);
            }
            text("status", std::move(status));
            auto table_scene = model.table.view(font);
            scene.insert(scene.end(), table_scene.begin(), table_scene.end());
            auto clear_scene = model.clear.view(font);
            scene.insert(scene.end(), clear_scene.begin(), clear_scene.end());
            return scene;
        },
        .load_assets = [source = std::move(*font)](xix::asset_loader_t& loader) { return loader.create_font(source, 16); }
    };
    try
    {
        const auto result = xix::run(std::move(app), { .title = "xix table", .extent = { 540, 440 } });
        if (!result)
        {
            std::cerr << result.error() << '\n';
            return 1;
        }
    }
    catch (const std::exception& exception)
    {
        std::cerr << exception.what() << '\n';
        return 1;
    }
}
