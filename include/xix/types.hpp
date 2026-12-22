#pragma once

#include <chrono>
#include <cstdint>
#include <expected>
#include <functional>
#include <iostream>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace xix
{

enum class platform_t
{
    desktop,
    android
};

auto current_platform() -> platform_t;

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

// SDL3 keycode values for keys that xix widgets handle.
namespace keycodes
{
inline constexpr std::uint32_t backspace = 0x00000008;
inline constexpr std::uint32_t tab = 0x00000009;
inline constexpr std::uint32_t enter = 0x0000000d;
inline constexpr std::uint32_t escape = 0x0000001b;
inline constexpr std::uint32_t space = 0x00000020;
inline constexpr std::uint32_t del = 0x0000007f;
inline constexpr std::uint32_t home = 0x4000004a;
inline constexpr std::uint32_t page_up = 0x4000004b;
inline constexpr std::uint32_t end = 0x4000004d;
inline constexpr std::uint32_t page_down = 0x4000004e;
inline constexpr std::uint32_t right = 0x4000004f;
inline constexpr std::uint32_t left = 0x40000050;
inline constexpr std::uint32_t down = 0x40000051;
inline constexpr std::uint32_t up = 0x40000052;
inline constexpr std::uint32_t keypad_enter = 0x40000058;
}  // namespace keycodes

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

struct pointer_button_changed_t
{
    std::uint8_t button{};
    bool pressed{};
    std::uint8_t clicks{};
    point_t<float> location{};
};

struct pointer_scrolled_t
{
    point_t<float> delta{};
    point_t<float> location{};
};

struct text_input_t
{
    std::string text;
};

struct text_editing_t
{
    std::string text;
    int start{};
    int length{};
};

enum class touch_phase_t
{
    down,
    up,
    moved,
    canceled
};

struct touch_t
{
    std::uint64_t device{};
    std::uint64_t finger{};
    touch_phase_t phase{};
    point_t<float> location{};
    float pressure{};
};

struct window_resized_t
{
    extent_t<float> extent{};
};

struct window_focus_changed_t
{
    bool focused{};
};

struct window_safe_area_t
{
    rectangle_t<float> area{};
    extent_t<float> window_extent{};
};

struct tick_t
{
    std::chrono::duration<double> elapsed{};
};

using event_t =
    std::variant<quit_requested_t, key_changed_t, pointer_moved_t, pointer_button_changed_t, pointer_scrolled_t,
                 text_input_t, text_editing_t, touch_t, window_resized_t, window_focus_changed_t, window_safe_area_t,
                 tick_t>;

struct window_options_t
{
    std::string title{ "xix" };
    extent_t<int> extent{ 800, 600 };
    bool resizable{ true };
    std::chrono::milliseconds frame_interval{ 16 };
    bool text_input{ false };
};

template <class Model>
struct transition_t
{
    Model model;
    bool quit{ false };
    std::optional<bool> text_input{};
};

}  // namespace xix
