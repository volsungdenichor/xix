# xix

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
  and resource cleanup. It returns `std::expected<void, xix::error_t>`.

Keep update and view pure: SDL side effects belong to the runtime. Public
headers do not require SDL headers. See [the counter example](examples/counter.cpp)
for a complete program using `<xix/xix.hpp>`.

`Assets` is a third `program_t` template parameter, defaulting to
`std::monostate`. A `load_assets(asset_loader_t&)` callback can load assets
once, after the renderer is created and before the first frame. Its errors are
returned from `run()` for the application to handle. If no callback is provided,
`Assets` must be default-constructible. Assets are passed separately to `view`
and are destroyed by the application before its runtime.

The initial rendering vocabulary is clearing, rectangles, points, lines,
textures, and text. Input covers quit requests, keyboard changes, pointer movement, touch,
window resizing, keyboard-focus and safe-area changes, and a steady-clock tick per frame. Keycodes use SDL3's numeric
values; ordinary character keys use their character values. Unmapped SDL events
are ignored. Quit/window-close requests are delivered to `to_message` and then
always terminate the loop. Callback exceptions propagate while RAII cleans up.

Call `run` on the main thread, with only one xix runtime active at a time.
xix balances its SDL video initialization reference without globally calling
`SDL_Quit`, so existing SDL initialization remains intact. The default minimum
frame interval is 16 ms (roughly a 60 Hz cap); ticks report actual elapsed time.
There is no command/effect system or subscription API yet.

`window_focus_changed_t` reports keyboard focus gained or lost by the xix window.
Focus changes do not automatically pause ticks or rendering. Applications can
choose how to respond, including clearing held-key state on focus loss.

Touch events contain device and finger IDs, phase (down, up, moved, or
canceled), pressure, and normalized window coordinates. Coordinates can be
outside 0..1. `window_safe_area_t` gives the safe rectangle and full window
extent in rendering pixels; use it to translate touch coordinates and place
interactive content away from system bars and cutouts. On Android it is sent
at startup, and on all platforms after resize, pixel-size, or safe-area changes.
`window_resized_t` carries the window size in window coordinates (the same as
pointer events). It is the first event polled on every platform and is sent
again after each resize, so layouts can derive from it.

Screen coordinates are `float` everywhere: drawing, pointer input, window and
safe-area extents, layout areas, table geometry and text clip rectangles. Only
`window_options_t::extent` is `int`, because windows are created in whole
pixels. `draw_text_clipped` and `draw_clipped` expand their clip rectangle
outward to whole pixels.
SDL may also synthesize mouse events from touch.

The runtime stops frames when backgrounded and resets the tick clock on
resume. It reports a renderer device reset or loss as an error from `run`:
the application must restart rather than continue using invalid textures.
This does not persist the model: Android can kill a backgrounded process, so
applications needing restoration must save their state separately.

## Drawing

`scene_t::operations` is an ordered list of
`std::function<std::expected<void, error_t>(drawing_context_t&)>` callables.
The runtime executes them in order and presents only after all succeed.
There is no separate background field or automatic clearing: begin each frame
with `clear(color)` unless every pixel will be overwritten. SDL does not
guarantee preservation of the previous frame's backbuffer after presentation.

```cpp
xix::scene_t view(const model_t& model, const std::monostate&)
{
    return { .operations = {
        xix::clear({ 24, 28, 36 }),
        xix::fill_rectangle({
            { model.x, model.y }, { 60, 60 }, { 80, 180, 240 }
        }),
        xix::outline_rectangle({ { 10, 10 }, { 80, 40 } }, { 255, 255, 255 }),
        xix::draw_point({ 50, 50 }, { 255, 100, 100 }),
        xix::draw_line({ 0, 0 }, { 100, 100 }, { 255, 255, 255 })
    } };
}
```

Use `fill_polygon(points, color)` to fill a simple convex or concave polygon.
Points are ordered around the outline in either direction and use rendering
coordinates. The outline closes automatically; a repeated closing point,
consecutive duplicates, and collinear edge points are accepted. Fewer than three
distinct non-collinear points, non-finite coordinates, self-intersections, and
overlapping edges return an error. Holes are not supported. The factory copies
the points, and the same method is available on `drawing_context_t`. This
convenience form triangulates each time it is rendered.

To triangulate once and reuse the result, call `triangulate_polygon(points)`.
It returns `result_t<polygon_t>` without creating a renderer. A polygon model
contains normalized outline vertices and indices in groups of three, accessible
through read-only spans returned by `vertices()` and `indices()`. Copies share
immutable geometry; each span remains valid while a copy of the model owns it.

```cpp
auto shape = xix::triangulate_polygon({ { 0, 0 }, { 40, 0 }, { 20, 30 } });
if (!shape) {
    // Handle shape.error().
}
// After handling errors, reuse *shape in a scene or custom drawing operation:
scene.push_back(xix::fill_polygon(*shape, { 255, 100, 100 }));
```

Both `fill_polygon(*shape, color)` and `context.fill_polygon(*shape, color)`
render the existing triangles without retriangulating. Do not call `vertices()`
or `indices()` on a moved-from model; rendering one returns an error.

`draw_clipped(clip, scene)` draws a nested scene with drawing limited to
`clip`. Nested clips intersect with the enclosing one, which is restored
afterwards. A negative or unrepresentable clip, or an empty operation in the
scene, returns an error.

The factories capture their arguments by value. Custom operations can compose
the context's drawing methods without
modifying the runtime:

```cpp
xix::drawing_operation_t marker(xix::point_t<float> position)
{
    return [position](xix::drawing_context_t& context)
        -> std::expected<void, xix::error_t>
    {
        return context.fill_rectangle({ position, { 8, 8 }, { 255, 100, 100 } });
    };
}
```

### Layout

`xix/layout.hpp` provides a renderer-free layout tree in `xix::layout`. Rows
and columns split their area using `fixed(pixels)`, `percent(value)`,
`flex(weight)` and `min(pixels)` children with an optional gap. `inset(margin, node)`
shrinks a node, and `within(function, node)` lays out content inside a computed
rectangle and clips the descendants to it. Named nodes (`leaf`, `named`) are
registered as areas:

```cpp
using namespace xix::layout;
const auto screen = inset(20, column({ fixed(24, leaf("title")),
                                       flex(leaf("table")),
                                       fixed(24, leaf("status")) }, 8));
auto areas = resolve(screen, resized.extent);  // result_t<areas_t>
```

Percent sizes are taken from the space left after gaps. Flex and min children
share the remainder by weight; `min` counts as weight 1 on top of its minimum.
Sizes are fractional, not rounded; round when pixel-snapped edges matter.
Overconstrained splits shrink
children from the last one backwards. `areas_t::find`/`get` look up an area,
`hit(point)` returns the deepest named area under a pointer, `parent(id)` the
enclosing named area, and `focus_order()` the ids marked `focusable` in
declaration order. Nonfinite or negative areas, gaps, margins and constraint
values, nonpositive flex weights, duplicate ids, empty `within` functions and
invalid content areas return errors. `split_horizontal`,
`split_vertical`, `inset`, `intersect`, `centered` and `contains` are also
available on their own. Resolve the tree on `window_resized_t` and keep the
areas in the model.

### Scrollable table

`table_t` is application-owned state for a read-only table of UTF-8 strings.
Create it with bounds in window coordinates, column titles and widths, and
rows containing exactly one string per column:

```cpp
auto table = xix::table_t::create(
    { .bounds = { { 20, 20 }, { 500, 400 } },
      .columns = { { "Name", 300 }, { "Value", 188 } } },
    { { "Apple", "12" }, { "Pear", "8" } });
// Handle table.error() if creation fails, then store *table in the model.
```

In `to_message`, forward pointer, focus and resize events as messages. In `update`,
pass them to `model.table.handle_event(event)` and handle its error; its boolean
result says whether the table consumed the event. In `view`, append the
operations from `model.table.view(assets.font)` to the scene. The font must
be loaded through `asset_loader_t`. See `examples/table.cpp` for a complete
program; run it with `xix_table /path/to/font.ttf`.

The mouse wheel scrolls vertically over the table; drag or click the scrollbar
to navigate. Click a row to select it and a column header to sort; repeated
header clicks reverse the order. Sorting is stable, case-sensitive lexical
string ordering. `selected_row()` reports an index in the original row vector,
not the sorted display order. `set_rows()` replaces the data, resets selection
and scrolling, and reapplies the current sort. `set_bounds()` supports
resizing and clamps the scroll position. Both methods return errors for invalid
input without changing the table. `table_options_t::metrics`
(`table_metrics_t`) sets the header and row height, scrollbar width and wheel
speed; the look comes from a skin (see below). Content wider than
the table is clipped; horizontal scrolling, editing and touch are not included.

Clicking inside the table gives it keyboard focus and clicking outside removes
it; `focused()` and `set_focused()` let the application manage focus too. A
focused table draws a focus outline (with the default skin) and handles
key presses (including repeats): Up/Down move the selection by one row,
PageUp/PageDown by the number of fully visible rows, and Home/End to the first or
last row, scrolling the selection into view. With no selection, any of these
keys select the first row, except End. Enter, keypad Enter and double clicks
activate the selected row: `activated_row()` returns its source index after
the `handle_event` call that activated it, and is cleared by the next call.
Unhandled keys, key releases and keys pressed while unfocused or in an empty table are not
consumed. `xix::keycodes` names the SDL3 keycodes for these keys. `set_selected_row(row)`
selects a source row (or clears the selection with `std::nullopt`) and scrolls
it into view. A `header_height` of zero hides the header.

To make the table follow the window, set `table_options_t::layout` to a
function mapping the window extent to table bounds (`xix::widget_layout_t`
from `<xix/widget.hpp>`, shared by all widgets). `xix::fill_window(margin)`
and `xix::fill_window(left, top, right, bottom)` fill the window minus margins:

```cpp
auto table = xix::table_t::create(
    { .bounds = { { 20, 20 }, { 500, 400 } },
      .columns = { { "Name", 300 }, { "Value", 188 } },
      .layout = xix::fill_window(20) },
    rows);
```

`handle_event` applies the layout on `window_resized_t`, including the initial
one, and returns `false` so other widgets can also react. Layouts smaller than
the header and scrollbar are enlarged to the smallest usable size; scrolling is
clamped and scrollbar dragging is cancelled. Without a layout, resize events
are ignored and `set_bounds()` remains available for manual layout. `bounds()`
returns the current bounds. The layout returns `result_t`, so errors are
forwarded from `handle_event`. `xix::layout::area_of(tree, "table")` builds a
layout from a named area of a layout tree; `examples/table.cpp` uses one to
place a title, the table and a status line.

Like the button, the table's look is a skin: `view(skin)` takes a
`table_skin_t` with one state-to-paint function per part, similar to CSS rules
for the parts of a widget. Each paint fills its part's box, and an empty
function draws nothing.

| Part | State | Box |
| --- | --- | --- |
| `background` | `widget_state_t` | table bounds, drawn first |
| `header` | `widget_state_t` | header strip, excluding the scrollbar |
| `header_cell` | `table_header_cell_t`: column, title, `sort_order_t` | header cell |
| `row` | `table_row_state_t`: display and source row, selected, table focused | full row, below its cells |
| `cell` | `table_cell_t`: row state, column, text | cell |
| `scrollbar_track`, `scrollbar_thumb` | `widget_state_t` | scrollbar parts |
| `overlay` | `widget_state_t` | table bounds, drawn last |

For the table, `widget_state_t::pressed` means the scrollbar thumb is being
dragged; hovering is not tracked. Rows keep their full height and are clipped
to the area below the header, so partially scrolled rows stay in place. The
table does not scroll horizontally, so a column's box ends at the scrollbar.
The header parts are skipped when `header_height` is zero.

`view(font)` uses `default_table_skin(font)`. `default_table_skin(font, theme)`
takes a `table_theme_t` with the text padding and colours; the table itself
never reads it. To change only some parts, start from the
default skin and replace them, the way a CSS rule overrides another:

```cpp
auto skin = xix::default_table_skin(font, {});
skin.row = [](const xix::table_row_state_t& row)
{
    using namespace xix::paint;
    return row.selected ? solid({ 50, 90, 150 }) : row.display_row % 2 ? solid({ 255, 255, 255, 10 }) : nothing();
};
```

The geometry (`header_height`, `row_height`, `scrollbar_width`) lives in
`table_metrics_t`, because hit testing and scrolling use it as well as drawing,
so a skin cannot change it.

### Button

`xix::button_t` is a renderer-free push button following the same pattern as
the table: store it in the model, pass events to `handle_event` and draw
`view(font)`.

```cpp
auto ok = xix::button_t::create({ .label = "OK", .layout = xix::layout::area_of(tree, "ok") });
// update:
auto consumed = model.ok.handle_event(event);  // result_t<bool>
if (model.ok.clicked()) { /* react */ }
```

Pressing button 1 inside the button focuses and arms it; releasing inside
clicks it, releasing outside cancels the click. While armed, the button
captures pointer motion and the release. Pressing outside removes focus and is
not consumed. Keyboard actions are handled only while the button is focused:
Space arms it and clicks on release, Enter and keypad Enter click on press; key
repeats are consumed but never click. Losing window focus or calling
`set_focused(false)` cancels a pending press. `clicked()` is set by the
`handle_event` call that clicked and cleared by the next call. `focused()`,
`hovered()` and `pressed()` expose the visual state. Bounds must be finite and
nonnegative. As with the table, `layout` is applied
on `window_resized_t` without consuming the event. `examples/table.cpp` uses a
button to clear the opened item.

The look is a skin: `view(skin)` takes a `button_skin_t`, a function from the
button's `widget_state_t` (`hovered`, `pressed`, `focused`, like the CSS
pseudo-classes) and label to a paint that fills the button (see Paints).
`view(font)` uses `default_button_skin(font)`, which centres the label in the
padded bounds and clips it there. `default_button_skin(font, theme)` takes a
`button_theme_t` with the padding and the normal, hovered, pressed, text and
focus-outline colours; the button itself never reads it. Unlike the table, the
button has no metrics: its size comes only from its bounds. Skins can hold textures, so build them where the assets are,
e.g. in `load_assets`, and pass them to `view`:

```cpp
const xix::button_skin_t skin = [=](const xix::widget_state_t& state, const std::string& label)
{
    using namespace xix::paint;
    return layers({ image(state.pressed ? pressed_texture : texture, xix::fit_t::stretch),
                    inset(8, text(font, label, { 255, 255, 255 })),
                    state.focused ? outline({ 90, 150, 230 }, 2) : nothing() });
};
```

When several widgets share the screen, pass every event to all of them rather
than stopping at the first one that consumes it: a click inside one widget must
also reach the others so they lose focus. Focus is exclusive and widgets do not
overlap, so only one of them reacts.

### Paints

`xix::paint_t` (`<xix/paint.hpp>`) is anything that can fill a box:
`std::function<scene_t(rectangle_t<float>)>`. Like a CSS `<image>`, it has no
position of its own, so widgets and layouts can draw it into any box without
knowing whether it is a colour, an image or something custom. Write your own
paint as a lambda returning drawing operations for the box.

| Paint | Effect |
| --- | --- |
| `paint::nothing()` | draws nothing |
| `paint::solid(color)` | fills the box |
| `paint::outline(color, width = 1)` | border inside the box |
| `paint::text(font, text, color, align_x, align_y)` | one line aligned in the box (centred by default) and clipped to it; overflowing text keeps its start visible |
| `paint::image(texture, fit)`, `paint::image(texture, source, fit)` | a texture, or a region of it, placed with `fit_t::stretch`, `contain`, `cover` or `none` (CSS `object-fit`) |
| `paint::layers({ ... })` | draws paints in order, later ones on top; empty paints are skipped |
| `paint::inset(insets, paint)`, `paint::inset(all, paint)` | draws a paint into the box shrunk by `insets_t` (padding) |

`xix::fit_image(source, box, fit)` is the pure geometry behind `image`,
returning the source and destination rectangles, or `std::nullopt` when
nothing is visible.

The `xix_paints` example shows button skins built from paints (including a
custom striped paint), a table with a skin that overrides parts of the default
one, and the four fit modes:
`xix_paints /path/to/font.ttf [/path/to/image.png]`. The image is optional;
without it, the fit-mode boxes only say "no image given".

### Text field

`xix::text_field_t` is a single-line UTF-8 text field. Placing the caret on a
click and scrolling it into view measure text while handling events, so the
field takes a `font_t` when it is created and `view()` takes no font. Create the
font before `run()` with `xix::font_t::create(source, point_size)`; it does not
need a window.

```cpp
auto font = xix::font_t::create(source, 16);
auto name = xix::text_field_t::create(*font, { .placeholder = "Name", .max_length = 40,
                                               .layout = xix::layout::area_of(tree, "name") });
// update:
check(model.name.handle_event(event));
if (model.name.submitted()) { /* use model.name.text() */ }
return { .model = std::move(model), .text_input = model_wants_text_input };
```

Clicking inside focuses the field and places the caret at the nearest character
boundary; clicking outside removes focus. While focused, `text_input_t` events
insert text at the caret (control characters are dropped and `max_length`, in
code points, truncates the input), Left/Right move by code point, Home/End jump
to the ends, and Backspace/Delete remove one code point. Enter sets
`submitted()` (not on key repeats). Character keys are consumed because they
also produce text; Escape, Tab and non-character keys pass through. `changed()`
and `submitted()` are set by the `handle_event` call that caused them and cleared
by the next call. The text scrolls horizontally to keep the caret visible, the
caret blinks every `blink_interval` seconds of `tick_t` time (0 disables
blinking), and a placeholder is shown while the text is empty. `set_text()`
replaces the text without reporting `changed()` and rejects invalid UTF-8 or
text over `max_length`. SDL only delivers `text_input_t` while text input is
enabled: return `wants_text_input()` (true while focused) through
`transition_t::text_input`, ideally only when it changes.

### List box

`xix::list_box_t` is a single-choice list of strings built on a one-column
`table_t` without a header, with the same mouse, wheel, scrollbar and keyboard
handling. `selected()` and `selected_item()` return the selection,
`set_selected()` changes it, `selection_changed()` reports a change made by the
last `handle_event` call, and `chosen()` returns the item confirmed by Enter or
a double click during that call. `set_items()` replaces the items and clears the
selection. Like the table, it requires bounds wider than its scrollbar even when
a `layout` is set. `list_box_metrics_t` sets the row height, scrollbar width
and wheel speed. `view(font)` uses the default table skin; `view(skin)` takes a
`table_skin_t`, e.g. `default_table_skin(font, theme)`, whose header parts are
not drawn.

### Modal window

`xix::modal_t` is a generic modal frame: a titled panel of `extent` size,
centred in the window (and shrunk to fit), drawn over a dimming overlay. The
application owns and routes the content widgets. `handle_event` returns `true`
for input events (keys, pointer, text and touch) while the modal is open, which
means widgets behind it must not receive them; resizes, ticks and focus changes
always pass through. The modal does not close itself: call `open()` and
`close()`, for example from its buttons.

```cpp
auto blocked = model.dialog.handle_event(event);
if (model.dialog.is_open() || std::holds_alternative<xix::window_resized_t>(event))
{
    // route to the dialog's widgets, e.g. its OK and Cancel buttons
}
if (blocked && !*blocked)
{
    // route to the widgets behind the dialog
}
```

`content_bounds()` is the area below the title bar, inside the padding.
`content_layout(tree, id)` returns a widget layout that resolves a layout tree
inside that area, so content widgets follow the window like other widgets.
Draw the modal's `view(font)` after the widgets behind it and before its
content. `examples/widgets.cpp` combines a list box, text fields, buttons and a
rename dialog.

### Two-phase assets

Load source objects before constructing the program, without creating a window
or initializing SDL_ttf:

```cpp
auto image = xix::image_source_t::load("assets/image.png");
auto font = xix::font_source_t::load("assets/font.ttf");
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
image-loading library outside xix. Texture handles retain their renderer and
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
scene.push_back(xix::draw_text(
    assets.font, "Count: " + std::to_string(model.count),
    { 20, 20 }, { 255, 255, 255 }));
```

`draw_text(font, text, location, color)` draws one UTF-8 line at its native font
size, with `location` specifying the upper-left corner. It supports
anti-aliasing and alpha blending. The factory captures the string and font by
value; the same method is available on `drawing_context_t` for custom operations.
Empty text is a no-op; invalid locations and moved-from font handles return
errors. Loading and rendering errors propagate through `run()` unchanged.
`xix::font_t::create(font_source, point_size)` creates a font without a window
or renderer, e.g. in `main` before `run()`, for widgets that measure text while
handling events. `font.measure(text)` returns the rendered size of a line as `extent_t<float>`
(the font height for empty text), e.g. for centring labels.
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
xix::sprite_animation_t animation;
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
    scene.push_back(xix::draw_texture(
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

The counter example builds four named walking sequences from
`/home/krzysiek/walk.png` (128x128, four 32x32 frames per row in the order
**south, east, north, west**).
Arrow keys select directions. Opposite keys cancel on their axis, and releasing
all keys retains the last facing.
The sprite animates continuously in place; the original counter controls remain.
Pass FPS as an optional argument, e.g. `xix_counter 12` (default: 10 FPS).
The example also needs its existing Lenna image and DejaVu font files.

The counter selects a functional platform policy once using
`xix::current_platform()`, rather than conditional compilation. This SDL-free
API returns `xix::platform_t::android` or `xix::platform_t::desktop` (including
Windows and Linux); SDL platform detection is private to `runtime.cpp` and
does not require SDL initialization. The policy supplies
asset paths, font size, error reporting, and a pure view function. Android uses
packaged assets, SDL logging, and a safe-area touch layout; Windows and Linux
retain the desktop paths, standard-error reporting, and keyboard layout. Both
views compile on every platform. Desktop asset paths remain the example's
original Linux-specific paths; replace them in `platform_for` for your machine.
The runtime also uses SDL platform detection for Android's initial safe-area
event. CMake's Android condition only selects the required shared-library
packaging instead of a desktop executable, and enables position-independent code.
SDL's main header provides the native entry-point bootstrap on all platforms.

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
./build/dev-fetch/examples/xix_counter
```

Space adds a square, Backspace removes one, and Escape exits.
`XIX_FETCH_SDL_TTF` can also fetch SDL_ttf independently of SDL3. Fetched
SDL_ttf uses installed FreeType and discovers optional HarfBuzz and plutosvg.
Tests use SDL's dummy video driver and software renderer; no display is needed.
Text tests discover DejaVu Sans or Arial; on other systems configure
`-DXIX_TEST_FONT=/path/to/font.ttf` with an installed TrueType font.
Building SDL on Linux still normally requires X11 or Wayland development
libraries; see [SDL's dependency list](https://wiki.libsdl.org/SDL3/README-linux#build-dependencies).
For headless-only validation without those libraries, configure with
`cmake --preset dev-fetch -DSDL_UNIX_CONSOLE_BUILD=ON`. That SDL build is not
suitable for the interactive desktop example.

### Android counter example

The `android/` project builds an APK for `arm64-v8a` and `x86_64`, with a
minimum API level of 21. It needs JDK 17, Gradle 8.12, Android SDK platform 35,
SDK CMake 3.30.5, and NDK 28.2.13676358. Install these using Android Studio
or the Android SDK tools and set `ANDROID_HOME` to the SDK directory.

Provide SDL 3.4.0 and SDL_ttf 3.2.2 source checkouts. SDL_ttf's FreeType
submodule is required. For example:

```sh
git clone --branch release-3.4.0 --depth 1 https://github.com/libsdl-org/SDL.git /path/to/SDL
git clone --branch release-3.2.2 --depth 1 https://github.com/libsdl-org/SDL_ttf.git /path/to/SDL_ttf
git -C /path/to/SDL_ttf submodule update --init external/freetype
export SDL3_SOURCE_DIR=/path/to/SDL
export SDL3_TTF_SOURCE_DIR=/path/to/SDL_ttf
```

Supply your own assets in `android/app/src/main/assets/`:

- `walk.png`: 128x128 sprite sheet, four 32x32 frames in each of the four rows
  listed above.
- `lenna.bmp`: a BMP image.
- `font.ttf`: a TrueType font.

The assets are not included in the repository. The build checks that all
three files exist; use files you have permission to distribute. Then run:

```sh
gradle -p android assembleDebug
adb install -r android/app/build/outputs/apk/debug/app-debug.apk
```

Alternatively open `android/` in Android Studio. Touch the direction buttons to
change the sprite's facing, and use `-` and `+` to change the count. The
Android build uses the vendored FreeType submodule but disables HarfBuzz and
plutosvg; enable and provide those dependencies if your application needs them.
For another application, build its entry point as an Android shared library
named `main`, link SDL3 and xix, and include `<SDL3/SDL_main.h>` once in the
source file defining `main`.

## Consume

As a subdirectory:

```cmake
add_subdirectory(path/to/xix)
target_link_libraries(my_app PRIVATE xix::xix)
```

Or install and use the exported package:

```sh
cmake --install build/dev --prefix "$PWD/install"
```

```cmake
find_package(xix 0.1 CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE xix::xix)
```

The installed package also requires a discoverable SDL3 CMake package.
When downloading SDL, installation of its development artifacts defaults on.
If you disable `SDL_INSTALL`, provide a separate installed SDL3 package for
downstream consumers.
`XIX_BUILD_EXAMPLES` defaults on only for standalone builds. Tests use CTest's
`BUILD_TESTING` option and are added only for standalone builds.

## Layout

```text
cmake/           Installed package configuration
include/xix/  Public API and internal runtime declarations
src/            SDL implementation
examples/       Counter application
tests/          Pure-function and headless runtime checks
```
