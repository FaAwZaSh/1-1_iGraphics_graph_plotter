// Draws the whole scene through a Canvas. Knows nothing about iGraphics or OpenGL.
#pragma once

#include <vector>

#include "app.h"
#include "canvas.h"

namespace plotter {

class Renderer {
public:
    void draw(const App& app, Canvas& canvas);

private:
    void drawGrid(const App& app, const Rgb& ink, Canvas& canvas);
    void drawAxes(const App& app, const Rgb& ink, Canvas& canvas);
    void drawAxisNumbers(const App& app, const Rgb& ink, Canvas& canvas) const;
    void drawCurve(const Curve& curve, const App& app, Canvas& canvas);
    void drawPanel(const App& app, Canvas& canvas) const;
    void drawButtons(const App& app, Canvas& canvas) const;
    void drawTitleScreen(Canvas& canvas) const;

    std::vector<Vec2> verts_;                        // reused every frame: one batch of segments
};

}  // namespace plotter
