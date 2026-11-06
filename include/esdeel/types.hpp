#pragma once

#include <chrono>
#include <cstdint>
#include <expected>
#include <functional>
#include <iostream>
#include <string>
#include <variant>
#include <vector>

namespace esdeel
{

struct error_t
{
    std::string operation;
    std::string message;

    friend std::ostream& operator<<(std::ostream& os, const error_t& error)
    {
        return os << error.operation << ": " << error.message;
    }
};

template <class T = void>
using result_t = std::expected<T, error_t>;

inline auto error(error_t error)
{
    return std::unexpected{ std::move(error) };
}

template <class T>
inline auto forward_error(result_t<T> result)
{
    return error(result.error());
}

struct color_t
{
    std::uint8_t red{};
    std::uint8_t green{};
    std::uint8_t blue{};
    std::uint8_t alpha{ 255 };
};

template <class T>
struct point_t
{
    T x{};
    T y{};
};

template <class T>
struct extent_t
{
    T width{};
    T height{};
};

template <class T>
struct rectangle_t
{
    point_t<T> location{};
    extent_t<T> extent{};
};

class drawing_context_t;

using drawing_operation_t = std::function<result_t<>(drawing_context_t&)>;

using scene_t = std::vector<drawing_operation_t>;

struct quit_requested_t
{
};

struct key_changed_t
{
    std::uint32_t keycode{};
    bool pressed{};
    bool repeat{};
};

struct pointer_moved_t
{
    point_t<float> location{};
};

struct window_resized_t
{
    extent_t<int> extent{};
};

struct tick_t
{
    std::chrono::duration<double> elapsed{};
};

using event_t = std::variant<quit_requested_t, key_changed_t, pointer_moved_t, window_resized_t, tick_t>;

struct window_options_t
{
    std::string title{ "esdeel" };
    extent_t<int> extent{ 800, 600 };
    bool resizable{ true };
    std::chrono::milliseconds frame_interval{ 16 };
};

template <class Model>
struct transition_t
{
    Model model;
    bool quit{ false };
};

}  // namespace esdeel
