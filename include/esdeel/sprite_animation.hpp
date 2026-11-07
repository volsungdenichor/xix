#pragma once

#include <algorithm>
#include <cmath>
#include <esdeel/types.hpp>
#include <limits>
#include <map>
#include <optional>
#include <string_view>
#include <utility>

namespace esdeel
{

struct sprite_frame_t
{
    rectangle_t<float> rectangle;
    std::chrono::duration<double> duration;
};

class sprite_animation_t
{
public:
    auto register_animation(std::string name, std::vector<sprite_frame_t> frames) -> result_t<>
    {
        if (name.empty())
        {
            return error({ "register sprite animation", "Animation name must not be empty" });
        }
        if (animations_.contains(name))
        {
            return error({ "register sprite animation", "Animation name is already registered" });
        }
        if (frames.empty())
        {
            return error({ "register sprite animation", "Animation must contain at least one frame" });
        }
        double cycle_duration{};
        for (const auto& frame : frames)
        {
            const auto& rectangle = frame.rectangle;
            if (!std::isfinite(rectangle.location.x) || !std::isfinite(rectangle.location.y)
                || !std::isfinite(rectangle.extent.width) || !std::isfinite(rectangle.extent.height)
                || rectangle.location.x < 0 || rectangle.location.y < 0
                || rectangle.extent.width <= 0 || rectangle.extent.height <= 0)
            {
                return error({ "register sprite animation", "Frame coordinates must be finite and nonnegative and sizes must be finite and positive" });
            }
            if (!std::isfinite(frame.duration.count()) || frame.duration.count() <= 0)
            {
                return error({ "register sprite animation", "Frame durations must be finite and positive" });
            }
            cycle_duration += frame.duration.count();
            if (!std::isfinite(cycle_duration))
            {
                return error({ "register sprite animation", "Animation duration exceeds the supported range" });
            }
        }
        animations_.emplace(std::move(name), animation_t{ std::move(frames), cycle_duration });
        return {};
    }

    auto play(std::string_view name) -> result_t<>
    {
        const auto animation = animations_.find(name);
        if (animation == animations_.end())
        {
            return error({ "play sprite animation", "Animation is not registered" });
        }
        if (current_ && *current_ == name)
        {
            return {};
        }
        double fraction{};
        if (current_)
        {
            const auto& previous = animations_.at(*current_);
            fraction = elapsed_in_frame_ / previous.frames[frame_].duration.count();
        }
        frame_ %= animation->second.frames.size();
        const auto duration = animation->second.frames[frame_].duration.count();
        elapsed_in_frame_ = std::min(fraction * duration, std::nextafter(duration, 0.0));
        current_ = animation->first;
        return {};
    }

    auto advance(std::chrono::duration<double> elapsed) -> result_t<>
    {
        if (!current_)
        {
            return error({ "advance sprite animation", "No animation is playing" });
        }
        if (!std::isfinite(elapsed.count()) || elapsed.count() < 0)
        {
            return error({ "advance sprite animation", "Elapsed time must be finite and nonnegative" });
        }
        const auto& animation = animations_.at(*current_);
        auto remaining = std::fmod(elapsed.count(), animation.cycle_duration);
        while (remaining > 0)
        {
            const auto duration = animation.frames[frame_].duration.count();
            const auto until_next = duration - elapsed_in_frame_;
            // Account for rounding in cycle reduction and accumulated tick durations.
            const auto tolerance = std::min(
                duration * 1e-12, animation.cycle_duration * (8 * std::numeric_limits<double>::epsilon()));
            if (remaining < until_next && until_next - remaining > tolerance)
            {
                elapsed_in_frame_ += remaining;
                if (elapsed_in_frame_ < duration)
                {
                    break;
                }
                remaining = 0;
            }
            else
            {
                remaining = std::max(0.0, remaining - until_next);
            }
            frame_ = (frame_ + 1) % animation.frames.size();
            elapsed_in_frame_ = 0;
        }
        return {};
    }

    auto frame() const -> result_t<std::size_t>
    {
        if (!current_)
        {
            return error({ "get sprite animation frame", "No animation is playing" });
        }
        return frame_;
    }

    auto source_rectangle() const -> result_t<rectangle_t<float>>
    {
        if (!current_)
        {
            return error({ "get sprite animation rectangle", "No animation is playing" });
        }
        return animations_.at(*current_).frames[frame_].rectangle;
    }

private:
    struct animation_t
    {
        std::vector<sprite_frame_t> frames;
        double cycle_duration;
    };

    std::map<std::string, animation_t, std::less<>> animations_;
    std::optional<std::string> current_;
    std::size_t frame_{};
    double elapsed_in_frame_{};
};

}  // namespace esdeel
