# Graph Plotter: refactoring notes

`final.cpp` (3,815 lines) is now `final.cpp` plus 12 small files. `iGraphics.h`, `stb_image.h`, the `.bmp` assets, the window, the colours and the look of the app are unchanged.

| File | Role | Lines |
|---|---|---|
| `final.cpp` | **Only file that includes `iGraphics.h`.** Implements the `Canvas`, forwards the iGraphics callbacks, `main()` | 174 |
| `geometry.h`, `canvas.h` | Shared constants and types; the drawing interface the renderer uses | 33 + 34 |
| `expression.h/.cpp` | Formula parser (`2*sin(x)+1`) | 45 + 295 |
| `curves.h/.cpp` | Curve model, all the maths, the formula sampler | 76 + 438 |
| `app.h/.cpp` | Application state, undo/redo, mouse and keyboard handling | 65 + 138 |
| `screens.h/.cpp` | Menu and input screens as a table, what Enter does | 30 + 228 |
| `render.h/.cpp` | Draws the whole scene through a `Canvas` | 27 + 238 |
| `tests/test_main.cpp` | 29,000+ checks; builds without OpenGL | 728 |

**To use it:** put the `.h` and `.cpp` files next to `iGraphics.h` and add the six new `.cpp` files (`curves`, `expression`, `app`, `screens`, `render`; `final.cpp` is already in your project) to the project. No other project setting changes. It needs a C++11 compiler (Visual Studio 2015+, GCC 4.9+).

---

## 1. What changed in this round

| You asked for | What I did |
|---|---|
| **Home snaps back to the centre, no deleting** | `Home` now only resets the pan (same as the crosshair button). It never touches curves. |
| **"A real undo history"** | `Ctrl+Z` undoes the last curve, `Ctrl+Y` redoes it. Adding a new curve clears the redo chain. Undo and redo work only on the plot screen (never while typing). |
| **Expression parser** | New menu entry **8. Any formula y = f(x)**. Type `2*sin(x)+1`, `x^2/4 - 3`, `1/x`, ... (details in section 3). |
| **Split into files** | See the table above, and section 4 for the one constraint that shapes the split. |
| **Batch each curve into one `glBegin(GL_LINES)`** | The grid, the axes and every curve are each handed to the canvas as **one batch**; `final.cpp` draws a batch with a single `glBegin/glEnd`. |

Also changed because of the above: the "limit reached" message now says *press Ctrl+Z to remove the last curve* (it used to say Home), and curves are now drawn **in the order they were added** (newest on top) instead of grouped by kind. Colours still come from "how many of this kind exist".

### How does it draw only the part of the grid that is on screen?

(I read your question as: *how come it only draws the grid lines that are visible?*)

The original looped over all 10,000 vertical and 10,000 horizontal lines every frame and let OpenGL throw away the ones off screen. The new code solves for which lines can be visible instead of testing each one.

Vertical line number `i` sits at screen position

```
x(i) = -10125 + 30*i - panX
```

It is visible when `-1 <= x(i) <= 1351`. Solving that for `i`:

```
first = ceil ((  -1 + 10125 + panX) / 30)
last  = floor((1351 + 10125 + panX) / 30)
```

With no pan that is `i = 338 .. 382`: 45 lines, the first at x = 15 and the last at x = 1335. Only those are generated. Horizontal lines work the same way (22 lines at no pan). Adding the doubled "major" lines (every 5th) and the 6 axis lines, an empty plot is 87 line segments in total, which matches what I counted from the original (24,006). This is `visibleIndices()` in `render.cpp`; the axis numbers use the same function, with a margin so a number that is partly on screen still appears.

---

## 2. Undo / redo, Home, End

| Key | Plot screen | Menu / input screen | Title screen |
|---|---|---|---|
| `Ctrl+Z` / `Ctrl+Y` | undo / redo the last curve | ignored | ignored |
| `Home` | snap view to the centre | snap view to the centre | ignored |
| `End` | open title screen | close the panel | quit |

`App::curves` is now one list in insertion order, so "last curve" means the last one you added, whatever its kind. (Before, Home removed one curve from every kind at once.)

---

## 3. Formula entry (menu entry 8)

**Syntax**

| | |
|---|---|
| Operators | `+ - * / ^` (`^` is right-associative; `-x^2` means `-(x^2)`; `2^-x` works) |
| Implicit multiplication | `2x`, `3sin(x)`, `(x+1)(x-1)`, `x(x+1)`, `2pi` (same precedence as `*`, so `1/2x` is `(1/2)*x`) |
| Variable / constants | `x`, `pi`, `e` |
| Functions | `sin cos tan csc cosec sec cot` `asin acos atan acsc asec acot` (and `arcsin`, ... spellings) `sinh cosh tanh exp ln log sqrt cbrt abs floor ceil sign` |
| Conventions | `log` is base 10 and `ln` natural (as in the existing log screens); angles are radians |
| Extras | an optional leading `y =` is ignored; case does not matter; at most 72 characters |

Errors are short and name the column: `Unknown name 'foo' at column 1`, `Missing ')' at column 8`, `Expected '(' after sin at column 5`, ...

**How it is plotted** (`FormulaSampler` in `curves.cpp`)

- One sample per pixel over x in [-150, 150].
- **Adaptive:** an interval whose ends are more than 20 px apart vertically is bisected (down to a millionth of a pixel). That is what lets the sampler walk right up to an asymptote or a domain edge: `sqrt(x)` starts exactly at 0, `ln(x)` runs down its asymptote.
- **Honest breaks:** anything still that tall at the finest size is a jump or an asymptote, so the line is *broken* there rather than joined. `1/x` is two branches, `tan(x)` is a clean set of branches, `floor(x)` is separate steps. A point where the formula is undefined (`sqrt` of a negative, `0/0`, ...) also ends the line.
- Refinement stops once both ends are about 3 screen heights above or below the screen on the same side, so a steep curve is not over-sampled far off screen. A global budget bounds the work per curve. `tan(x)` is about 36,000 points; `x^2` about 9,000.
- Very large values are clamped to +/-100,000 px so `float` conversion inside OpenGL cannot overflow (`1e300*x` is fine).

**Limits you should know about**

- Only `y = f(x)`. Circles, ellipses, hyperbolas and the horizontal parabola are not functions of x, so they keep their own screens.
- Anything that oscillates faster than about one cycle per two pixels (`sin(200*x)`) is aliased: the sampler cannot see inside a pixel. Most plotters have the same limit.
- A formula that is undefined everywhere (`sqrt(-1-x*x)`) is rejected with a message.
- Curves exist for x in [-150, 150]; panning further out than that shows nothing, like the other curve kinds.
- Up to 50 formulas, like the other kinds.

**The old screens are all still there.** The formula entry can express every y = f(x) screen (lines, quadratics, vertical parabola, exponentials, logs, trig, inverse trig). I did not remove them, because they are your project's menu and removing 20+ screens is your call. To retire one, delete its row in `screens.cpp` and its entry in the parent menu's choices.

---

## 4. The file split, and why there is a `Canvas`

**Only one `.cpp` file may include `iGraphics.h`.** It defines functions and globals in the header (`iLine`, `iText`, `iScreenWidth`, the whole of `stb_image`, ...). Including it from a second `.cpp` fails at link time. I checked with your real header: 79 duplicate-symbol errors.

So everything that draws goes through a small interface (`canvas.h`): `setColor`, `fillRect`, `lines` (a batch), `text`, `image`. `render.cpp` knows nothing about OpenGL. `final.cpp` implements the interface with `iSetColor`, `iFilledRectangle`, `iText`, one `glBegin(GL_LINES)` per batch, and the image cache.

Benefits you get for free: the parser, curves, screens, state and renderer compile without OpenGL, so `tests/test_main.cpp` runs anywhere; and GLUT constants stop at the edge (`final.cpp` turns them into `MouseButton` / `SpecialKey`).

```
final.cpp ──► iGraphics.h / OpenGL
   │ calls
   ▼
app.cpp ◄── screens.cpp ──► curves.cpp ──► expression.cpp
   │
render.cpp ──► canvas.h  (implemented by final.cpp, or by a recorder in the tests)
```

---

## 5. Tests and verification

I could not run a real GLUT window here, so "looks right on screen" is **not** something I saw directly. What I did check:

1. **Compiles against your real `iGraphics.h`** and real GL/GLUT headers (only `windows.h` and `glaux.h` stubbed): C++11, 14, 17, 20, with `-Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wold-style-cast`, zero warnings in the new code. All six translation units link against freeglut.
2. **Unit tests** (`tests/test_main.cpp`, 29,247 checks, run under AddressSanitizer + UBSan): ~60 parser cases; every numeric builder against its equation; the formula sampler (`1/x`, `tan`, `sqrt`, `floor`, `sin(200x)`, huge values, undefined everywhere); all 31 input screens through the real key path; bad input; limits; undo/redo; Home/End; mouse regions; **the grid and axis numbers checked against a brute-force pass over all 10,000 candidates at ten pan positions**; and batching (an empty frame is exactly 2 batches, a frame with n visible curves is 2 + n).
3. **Output equivalence with your original program.** I drove the original and the new build with the same 119-frame scripted session and diffed every line, text, rectangle and bitmap, clipped to the window. 83 frames are identical. The 36 that differ are all intended: the new "8." menu line and the echo line moved from y=500 to y=480 (30 frames), the quadratic-prompt typo fix (3), and three extreme/boundary pans described in section 7. So the split and the batching changed no pixels.
4. **Curve overlay.** Old vs new for each of the 30 curve types: pixel-identical for lines, circles, ellipse, all exponentials, both logs, sin, cos, cosec, cot; the rest differ for the reasons in section 6.
5. **Formula plots** (18 formulas including asymptotes, jumps and domain edges) were rasterised and inspected.

To run the tests (no OpenGL needed):

```
g++ -std=c++11 -I. tests/test_main.cpp curves.cpp expression.cpp app.cpp screens.cpp render.cpp -o tests/run_tests
tests/run_tests
```

---

## 6. First-round changes (unchanged, kept for reference)

### Structure: where everything went

| Old (`final.cpp`) | New |
|---|---|
| 99 `[50]` parameter arrays and dozens of counters | `Curve` (polylines + colour + thickness) in `App::curves` |
| `int mode` with codes like `1`, `121`, `1311` | `enum class Screen` |
| 28 `*_window()` functions | one `ScreenSpec` table and one `drawPanel()` |
| ~1,500-line `iKeyboard` | `App::onKey` (14 lines) and `submitInput()` |
| `flag11` ... `flag1322` | removed: only the current screen sees a key |
| `str`, `str2`, `str3`, `len` | `App::input` / `App::error` (`std::string`) |
| 30 `draw_*` functions | `trace()` + 30 `build::*` + `Renderer::drawCurve` |
| `iShowBMP` every frame | `Sprite` in `final.cpp`: loaded once, kept as RGBA |

### Bugs fixed in the original (line numbers refer to the original file)

| # | Original behaviour | Effect | Fix |
|---|---|---|---|
| 1 | `char numStr[3]` receives `sprintf("%0.0lf")` for axis labels (l.1613, 1659, 1705, ...) | Labels are built for all 10,000 positions every frame and any label of 3+ characters overflows the buffer: undefined behaviour every frame | `char[16]` + `snprintf`; only visible labels are built |
| 2 | `str[len] = key` with no limit; `str` is `char[100]` | Typing 100+ characters overflows | Input capped (96 characters; 72 on the formula screen) |
| 3 | `num_*++` with arrays of 50, no check | The 51st curve of a kind writes out of bounds | Cap of 50 per kind kept, enforced with a message |
| 4 | `sscanf` result ignored, locals uninitialised | Bad or empty input plots a curve of zeros or garbage | Validated; error shown under the prompt; you stay on the screen |
| 5 | Menus: if the input is not exactly 1 char, `str3` keeps the previous selection | Enter on an empty line jumps to your last choice | A menu accepts exactly one valid digit |
| 6 | `flagNN` set in `iDraw`, only cleared when Enter is consumed | After leaving a screen with the back arrow, End or right-click, the next visit handles the same Enter twice: screens are skipped or a zero curve is added | Flags removed |
| 7 | Quadratic forms share `num_quad_curves`, parabola forms share `num_parabolas`, and every drawer loops over the shared count | Phantom segments on the x-axis (5,300-10,700 per quadratic) or the y-axis (1,334 per form-1 parabola), plus NaN-coordinate lines | One `Curve` per added curve |
| 8 | `draw_tan` (l.1093) and the hyperbola (l.770, 806) compute y from the previous x | Drawn 0.15 units (4.5 px) off | y computed at the same x |
| 9 | Hyperbola left branch mirrored with `x' = -x + a + h` (l.763) | Correct only when `a == h` | `x' = 2h - x` |
| 10 | Tan, arccosec ... draw a segment only if `yPrev < y` (or `>`); cosec/sec use a "jump < 26" guess | With negative `a` or `b` tan draws only the jumps across asymptotes, not the curve (42 vs 843 segments in my test) | Break the line at undefined points and poles |
| 11 | Inverse trig calls `iLine` with NaN coordinates outside the domain (about 4,400 per curve per frame) | Undefined in OpenGL | Undefined points are skipped |
| 12 | Home for inverse trig decrements `inum_trig_*` but clears the plain `sin_*`/`cos_*` arrays (l.3767-3800) | Removing an arcsine can zero a live sine curve | Gone with the arrays (and Home no longer deletes) |
| 13 | Re-centre button drawn if `diff_x \|\| diff_y`, click needs `diff_x` (l.2201) | With only a vertical pan the button does nothing | Same condition for both |
| 14 | Drag anchor set only when `mode == 0` (l.2176) but dragging always pans | Dragging with a panel open jumps | Anchor set on every press |
| 15 | Click handlers ignore the title screen and the panel | Clicking through the title toggles dark mode; the hidden menu button restarts the menu | Only Start works on the title screen; the menu button only on the plot |
| 16 | Back arrow / End leave typed text in `str` | Stale text on the next input line | Input cleared whenever the screen changes |
| 17 | Backspace (char 8) appended as a character | Corrupts the line | Backspace edits |
| 18 | `iShowBMP` every frame; `stbi_load` result used unchecked | Disk read + decode + allocation per image per frame; a missing `.bmp` crashes | Cached; a missing file prints one message to `stderr` and is skipped |
| 19 | Prompt typo "Enter the number **that of** the type of quadratic equation" | Cosmetic | Fixed |

### Performance

| Per frame, empty plot | Original | Now |
|---|---|---|
| Line segments | 24,006 (each its own `glBegin/glEnd`) | 87 |
| `glBegin/glEnd` pairs | ~24,000 | **2** (grid, axes) |
| Text calls / glyphs | 39,997 / 211,107 | 14 / 29 |
| Image decodes | 2 (8 on the title screen), from disk | 0 after the first frame |
| Each visible curve | recomputed, one `glBegin` per segment | cached; **1** batch |

The old code did its work for things that are off screen; the new code does the work once (curves, when added) or only for what is visible (grid, numbers, curve segments).

---

## 7. Behaviour you may notice

- **Horizontal parabola input order** follows the prompt (`a, k, h`); the old code read `a, h, k`. If you wrote tests against the old code, either swap `h` and `k` in `build::parabolaHorizontal` or change the prompt text. *(Still the one decision I'd like you to confirm.)*
- **Input errors** show in red under the input line. Extra numbers after the required ones are ignored, as `sscanf` did.
- **Validity rules** that were unchecked: quadratic standard form needs `a != 0`; line intercept form needs `a != 0`; circle needs `r > 0` (general form `g^2+f^2-c > 0`); ellipse needs `a, b > 0`; `a > 0` for `k*a^x`; hyperbola takes `|a|` and `|b|`. A curve with no drawable point (arcsin with `b = 100`) is rejected.
- **Sampling ranges** of arccosec / arcsec / arccot are unified with the other trig curves (x in [-100, 125]). Inverse-trig line thickness uses uniform +/-0.75 px offsets instead of slightly skewed ones. Exponentials use `std::exp` (the old code used `pow(2.71828, x)`).
- **Extreme pans:** horizontal grid lines no longer vanish beyond about 8,650 px of sideways pan; at the exact switch point (`panY = -315`, `panX = -665`) the axis numbers stick to the edge instead of disappearing for that one position.
- **Draw order** is insertion order, not grouped by kind.

## 8. Left unchanged on purpose

- `iGraphics.h` (the course template). It redraws on the idle callback, so the app still runs flat out; a `Sleep(10)` at the end of `iDraw` is a safe cap if CPU use bothers you. Your `glutInit` / `_putenv("DISPLAY=")` addition is inside `iInitialize`, so nothing here calls `glutInit`; I compiled against a header with those lines to be sure.
- Window size, origin placement (`console_y = 650` while the window is 680 tall), the 30 px/unit scale, palette order, prompt wording, button positions, `End` behaviour.
- The odd-looking axis-number offsets (`-19.5`, `-12.5`, ...): they reproduce the old pixel positions exactly.

## 9. Build notes

- `Sprite` (in `final.cpp`) calls `stbi_load` and `glDrawPixels`, the same calls `iShowBMP2` makes. `iGraphics.h` already includes `stb_image.h` with the implementation, so nothing extra to link.
- C++11 only (`enum class`, lambdas, `constexpr`, in-class initialisers). Visual Studio 2013 will not build it.
- No `std::min`/`std::max`/`std::to_string`/`std::nan`, and unqualified `snprintf`, to stay clear of the `windows.h` min/max macros and older MinGW headers.

## 10. Ideas for later

- Replace most input screens with the formula entry once you are happy with it (delete table rows).
- An implicit-curve plotter (marching squares over `f(x, y) = 0`) would let the formula entry cover circles, ellipses and hyperbolas too.
- Replace the idle redraw with a timer so the app stops using a full CPU core (needs a change to `iGraphics.h`).
