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

auto is_rectangle(const esdeel::result_t<esdeel::rectangle_t<float>>& result, float x, float y, float width, float height)
    -> bool
{
    return result && result->location.x == x && result->location.y == y && result->extent.width == width
        && result->extent.height == height;
}
}

int main()
{
    using namespace std::chrono_literals;
    using esdeel::sprite_frame_t;
    const std::vector<sprite_frame_t> south{
        { { { 10, 70 }, { 12, 16 } }, 100ms },
        { { { 42, 3 }, { 20, 8 } }, 200ms },
        { { { 1, 120 }, { 7, 9 } }, 300ms }
    };
    const std::vector<sprite_frame_t> north{
        { { { 200, 8 }, { 5, 6 } }, 400ms },
        { { { 16, 50 }, { 9, 10 } }, 800ms }
    };
    esdeel::sprite_animation_t animation;
    check(!animation.frame() && !animation.source_rectangle() && !animation.advance(1ms),
          "playback requires a selected animation");
    check(animation.register_animation("walk.south", south).has_value(), "arbitrary frames can be registered");
    check(animation.register_animation("walk.north", north).has_value(), "multiple animations can be registered");
    check(!animation.frame(), "registration does not implicitly start playback");
    check(animation.play("walk.south").has_value(), "registered animation can be selected");
    check(animation.frame() == 0 && is_rectangle(animation.source_rectangle(), 10, 70, 12, 16),
          "playback starts at the first arbitrary rectangle");
    check(animation.advance(50ms).has_value() && animation.frame() == 0, "partial frame retains current rectangle");
    check(animation.advance(50ms).has_value() && animation.frame() == 1, "partial ticks accumulate");
    check(is_rectangle(animation.source_rectangle(), 42, 3, 20, 8), "next frame uses its own rectangle");
    check(animation.advance(199ms).has_value() && animation.frame() == 1, "frame duration controls playback");
    check(animation.advance(1ms).has_value() && animation.frame() == 2, "frame advances at its duration");
    check(animation.advance(300ms).has_value() && animation.frame() == 0, "playback loops");
    check(animation.advance(1250ms).has_value() && animation.frame() == 0, "multi-cycle tick retains remainder");
    check(animation.advance(50ms).has_value() && animation.frame() == 1, "remainder accumulates after multi-cycle tick");
    check(animation.advance(100ms).has_value(), "half of the second frame elapses");
    check(animation.play("walk.north").has_value() && animation.frame() == 1
              && is_rectangle(animation.source_rectangle(), 16, 50, 9, 10),
          "switching animation preserves the frame index");
    check(animation.advance(399ms).has_value() && animation.frame() == 1,
          "switching animation preserves fractional frame progress");
    check(animation.play("walk.north").has_value() && animation.advance(1ms).has_value() && animation.frame() == 0,
          "reselecting the same animation does not restart it");
    check(!animation.play("missing") && animation.frame() == 0
              && is_rectangle(animation.source_rectangle(), 200, 8, 5, 6),
          "unknown animation leaves playback unchanged");
    check(animation.play("walk.south").has_value() && animation.advance(300ms).has_value()
              && animation.frame() == 2 && animation.advance(150ms).has_value()
              && animation.play("walk.north").has_value() && animation.frame() == 0,
          "switching to a shorter sequence wraps the frame index");
    check(animation.advance(199ms).has_value() && animation.frame() == 0
              && animation.advance(1ms).has_value() && animation.frame() == 1,
          "switching to a shorter sequence retains fractional frame progress");

    auto copy = animation;
    check(copy.advance(800ms).has_value() && copy.frame() == 0 && animation.frame() == 1,
          "copies have independent playback state");

    const auto nan = std::numeric_limits<double>::quiet_NaN();
    const auto infinity = std::numeric_limits<double>::infinity();
    check(!animation.register_animation("", south), "empty name is rejected");
    check(!animation.register_animation("walk.south", south), "duplicate name is rejected");
    check(!animation.register_animation("empty", {}), "empty sequence is rejected");
    check(!animation.register_animation("partly-invalid", { south[0], { { { 0, 0 }, { 1, 1 } }, 0ms } })
              && !animation.play("partly-invalid"),
          "invalid later frame does not register a partial sequence");
    for (const auto duration : { 0.0, -1.0, nan, infinity })
    {
        check(!animation.register_animation("invalid", { { { { 0, 0 }, { 1, 1 } }, std::chrono::duration<double>{ duration } } }),
              "invalid duration is rejected");
    }
    const double max = std::numeric_limits<double>::max();
    check(!animation.register_animation("overflow", {
              { { { 0, 0 }, { 1, 1 } }, std::chrono::duration<double>{ max } },
              { { { 0, 0 }, { 1, 1 } }, std::chrono::duration<double>{ max } }
          }), "overflowing cycle duration is rejected");
    for (const auto rectangle : {
             esdeel::rectangle_t<float>{ { -1, 0 }, { 1, 1 } },
             esdeel::rectangle_t<float>{ { 0, -1 }, { 1, 1 } },
             esdeel::rectangle_t<float>{ { 0, 0 }, { 0, 1 } },
             esdeel::rectangle_t<float>{ { 0, 0 }, { 1, -1 } },
             esdeel::rectangle_t<float>{ { static_cast<float>(nan), 0 }, { 1, 1 } },
             esdeel::rectangle_t<float>{ { 0, 0 }, { 1, static_cast<float>(infinity) } }
         })
    {
        check(!animation.register_animation("invalid", { { rectangle, 1s } }), "invalid rectangle is rejected");
    }
    for (const auto elapsed : { -1.0, nan, infinity })
    {
        check(!animation.advance(std::chrono::duration<double>{ elapsed }) && animation.frame() == 1,
              "invalid tick leaves playback unchanged");
    }
    check(animation.advance(0ms).has_value() && animation.frame() == 1, "zero elapsed time preserves state");
    check(animation.advance(std::chrono::duration<double>{ max }).has_value(), "large finite ticks are supported");
    check(animation.register_animation("valid-after-failure", south).has_value(),
          "failed registrations do not reserve names");

    esdeel::sprite_animation_t boundary;
    check(boundary.register_animation("boundary", south).has_value() && boundary.play("boundary").has_value()
              && boundary.advance(99ms).has_value() && boundary.frame() == 0,
          "rounding tolerance does not advance measurably early");
    esdeel::sprite_animation_t small_ticks;
    check(small_ticks.register_animation("small-ticks", south).has_value() && small_ticks.play("small-ticks").has_value(),
          "small-tick animation starts");
    for (int i = 0; i < 1000; ++i)
    {
        check(small_ticks.advance(100us).has_value(), "small tick is accepted");
    }
    check(small_ticks.frame() == 1, "many small ticks reach the frame boundary");
    esdeel::sprite_animation_t mixed_durations;
    check(mixed_durations.register_animation("mixed", {
              { { { 0, 0 }, { 1, 1 } }, std::chrono::duration<double>{ 1e-100 } },
              { { { 1, 0 }, { 1, 1 } }, std::chrono::duration<double>{ 1e100 } }
          }).has_value()
              && mixed_durations.play("mixed").has_value()
              && mixed_durations.advance(std::chrono::duration<double>{ 5e-101 }).has_value()
              && mixed_durations.frame() == 0,
          "rounding tolerance respects very short frames in long cycles");
    return failures == 0 ? 0 : 1;
}
