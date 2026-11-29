# How to Compile and Run Graph Plotter

This folder contains the refactored C++11 source code for the iGraphics Graph Plotter inside [`plotter_source/plotter/`](plotter_source/plotter/).

> **Important:** This directory only contains the refactored application source files and unit tests. To build the full graphical application, you must combine these files with your existing iGraphics template (`iGraphics.h`, `stb_image.h`, OpenGL/GLUT libraries, and the `.bmp` assets).

---

## 1. File Overview

Inside [`plotter_source/plotter/`](plotter_source/plotter/):

- **Application `.cpp` files (6 total — compile and link all 6 for the app):**
  - `final.cpp` — Entry point (`main()`), `iGraphics.h` callbacks, OpenGL `Canvas` implementation, and `.bmp` sprite loader.
  - `app.cpp` — Application state, undo/redo, mouse, and keyboard handling.
  - `curves.cpp` — Curve models, math builders, and adaptive formula sampler.
  - `expression.cpp` — Formula parser (`y = f(x)`).
  - `render.cpp` — Scene, grid, axis labels, and UI panel renderer.
  - `screens.cpp` — Menu and input screen definitions.
- **Header `.h` files (7 total):**
  - `app.h`, `canvas.h`, `curves.h`, `expression.h`, `geometry.h`, `render.h`, `screens.h`
- **Unit tests (standalone, no OpenGL required):**
  - `tests/test_main.cpp` — Do **not** include this file in the main iGraphics app build (it defines its own `main()`).

---

## 2. Prerequisites

1. **A C++11 (or newer) compiler:**
   - **Visual Studio 2015 or newer** (Visual Studio 2013 will **not** compile this code), **or**
   - **GCC / MinGW 4.9 or newer** (`-std=c++11`).
2. **Your iGraphics template files:**
   - `iGraphics.h` (and `stb_image.h`, which `iGraphics.h` includes)
   - OpenGL / GLUT / freeglut headers and libraries from your course setup (`opengl32`, `glu32`, `freeglut` or `glut32`).
3. **Runtime `.bmp` assets** (must be in the working directory when running the executable):
   - `background.bmp`
   - `title.bmp`
   - `design.bmp`
   - `title_name.bmp`
   - `title_ID.bmp`
   - `startpkmn.bmp`
   - `darkmode2.bmp`
   - `rightarrow.bmp`
   - `leftarrow.bmp`
   - `center.bmp`

---

## 3. Building the Full Graphical Application

### Before You Start
Copy all **6 `.cpp` files** and **7 `.h` files** from `plotter_source/plotter/` into the same folder as `iGraphics.h` (and your `.bmp` files).

> **Critical Rule:** `final.cpp` must remain the **only** `.cpp` file that `#include`s `"iGraphics.h"`. `iGraphics.h` defines functions and globals directly in the header, so including it in more than one `.cpp` file will cause duplicate-symbol linker errors.

### Option A: Visual Studio (2015 / 2017 / 2019 / 2022)

1. Open your existing working iGraphics Visual Studio project (`.sln` / `.vcxproj`).
2. Copy all `.cpp` and `.h` files from `plotter_source/plotter/` into the project's source directory next to `iGraphics.h`.
   - If your template has an existing `iMain.cpp` or old `final.cpp`, replace/remove it so there is only **one** `main()`.
3. In **Solution Explorer**, right-click **Source Files** → **Add** → **Existing Item...** and add:
   - `app.cpp`
   - `curves.cpp`
   - `expression.cpp`
   - `render.cpp`
   - `screens.cpp`
   - `final.cpp` (if not already in the project)
   - *(Do **not** add `tests/test_main.cpp`.)*
4. *(Optional)* Add the 7 `.h` files under **Header Files**.
5. Build and run (`Ctrl+F5` or `F5`).
   - Make sure the 10 `.bmp` files (and any required `freeglut.dll` / `glut32.dll`) are in your **Working Directory** (*Project Properties → Debugging → Working Directory*).

### Option B: MinGW / GCC (`g++`) on Windows

Open a terminal in the folder containing `iGraphics.h`, the 6 `.cpp` files, and the 7 `.h` files, then compile with:

```powershell
g++ -std=c++11 -I. final.cpp app.cpp curves.cpp expression.cpp render.cpp screens.cpp -o plotter.exe -lfreeglut -lopengl32 -lglu32 -lwinmm -lgdi32
```

Notes:
- If your iGraphics kit uses `glut32` instead of `freeglut`, replace `-lfreeglut` with `-lglut32`.
- If your GL/GLUT headers and `.a`/`.lib` files are in custom folders, add `-I<include-path>` and `-L<lib-path>` to the command.
- Run the program from the folder containing the `.bmp` files (and `freeglut.dll` / `glut32.dll` if dynamically linked):
  ```powershell
  .\plotter.exe
  ```

### Option C: Code::Blocks (MinGW)

1. Open your existing iGraphics Code::Blocks project.
2. Copy all 6 `.cpp` and 7 `.h` files next to `iGraphics.h`.
3. Remove any old `iMain.cpp` / old `final.cpp` from the project, then right-click the project → **Add files...** and add `final.cpp`, `app.cpp`, `curves.cpp`, `expression.cpp`, `render.cpp`, and `screens.cpp` (do **not** add `tests/test_main.cpp`).
4. Go to **Project → Build options → Compiler settings → Compiler flags** and enable C++11 (`-std=c++11`).
5. Build and run (`F9`).

---

## 4. Building and Running the Unit Tests (No OpenGL Required)

The core logic (`app`, `curves`, `expression`, `render`, `screens`) does not depend on `iGraphics.h` or OpenGL, so you can compile and run the test suite directly inside `plotter_source/plotter/`.

### Using `g++` (MinGW / Linux / macOS)

From `plotter_source/plotter/`:

```powershell
g++ -std=c++11 -I. tests/test_main.cpp curves.cpp expression.cpp app.cpp screens.cpp render.cpp -o tests/run_tests.exe
.\tests\run_tests.exe
```

### Using MSVC (`cl`) in Developer PowerShell for VS

From `plotter_source/plotter/`:

```powershell
cl /EHsc /std:c++14 /I. tests\test_main.cpp curves.cpp expression.cpp app.cpp screens.cpp render.cpp /Fe:tests\run_tests.exe
.\tests\run_tests.exe
```

*(On Visual Studio 2015, omit `/std:c++14`.)*

---

## 5. Troubleshooting

| Error | Cause | Fix |
|---|---|---|
| `multiple definition of iLine` / duplicate symbol linker errors | `iGraphics.h` is included in more than one `.cpp` file, or an old entry `.cpp` file is still in the project. | Keep `#include "iGraphics.h"` only in `final.cpp` and remove any old `iMain.cpp` / duplicate file. |
| `multiple definition of main` | `tests/test_main.cpp` was added to the app build, or an old `.cpp` with `main()` remains. | Exclude `tests/test_main.cpp` from the main app build and ensure only `final.cpp` defines `main()`. |
| `undefined reference to plotter::...` | One or more `.cpp` files (`app.cpp`, `curves.cpp`, `expression.cpp`, `render.cpp`, `screens.cpp`) were not compiled/linked. | Add all 6 `.cpp` files to your project or `g++` command. |
| Errors on `enum class`, `constexpr`, or lambdas | Compiler is older than C++11 or C++11 mode is disabled. | Enable `-std=c++11` (GCC/MinGW) or use Visual Studio 2015+. |
| `freeglut ERROR: Function <glutCreateWindow> called without first calling 'glutInit'` | Your `iGraphics.h` does not call `glutInit` inside `iInitialize`, and `main()` does not call it either (common when using MSYS2 `freeglut`). | Call `glutInit(&argc, argv);` in `main(int argc, char** argv)` before `iInitialize(...)` (or inside `iGraphics.h` before `glutCreateWindow`), in **only one** place. |
| `Could not load image '...bmp'` in console | `.bmp` files are not in the current working directory. | Run the executable from the folder containing the 10 `.bmp` files (or set the Working Directory in Visual Studio). |
