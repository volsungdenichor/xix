# esdeel

A small C++23 library for Elm-like SDL 3.4 applications. This is a starter
architecture, not a complete Elm runtime.

## Model / message / update / view

- `Model` is application-owned state; `Message` is an application-owned type
  (for example, an enum or `std::variant`).
- `to_message(event)` maps input to an optional message.
- `update(Model, const Message&)` returns a new `transition<Model>`,
  optionally requesting termination.
- `view(const Model&, const Assets&)` returns a `scene_t` containing ordered drawing operations.
- `run(program, window_options)` owns the SDL window, renderer, event loop,
  and resource cleanup. It returns `std::expected<void, esdeel::error_t>`.

Keep update and view pure: SDL side effects belong to the runtime. Public
headers do not require SDL headers. See [the counter example](examples/counter.cpp)
for a complete program using `<esdeel/esdeel.hpp>`.

`Assets` is a third `program_t` template parameter, defaulting to
`std::monostate`. A `load_assets(asset_loader_t&)` callback can load assets
once, after the renderer is created and before the first frame. Its errors are
returned from `run()` for the application to handle. If no callback is provided,
`Assets` must be default-constructible. Assets are passed separately to `view`
and are destroyed by the application before its runtime.

The initial rendering vocabulary is clearing, rectangles, points, lines,
textures, and text. Input covers quit requests, keyboard changes, pointer movement,
window resizing, and a steady-clock tick per frame. Keycodes use SDL3's numeric
values; ordinary character keys use their character values. Unmapped SDL events
are ignored. Quit/window-close requests are delivered to `to_message` and then
always terminate the loop. Callback exceptions propagate while RAII cleans up.

Call `run` on the main thread, with only one esdeel runtime active at a time.
esdeel balances its SDL video initialization reference without globally calling
`SDL_Quit`, so existing SDL initialization remains intact. The default minimum
frame interval is 16 ms (roughly a 60 Hz cap); ticks report actual elapsed time.
There is no command/effect system or subscription API yet.

## Drawing

`scene_t::operations` is an ordered list of
`std::function<std::expected<void, error_t>(drawing_context_t&)>` callables.
The runtime executes them in order and presents only after all succeed.
There is no separate background field or automatic clearing: begin each frame
with `clear(color)` unless every pixel will be overwritten. SDL does not
guarantee preservation of the previous frame's backbuffer after presentation.

```cpp
esdeel::scene_t view(const model_t& model, const std::monostate&)
{
    return { .operations = {
        esdeel::clear({ 24, 28, 36 }),
        esdeel::fill_rectangle({
            { model.x, model.y }, { 60, 60 }, { 80, 180, 240 }
        }),
        esdeel::outline_rectangle({ { 10, 10 }, { 80, 40 } }, { 255, 255, 255 }),
        esdeel::draw_point({ 50, 50 }, { 255, 100, 100 }),
        esdeel::draw_line({ 0, 0 }, { 100, 100 }, { 255, 255, 255 })
    } };
}
```

The factories capture their arguments by value. Custom operations can compose
the context's drawing methods without
modifying the runtime:

```cpp
esdeel::drawing_operation_t marker(esdeel::point_t<float> position)
{
    return [position](esdeel::drawing_context_t& context)
        -> std::expected<void, esdeel::error_t>
    {
        return context.fill_rectangle({ position, { 8, 8 }, { 255, 100, 100 } });
    };
}
```

### Two-phase assets

Load source objects before constructing the program, without creating a window
or initializing SDL_ttf:

```cpp
auto image = esdeel::image_source_t::load("assets/image.png");
auto font = esdeel::font_source_t::load("assets/font.ttf");
// Handle each source-loading error before capturing the successful sources.
```

`image_source_t` owns decoded image pixels; `font_source_t` owns font-file bytes.
Both are opaque, copyable objects, independent of any renderer. In the program's
`load_assets` callback, materialize resources with
`loader.create_texture(image_source)` and
`loader.create_font(font_source, point_size)`. These calls return `std::expected`
and do not reread the files. A source can be reused for multiple resources or
multiple runs; one font source can produce fonts at different point sizes.
Source loading and materialization failures can therefore be handled separately.
The previous `load_texture(path)` and `load_font(path, size)` methods are replaced
by this API.

Materializing an image returns an opaque, copyable `texture_t`.
`texture.extent()` returns its pixel dimensions directly as `extent_t<float>`.
The texture must not be moved-from; this precondition is asserted in debug builds.
Draw the full texture with `draw_texture(texture, destination)`, or crop a
source region in pixel coordinates with
`draw_texture(texture, source, destination)`. Source regions must be within
the texture bounds. SDL types stay private to the implementation. SDL 3.4's
built-in loader accepts BMP and PNG images; other formats require an
image-loading library outside esdeel. Texture handles retain their renderer and
window until the last copy is released, even after `run` returns. Release them
on the main thread.

### Fonts and text

Materialize a font once in `load_assets` with
`loader.create_font(font_source, 24.0F)`. The point size must be finite and
positive. The result is an expected, opaque, copyable `font_t`; store it in your
asset type alongside textures. TrueType and OpenType support is provided by
SDL_ttf and FreeType, without exposing either library's types publicly.

```cpp
// In view(model, assets):
scene.push_back(esdeel::draw_text(
    assets.font, "Count: " + std::to_string(model.count),
    { 20, 20 }, { 255, 255, 255 }));
```

`draw_text(font, text, location, color)` draws one UTF-8 line at its native font
size, with `location` specifying the upper-left corner. It supports
anti-aliasing and alpha blending. The factory captures the string and font by
value; the same method is available on `drawing_context_t` for custom operations.
Empty text is a no-op; invalid locations and moved-from font handles return
errors. Loading and rendering errors propagate through `run()` unchanged.
Font handles retain their source bytes and stream, so destroying the source
object does not invalidate a materialized font. Font handles keep SDL_ttf
initialized until the last copy is destroyed, and
balance initialization without disrupting external SDL_ttf users. Load, draw,
and release fonts on the main thread, like other SDL resources.

This initial implementation rasterizes text and creates a temporary texture
for each draw; it does not cache glyphs or text, wrap lines, or expose font styles.
Install SDL_ttf with HarfBuzz support if you need complex-script shaping.

### Sprite animation

`sprite_animation_t` is a renderer-independent registry and playback state.
Register named sequences of source rectangles and per-frame durations; frames
can have different sizes, durations, and positions anywhere in a texture.
The application chooses names and builds sequences appropriate to its assets:

```cpp
using namespace std::chrono_literals;
esdeel::sprite_animation_t animation;
// Check each result; registration does not start playback.
animation.register_animation("walk.south", {
    { { { 0, 0 }, { 48, 48 } }, 100ms },
    { { { 48, 0 }, { 48, 48 } }, 150ms }
});
animation.register_animation("walk.north", {
    { { { 10, 96 }, { 48, 48 } }, 100ms }
});
animation.play("walk.south");
// In update, check errors from animation.advance(tick.elapsed) and, when needed,
// animation.play("walk.north").
// In view, check the result before drawing:
auto source = animation.source_rectangle();
if (source) {
    scene.push_back(esdeel::draw_texture(
        assets.sprites, *source, { { 350, 100 }, { 48, 48 } }));
} else {
    // Handle source.error().
}
```

Keep animation state in the model and the texture in assets. Playback loops and
accumulates fractional frame time, including ticks spanning multiple frames or
cycles. Switching sequences preserves the frame index (wrapped to the new frame
count) and fractional progress through that frame. Playing the current sequence
again does not restart it. Names must be nonempty and unique, sequences must
contain frames with finite nonnegative coordinates, finite positive sizes, and
finite positive durations, and elapsed time must be finite and nonnegative.
Invalid operations leave playback and registration unchanged. Selecting an
unknown name or accessing playback before `play()` returns an error. Texture
bounds are validated when drawing.

The counter example builds eight named walking sequences from the rows of
`/home/krzysiek/Anim.bmp` (192x384, four frames per row in the order
**S, SW, W, NW, N, NE, E, SE**).
Arrow keys select directions; holding two perpendicular arrows selects a diagonal.
Opposite keys cancel on their axis, and releasing all keys retains the last facing.
The sprite animates continuously in place; the original counter controls remain.
Pass FPS as an optional argument, e.g. `esdeel_counter 12` (default: 10 FPS).
The example also needs its existing Lenna image and DejaVu font files.

The context borrows the runtime's renderer and is neither copyable nor movable.
Use it only during an operation; do not retain a pointer or reference to it.
Capture model data by value and keep operations drawing-only so constructing
a scene remains pure. `std::function` requires copyable captures.

Empty callables are rejected before executing any operations. Geometry is
validated when each drawing method is called, so earlier drawing may already
have occurred when a later operation fails; the failed frame is not presented.
Custom operations must propagate drawing errors. Exceptions propagate while
RAII releases SDL resources. Adding new backend capabilities still requires
extending the context, but composing existing ones does not.

## Build

Requires CMake 3.25+, a compiler and standard library supporting C++23
`std::expected` (e.g. GCC 13+), SDL 3.4.x or a later SDL3 release, and SDL_ttf 3.2+.

With SDL3 and SDL_ttf installed and discoverable through `CMAKE_PREFIX_PATH`:

```sh
cmake --preset dev
cmake --build --preset dev -j
ctest --preset dev
```

Alternatively, explicitly download SHA-256-verified SDL 3.4.0 and SDL_ttf 3.2.2
release archives (requires network access, SDL's platform development dependencies,
and FreeType development files, e.g. `libfreetype-dev` on Debian/Ubuntu):

```sh
cmake --preset dev-fetch
cmake --build --preset dev-fetch -j
ctest --preset dev-fetch
./build/dev-fetch/examples/esdeel_counter
```

Space adds a square, Backspace removes one, and Escape exits.
`ESDEEL_FETCH_SDL_TTF` can also fetch SDL_ttf independently of SDL3. Fetched
SDL_ttf uses installed FreeType and discovers optional HarfBuzz and plutosvg.
Tests use SDL's dummy video driver and software renderer; no display is needed.
Text tests discover DejaVu Sans or Arial; on other systems configure
`-DESDEEL_TEST_FONT=/path/to/font.ttf` with an installed TrueType font.
Building SDL on Linux still normally requires X11 or Wayland development
libraries; see [SDL's dependency list](https://wiki.libsdl.org/SDL3/README-linux#build-dependencies).
For headless-only validation without those libraries, configure with
`cmake --preset dev-fetch -DSDL_UNIX_CONSOLE_BUILD=ON`. That SDL build is not
suitable for the interactive desktop example.

## Consume

As a subdirectory:

```cmake
add_subdirectory(path/to/esdeel)
target_link_libraries(my_app PRIVATE esdeel::esdeel)
```

Or install and use the exported package:

```sh
cmake --install build/dev --prefix "$PWD/install"
```

```cmake
find_package(esdeel 0.1 CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE esdeel::esdeel)
```

The installed package also requires a discoverable SDL3 CMake package.
When downloading SDL, installation of its development artifacts defaults on.
If you disable `SDL_INSTALL`, provide a separate installed SDL3 package for
downstream consumers.
`ESDEEL_BUILD_EXAMPLES` defaults on only for standalone builds. Tests use CTest's
`BUILD_TESTING` option and are added only for standalone builds.

## Layout

```text
cmake/           Installed package configuration
include/esdeel/  Public API and internal runtime declarations
src/            SDL implementation
examples/       Counter application
tests/          Pure-function and headless runtime checks
```
