// =============================================================================
//  Graph Plotter  -  an iGraphics application
//
//  Controls
//    Left button drag ........ pan the graph
//    Right button ............ open the "what do you want to plot" menu
//    Arrow buttons (on screen) open / close the menu; the moon icon toggles
//                              dark mode; the crosshair icon re-centres the view
//    Menus ................... type the number of an entry, press Enter
//    Input screens ........... type the values separated by spaces, press Enter
//                              (Backspace edits the line)
//    Home .................... remove the most recent curve of every kind
//    End ..................... close menu -> title screen -> exit
//
//  Layout of this file
//    1. Constants
//    2. Small value types and colours
//    3. Curve model and curve builders (all maths lives here)
//    4. Application state
//    5. Menu / input-screen table and input handling
//    6. Rendering
//    7. iGraphics callbacks and main()
//
//  Requires C++11. Every curve is sampled once, when the user adds it, and the
//  samples are cached; a frame only draws what is on screen.
// =============================================================================

#include "iGraphics.h"

#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

namespace {

// =============================================================================
// 1. Constants
// =============================================================================

constexpr int    kWindowW  = 1350;
constexpr int    kWindowH  = 680;
constexpr int    kConsoleH = 650;                  // the graph origin is placed
constexpr double kOriginX  = kWindowW / 2.0;       // from this height, not from
constexpr double kOriginY  = kConsoleH / 2.0;      // the window height
constexpr double kUnit     = 30.0;                 // pixels per graph unit
constexpr double kPi       = 3.14159265358979323846;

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

// Sampling
constexpr double kSampleStep = 0.15;               // graph units between samples
constexpr int    kArmSteps   = 667;                // 100 units each side of an apex
constexpr double kTrigStart  = -100.0;
constexpr int    kTrigSteps  = 1501;
constexpr double kLogStart   = -10.0;
constexpr int    kLogSteps   = 801;
constexpr double kExpStart   = 100.0;              // exp(+-x) curves
constexpr int    kExpSteps   = 801;
constexpr double kBaseStart  = 120.0;              // a^(+-x) curves
constexpr int    kBaseSteps  = 1001;
constexpr int    kRoundSlices = 500;               // circles and ellipses
constexpr double kLineHalfSpan = 1000.0;           // straight lines: x in [-1000, 1000]

constexpr double kMaxCoord     = 1.0e5;            // pixel clamp for steep curves
constexpr double kMaxLinePixel = 1.0e9;
constexpr double kCullMargin   = 4.0;

constexpr std::size_t kMaxCurvesPerFamily = 50;
constexpr std::size_t kMaxInputChars      = 96;
constexpr int         kMaxValues          = 4;     // most values any input screen takes

// =============================================================================
// 2. Small value types and colours
// =============================================================================

struct Vec2 {
    double x, y;
};

using Strand = std::vector<Vec2>;                  // one connected polyline

struct Rect {                                      // inclusive bounds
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

struct Rgb {
    unsigned char r, g, b;
};

const Rgb kBlack = {0, 0, 0};
const Rgb kWhite = {255, 255, 255};

constexpr int kPaletteSize = 5;
const Rgb kLightPalette[kPaletteSize] = {
    {0, 0, 0}, {76, 152, 89}, {205, 87, 84}, {67, 128, 188}, {93, 73, 168}};
const Rgb kDarkPalette[kPaletteSize] = {
    {255, 255, 255}, {50, 162, 166}, {170, 115, 61}, {169, 178, 86}, {198, 115, 184}};

void setPen(const Rgb& c) { iSetColor(c.r, c.g, c.b); }

inline double clampTo(double v, double lo, double hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

// iText() takes a non-const char* but never modifies the string.
void drawText(double x, double y, const char* text, void* font = GLUT_BITMAP_8_BY_13) {
    iText(x, y, const_cast<char*>(text), font);
}

// =============================================================================
// 3. Curve model and curve builders
// =============================================================================

// Every kind of curve the user can add. Curves are kept (and drawn) per family;
// the colour of a new curve is the number of curves its family already has.
enum class Family {
    Line, Circle, Ellipse, Quadratic, Parabola,
    ExpE, ExpNegE, ExpBase, ExpNegBase,
    Hyperbola, Log10, LogE,
    Sin, Cos, Tan, Cosec, Sec, Cot,
    ArcSin, ArcCos, ArcTan, ArcCosec, ArcSec, ArcCot,
    Count
};
constexpr int kFamilyCount = static_cast<int>(Family::Count);

// A curve is drawn once per offset so that it looks thicker than one pixel.
struct Stroke {
    const Vec2* offsets;
    int count;
};

template <std::size_t N>
Stroke makeStroke(const Vec2 (&offsets)[N]) {
    return Stroke{offsets, static_cast<int>(N)};
}

const Vec2 kOffsetsSingle[]   = {{0, 0}};
const Vec2 kOffsetsLine[]     = {{0, 0}, {1, 0}, {2, 0}};
const Vec2 kOffsetsConic[]    = {{0, 0}, {0.75, 0}, {0.25, 0}, {0.5, 0}};
const Vec2 kOffsetsHyperbola[] = {{0, 0}, {1, 0}, {-1, 0}};
const Vec2 kOffsetsExpo[]     = {{0, 0}, {0.5, 0}, {-0.5, 0}};
const Vec2 kOffsetsDiagonal[] = {{0, 0}, {0.5, 0.5}, {-0.5, -0.5}};
const Vec2 kOffsetsInverse[]  = {{0, 0}, {0.75, 0.75}, {-0.75, -0.75}};

const Stroke kStrokeSingle    = makeStroke(kOffsetsSingle);
const Stroke kStrokeLine      = makeStroke(kOffsetsLine);
const Stroke kStrokeConic     = makeStroke(kOffsetsConic);
const Stroke kStrokeHyperbola = makeStroke(kOffsetsHyperbola);
const Stroke kStrokeExpo      = makeStroke(kOffsetsExpo);
const Stroke kStrokeDiagonal  = makeStroke(kOffsetsDiagonal);
const Stroke kStrokeInverse   = makeStroke(kOffsetsInverse);

struct Curve {
    Family family = Family::Line;
    int colourSlot = 0;
    Stroke stroke = kStrokeSingle;
    std::vector<Strand> strands;                   // pixel space, before panning
};

// Graph units -> pixels (before panning). Very steep curves are clamped so that
// the coordinates stay inside what OpenGL handles well.
Vec2 toPixel(double gx, double gy) {
    return Vec2{clampTo(gx * kUnit + kOriginX, -kMaxCoord, kMaxCoord),
                clampTo(gy * kUnit + kOriginY, -kMaxCoord, kMaxCoord)};
}

// Pole "cells". A pole (asymptote) lies between two samples when their cells
// differ, and the polyline is broken there instead of joining +inf to -inf.
inline double noPole(double) { return 0.0; }
inline double poleAtMultiplesOfPi(double u) { return std::floor(u / kPi); }              // 1/sin, cot
inline double poleAtOddHalfPi(double u) { return std::floor((u + kPi / 2.0) / kPi); }    // 1/cos, tan
inline double poleAtZero(double u) { return u < 0.0 ? -1.0 : 1.0; }                      // 1/u

// Samples t = t0 + i*dt, i = 0..steps. `eval(t)` returns the graph-space point,
// or a point with a NaN/inf coordinate where the curve is undefined.
template <typename Eval, typename Pole>
std::vector<Strand> trace(double t0, double dt, int steps, Eval eval, Pole poleCell) {
    std::vector<Strand> strands;
    Strand run;
    double runCell = 0.0;

    auto flush = [&]() {
        if (run.size() >= 2) strands.push_back(std::move(run));
        run.clear();
    };

    for (int i = 0; i <= steps; ++i) {
        const double t = t0 + dt * i;                // no accumulated rounding drift
        const Vec2 g = eval(t);
        if (!std::isfinite(g.x) || !std::isfinite(g.y)) {
            flush();
            continue;
        }
        const double cell = poleCell(t);
        if (!run.empty() && cell != runCell) flush();
        run.push_back(toPixel(g.x, g.y));
        runCell = cell;
    }
    flush();
    return strands;
}

// Two arms leaving the apex t = 0, one towards +t and one towards -t.
template <typename Eval>
std::vector<Strand> traceArms(Eval eval) {
    std::vector<Strand> out = trace(0.0, kSampleStep, kArmSteps, eval, noPole);
    std::vector<Strand> back = trace(0.0, -kSampleStep, kArmSteps, eval, noPole);
    out.insert(out.end(), std::make_move_iterator(back.begin()),
               std::make_move_iterator(back.end()));
    return out;
}

void addRound(Curve& c, double cx, double cy, double rx, double ry) {   // pixels
    Strand s;
    s.reserve(kRoundSlices + 1);
    for (int i = 0; i <= kRoundSlices; ++i) {
        const double a = 2.0 * kPi * i / kRoundSlices;
        s.push_back(Vec2{cx + rx * std::cos(a), cy + ry * std::sin(a)});
    }
    c.strands.push_back(std::move(s));
}

// ---- straight lines ---------------------------------------------------------

template <typename F>
bool makeLine(Curve& c, F f) {
    const double y0 = f(-kLineHalfSpan) * kUnit + kOriginY;
    const double y1 = f(kLineHalfSpan) * kUnit + kOriginY;
    if (!std::isfinite(y0) || !std::isfinite(y1) ||
        std::fabs(y0) > kMaxLinePixel || std::fabs(y1) > kMaxLinePixel)
        return false;
    c.family = Family::Line;
    c.stroke = kStrokeLine;
    c.strands.push_back(Strand{Vec2{-kLineHalfSpan * kUnit + kOriginX, y0},
                               Vec2{kLineHalfSpan * kUnit + kOriginX, y1}});
    return true;
}

bool buildLineSlopeIntercept(const double* v, Curve& c) {      // y = m x + c
    const double m = v[0], k = v[1];
    return makeLine(c, [=](double x) { return m * x + k; });
}

bool buildLineIntercepts(const double* v, Curve& c) {          // x/a + y/b = 1
    const double p = v[0], q = v[1];
    if (p == 0.0) return false;
    return makeLine(c, [=](double x) { return q - (q / p) * x; });
}

bool buildLinePointSlope(const double* v, Curve& c) {          // y - y1 = m (x - x1)
    const double y1 = v[0], x1 = v[1], m = v[2];
    return makeLine(c, [=](double x) { return y1 + m * (x - x1); });
}

// ---- quadratics and parabolas -------------------------------------------------

template <typename Eval>
bool makeConicArms(Curve& c, Family family, Eval eval) {
    c.family = family;
    c.stroke = kStrokeConic;
    c.strands = traceArms(eval);
    return !c.strands.empty();
}

bool buildQuadStandard(const double* v, Curve& c) {            // y = a x^2 + b x + c
    const double a = v[0], b = v[1], k = v[2];
    if (a == 0.0) return false;
    const double apex = -b / (2.0 * a);
    return makeConicArms(c, Family::Quadratic, [=](double t) {
        const double x = apex + t;
        return Vec2{x, (a * x + b) * x + k};
    });
}

bool buildQuadVertex(const double* v, Curve& c) {              // y = a (x-h)^2 + k
    const double a = v[0], h = v[1], k = v[2];
    return makeConicArms(c, Family::Quadratic,
                         [=](double t) { return Vec2{h + t, a * t * t + k}; });
}

bool buildQuadRoots(const double* v, Curve& c) {               // y = a (x-R1)(x-R2)
    const double a = v[0], r1 = v[1], r2 = v[2];
    const double apex = (r1 + r2) / 2.0;
    return makeConicArms(c, Family::Quadratic, [=](double t) {
        const double x = apex + t;
        return Vec2{x, a * (x - r1) * (x - r2)};
    });
}

bool buildParabolaVertical(const double* v, Curve& c) {        // y = a (x-h)^2 + k
    const double a = v[0], h = v[1], k = v[2];
    return makeConicArms(c, Family::Parabola,
                         [=](double t) { return Vec2{h + t, a * t * t + k}; });
}

bool buildParabolaHorizontal(const double* v, Curve& c) {      // x = a (y-k)^2 + h
    const double a = v[0], k = v[1], h = v[2];
    return makeConicArms(c, Family::Parabola,
                         [=](double t) { return Vec2{a * t * t + h, k + t}; });
}

// ---- circle, ellipse, hyperbola -----------------------------------------------

bool makeCircle(Curve& c, double h, double k, double r) {
    if (!(r > 0.0) || !std::isfinite(h) || !std::isfinite(k) || !std::isfinite(r)) return false;
    c.family = Family::Circle;
    c.stroke = kStrokeSingle;
    const double cx = h * kUnit + kOriginX, cy = k * kUnit + kOriginY, rp = r * kUnit;
    addRound(c, cx, cy, rp, rp);
    addRound(c, cx, cy, rp + 0.5, rp + 0.5);
    addRound(c, cx, cy, rp + 1.0, rp + 1.0);
    return true;
}

bool buildCircleCentreRadius(const double* v, Curve& c) {      // (x-h)^2 + (y-k)^2 = r^2
    return makeCircle(c, v[0], v[1], v[2]);
}

bool buildCircleGeneral(const double* v, Curve& c) {           // x^2+y^2+2gx+2fy+c = 0
    const double g = v[0], f = v[1], k = v[2];
    return makeCircle(c, -g, -f, std::sqrt(g * g + f * f - k));
}

bool buildEllipse(const double* v, Curve& c) {                 // (x-h)^2/a^2 + (y-k)^2/b^2 = 1
    const double h = v[0], k = v[1], a = v[2] * kUnit, b = v[3] * kUnit;
    if (!(a > 0.0) || !(b > 0.0)) return false;
    c.family = Family::Ellipse;
    c.stroke = kStrokeSingle;
    const double cx = h * kUnit + kOriginX, cy = k * kUnit + kOriginY;
    addRound(c, cx, cy, a, b);
    addRound(c, cx, cy, a + 0.5, b + 0.5);
    addRound(c, cx, cy, a - 0.5, b - 0.5);
    return true;
}

bool buildHyperbola(const double* v, Curve& c) {               // (x-h)^2/a^2 - (y-k)^2/b^2 = 1
    const double h = v[0], a = std::fabs(v[1]), k = v[2], b = std::fabs(v[3]);
    if (a == 0.0 || b == 0.0) return false;
    c.family = Family::Hyperbola;
    c.stroke = kStrokeHyperbola;
    for (int side = -1; side <= 1; side += 2) {                // left / right branch
        for (int half = -1; half <= 1; half += 2) {            // lower / upper half
            // t = distance past the vertex, so x - h = +-(a + t)
            std::vector<Strand> arm = trace(0.0, kSampleStep, kArmSteps, [=](double t) {
                return Vec2{h + side * (a + t), k + half * (b / a) * std::sqrt(t * (t + 2.0 * a))};
            }, noPole);
            c.strands.insert(c.strands.end(), std::make_move_iterator(arm.begin()),
                             std::make_move_iterator(arm.end()));
        }
    }
    return !c.strands.empty();
}

// ---- exponentials ---------------------------------------------------------------

template <typename F>
bool makeExpo(Curve& c, Family family, double x0, double dx, int steps, F f) {
    c.family = family;
    c.stroke = kStrokeExpo;
    c.strands = trace(x0, dx, steps, [=](double x) { return Vec2{x, f(x)}; }, noPole);
    return !c.strands.empty();
}

bool buildExpE(const double* v, Curve& c) {                    // y = k e^x
    const double k = v[0];
    return makeExpo(c, Family::ExpE, -kExpStart, kSampleStep, kExpSteps,
                    [=](double x) { return k * std::exp(x); });
}

bool buildExpNegE(const double* v, Curve& c) {                 // y = k e^(-x)
    const double k = v[0];
    return makeExpo(c, Family::ExpNegE, kExpStart, -kSampleStep, kExpSteps,
                    [=](double x) { return k * std::exp(-x); });
}

bool buildExpBase(const double* v, Curve& c) {                 // y = k a^x
    const double k = v[0], a = v[1];
    if (!(a > 0.0)) return false;
    return makeExpo(c, Family::ExpBase, -kBaseStart, kSampleStep, kBaseSteps,
                    [=](double x) { return k * std::pow(a, x); });
}

bool buildExpNegBase(const double* v, Curve& c) {              // y = k a^(-x)
    const double k = v[0], a = v[1];
    if (!(a > 0.0)) return false;
    return makeExpo(c, Family::ExpNegBase, kBaseStart, -kSampleStep, kBaseSteps,
                    [=](double x) { return k * std::pow(a, -x); });
}

// ---- y = k + a * g(b x + c): logarithms, trigonometric and inverse functions -----

template <typename G, typename Pole>
bool makeKabc(const double* v, Curve& c, Family family, const Stroke& stroke,
              double x0, int steps, G g, Pole poleOfU) {
    const double k = v[0], a = v[1], b = v[2], cc = v[3];
    c.family = family;
    c.stroke = stroke;
    c.strands = trace(x0, kSampleStep, steps,
                      [=](double x) { return Vec2{x, k + a * g(b * x + cc)}; },
                      [=](double x) { return poleOfU(b * x + cc); });
    return !c.strands.empty();
}

template <typename G>
bool makeLog(const double* v, Curve& c, Family family, G g) {
    return makeKabc(v, c, family, kStrokeDiagonal, kLogStart, kLogSteps, g, noPole);
}

template <typename G, typename Pole>
bool makeTrig(const double* v, Curve& c, Family family, G g, Pole pole) {
    return makeKabc(v, c, family, kStrokeDiagonal, kTrigStart, kTrigSteps, g, pole);
}

template <typename G, typename Pole>
bool makeInverseTrig(const double* v, Curve& c, Family family, G g, Pole pole) {
    return makeKabc(v, c, family, kStrokeInverse, kTrigStart, kTrigSteps, g, pole);
}

bool buildLog10(const double* v, Curve& c) {                   // y = k + a log10(b x + c)
    return makeLog(v, c, Family::Log10, [](double u) { return std::log10(u); });
}
bool buildLogE(const double* v, Curve& c) {                    // y = k + a ln(b x + c)
    return makeLog(v, c, Family::LogE, [](double u) { return std::log(u); });
}

bool buildSin(const double* v, Curve& c) {
    return makeTrig(v, c, Family::Sin, [](double u) { return std::sin(u); }, noPole);
}
bool buildCos(const double* v, Curve& c) {
    return makeTrig(v, c, Family::Cos, [](double u) { return std::cos(u); }, noPole);
}
bool buildTan(const double* v, Curve& c) {
    return makeTrig(v, c, Family::Tan, [](double u) { return std::tan(u); }, poleAtOddHalfPi);
}
bool buildCosec(const double* v, Curve& c) {
    return makeTrig(v, c, Family::Cosec, [](double u) { return 1.0 / std::sin(u); },
                    poleAtMultiplesOfPi);
}
bool buildSec(const double* v, Curve& c) {
    return makeTrig(v, c, Family::Sec, [](double u) { return 1.0 / std::cos(u); },
                    poleAtOddHalfPi);
}
bool buildCot(const double* v, Curve& c) {
    return makeTrig(v, c, Family::Cot, [](double u) { return std::cos(u) / std::sin(u); },
                    poleAtMultiplesOfPi);
}

bool buildArcSin(const double* v, Curve& c) {
    return makeInverseTrig(v, c, Family::ArcSin, [](double u) { return std::asin(u); }, noPole);
}
bool buildArcCos(const double* v, Curve& c) {
    return makeInverseTrig(v, c, Family::ArcCos, [](double u) { return std::acos(u); }, noPole);
}
bool buildArcTan(const double* v, Curve& c) {
    return makeInverseTrig(v, c, Family::ArcTan, [](double u) { return std::atan(u); }, noPole);
}
bool buildArcCosec(const double* v, Curve& c) {
    return makeInverseTrig(v, c, Family::ArcCosec, [](double u) { return std::asin(1.0 / u); },
                           poleAtZero);
}
bool buildArcSec(const double* v, Curve& c) {
    return makeInverseTrig(v, c, Family::ArcSec, [](double u) { return std::acos(1.0 / u); },
                           poleAtZero);
}
bool buildArcCot(const double* v, Curve& c) {
    return makeInverseTrig(v, c, Family::ArcCot, [](double u) { return std::atan(1.0 / u); },
                           poleAtZero);
}

// =============================================================================
// 4. Application state
// =============================================================================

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
    InvTrigMenu, ArcSinInput, ArcCosInput, ArcTanInput, ArcCosecInput, ArcSecInput, ArcCotInput
};

struct App {
    Screen screen = Screen::Plot;
    bool titleVisible = true;
    bool darkMode = false;

    std::string input;                               // text being typed
    std::string error;                               // shown under the input line

    double panX = 0.0, panY = 0.0;                   // how far the view is scrolled
    double dragX = 0.0, dragY = 0.0;                 // last mouse position while dragging

    std::vector<Curve> curves[kFamilyCount];

    bool isPanned() const { return panX != 0.0 || panY != 0.0; }

    void showScreen(Screen next) {
        screen = next;
        input.clear();
        error.clear();
    }

    bool addCurve(Curve&& c) {
        std::vector<Curve>& list = curves[static_cast<int>(c.family)];
        if (list.size() >= kMaxCurvesPerFamily) return false;
        c.colourSlot = static_cast<int>(list.size() % kPaletteSize);
        list.push_back(std::move(c));
        return true;
    }

    void removeLatestCurves() {
        for (std::vector<Curve>& list : curves)
            if (!list.empty()) list.pop_back();
    }
};

App& theApp() {
    static App app;
    return app;
}

// =============================================================================
// 5. Menu / input-screen table and input handling
// =============================================================================

using Builder = bool (*)(const double* values, Curve& out);

struct ScreenSpec {
    Screen id;
    std::vector<const char*> lines;                  // prompt text, top to bottom
    int lineSpacing;                                 // pixels between prompt lines
    int echoY;                                       // where the typed text is shown
    std::vector<Screen> choices;                     // non-empty: this is a menu
    int valueCount;                                  // otherwise: numbers expected
    Builder build;                                   // otherwise: how to make the curve
};

const std::vector<ScreenSpec>& screenTable() {
    static const std::vector<ScreenSpec> table = {
        {Screen::MainMenu,
         {"Enter the number that corresponds to what you want to plot",
          "1. Straight Lines", "2. Quadratic Equations", "3. Conics",
          "4. Exponential Functions", "5. Logarithmic Functions",
          "6. Trigonometric Functions", "7. Inverse Trigonometric Functions"},
         20, 500,
         {Screen::LineMenu, Screen::QuadMenu, Screen::ConicMenu, Screen::ExpMenu,
          Screen::LogMenu, Screen::TrigMenu, Screen::InvTrigMenu},
         0, nullptr},

        // ---- straight lines
        {Screen::LineMenu,
         {"Enter the number that corresponds to the equation of your straight line",
          "1. y = mx + c", "2. x/a + y/b = 1", "3. y - y1 = m (x - x1)"},
         15, 590, {Screen::LineSlopeIntercept, Screen::LineIntercepts, Screen::LinePointSlope},
         0, nullptr},
        {Screen::LineSlopeIntercept, {"Please enter the value of m and c"}, 15, 610, {}, 2,
         buildLineSlopeIntercept},
        {Screen::LineIntercepts, {"Please enter the values of a and b"}, 15, 610, {}, 2,
         buildLineIntercepts},
        {Screen::LinePointSlope, {"Please enter the values of y1, x1 and m"}, 15, 610, {}, 3,
         buildLinePointSlope},

        // ---- quadratics
        {Screen::QuadMenu,
         {"Enter the number of the type of quadratic equation you want to plot",
          "1. y = ax^2 + bx + c", "2. y = a(x - h)^2 + k", "3. y = a(x - R1)(x - R2)"},
         15, 590, {Screen::QuadStandard, Screen::QuadVertex, Screen::QuadRoots}, 0, nullptr},
        {Screen::QuadStandard, {"Please enter the values of a, b, c"}, 15, 610, {}, 3,
         buildQuadStandard},
        {Screen::QuadVertex, {"Please enter the values of a, h and k"}, 15, 610, {}, 3,
         buildQuadVertex},
        {Screen::QuadRoots, {"Please enter the values of a, R1 and R2"}, 15, 610, {}, 3,
         buildQuadRoots},

        // ---- conics
        {Screen::ConicMenu,
         {"Enter the number that corresponds to the conic you want to draw",
          "1. Circle", "2. Parabola", "3. Ellipse", "4. Hyperbola"},
         25, 540,
         {Screen::CircleMenu, Screen::ParabolaMenu, Screen::EllipseInput, Screen::HyperbolaInput},
         0, nullptr},
        {Screen::CircleMenu,
         {"Enter the number that corresponds to the form you want to input parameters",
          "1. (x - h)^2 + (y - k)^2 = r^2", "2. x^2 + y^2 + 2gx + 2fy + c = 0"},
         15, 610, {Screen::CircleCentreRadius, Screen::CircleGeneral}, 0, nullptr},
        {Screen::CircleCentreRadius, {"Please enter the values of h, k and r"}, 15, 590, {}, 3,
         buildCircleCentreRadius},
        {Screen::CircleGeneral, {"Please enter the values of g, f and c"}, 15, 590, {}, 3,
         buildCircleGeneral},
        {Screen::ParabolaMenu,
         {"Enter the number that corresponds to the form you want to input parameters",
          "1. y = a(x-h)^2+k", "2. x = a(y-k)^2 +h"},
         15, 590, {Screen::ParabolaVertical, Screen::ParabolaHorizontal}, 0, nullptr},
        {Screen::ParabolaVertical,
         {"Please enter the values of a, h, k in y = a(x-h)^2+k"}, 15, 590, {}, 3,
         buildParabolaVertical},
        {Screen::ParabolaHorizontal,
         {"Please enter the values of a, k, h in x = a(y-k)^2 +h"}, 15, 590, {}, 3,
         buildParabolaHorizontal},
        {Screen::EllipseInput,
         {"Please enter the values of h, k, a and b in (x-h)^2 /a^2 + (y-k)^2/ b^2 =1"},
         15, 610, {}, 4, buildEllipse},
        {Screen::HyperbolaInput,
         {"Enter the values of h, a, k and b in (x-h)^2 /a^2 - (y-k)^2/ b^2 =1"},
         15, 610, {}, 4, buildHyperbola},

        // ---- exponentials
        {Screen::ExpMenu,
         {"Enter the number of the exponential equation",
          "1. y = k*e^x", "2. y = k*e^(-x)", "3. y = k*a^x", "4. y = k*a^(-x)"},
         15, 560, {Screen::ExpE, Screen::ExpNegE, Screen::ExpBase, Screen::ExpNegBase}, 0, nullptr},
        {Screen::ExpE, {"Enter the value of k"}, 15, 600, {}, 1, buildExpE},
        {Screen::ExpNegE, {"Enter the value of k"}, 15, 600, {}, 1, buildExpNegE},
        {Screen::ExpBase, {"Enter the value of k and a"}, 15, 600, {}, 2, buildExpBase},
        {Screen::ExpNegBase, {"Enter the value of k and a"}, 15, 600, {}, 2, buildExpNegBase},

        // ---- logarithms
        {Screen::LogMenu,
         {"Enter the number of the logarithmic function",
          "1. y = k + a*log(b*x + c)", "2. y = k + a*ln(b*x + c)"},
         15, 560, {Screen::Log10Input, Screen::LnInput}, 0, nullptr},
        {Screen::Log10Input, {"Enter the values of k, a, b, c"}, 15, 560, {}, 4, buildLog10},
        {Screen::LnInput, {"Enter the values of k, a, b, c"}, 15, 560, {}, 4, buildLogE},

        // ---- trigonometric
        {Screen::TrigMenu,
         {"Enter the number of the trigonometric function",
          "1. y = k + a*sin(b*x+c)", "2. y = k + a*cos(b*x+c)", "3. y = k + a*tan(b*x+c)",
          "4. y = k + a*cosec(b*x+c)", "5. y = k + a*sec(b*x+c)", "6. y = k + a*cot(b*x+c)"},
         15, 550,
         {Screen::SinInput, Screen::CosInput, Screen::TanInput, Screen::CosecInput,
          Screen::SecInput, Screen::CotInput},
         0, nullptr},
        {Screen::SinInput, {"Enter the values of k, a, b and c"}, 15, 560, {}, 4, buildSin},
        {Screen::CosInput, {"Enter the values of k, a, b and c"}, 15, 560, {}, 4, buildCos},
        {Screen::TanInput, {"Enter the values of k, a, b and c"}, 15, 560, {}, 4, buildTan},
        {Screen::CosecInput, {"Enter the values of k, a, b and c"}, 15, 560, {}, 4, buildCosec},
        {Screen::SecInput, {"Enter the values of k, a, b and c"}, 15, 560, {}, 4, buildSec},
        {Screen::CotInput, {"Enter the values of k, a, b and c"}, 15, 560, {}, 4, buildCot},

        // ---- inverse trigonometric
        {Screen::InvTrigMenu,
         {"Enter the number of the inverse trigonometric function",
          "1. y = k + a*arcsin(b*x+c)", "2. y = k + a*arccos(b*x+c)",
          "3. y = k + a*arctan(b*x+c)", "4. y = k + a*arccosec(b*x+c)",
          "5. y = k + a*arcsec(b*x+c)", "6. y = k + a*arccot(b*x+c)"},
         15, 550,
         {Screen::ArcSinInput, Screen::ArcCosInput, Screen::ArcTanInput, Screen::ArcCosecInput,
          Screen::ArcSecInput, Screen::ArcCotInput},
         0, nullptr},
        {Screen::ArcSinInput, {"Enter the values of k, a, b and c"}, 15, 560, {}, 4, buildArcSin},
        {Screen::ArcCosInput, {"Enter the values of k, a, b and c"}, 15, 560, {}, 4, buildArcCos},
        {Screen::ArcTanInput, {"Enter the values of k, a, b and c"}, 15, 560, {}, 4, buildArcTan},
        {Screen::ArcCosecInput, {"Enter the values of k, a, b and c"}, 15, 560, {}, 4, buildArcCosec},
        {Screen::ArcSecInput, {"Enter the values of k, a, b and c"}, 15, 560, {}, 4, buildArcSec},
        {Screen::ArcCotInput, {"Enter the values of k, a, b and c"}, 15, 560, {}, 4, buildArcCot},
    };
    return table;
}

const ScreenSpec* findSpec(Screen id) {
    for (const ScreenSpec& spec : screenTable())
        if (spec.id == id) return &spec;
    return nullptr;                                  // Screen::Plot has no panel
}

// Parses exactly `count` finite numbers from the start of `text`
// (anything after them is ignored).
bool parseNumbers(const std::string& text, double* out, int count) {
    const char* p = text.c_str();
    for (int i = 0; i < count; ++i) {
        char* end = nullptr;
        const double value = std::strtod(p, &end);
        if (end == p || !std::isfinite(value)) return false;
        out[i] = value;
        p = end;
    }
    return true;
}

// Called when Enter is pressed on a menu or input screen.
void submit(App& app) {
    const ScreenSpec* spec = findSpec(app.screen);
    if (!spec) return;

    if (!spec->choices.empty()) {                    // ---- menu: pick an entry
        const int n = static_cast<int>(spec->choices.size());
        if (app.input.size() == 1 && app.input[0] >= '1' && app.input[0] < '1' + n) {
            app.showScreen(spec->choices[static_cast<std::size_t>(app.input[0] - '1')]);
        } else {
            char message[64];
            snprintf(message, sizeof message, "Please enter a number from 1 to %d", n);
            app.input.clear();
            app.error = message;
        }
        return;
    }

    double values[kMaxValues] = {0.0};               // ---- input screen: make a curve
    Curve curve;
    if (!parseNumbers(app.input, values, spec->valueCount)) {
        char message[64];
        snprintf(message, sizeof message, "Please enter %d number%s separated by spaces",
                 spec->valueCount, spec->valueCount == 1 ? "" : "s");
        app.error = message;
    } else if (!spec->build(values, curve)) {
        app.error = "Those values do not give a curve that can be drawn";
    } else if (!app.addCurve(std::move(curve))) {
        app.error = "Limit reached: press Home to remove curves of this kind";
    } else {
        app.showScreen(Screen::Plot);
    }
}

// =============================================================================
// 6. Rendering
// =============================================================================

// ---- images: loaded once, kept as RGBA, drawn with glDrawPixels ---------------

class Sprite {
public:
    explicit Sprite(const char* path) : path_(path) {}

    void draw(int x, int y) {
        load();
        if (pixels_.empty()) return;
        glRasterPos2f(static_cast<GLfloat>(x), static_cast<GLfloat>(y));
        glDrawPixels(width_, height_, GL_RGBA, GL_UNSIGNED_BYTE, pixels_.data());
    }

private:
    void load() {
        if (loaded_) return;
        loaded_ = true;                              // never retry a failed load
        int channels = 0;
        stbi_set_flip_vertically_on_load(1);
        unsigned char* data = stbi_load(path_.c_str(), &width_, &height_, &channels, 4);
        if (!data) {
            std::fprintf(stderr, "Could not load image '%s': %s\n", path_.c_str(),
                         stbi_failure_reason());
            return;
        }
        pixels_.assign(data, data + static_cast<std::size_t>(width_) * height_ * 4);
        stbi_image_free(data);
        for (std::size_t i = 3; i < pixels_.size(); i += 4) pixels_[i] = 255;   // opaque
    }

    std::string path_;
    std::vector<unsigned char> pixels_;
    int width_ = 0, height_ = 0;
    bool loaded_ = false;
};

struct Assets {
    Sprite background{"background.bmp"};
    Sprite title{"title.bmp"};
    Sprite design{"design.bmp"};
    Sprite titleName{"title_name.bmp"};
    Sprite titleId{"title_ID.bmp"};
    Sprite startButton{"startpkmn.bmp"};
    Sprite darkToggle{"darkmode2.bmp"};
    Sprite menuArrow{"rightarrow.bmp"};
    Sprite backArrow{"leftarrow.bmp"};
    Sprite recenter{"center.bmp"};
};

Assets& assets() {
    static Assets a;
    return a;
}

// ---- helpers -------------------------------------------------------------------

// Indices i in [lo, hi] for which  base + sign*step*i  lies inside [winMin, winMax].
// Returns false when there are none.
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

// ---- grid, axes and numbers -------------------------------------------------------

void drawGrid(const App& app, const Rgb& ink) {
    setPen(ink);
    int first, last;

    if (visibleIndices(1, kGridStartX - app.panX, kUnit, -1.0, kWindowW + 1.0, 0,
                       kGridCells - 1, first, last)) {
        for (int i = first; i <= last; ++i) {
            const double x = kGridStartX + kUnit * i - app.panX;
            iLine(x, -1, x, kWindowH + 1);
            if (i % kMajorEvery == 0) iLine(x + 0.5, -1, x + 0.5, kWindowH + 1);
        }
    }
    if (visibleIndices(1, kGridStartY - app.panY, kUnit, -1.0, kWindowH + 1.0, 0,
                       kGridCells - 1, first, last)) {
        for (int j = first; j <= last; ++j) {
            const double y = kGridStartY + kUnit * j - app.panY;
            iLine(-1, y, kWindowW + 1, y);
            if (j % kMajorEvery == 0) iLine(-1, y + 1, kWindowW + 1, y + 1);
        }
    }
}

void drawAxes(const App& app, const Rgb& ink) {
    setPen(ink);
    const double ax = kOriginX - app.panX, ay = kOriginY - app.panY;
    for (int d = -1; d <= 1; ++d) iLine(ax + d, -1, ax + d, kWindowH + 1);   // y-axis, 3 px
    for (int d = 0; d <= 2; ++d) iLine(-1, ay + d, kWindowW + 1, ay + d);    // x-axis, 3 px
}

void drawNumber(double x, double y, int value) {
    char text[16];
    snprintf(text, sizeof text, "%d", value);
    drawText(x, y, text, GLUT_BITMAP_HELVETICA_18);
}

// Where an axis' numbers go as the view is scrolled: next to the axis while it is
// on screen, otherwise they stick to the nearest edge of the window.
enum class Dock { Follow, Low, High };

Dock dockFor(double axisPos, double followMin, double followMax) {
    if (axisPos > followMin && axisPos < followMax) return Dock::Follow;
    return axisPos >= followMax ? Dock::High : Dock::Low;
}

void drawAxisNumbers(const App& app, const Rgb& ink) {
    setPen(ink);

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
                drawNumber(kOriginX + sign * kLabelStepPx * i + dx - app.panX, y,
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
                drawNumber(x, kOriginY + sign * kLabelStepPx * i + dy - app.panY,
                           sign * kLabelStepUnits * i);
        }
    }
}

// ---- curves ----------------------------------------------------------------------

void drawCurve(const Curve& curve, bool dark, double panX, double panY) {
    setPen((dark ? kDarkPalette : kLightPalette)[curve.colourSlot]);
    for (const Strand& strand : curve.strands) {
        for (std::size_t i = 1; i < strand.size(); ++i) {
            const Vec2& a = strand[i - 1];
            const Vec2& b = strand[i];
            if (segmentOffscreen(a, b, panX, panY)) continue;
            for (int k = 0; k < curve.stroke.count; ++k) {
                const Vec2& o = curve.stroke.offsets[k];
                iLine(a.x + o.x - panX, a.y + o.y - panY, b.x + o.x - panX, b.y + o.y - panY);
            }
        }
    }
}

// ---- panel and buttons ---------------------------------------------------------------

void drawPanel(const App& app) {
    const ScreenSpec* spec = findSpec(app.screen);
    if (!spec) return;

    setPen(kBlack);
    iFilledRectangle(0, 380, 600, 300);

    setPen(kWhite);
    int y = 660;
    for (const char* line : spec->lines) {
        drawText(5, y, line);
        y -= spec->lineSpacing;
    }
    drawText(5, spec->echoY, app.input.c_str());

    if (!app.error.empty()) {
        iSetColor(255, 110, 110);
        drawText(5, spec->echoY - 20, app.error.c_str());
    }
}

void drawButtons(const App& app) {
    Assets& a = assets();
    a.darkToggle.draw(1300, 625);
    if (app.screen == Screen::Plot)
        a.menuArrow.draw(15, 625);
    else
        a.backArrow.draw(570, 620);
    if (app.isPanned()) a.recenter.draw(1300, 510);
}

void drawTitleScreen() {
    Assets& a = assets();
    a.background.draw(0, 0);
    a.title.draw(320, 500);
    a.design.draw(470, 430);
    a.titleName.draw(340, 360);
    a.titleId.draw(740, 360);
    a.startButton.draw(400, 200);
}

}  // namespace

// =============================================================================
// 7. iGraphics callbacks and main()
// =============================================================================

void iDraw() {
    const App& app = theApp();
    const Rgb& ink = app.darkMode ? kWhite : kBlack;

    iClear();
    setPen(app.darkMode ? kBlack : kWhite);
    iFilledRectangle(0, 0, kWindowW, kWindowH);

    drawGrid(app, ink);
    drawAxes(app, ink);
    drawAxisNumbers(app, ink);

    for (int f = 0; f < kFamilyCount; ++f)
        for (const Curve& curve : app.curves[f]) drawCurve(curve, app.darkMode, app.panX, app.panY);

    drawPanel(app);
    drawButtons(app);
    if (app.titleVisible) drawTitleScreen();
}

// Called while a mouse button is held down and the mouse moves.
void iMouseMove(int mx, int my) {
    App& app = theApp();
    if (app.titleVisible) return;
    app.panX += app.dragX - mx;
    app.panY += app.dragY - my;
    app.dragX = mx;
    app.dragY = my;
}

void iMouse(int button, int state, int mx, int my) {
    if (state != GLUT_DOWN) return;
    App& app = theApp();

    if (app.titleVisible) {                          // only the start button works here
        if (button == GLUT_LEFT_BUTTON && kStartButton.contains(mx, my)) app.titleVisible = false;
        return;
    }

    app.dragX = mx;                                  // anchor for a possible drag
    app.dragY = my;

    if (button == GLUT_RIGHT_BUTTON) {
        app.showScreen(Screen::MainMenu);
        return;
    }
    if (button != GLUT_LEFT_BUTTON) return;

    if (kDarkToggleButton.contains(mx, my)) app.darkMode = !app.darkMode;

    if (app.screen == Screen::Plot) {
        if (kMenuButton.contains(mx, my)) app.showScreen(Screen::MainMenu);
    } else if (kBackButton.contains(mx, my)) {
        app.showScreen(Screen::Plot);
    }

    if (app.isPanned() && kRecenterButton.contains(mx, my)) {
        app.panX = 0.0;
        app.panY = 0.0;
    }
}

void iKeyboard(unsigned char key) {
    App& app = theApp();
    if (app.titleVisible || app.screen == Screen::Plot) return;

    if (key == '\r' || key == '\n') {
        submit(app);
    } else if (key == 8 || key == 127) {             // Backspace / Delete
        if (!app.input.empty()) app.input.pop_back();
        app.error.clear();
    } else if (key >= 32 && key < 127 && app.input.size() < kMaxInputChars) {
        app.input.push_back(static_cast<char>(key));
        app.error.clear();
    }
}

void iSpecialKeyboard(unsigned char key) {
    App& app = theApp();

    if (key == GLUT_KEY_END) {
        if (app.screen != Screen::Plot)
            app.showScreen(Screen::Plot);
        else if (!app.titleVisible)
            app.titleVisible = true;
        else
            std::exit(0);
    } else if (key == GLUT_KEY_HOME && !app.titleVisible) {
        app.removeLatestCurves();
    }
}

int main() {
    iInitialize(kWindowW, kWindowH, "Graph Plotter");
    return 0;
}
