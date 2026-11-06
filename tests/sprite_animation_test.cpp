#include <esdeel/esdeel.hpp>

#include <iostream>
#include <limits>

namespace
{
int failures{};

void check(bool condition, const char* description)
{
    if (!condition)
    {
        std::cerr << "FAIL: " << description << '\n';
        ++failures;
    }
}
}

int main()
{
    using namespace std::chrono_literals;
    using direction_t = esdeel::sprite_direction_t;

    auto animation = esdeel::sprite_animation_t::create({ 48, 48 }, 4, 8);
    check(animation.has_value(), "valid sprite animation is created");
    if (!animation)
    {
        return 1;
    }
    check(animation->frame() == 0 && animation->direction() == direction_t::south, "animation starts at south frame zero");
    check(animation->frames_per_second() == 8, "animation uses the configured frame rate");
    const auto sheet = animation->sheet_extent();
    check(sheet.width == 192 && sheet.height == 384, "animation describes the expected sheet extent");
    check(animation->advance(62.5ms).has_value() && animation->frame() == 0, "partial tick retains the current frame");
    check(animation->advance(62.5ms).has_value() && animation->frame() == 1, "partial ticks accumulate to one frame");
    check(animation->advance(250ms).has_value() && animation->frame() == 3, "a long tick advances multiple frames");
    check(animation->advance(125ms).has_value() && animation->frame() == 0, "last frame wraps to the first");
    check(animation->advance(1062.5ms).has_value() && animation->frame() == 0, "multiple cycles retain fractional time");
    check(animation->advance(62.5ms).has_value() && animation->frame() == 1, "remainder survives a multi-cycle tick");

    const direction_t directions[]{
        direction_t::south, direction_t::southwest, direction_t::west, direction_t::northwest,
        direction_t::north, direction_t::northeast, direction_t::east, direction_t::southeast
    };
    for (int row = 0; row < 8; ++row)
    {
        check(animation->set_direction(directions[row]).has_value(), "direction can be selected");
        const auto rectangle = animation->source_rectangle();
        check(
            rectangle.location.x == 48 && rectangle.location.y == static_cast<float>(row * 48)
                && rectangle.extent.width == 48 && rectangle.extent.height == 48,
            "source rectangle selects the current frame in the specified direction row");
        check(animation->frame() == 1, "direction changes preserve animation phase");
    }
    const auto invalid_direction = animation->set_direction(static_cast<direction_t>(8));
    check(!invalid_direction && animation->direction() == direction_t::southeast, "invalid direction preserves state");

    const auto nan = std::numeric_limits<double>::quiet_NaN();
    const auto infinity = std::numeric_limits<double>::infinity();
    for (const auto rate : { 0.0, -1.0, nan, infinity })
    {
        check(!esdeel::sprite_animation_t::create({ 48, 48 }, 4, rate), "invalid frame rates are rejected");
    }
    check(!esdeel::sprite_animation_t::create({ 0, 48 }, 4, 8), "zero frame width is rejected");
    check(!esdeel::sprite_animation_t::create({ 48, -1 }, 4, 8), "negative frame height is rejected");
    check(!esdeel::sprite_animation_t::create({ 48, 48 }, 0, 8), "empty animation is rejected");
    for (const auto elapsed : { -1.0, nan, infinity, std::numeric_limits<double>::max() })
    {
        check(
            !animation->advance(std::chrono::duration<double>{ elapsed }) && animation->frame() == 1,
            "invalid tick is rejected without modifying animation state");
    }
    check(animation->advance(0ms).has_value() && animation->frame() == 1, "zero elapsed time preserves state");
    auto slow = esdeel::sprite_animation_t::create({ 48, 48 }, 4, 2);
    check(slow && slow->advance(250ms).has_value() && slow->frame() == 0, "a different frame rate changes playback timing");
    return failures == 0 ? 0 : 1;
}
