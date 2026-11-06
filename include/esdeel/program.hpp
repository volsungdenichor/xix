#pragma once

#include <chrono>
#include <esdeel/detail/runtime.hpp>
#include <expected>
#include <functional>
#include <optional>
#include <thread>
#include <type_traits>
#include <utility>
#include <variant>

namespace esdeel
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
    using load_assets_t = std::function<std::expected<assets_type, error_t>(asset_loader_t&)>;

    model_type initial_model;
    to_message_t to_message;
    update_t update;
    view_t view;
    load_assets_t load_assets;
};

template <class Model, class Message, class Assets>
auto run(program_t<Model, Message, Assets> app, const window_options_t& options = {}) -> std::expected<void, error_t>
{
    if (!app.to_message || !app.update || !app.view)
    {
        return std::unexpected(error_t{ "run", "All program callbacks must be provided" });
    }

    auto backend = detail::runtime_t::create(options);
    if (!backend)
    {
        return std::unexpected(backend.error());
    }

    auto loader = backend->make_asset_loader();
    std::optional<Assets> assets;
    if (app.load_assets)
    {
        auto loaded_assets = app.load_assets(loader);
        if (!loaded_assets)
        {
            return std::unexpected(loaded_assets.error());
        }
        assets.emplace(std::move(*loaded_assets));
    }
    else if constexpr (std::is_default_constructible_v<Assets>)
    {
        assets.emplace();
    }
    else
    {
        return std::unexpected(error_t{ "run", "A load_assets callback is required for non-default-constructible assets" });
    }

    auto model = std::move(app.initial_model);
    const auto dispatch = [&](const event_t& input)
    {
        if (auto message = app.to_message(input))
        {
            auto next = app.update(std::move(model), *message);
            model = std::move(next.model);
            if (next.quit)
            {
                return true;
            }
        }
        return std::holds_alternative<quit_requested_t>(input);
    };

    auto previous = std::chrono::steady_clock::now();
    while (true)
    {
        const auto start = std::chrono::steady_clock::now();
        while (auto input = backend->poll_event())
        {
            if (dispatch(*input))
            {
                return {};
            }
        }
        if (dispatch(tick_t{ start - previous }))
        {
            return {};
        }
        previous = start;

        if (auto result = backend->render(app.view(model, *assets)); !result)
        {
            return std::unexpected(result.error());
        }
        std::this_thread::sleep_until(start + options.frame_interval);
    }
}

}  // namespace esdeel
