#include "app.h"

#include <utility>

#include "screens.h"

namespace plotter {

namespace {

struct Rect {                                        // inclusive bounds
    int left, bottom, right, top;
    bool contains(int x, int y) const {
        return x >= left && x <= right && y >= bottom && y <= top;
    }
};

const Rect kDarkToggleButton = {1300, 625, 1327, 655};
const Rect kMenuButton       = {  15, 625,   40, 650};
const Rect kBackButton       = { 570, 620,  590, 640};
const Rect kRecenterButton   = {1300, 510, 1334, 545};
const Rect kStartButton      = { 400, 200,  929, 270};

}  // namespace

std::size_t App::countOf(Family family) const {
    std::size_t n = 0;
    for (const Curve& c : curves)
        if (c.family == family) ++n;
    return n;
}

void App::showScreen(Screen next) {
    screen = next;
    input.clear();
    error.clear();
}

void App::recenter() {
    panX = 0.0;
    panY = 0.0;
}

bool App::addCurve(Curve&& curve) {
    const std::size_t sameKind = countOf(curve.family);
    if (sameKind >= kMaxCurvesPerFamily) return false;
    curve.colourSlot = static_cast<int>(sameKind % kPaletteSize);
    curves.push_back(std::move(curve));
    undone.clear();                                  // a new curve ends the redo chain
    return true;
}

bool App::undo() {
    if (curves.empty()) return false;
    undone.push_back(std::move(curves.back()));
    curves.pop_back();
    return true;
}

bool App::redo() {
    if (undone.empty()) return false;
    curves.push_back(std::move(undone.back()));
    undone.pop_back();
    return true;
}

void App::onMouseDown(MouseButton button, int x, int y) {
    if (titleVisible) {                              // only the start button works here
        if (button == MouseButton::Left && kStartButton.contains(x, y)) titleVisible = false;
        return;
    }

    dragX = x;                                       // anchor for a possible drag
    dragY = y;

    if (button == MouseButton::Right) {
        showScreen(Screen::MainMenu);
        return;
    }
    if (button != MouseButton::Left) return;

    if (kDarkToggleButton.contains(x, y)) darkMode = !darkMode;

    if (screen == Screen::Plot) {
        if (kMenuButton.contains(x, y)) showScreen(Screen::MainMenu);
    } else if (kBackButton.contains(x, y)) {
        showScreen(Screen::Plot);
    }

    if (isPanned() && kRecenterButton.contains(x, y)) recenter();
}

void App::onMouseDrag(int x, int y) {
    if (titleVisible) return;
    panX += dragX - x;
    panY += dragY - y;
    dragX = x;
    dragY = y;
}

void App::onKey(unsigned char key) {
    if (titleVisible) return;

    if (screen == Screen::Plot) {                    // no text entry here: shortcuts only
        if (key == kCtrlZ) undo();
        else if (key == kCtrlY) redo();
        return;
    }

    const ScreenSpec* spec = findSpec(screen);
    const std::size_t limit = spec ? spec->maxChars : kMaxInputChars;

    if (key == '\r' || key == '\n') {
        submitInput(*this);
    } else if (key == 8 || key == 127) {             // Backspace / Delete
        if (!input.empty()) input.pop_back();
        error.clear();
    } else if (key >= 32 && key < 127 && input.size() < limit) {
        input.push_back(static_cast<char>(key));
        error.clear();
    }
}

bool App::onSpecialKey(SpecialKey key) {
    if (key == SpecialKey::End) {                    // close menu -> title screen -> quit
        if (screen != Screen::Plot)
            showScreen(Screen::Plot);
        else if (!titleVisible)
            titleVisible = true;
        else
            return true;
    } else if (key == SpecialKey::Home && !titleVisible) {
        recenter();
    }
    return false;
}

}  // namespace plotter
