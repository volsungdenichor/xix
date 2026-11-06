#pragma once

#include <chrono>
#include <esdeel/detail/runtime.hpp>
#include <expected>
#include <functional>
#include <optional>
#include <thread>
#include <utility>

namespace esdeel
{

template <class Model, class Message>
struct program_t
{
    using model_type = Model;
    using message_type = Message;
    using to_message_t = std::function<std::optional<message_type>(const event_t&)>;
    using update_t = std::function<transition_t<model_type>(model_type, const message_type&)>;
    using view_t = std::function<scene_t(const model_type&)>;

    model_type initial_model;
    to_message_t to_message;
    update_t update;
    view_t view;
};

template <class Model, class Message>
auto run(program_t<Model, Message> app, const window_options_t& options = {}) -> std::expected<void, error_t>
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

        if (auto result = backend->render(app.view(model)); !result)
        {
            return std::unexpected(result.error());
        }
        std::this_thread::sleep_until(start + options.frame_interval);
    }
}

}  // namespace esdeel
