#include "render.h"

#include <cmath>
#include <cstdio>
#include <cstddef>

#include "screens.h"

namespace plotter {

namespace {

// Background grid. The extent of the original program is kept.
constexpr int    kGridCells  = 10000;
constexpr double kGridStartX = -10125.0;           // first vertical line
constexpr double kGridStartY = -10023.0;           // first horizontal line
constexpr int    kMajorEvery = 5;                  // every 5th line is doubled

// Axis number labels sit every 5 units (150 px).
constexpr int    kLabelStepUnits = 5;
constexpr double kLabelStepPx    = kLabelStepUnits * kUnit;
constexpr double kLabelMarginX   = 80.0;           // text is up to ~70 px wide
constexpr double kLabelMarginY   = 40.0;

constexpr double kCullMargin = 4.0;

const Rgb kLightPalette[kPaletteSize] = {
    {0, 0, 0}, {76, 152, 89}, {205, 87, 84}, {67, 128, 188}, {93, 73, 168}};
const Rgb kDarkPalette[kPaletteSize] = {
    {255, 255, 255}, {50, 162, 166}, {170, 115, 61}, {169, 178, 86}, {198, 115, 184}};

// Indices i in [lo, hi] for which  base + sign*step*i  lies inside [winMin, winMax].
// This is how only the part of a regular pattern (grid lines, axis numbers) that is
// on screen gets drawn: solve  winMin <= base + step*i <= winMax  for i instead of
// looping over every i and testing it. Returns false when there are none.
bool visibleIndices(int sign, double base, double step, double winMin, double winMax,
                    int lo, int hi, int& first, int& last) {
    double f, l;
    if (sign > 0) {
        f = std::ceil((winMin - base) / step);
        l = std::floor((winMax - base) / step);
    } else {
        f = std::ceil((base - winMax) / step);
        l = std::floor((base - winMin) / step);
    }
    first = static_cast<int>(clampTo(f, lo, hi + 1.0));
    last = static_cast<int>(clampTo(l, lo - 1.0, hi));
    return first <= last;
}

bool segmentOffscreen(const Vec2& a, const Vec2& b, double panX, double panY) {
    const double ax = a.x - panX, bx = b.x - panX, ay = a.y - panY, by = b.y - panY;
    return (ax < -kCullMargin && bx < -kCullMargin) ||
           (ax > kWindowW + kCullMargin && bx > kWindowW + kCullMargin) ||
           (ay < -kCullMargin && by < -kCullMargin) ||
           (ay > kWindowH + kCullMargin && by > kWindowH + kCullMargin);
}

void addSegment(std::vector<Vec2>& v, double x1, double y1, double x2, double y2) {
    v.push_back(Vec2{x1, y1});
    v.push_back(Vec2{x2, y2});
}

void drawNumber(Canvas& canvas, double x, double y, int value) {
    char text[16];
    snprintf(text, sizeof text, "%d", value);
    canvas.text(x, y, text, Font::Label);
}

// Where an axis' numbers go as the view is scrolled: next to the axis while it is
// on screen, otherwise they stick to the nearest edge of the window.
enum class Dock { Follow, Low, High };

Dock dockFor(double axisPos, double followMin, double followMax) {
    if (axisPos > followMin && axisPos < followMax) return Dock::Follow;
    return axisPos >= followMax ? Dock::High : Dock::Low;
}

}  // namespace

void Renderer::draw(const App& app, Canvas& canvas) {
    const Rgb& ink = app.darkMode ? kWhite : kBlack;

    canvas.setColor(app.darkMode ? kBlack : kWhite);
    canvas.fillRect(0, 0, kWindowW, kWindowH);

    drawGrid(app, ink, canvas);
    drawAxes(app, ink, canvas);
    drawAxisNumbers(app, ink, canvas);

    for (const Curve& curve : app.curves) drawCurve(curve, app, canvas);

    drawPanel(app, canvas);
    drawButtons(app, canvas);
    if (app.titleVisible) drawTitleScreen(canvas);
}

void Renderer::drawGrid(const App& app, const Rgb& ink, Canvas& canvas) {
    verts_.clear();
    int first, last;

    // vertical line i is at screen x = kGridStartX + kUnit*i - panX
    if (visibleIndices(1, kGridStartX - app.panX, kUnit, -1.0, kWindowW + 1.0, 0,
                       kGridCells - 1, first, last)) {
        for (int i = first; i <= last; ++i) {
            const double x = kGridStartX + kUnit * i - app.panX;
            addSegment(verts_, x, -1, x, kWindowH + 1);
            if (i % kMajorEvery == 0) addSegment(verts_, x + 0.5, -1, x + 0.5, kWindowH + 1);
        }
    }
    // horizontal line j is at screen y = kGridStartY + kUnit*j - panY
    if (visibleIndices(1, kGridStartY - app.panY, kUnit, -1.0, kWindowH + 1.0, 0,
                       kGridCells - 1, first, last)) {
        for (int j = first; j <= last; ++j) {
            const double y = kGridStartY + kUnit * j - app.panY;
            addSegment(verts_, -1, y, kWindowW + 1, y);
            if (j % kMajorEvery == 0) addSegment(verts_, -1, y + 1, kWindowW + 1, y + 1);
        }
    }
    canvas.setColor(ink);
    canvas.lines(verts_);
}

void Renderer::drawAxes(const App& app, const Rgb& ink, Canvas& canvas) {
    verts_.clear();
    const double ax = kOriginX - app.panX, ay = kOriginY - app.panY;
    for (int d = -1; d <= 1; ++d) addSegment(verts_, ax + d, -1, ax + d, kWindowH + 1);   // y-axis, 3 px
    for (int d = 0; d <= 2; ++d) addSegment(verts_, -1, ay + d, kWindowW + 1, ay + d);    // x-axis, 3 px
    canvas.setColor(ink);
    canvas.lines(verts_);
}

void Renderer::drawAxisNumbers(const App& app, const Rgb& ink, Canvas& canvas) const {
    canvas.setColor(ink);

    // --- numbers along the x-axis (y = Oy - panY on screen) ---
    {
        const Dock dock = dockFor(kOriginY - app.panY, -40.0, 640.0);
        const double y = dock == Dock::Follow ? kOriginY - 20.0 - app.panY
                       : dock == Dock::High   ? 660.0
                                              : 0.0;
        // x offset of the text relative to the tick, for positive / negative values
        const double dxPositive = dock == Dock::High ? 0.0 : -5.0;
        const double dxNegative = dock == Dock::Follow ? -15.0 : -5.0;

        for (int sign = 1; sign >= -1; sign -= 2) {
            const double dx = sign > 0 ? dxPositive : dxNegative;
            int first, last;
            if (!visibleIndices(sign, kOriginX + dx - app.panX, kLabelStepPx, -kLabelMarginX,
                                kWindowW + kLabelMarginX, 1, kGridCells - 1, first, last))
                continue;
            for (int i = first; i <= last; ++i)
                drawNumber(canvas, kOriginX + sign * kLabelStepPx * i + dx - app.panX, y,
                           sign * kLabelStepUnits * i);
        }
    }

    // --- numbers along the y-axis (x = Ox - panX on screen) ---
    {
        const Dock dock = dockFor(kOriginX - app.panX, -10.0, 1340.0);
        for (int sign = 1; sign >= -1; sign -= 2) {
            double x, dy;
            if (dock == Dock::Follow) {
                x = kOriginX - (sign > 0 ? 10.0 : 15.0) - app.panX;
                dy = sign > 0 ? -19.5 : -12.5;
            } else {
                x = dock == Dock::High ? (sign > 0 ? 1335.0 : 1320.0) : 0.0;
                dy = sign > 0 ? -9.5 : -12.5;
            }
            int first, last;
            if (!visibleIndices(sign, kOriginY + dy - app.panY, kLabelStepPx, -kLabelMarginY,
                                kWindowH + kLabelMarginY, sign > 0 ? 0 : 1, kGridCells - 1,
                                first, last))
                continue;
            for (int i = first; i <= last; ++i)
                drawNumber(canvas, x, kOriginY + sign * kLabelStepPx * i + dy - app.panY,
                           sign * kLabelStepUnits * i);
        }
    }
}

void Renderer::drawCurve(const Curve& curve, const App& app, Canvas& canvas) {
    verts_.clear();
    for (const Strand& strand : curve.strands) {
        for (std::size_t i = 1; i < strand.size(); ++i) {
            const Vec2& a = strand[i - 1];
            const Vec2& b = strand[i];
            if (segmentOffscreen(a, b, app.panX, app.panY)) continue;
            for (const Vec2& o : curve.offsets)
                addSegment(verts_, a.x + o.x - app.panX, a.y + o.y - app.panY,
                           b.x + o.x - app.panX, b.y + o.y - app.panY);
        }
    }
    if (verts_.empty()) return;
    canvas.setColor((app.darkMode ? kDarkPalette : kLightPalette)[curve.colourSlot]);
    canvas.lines(verts_);
}

void Renderer::drawPanel(const App& app, Canvas& canvas) const {
    const ScreenSpec* spec = findSpec(app.screen);
    if (!spec) return;

    canvas.setColor(kBlack);
    canvas.fillRect(0, 380, 600, 300);

    canvas.setColor(kWhite);
    int y = 660;
    for (const char* line : spec->lines) {
        canvas.text(5, y, line, Font::Small);
        y -= spec->lineSpacing;
    }
    canvas.text(5, spec->echoY, app.input.c_str(), Font::Small);

    if (!app.error.empty()) {
        canvas.setColor(Rgb{255, 110, 110});
        canvas.text(5, spec->echoY - 20, app.error.c_str(), Font::Small);
    }
}

void Renderer::drawButtons(const App& app, Canvas& canvas) const {
    canvas.image(Image::DarkToggle, 1300, 625);
    if (app.screen == Screen::Plot)
        canvas.image(Image::MenuArrow, 15, 625);
    else
        canvas.image(Image::BackArrow, 570, 620);
    if (app.isPanned()) canvas.image(Image::Recenter, 1300, 510);
}

void Renderer::drawTitleScreen(Canvas& canvas) const {
    canvas.image(Image::Background, 0, 0);
    canvas.image(Image::Title, 320, 500);
    canvas.image(Image::Design, 470, 430);
    canvas.image(Image::TitleName, 340, 360);
    canvas.image(Image::TitleId, 740, 360);
    canvas.image(Image::StartButton, 400, 200);
}

}  // namespace plotter
