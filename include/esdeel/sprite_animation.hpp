#pragma once

#include <cmath>
#include <esdeel/types.hpp>

namespace esdeel
{

enum class sprite_direction_t
{
    south,
    southwest,
    west,
    northwest,
    north,
    northeast,
    east,
    southeast
};

class sprite_animation_t
{
public:
    static auto create(extent_t<int> frame_extent, int frames_per_direction, double frames_per_second)
        -> result_t<sprite_animation_t>
    {
        if (frame_extent.width <= 0 || frame_extent.height <= 0 || frames_per_direction <= 0)
        {
            return error({ "create sprite animation", "Frame dimensions and frame count must be positive" });
        }
        if (!std::isfinite(frames_per_second) || frames_per_second <= 0)
        {
            return error({ "create sprite animation", "Frame rate must be finite and positive" });
        }
        return sprite_animation_t{ frame_extent, frames_per_direction, frames_per_second };
    }

    auto advance(std::chrono::duration<double> elapsed) -> result_t<>
    {
        if (!std::isfinite(elapsed.count()) || elapsed.count() < 0)
        {
            return error({ "advance sprite animation", "Elapsed time must be finite and nonnegative" });
        }
        const auto frames = elapsed.count() * frames_per_second_;
        if (!std::isfinite(frames))
        {
            return error({ "advance sprite animation", "Elapsed time exceeds the supported range" });
        }
        // Reduce long ticks before adding them to preserve a bounded animation phase.
        phase_ = std::fmod(phase_ + std::fmod(frames, frame_count_), frame_count_);
        return {};
    }

    auto set_direction(sprite_direction_t direction) -> result_t<>
    {
        const auto row = static_cast<int>(direction);
        if (row < 0 || row >= 8)
        {
            return error({ "set sprite direction", "Direction must identify one of the eight sprite rows" });
        }
        direction_ = direction;
        return {};
    }

    auto direction() const noexcept -> sprite_direction_t { return direction_; }
    auto frame() const noexcept -> int { return static_cast<int>(phase_); }
    auto frames_per_second() const noexcept -> double { return frames_per_second_; }

    auto source_rectangle() const noexcept -> rectangle_t<float>
    {
        return {
            { static_cast<float>(frame()) * static_cast<float>(frame_extent_.width),
              static_cast<float>(direction_) * static_cast<float>(frame_extent_.height) },
            { static_cast<float>(frame_extent_.width), static_cast<float>(frame_extent_.height) }
        };
    }

    auto sheet_extent() const noexcept -> extent_t<float>
    {
        return { static_cast<float>(frame_extent_.width) * static_cast<float>(frame_count_),
                 static_cast<float>(frame_extent_.height) * 8.0F };
    }

private:
    sprite_animation_t(extent_t<int> frame_extent, int frame_count, double frames_per_second)
        : frame_extent_(frame_extent), frame_count_(frame_count), frames_per_second_(frames_per_second)
    {
    }

    extent_t<int> frame_extent_;
    int frame_count_;
    double frames_per_second_;
    double phase_{};
    sprite_direction_t direction_{ sprite_direction_t::south };
};

}  // namespace esdeel
