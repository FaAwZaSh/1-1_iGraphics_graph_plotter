# `final.cpp` refactoring notes

Drop-in replacement for the old `final.cpp`. `iGraphics.h`, `stb_image.h`, the `.bmp` assets, the window size, the key/mouse bindings and the look of the app are unchanged. It needs a C++11 compiler (VS 2015+, GCC 4.9+).

| | Before | After |
|---|---|---|
| Lines (non-blank, non-comment) | 3,213 | 851 |
| Global variables | 99 arrays of `[50]` plus dozens of counters, flags and scratch variables | 1 `App` object |
| Input handler | one ~1,500-line `iKeyboard` with 41 integer `mode` codes | `iKeyboard` is 14 lines; `submit()` is ~35 lines, driven by a table |
| Curve drawing | 30 hand-written `draw_*` functions | 1 sampler (`trace`), 30 small builders, 1 `drawCurve` |
| Draw calls per frame, empty plot | 24,006 `iLine` + 39,997 `iText` (211,107 glyphs) | 87 `iLine` + 14 `iText` (29 glyphs) |
| Draw calls per frame, one curve | ~29,300 `iLine` (mean over 30 curve types) | ~730 (mean) |
| Image decoding | every `iShowBMP`, every frame, from disk | once per image |

---

## 1. What was tested, and what was not

I could not run a real GLUT window here, so "looks right on screen" is **not** something I verified directly. What I did verify:

1. **Compiled against your real `iGraphics.h`** and the real GL/GLUT headers (only `windows.h` and `glaux.h` were stubbed), as C++11, 14, 17 and 20 with `-Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wold-style-cast`: zero diagnostics in `final.cpp`. It also links against freeglut.
2. **Output equivalence.** I drove the old and new programs with the identical scripted mouse and keyboard session (119 frames: title screen, 20 pan positions, dark mode, all 30 input screens, prompts and echo text) through a recording stub of `iGraphics.h`, clipped everything to the window, and diffed the draw calls. 113 of 119 frames are identical in every visible line, text, rectangle and bitmap. The 6 that differ are explained in section 4 (3 are the prompt typo fix, 2 are exact-boundary cases, 1 is the extreme-pan grid case).
3. **Curve overlay.** I rasterised the old and new output for each of the 30 curve types (old in red, new in blue), one curve per frame. Pixel-for-pixel identical for the parameters I used: lines, circles, ellipse, all four exponentials, both logs, sin, cos, cosec, cot. The rest differ for the reasons in section 3 (phantom curves, the 0.15-unit shift on tan and the hyperbola, the hyperbola's left branch, the parabola input order, sec near asymptotes, and sampling-range differences on the inverse functions).
4. **5,551 automated checks** under AddressSanitizer + UBSan: every input screen builds a curve, sampled points satisfy each curve's equation, bad input is rejected, the 50-curve limit, input-length limit, Home/End, mouse buttons, and rendering with every curve family on screen at extreme pans in both themes. No errors.

---

## 2. Structure: where everything went

| Old | New |
|---|---|
| ~100 parameter arrays (`a1[]`, `H122[]`, `sin_k_1[]`, ...) and ~40 `num_*` counters | `struct Curve` (pixel-space polylines, colour slot, stroke) stored in `App::curves[Family]` |
| `int mode` with codes like `1`, `121`, `1311` | `enum class Screen` with names (`QuadVertex`, `CircleGeneral`, ...) |
| 28 `*_window()` functions, 28 copies of the panel-drawing code | one `ScreenSpec` table (prompt lines, spacing, echo position, menu choices or value count + builder) and one `drawPanel()` |
| ~1,500-line `iKeyboard` | `submit()`: a menu picks `choices[digit]`, an input screen parses N numbers and calls its builder |
| `flag11` ... `flag1322` + `flag` (guards against one Enter being handled by two screens) | removed. Only the current screen handles a key, so there is nothing to guard |
| `str`, `str2`, `str3`, `len` (C arrays) | `App::input` / `App::error` (`std::string`) |
| `diff_x`, `diff_y`, `d`, `e`, `a`, `b`, `darkmode`, `title_screen` | `App::panX/panY/dragX/dragY/darkMode/titleVisible` |
| `red[]`, `green[]`, `blue[]`, `red_dark[]`, ... | `kLightPalette`, `kDarkPalette` (`struct Rgb`) |
| 30 `draw_*` functions (e.g. `draw_QuadCurve_Positive/Negative`, `draw_cosec_half/otherhalf`) | `trace()` + `traceArms()`, 30 `build*()` functions, `drawCurve()` |
| `iShowBMP(...)` each frame | `class Sprite` (loads once, keeps RGBA pixels) |
| Magic numbers (`30`, `675`, `1350`, `150`, `-10125`, ...) | named constants in section 1 of the file |

### Best-practice changes

- **No globals except one state object**, reached through `theApp()` (function-local static, so no initialisation-order problems). All helpers live in an anonymous namespace; only the iGraphics callbacks and `main` are global.
- **`enum class`** for `Family` and `Screen` instead of ints.
- **Data-driven screens.** Adding a screen is one table row plus one builder; previously it was a new window function, a new flag, a new handler block and edits in `iDraw` and `Home`.
- **Value semantics / RAII.** `std::string`, `std::vector`, `Sprite` with owned pixel buffer. Nothing is `new`ed or freed by hand.
- **`const` correctness.** `iDraw` takes `const App&`; `drawText()` is the single place where `const char*` is cast for `iText(char*)`.
- **No macros, no C-style casts.**
- **Sampling by index** (`t = t0 + dt * i`) instead of `t += 0.15` in a `for (double ...)` loop, which drifted and changed the iteration count.
- **Every `sscanf` return value is checked** (`parseNumbers` uses `strtod` and rejects NaN/inf). The old code ignored it.
- **Bounds everywhere:** input length, curves per family, no unbounded `sprintf`.
- **Dead code removed:** `flag`, the whole second hyperbola set (`HHyper2`, `num_hyperbolas2`, ... never filled), unused `a`/`b`/`h`/`k`/`r` globals.

---

## 3. Bugs found and fixed (each is a behaviour change)

Line numbers refer to the original file.

| # | Original behaviour | Effect | Fix |
|---|---|---|---|
| 1 | `char numStr[3]` receives `sprintf("%0.0lf")` for axis labels (l.1613, 1659, 1705, ...) | The loops build labels for all 10,000 positions on **every frame**, and any label of 3+ characters (`-10`, `100`, `49995`, ...) needs 4+ bytes: a **stack buffer overflow** every frame, whether or not you pan | `char[16]` + `snprintf`, and only visible labels are built |
| 2 | `str[len] = key` with no limit; `str` is `char[100]` | Typing 100+ characters overflows | Input capped at 96 printable ASCII characters |
| 3 | `num_*++` with arrays of 50 and no check | The 51st curve of a kind writes out of bounds | Cap of 50 kept, but enforced with a message |
| 4 | `sscanf` result ignored, locals uninitialised | Bad or empty input plots a curve of zeros or garbage (UB) | Input is validated; error shown under the prompt; you stay on the screen |
| 5 | Menus: if the input is not exactly 1 char, `str3` keeps the **previous** selection | Pressing Enter on an empty line jumps to whatever you picked last time | Menu accepts exactly one valid digit, otherwise clears and shows a message |
| 6 | `flagNN` is set in `iDraw` and only cleared when Enter is consumed. Leaving via the back arrow, End or right-click leaves it set | Next time you enter that screen, the same Enter is also handled by the next screen. Screens get skipped or a zero curve is added. I reproduced this in the harness | Flags removed; a key goes to the screen it arrived on |
| 7 | Quadratic forms 1-3 share `num_quad_curves`, parabola forms 1-2 share `num_parabolas`, and **every** drawer loops over the shared count | One quadratic is also drawn by the other forms' drawers with all-zero or NaN parameters. In my run: 5,300-10,700 phantom segments lying on the x-axis per quadratic, 1,334 on the y-axis per form-1 parabola (all in the curve's colour, on top of the axis), plus 5,336 NaN-coordinate lines for two of the quadratic forms | One `Curve` per added curve; nothing is drawn that wasn't entered |
| 8 | `draw_tan` computes `y163` from `xPrev163` (l.1093); the hyperbola does the same (l.770, 806) | Those curves are drawn **0.15 units (4.5 px) to the right** of where they belong | y is computed from the same x as the point |
| 9 | Hyperbola left branch is mirrored with `x' = -x + a + h` (l.763) | Only correct when `a == h`. Otherwise the left branch is in the wrong place | Mirrored about the centre: `x' = 2h - x` |
| 10 | Tan, arccosec etc. draw a segment only if `yPrev < y` (or `>`); cosec/sec use a "jump < 26" guess | With negative `a` or `b`, tan draws only the vertical jumps across the asymptotes and **not the curve** (42 segments vs 843 for the correct curve in my test); steep branches near asymptotes of sec are cut short | Generic rule: break the polyline where the function is undefined or a pole lies between two samples |
| 11 | Inverse trig functions call `iLine` with NaN coordinates for every sample outside the domain (about 4,400 such calls per arcsin or arccos curve per frame) | What OpenGL does with a NaN vertex is undefined; most drivers drop the line, but it is not guaranteed | Undefined points are skipped and never sent to `iLine` |
| 12 | Home for inverse trig decrements `inum_trig_*` but clears the **plain** `sin_*`/`cos_*`/... arrays (l.3767-3800) | Removing an arcsine can zero a live sine curve | Curves are removed from their own family |
| 13 | Re-centre button is drawn when `diff_x \|\| diff_y`, but the click requires `diff_x` (l.2201) | With only a vertical pan the button shows and does nothing | Click condition matches the drawing condition |
| 14 | Drag anchor is only set when `mode == 0` (l.2176) but `iMouseMove` always pans | Dragging while a menu is open pans with a sudden jump | Anchor is set on every press |
| 15 | Click handlers ignore the title screen and the panel | Clicking through the title screen toggles dark mode, right-click on it opens a hidden menu. The menu button (hidden under the panel) restarts the menu from any screen | While the title is up only Start works; the menu button only works on the plot |
| 16 | Back arrow / End leave typed text in `str` | Stale text reappears on the next input line | Input is cleared whenever the screen changes |
| 17 | Backspace (char 8) is appended as a character | Corrupts the line | Backspace edits the line |
| 18 | `iShowBMP` is called every frame, and `iShowBMP2` dereferences the `stbi_load` result unchecked | Disk read + decode + heap allocation per image per frame; a missing `.bmp` crashes | `Sprite` loads once; a missing file prints one message to `stderr` and is skipped |
| 19 | Prompt typo: "Enter the number **that of** the type of quadratic equation" | Cosmetic | "Enter the number of the type of..." |

---

## 4. Performance changes

The old `iDraw` did nearly all its work for things that are off-screen, every frame, and the idle callback redraws continuously.

| Change | Why it matters |
|---|---|
| **Grid** draws only the lines inside the window instead of 2 x 10,000 (+ the doubled lines) | An empty plot is 87 `iLine` calls in total (grid + axes) instead of 24,006. Output is identical; the original grid extent (`kGridCells`) is kept as a bound |
| **Axis numbers** only for the labels that can be on screen, with `snprintf` into a stack buffer | The old code ran 4 loops of 10,000 iterations with `sprintf` + `iText`, about 40,000 `iText` calls and 211,000 glyph calls per frame |
| **Curves are sampled once**, when added, into pixel-space polylines | The old code recomputed `sin`, `pow`, `sqrt`, ... for 600-1,500 points per curve per frame. A frame now only subtracts the pan offset |
| **Segments off-screen are skipped** before any `iLine` | Curves extend 100 units each side of the origin but the window shows ~45 |
| **Phantom curves removed** (bug 7) | A single quadratic used to be drawn 6 times |
| **Images cached** | See bug 18. Title screen: 8 decodes per frame before, 0 after the first frame |
| `iSetColor` once per primitive group instead of once per line | Fewer GL state calls |

Pixel outputs of the grid, axes, numbers, panels, buttons and the unchanged curve types are identical to the original (section 1).

---

## 5. Behaviour you may notice, and decisions I need you to confirm

**Please confirm these two:**

1. **Horizontal parabola input order.** The prompt says *"a, k, h in x = a(y-k)^2 + h"*, but the old code read the values as *a, h, k* (`sscanf(&constant_para, &para2, &para22)`, with `para2` used as `h`). So a user following the prompt got a parabola with `h` and `k` swapped. I made the code follow the **prompt**. If your tests were written against the old code, either swap `h` and `k` in `buildParabolaHorizontal` (`const double a = v[0], k = v[1], h = v[2];`) or change the prompt text to "a, h, k".
2. **Home key.** It removes the most recent curve of **every** kind at once (one from each family), as in the original. That looks more like a bug than a design, but I kept it because changing it changes behaviour. A true "undo last curve" needs a small history vector; say so and I'll add it.

**Smaller differences:**

- **Input errors** are now shown in red under the input line (e.g. "Please enter 2 numbers separated by spaces"). Extra numbers after the required ones are ignored, as `sscanf` did.
- **Validity rules** that were previously unchecked: quadratic standard form needs `a != 0`; line intercept form needs `a != 0`; circle needs `r > 0` (general form: `g^2+f^2-c > 0`); ellipse needs `a, b > 0`; `a > 0` for `k*a^x`; hyperbola takes `|a|` and `|b|`. A curve that produces no drawable points (e.g. arcsin with `b = 100`, where the domain is narrower than the sample spacing) is rejected instead of silently adding an invisible curve.
- **Sample ranges** are unified: arccosec / arcsec / arccot used slightly different ranges and step sizes for their "halves" (some stopped at x = 37 or 50); they now all cover x in [-100, 125] like the other trig curves. The first sample step on quadratics and parabolas started at 0.1/0.15 depending on the form; all now start at the apex and step 0.15 (sub-pixel difference).
- **Line thickness** is built from small offsets. The inverse-trig versions used slightly skewed offsets (start and end offset differed by half a pixel); they use a uniform +/-0.75 px offset now.
- **Exponentials** use `std::exp`. The old code used `pow(2.71828, x)`, about 7e-5 off at x = 100.
- **Very steep curves** have their pixel coordinates clamped to +/-100,000 so `float` conversion in OpenGL cannot overflow (e.g. `k*a^x` with `a = 1e6`).
- **Grid at extreme pan.** The old horizontal grid lines only spanned +/-10,000 px, so they disappeared once you panned about 8,650 px sideways. They are now always drawn.
- **Axis-number boundary.** When the axis is exactly at the switch point (`panY = -315` or `panX = -665`), the old code drew no numbers for that one position; the new code sticks them to the edge.
- **Missing images** print a message to `stderr` instead of crashing.

---

## 6. Left unchanged on purpose

- `iGraphics.h` (not yours to edit if it is the course template). It redraws on the idle callback, so the app still runs flat out. If CPU use bothers you, a `Sleep(10)` at the end of `iDraw` is a safe cap.
- Window size, origin placement (`console_y = 650` while the window is 680 tall), the 30 px/unit scale, colours and palette order, prompt wording, button positions, all key bindings.
- The odd-looking label offsets (`-19.5`, `-12.5`, ...). They are kept because they reproduce the old pixel positions exactly.
- Single-file layout, so your project/build settings do not change.

## 7. Notes for building

- `Sprite` calls `stbi_load` and `glDrawPixels` directly (the same calls `iShowBMP2` makes). `iGraphics.h` already includes `stb_image.h` with the implementation, so nothing extra to link.
- Everything uses C++11 features only (`enum class`, lambdas, `constexpr`, in-class initialisers). Older compilers such as Visual Studio 2013 will not build it.
- No `std::min`/`std::max`/`std::to_string`, so it is unaffected by the `windows.h` min/max macros or old MinGW's missing `to_string`.

## 8. Ideas for later

- Split into `curves.h/.cpp`, `screens.cpp`, `render.cpp` (kept as one file here so your project settings do not change).
- Batch each curve into one `glBegin(GL_LINES)` call (would cut draw-call overhead further; it means calling raw GL from `final.cpp`).
- A real undo history and an expression parser (`y = 2*sin(x)+1`) would replace most of the input screens.
