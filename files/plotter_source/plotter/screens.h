// The menu and input screens, described as data, and what Enter does on each.
#pragma once

#include <cstddef>
#include <vector>

#include "app.h"
#include "curves.h"

namespace plotter {

struct ScreenSpec {
    Screen id;
    std::vector<const char*> lines;                  // prompt text, top to bottom
    int lineSpacing;                                 // pixels between prompt lines
    int echoY;                                       // where the typed text is shown
    std::vector<Screen> choices;                     // non-empty: this is a menu
    int valueCount;                                  // > 0: that many numbers are expected ...
    Builder build;                                   //      ... and this turns them into a curve
    bool formula;                                    // true: the text is a formula y = f(x)
    std::size_t maxChars;                            // longest text the screen accepts
};

// nullptr for Screen::Plot, which has no panel.
const ScreenSpec* findSpec(Screen id);

// Enter was pressed on a menu or input screen.
void submitInput(App& app);

}  // namespace plotter
