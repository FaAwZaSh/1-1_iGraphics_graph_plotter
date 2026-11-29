// Application state and how user input changes it. No drawing, no iGraphics.
#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "curves.h"

namespace plotter {

enum class Screen {
    Plot,                                            // no panel: just the graph
    MainMenu,
    LineMenu, LineSlopeIntercept, LineIntercepts, LinePointSlope,
    QuadMenu, QuadStandard, QuadVertex, QuadRoots,
    ConicMenu, CircleMenu, CircleCentreRadius, CircleGeneral,
    ParabolaMenu, ParabolaVertical, ParabolaHorizontal,
    EllipseInput, HyperbolaInput,
    ExpMenu, ExpE, ExpNegE, ExpBase, ExpNegBase,
    LogMenu, Log10Input, LnInput,
    TrigMenu, SinInput, CosInput, TanInput, CosecInput, SecInput, CotInput,
    InvTrigMenu, ArcSinInput, ArcCosInput, ArcTanInput, ArcCosecInput, ArcSecInput, ArcCotInput,
    FormulaInput
};

enum class MouseButton { Left, Right, Other };
enum class SpecialKey { Home, End, Other };

constexpr std::size_t kMaxCurvesPerFamily = 50;
constexpr std::size_t kMaxInputChars = 96;
constexpr unsigned char kCtrlY = 25;                 // redo
constexpr unsigned char kCtrlZ = 26;                 // undo

struct App {
    Screen screen = Screen::Plot;
    bool titleVisible = true;
    bool darkMode = false;

    std::string input;                               // text being typed
    std::string error;                               // shown under the input line

    double panX = 0.0, panY = 0.0;                   // how far the view is scrolled
    double dragX = 0.0, dragY = 0.0;                 // last mouse position while dragging

    std::vector<Curve> curves;                       // in the order they were added
    std::vector<Curve> undone;                       // what Ctrl+Y can bring back

    bool isPanned() const { return panX != 0.0 || panY != 0.0; }
    std::size_t countOf(Family family) const;

    void showScreen(Screen next);                    // also clears the typed text
    void recenter();
    bool addCurve(Curve&& curve);                    // false if that family is full
    bool undo();
    bool redo();

    // Input events. Coordinates are window pixels with the origin bottom-left.
    void onMouseDown(MouseButton button, int x, int y);
    void onMouseDrag(int x, int y);
    void onKey(unsigned char key);
    bool onSpecialKey(SpecialKey key);               // true => the program should quit
};

}  // namespace plotter
