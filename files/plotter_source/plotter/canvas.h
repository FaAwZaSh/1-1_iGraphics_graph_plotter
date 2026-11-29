// The only thing the scene renderer knows about the outside world.
// final.cpp implements it on top of iGraphics / OpenGL; the tests implement it
// by recording the calls.
#pragma once

#include <vector>

#include "geometry.h"

namespace plotter {

enum class Font { Small, Label };                  // 8x13 prompt text, 18 pt axis numbers

enum class Image {
    Background, Title, Design, TitleName, TitleId, StartButton,    // title screen
    DarkToggle, MenuArrow, BackArrow, Recenter                     // buttons
};

class Canvas {
public:
    virtual ~Canvas() = default;

    virtual void setColor(const Rgb& colour) = 0;
    virtual void fillRect(double left, double bottom, double width, double height) = 0;

    // Draws one 1-pixel line between every consecutive pair: (v0,v1), (v2,v3), ...
    // A whole grid or curve is handed over in a single call.
    virtual void lines(const std::vector<Vec2>& endpoints) = 0;

    virtual void text(double x, double y, const char* str, Font font) = 0;
    virtual void image(Image which, int x, int y) = 0;
};

}  // namespace plotter
