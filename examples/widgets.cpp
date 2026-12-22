#include <SDL3/SDL_main.h>

#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#include <xix/xix.hpp>

namespace
{

struct model_t
{
    xix::list_box_t items;
    xix::text_field_t new_item;
    xix::button_t add;
    xix::button_t rename;
    xix::modal_t dialog;
    xix::text_field_t dialog_name;
    xix::button_t ok;
    xix::button_t cancel;
    bool text_input{};
};

auto screen_layout() -> xix::layout::node_t
{
    using namespace xix::layout;
    return inset(
        20,
        row({ flex(leaf("items")),
              fixed(
                  220,
                  column(
                      { fixed(32, leaf("new_item")),
                        fixed(32, leaf("add")),
                        fixed(32, leaf("rename")),
                        flex(leaf("spacer")) },
                      8)) },
            12));
}

auto dialog_layout() -> xix::layout::node_t
{
    using namespace xix::layout;
    return column(
        { fixed(32, leaf("name")),
          flex(leaf("gap")),
          fixed(32, row({ flex(leaf("filler")), fixed(90, leaf("ok")), fixed(90, leaf("cancel")) }, 8)) },
        8);
}

void check(const xix::result_t<>& result)
{
    if (!result)
    {
        throw std::runtime_error(result.error().operation + ": " + result.error().message);
    }
}

void check(const xix::result_t<bool>& result)
{
    if (!result)
    {
        throw std::runtime_error(result.error().operation + ": " + result.error().message);
    }
}

template <class T>
auto require(xix::result_t<T> result) -> T
{
    if (!result)
    {
        throw std::runtime_error(result.error().operation + ": " + result.error().message);
    }
    return std::move(*result);
}

// Every widget of a group sees every event: clicks outside a widget remove its focus, and only the focused
// widget reacts to keys, so delivering to all of them is safe.
template <class... Widgets>
void deliver(const xix::event_t& event, Widgets&... widgets)
{
    (check(widgets.handle_event(event)), ...);
}

template <class... Scenes>
void append(xix::scene_t& scene, Scenes... parts)
{
    (scene.insert(scene.end(), parts.begin(), parts.end()), ...);
}

void add_item(model_t& model)
{
    if (model.new_item.text().empty())
    {
        return;
    }
    std::vector<std::string> items(model.items.items().begin(), model.items.items().end());
    items.push_back(model.new_item.text());
    check(model.items.set_items(std::move(items)));
    check(model.items.set_selected(model.items.items().size() - 1));
    check(model.new_item.set_text(""));
}

void open_dialog(model_t& model)
{
    const auto* selected = model.items.selected_item();
    if (!selected)
    {
        return;
    }
    check(model.dialog_name.set_text(*selected));
    model.dialog.set_title("Rename \"" + *selected + "\"");
    model.dialog.open();
    model.items.set_focused(false);
    model.new_item.set_focused(false);
    model.dialog_name.set_focused(true);
}

void close_dialog(model_t& model, bool accept)
{
    const auto selected = model.items.selected();
    if (accept && selected && !model.dialog_name.text().empty())
    {
        std::vector<std::string> items(model.items.items().begin(), model.items.items().end());
        items[*selected] = model.dialog_name.text();
        check(model.items.set_items(std::move(items)));
        check(model.items.set_selected(selected));
    }
    model.dialog.close();
    model.dialog_name.set_focused(false);
    model.ok.set_focused(false);
    model.cancel.set_focused(false);
    model.items.set_focused(true);
}

}  // namespace

int main(int argc, char** argv)
{
    if (argc != 2)
    {
        std::cerr << "Usage: xix_widgets /path/to/font.ttf\n";
        return 1;
    }
    try
    {
        const auto source = require(xix::font_source_t::load(argv[1]));
        // Text fields measure text while handling events, so the font is created before the program.
        const auto font = require(xix::font_t::create(source, 16));
        auto dialog = require(xix::modal_t::create({ .title = "Rename", .extent = { 360, 160 } }));
        const auto area = [](const char* id) { return xix::layout::area_of(screen_layout(), id); };
        model_t model{
            .items = require(
                xix::list_box_t::create({ .bounds = { { 20, 20 }, { 300, 300 } },
                                          .items = { "Apple", "Banana", "Cherry", "Date", "Elderberry", "Fig", "Grape" },
                                          .selected = 0,
                                          .layout = area("items") })),
            .new_item = require(xix::text_field_t::create(
                font, { .placeholder = "New item", .max_length = 40, .layout = area("new_item") })),
            .add = require(xix::button_t::create({ .label = "Add", .layout = area("add") })),
            .rename = require(xix::button_t::create({ .label = "Rename...", .layout = area("rename") })),
            .dialog = dialog,
            .dialog_name = require(xix::text_field_t::create(
                font, { .max_length = 40, .layout = dialog.content_layout(dialog_layout(), "name") })),
            .ok = require(xix::button_t::create({ .label = "OK", .layout = dialog.content_layout(dialog_layout(), "ok") })),
            .cancel = require(
                xix::button_t::create({ .label = "Cancel", .layout = dialog.content_layout(dialog_layout(), "cancel") })),
        };
        xix::program_t<model_t, xix::event_t, xix::font_t> app{
            .initial_model = std::move(model),
            .to_message = [](const xix::event_t& event) -> std::optional<xix::event_t> { return event; },
            .update = [](model_t model, const xix::event_t& event) -> xix::transition_t<model_t>
            {
                const auto blocked = model.dialog.handle_event(event);
                check(blocked);
                if (model.dialog.is_open() || std::holds_alternative<xix::window_resized_t>(event))
                {
                    deliver(event, model.dialog_name, model.ok, model.cancel);
                    if (model.ok.clicked() || model.dialog_name.submitted())
                    {
                        close_dialog(model, true);
                    }
                    else if (model.cancel.clicked())
                    {
                        close_dialog(model, false);
                    }
                }
                if (!*blocked)
                {
                    deliver(event, model.items, model.new_item, model.add, model.rename);
                    if (model.add.clicked() || model.new_item.submitted())
                    {
                        add_item(model);
                    }
                    if (model.rename.clicked() || model.items.chosen())
                    {
                        open_dialog(model);
                    }
                }
                const bool text_input = model.new_item.wants_text_input() || model.dialog_name.wants_text_input();
                std::optional<bool> toggle;
                if (text_input != model.text_input)
                {
                    model.text_input = text_input;
                    toggle = text_input;
                }
                return { .model = std::move(model), .text_input = toggle };
            },
            .view =
                [](const model_t& model, const xix::font_t& font)
            {
                xix::scene_t scene{ xix::clear({ 18, 22, 28 }) };
                append(scene, model.items.view(font), model.new_item.view(), model.add.view(font), model.rename.view(font));
                if (model.dialog.is_open())
                {
                    append(
                        scene,
                        model.dialog.view(font),
                        model.dialog_name.view(),
                        model.ok.view(font),
                        model.cancel.view(font));
                }
                return scene;
            },
            .load_assets = [font](xix::asset_loader_t&) -> xix::result_t<xix::font_t> { return font; }
        };
        const auto result = xix::run(std::move(app), { .title = "xix widgets", .extent = { 640, 400 } });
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
