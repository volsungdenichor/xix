#pragma once

#include <chrono>
#include <xix/detail/runtime.hpp>
#include <expected>
#include <functional>
#include <optional>
#include <thread>
#include <type_traits>
#include <utility>
#include <variant>

namespace xix
{

template <class Model, class Message, class Assets = std::monostate>
struct program_t
{
    using model_type = Model;
    using message_type = Message;
    using assets_type = Assets;
    using to_message_t = std::function<std::optional<message_type>(const event_t&)>;
    using update_t = std::function<transition_t<model_type>(model_type, const message_type&)>;
    using view_t = std::function<scene_t(const model_type&, const assets_type&)>;
    using load_assets_t = std::function<result_t<assets_type>(asset_loader_t&)>;

    model_type initial_model;
    to_message_t to_message;
    update_t update;
    view_t view;
    load_assets_t load_assets;
};

template <class Model, class Message, class Assets>
auto run(program_t<Model, Message, Assets> app, const window_options_t& options = {}) -> result_t<>
{
    if (!app.to_message || !app.update || !app.view)
    {
        return error(error_t{ "run", "All program callbacks must be provided" });
    }

    auto backend = detail::runtime_t::create(options);
    if (!backend)
    {
        return error(backend.error());
    }

    auto loader = backend->make_asset_loader();
    std::optional<Assets> assets;
    if (app.load_assets)
    {
        auto loaded_assets = app.load_assets(loader);
        if (!loaded_assets)
        {
            return error(loaded_assets.error());
        }
        assets.emplace(std::move(*loaded_assets));
    }
    else if constexpr (std::is_default_constructible_v<Assets>)
    {
        assets.emplace();
    }
    else
    {
        return error(error_t{ "run", "A load_assets callback is required for non-default-constructible assets" });
    }

    auto model = std::move(app.initial_model);
    const auto dispatch = [&](const event_t& input) -> result_t<bool>
    {
        if (auto message = app.to_message(input))
        {
            auto next = app.update(std::move(model), *message);
            model = std::move(next.model);
            if (next.quit)
            {
                return true;
            }
            if (next.text_input)
            {
                if (auto result = backend->set_text_input(*next.text_input); !result)
                {
                    return error(result.error());
                }
            }
        }
        return std::holds_alternative<quit_requested_t>(input);
    };

    auto previous = std::chrono::steady_clock::now();
    while (true)
    {
        while (true)
        {
            auto input = backend->poll_event();
            if (!input)
            {
                return error(input.error());
            }
            if (!*input)
            {
                break;
            }
            auto result = dispatch(**input);
            if (!result)
            {
                return error(result.error());
            }
            if (*result)
            {
                return {};
            }
        }
        const auto start = std::chrono::steady_clock::now();
        if (backend->is_backgrounded())
        {
            previous = start;
            std::this_thread::sleep_for(std::chrono::milliseconds{ 16 });
            continue;
        }
        if (backend->is_resumed())
        {
            previous = start;
        }
        auto result = dispatch(tick_t{ start - previous });
        if (!result)
        {
            return error(result.error());
        }
        if (*result)
        {
            return {};
        }
        previous = start;

        if (auto result = backend->render(app.view(model, *assets)); !result)
        {
            return error(result.error());
        }
        std::this_thread::sleep_until(start + options.frame_interval);
    }
}

}  // namespace xix
