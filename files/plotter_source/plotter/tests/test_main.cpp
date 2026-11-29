// Tests for everything except final.cpp (the only file that needs iGraphics/OpenGL).
//
// Build and run from the source folder, no OpenGL needed:
//   g++ -std=c++11 -I. tests/test_main.cpp curves.cpp expression.cpp app.cpp screens.cpp render.cpp -o tests/run_tests
//   tests/run_tests

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

#include "app.h"
#include "canvas.h"
#include "curves.h"
#include "expression.h"
#include "render.h"
#include "screens.h"

using namespace plotter;

static int g_checks = 0, g_fails = 0;
#define CHECK(cond)                                                              \
    do {                                                                         \
        ++g_checks;                                                              \
        if (!(cond)) {                                                           \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);          \
            ++g_fails;                                                           \
        }                                                                        \
    } while (0)

static bool near_(double a, double b, double tol = 1e-9) {
    if (std::isnan(a) && std::isnan(b)) return true;
    if (std::isinf(a) || std::isinf(b)) return a == b;
    return std::fabs(a - b) <= tol * (1.0 + std::fabs(b));
}

// ---------------------------------------------------------------------------------
// A Canvas that records what it is asked to draw
// ---------------------------------------------------------------------------------
struct Recorder : Canvas {
    struct Batch { Rgb colour; std::vector<Vec2> verts; };
    struct Text { double x, y; std::string str; Font font; };

    Rgb current = {0, 0, 0};
    std::vector<Batch> batches;
    std::vector<Text> texts;
    std::vector<Image> images;
    int rects = 0;

    void setColor(const Rgb& c) override { current = c; }
    void fillRect(double, double, double, double) override { ++rects; }
    void lines(const std::vector<Vec2>& v) override { batches.push_back({current, v}); }
    void text(double x, double y, const char* s, Font f) override { texts.push_back({x, y, s, f}); }
    void image(Image w, int, int) override { images.push_back(w); }

    std::size_t segments() const {
        std::size_t n = 0;
        for (const Batch& b : batches) n += b.verts.size() / 2;
        return n;
    }
    bool hasText(const std::string& s, double x, double y) const {
        for (const Text& t : texts)
            if (t.str == s && std::fabs(t.x - x) < 1e-6 && std::fabs(t.y - y) < 1e-6) return true;
        return false;
    }
};

static Recorder drawFrame(const App& app) {
    Recorder rec;
    Renderer renderer;
    renderer.draw(app, rec);
    return rec;
}

// ---------------------------------------------------------------------------------
// helpers that drive an App the way the iGraphics callbacks do
// ---------------------------------------------------------------------------------
static void typeText(App& app, const std::string& s) {
    for (char c : s) app.onKey(static_cast<unsigned char>(c));
}
static void click(App& app, MouseButton b, int x, int y) { app.onMouseDown(b, x, y); }

static App startedApp() {
    App app;
    click(app, MouseButton::Left, 500, 230);          // the title screen's start button
    return app;
}

// right-click, choose the menu entries in `path`, type `text`, Enter. True if a curve was added.
static bool addVia(App& app, const char* path, const std::string& text) {
    const std::size_t before = app.curves.size();
    click(app, MouseButton::Right, 100, 100);
    for (const char* d = path; *d; ++d) {
        app.onKey(static_cast<unsigned char>(*d));
        app.onKey('\r');
    }
    typeText(app, text);
    app.onKey('\r');
    return app.curves.size() == before + 1;
}

static double gx(const Vec2& p) { return (p.x - kOriginX) / kUnit; }
static double gy(const Vec2& p) { return (p.y - kOriginY) / kUnit; }

template <typename Eq>
static bool allPoints(const Curve& c, Eq eq, std::size_t minPoints = 10) {
    std::size_t n = 0;
    for (const Strand& s : c.strands)
        for (const Vec2& p : s) {
            if (std::fabs(p.y) >= 1e5 - 1 || std::fabs(p.x) >= 1e5 - 1) continue;   // clamped
            ++n;
            if (!eq(gx(p), gy(p))) return false;
        }
    return n >= minPoints;
}

// ---------------------------------------------------------------------------------
// expression parser
// ---------------------------------------------------------------------------------
static void value(const char* formula, double x, double want) {
    Expression e;
    std::string err;
    if (!Expression::parse(formula, e, err)) {
        std::printf("   parse failed for '%s': %s\n", formula, err.c_str());
        CHECK(false);
        return;
    }
    const double got = e.eval(x);
    if (!near_(got, want)) std::printf("   '%s' at %g = %.12g, wanted %.12g\n", formula, x, got, want);
    CHECK(near_(got, want));
}

static void invalid(const char* formula) {
    Expression e;
    std::string err;
    CHECK(!Expression::parse(formula, e, err));
    CHECK(!err.empty() && err.size() <= 60);
}

static void testExpression() {
    const double pi = kPi, e = 2.71828182845904523536;
    value("2*sin(x)+1", 0, 1);
    value("x^2", -3, 9);
    value("-x^2", 3, -9);                              // -(x^2)
    value("2^3^2", 0, 512);                            // right-associative
    value("2^-1", 0, 0.5);
    value("-2^2", 0, -4);
    value("--x", 3, 3);
    value("+x", 3, 3);
    value("2-3", 0, -1);
    value("2 -x", 1, 1);
    value("2x", 4, 8);                                 // implicit multiplication
    value("3sin(x)", 1.5, 3 * std::sin(1.5));
    value("(x+1)(x-1)", 3, 8);
    value("x(x+1)", 2, 6);
    value("2pi x", 1, 2 * pi);
    value("2(3)", 0, 6);
    value("1/2x", 4, 2);                               // same precedence as * : (1/2)*x
    value("x/ 2 / 2", 8, 2);
    value("pi", 0, pi);
    value("e^x", 1, e);
    value("2e", 0, 2 * e);                             // 2*e, not an exponent
    value("2e3", 0, 2000);
    value("1.5e2*x", 2, 300);
    value(".5x", 4, 2);
    value("2 * x + 1", 3, 7);
    value("y = 2x", 5, 10);                            // optional "y ="
    value("  Y=x+1", 1, 2);
    value("SIN(X)", 1, std::sin(1.0));                 // case does not matter
    value("sqrt(x)", -1, std::nan(""));
    value("ln(e)", 0, 1);
    value("log(1000)", 0, 3);                          // log is base 10
    value("abs(-4)", 0, 4);
    value("cbrt(-8)", 0, -2);
    value("floor(2.7)", 0, 2);
    value("ceil(2.1)", 0, 3);
    value("sign(-5)", 0, -1);
    value("1/0", 0, INFINITY);
    value("tan(x)", 0.3, std::tan(0.3));
    value("cot(x)", 0.3, std::cos(0.3) / std::sin(0.3));
    value("acot(2)", 0, std::atan(0.5));
    value("arcsin(1)", 0, pi / 2);
    value("sinh(1)+cosh(1)", 0, std::exp(1.0));
    value("5", 123, 5);

    invalid("");
    invalid("   ");
    invalid("2*");
    invalid("(x");
    invalid("x)");
    invalid("foo(x)");
    invalid("sin x");
    invalid("sin(");
    invalid("sin()");
    invalid("x$");
    invalid("y");
    invalid("1e999");
    invalid("x+*3");
    invalid("()");
    invalid("x^");
    invalid("abcdefghijklmnopqrstuvwxyz");

    Expression ex;
    std::string err;
    CHECK(!Expression::parse("x + $", ex, err));
    CHECK(err.find("column 5") != std::string::npos);  // points at the problem
}

// ---------------------------------------------------------------------------------
// numeric builders
// ---------------------------------------------------------------------------------
static void testBuilders() {
    {
        Curve c; double v[4] = {1, -2, -3};
        CHECK(build::quadStandard(v, c));
        CHECK(allPoints(c, [](double x, double y) { return near_(y, x * x - 2 * x - 3, 1e-6); }));
        Curve z; double zero[4] = {0, 1, 1};
        CHECK(!build::quadStandard(zero, z));
    }
    {
        Curve c; double v[4] = {-0.5, 2, 3};
        CHECK(build::quadVertex(v, c));
        CHECK(allPoints(c, [](double x, double y) { return near_(y, -0.5 * (x - 2) * (x - 2) + 3, 1e-6); }));
    }
    {
        Curve c; double v[4] = {2, -1, 4};
        CHECK(build::quadRoots(v, c));
        CHECK(allPoints(c, [](double x, double y) { return near_(y, 2 * (x + 1) * (x - 4), 1e-6); }));
    }
    {
        Curve c; double v[4] = {0.5, -2, 1};           // x = a (y-k)^2 + h, prompt order a, k, h
        CHECK(build::parabolaHorizontal(v, c));
        CHECK(allPoints(c, [](double x, double y) { return near_(x, 0.5 * (y + 2) * (y + 2) + 1, 1e-6); }));
    }
    {
        Curve c; double v[4] = {1, 2, 3};
        CHECK(build::circleCentreRadius(v, c));
        CHECK(c.strands.size() == 3);
        CHECK(allPoints(c, [](double x, double y) { return std::fabs(std::hypot(x - 1, y - 2) - 3) < 0.04; }));
        Curve d; double w[4] = {-1, -2, -4};           // centre (1, 2), r = 3
        CHECK(build::circleGeneral(w, d));
        CHECK(allPoints(d, [](double x, double y) { return std::fabs(std::hypot(x - 1, y - 2) - 3) < 0.04; }));
        Curve e; double z[4] = {0, 0, 1};
        CHECK(!build::circleGeneral(z, e));            // r^2 < 0
    }
    {
        Curve c; double v[4] = {1, -1, 4, 2};
        CHECK(build::ellipse(v, c));
        CHECK(allPoints(c, [](double x, double y) {
            return std::fabs((x - 1) * (x - 1) / 16 + (y + 1) * (y + 1) / 4 - 1) < 0.08; }));
    }
    {
        Curve c; double v[4] = {1, 2, -1, 3};          // h, a, k, b
        CHECK(build::hyperbola(v, c));
        CHECK(c.strands.size() == 4);
        CHECK(allPoints(c, [](double x, double y) {
            return near_((x - 1) * (x - 1) / 4 - (y + 1) * (y + 1) / 9, 1.0, 1e-6); }, 100));
        bool left = false, right = false;
        for (const Strand& s : c.strands)
            for (const Vec2& p : s) {
                if (gx(p) < 1 - 1.99) left = true;
                if (gx(p) > 1 + 1.99) right = true;
            }
        CHECK(left && right);
    }
    {
        Curve c; double v[4] = {1, 1, 1, 0};
        CHECK(build::tangent(v, c));
        CHECK(allPoints(c, [](double x, double y) { return near_(y, 1 + std::tan(x), 1e-5); }, 100));
        for (const Strand& s : c.strands)              // never joined across a pole
            for (std::size_t i = 1; i < s.size(); ++i)
                CHECK(std::floor((gx(s[i - 1]) + kPi / 2) / kPi) == std::floor((gx(s[i]) + kPi / 2) / kPi));
        Curve n; double neg[4] = {0, -2, 0.5, 1};      // negative a / b used to draw nothing
        CHECK(build::tangent(neg, n));
        CHECK(allPoints(n, [](double x, double y) { return near_(y, -2 * std::tan(0.5 * x + 1), 1e-5); }, 100));
    }
    {
        Curve c; double v[4] = {0, 1, 0.5, 0};
        CHECK(build::arcSine(v, c));
        CHECK(allPoints(c, [](double x, double y) { return std::fabs(0.5 * x) <= 1 + 1e-9 && near_(y, std::asin(0.5 * x)); }, 5));
        Curve d; double narrow[4] = {0, 1, 100, 0};    // no sample inside the domain -> rejected
        CHECK(!build::arcSine(narrow, d));
    }
    {
        Curve c; double v[4] = {0, 1, 1, 0};           // arccosec: |u| >= 1, never joined across 0
        CHECK(build::arcCosecant(v, c));
        for (const Strand& s : c.strands) {
            const bool pos = gx(s[0]) > 0;
            for (const Vec2& p : s) CHECK((gx(p) > 0) == pos);
        }
    }
    {
        Curve c; double v[4] = {0, 1, 1, 0};
        CHECK(build::logBase10(v, c));
        CHECK(allPoints(c, [](double x, double y) { return x > 0 && near_(y, std::log10(x), 1e-6); }, 50));
    }
    {
        Curve c; double v[4] = {2};
        CHECK(build::expE(v, c));
        CHECK(allPoints(c, [](double x, double y) { return near_(y, 2 * std::exp(x), 1e-6); }, 100));
        Curve d; double w[4] = {1, -2};
        CHECK(!build::expBase(w, d));                  // base must be positive
        Curve e; double huge[4] = {1, 1e6};            // stays finite and clamped
        CHECK(build::expBase(huge, e));
        for (const Strand& s : e.strands)
            for (const Vec2& p : s) CHECK(std::isfinite(p.x) && std::isfinite(p.y) && std::fabs(p.y) <= 1e5);
    }
    {
        Curve c; double v[4] = {0, 2};
        CHECK(!build::lineIntercepts(v, c));           // a = 0
        Curve d; double w[4] = {1e300, 1};
        CHECK(!build::lineSlopeIntercept(w, d));       // overflow
    }
}

// ---------------------------------------------------------------------------------
// formula sampler
// ---------------------------------------------------------------------------------
static bool formulaCurve(const char* text, Curve& c) {
    Expression e;
    std::string err;
    return Expression::parse(text, e, err) && buildFormula(e, c);
}

static void testFormulaSampler() {
    {
        Curve c;
        CHECK(formulaCurve("x^2/4 - 3", c));
        CHECK(c.family == Family::Formula);
        CHECK(allPoints(c, [](double x, double y) { return near_(y, x * x / 4 - 3, 1e-6); }, 1000));
    }
    {
        Curve c;                                       // 1/x: two branches, never joined across x = 0
        CHECK(formulaCurve("1/x", c));
        CHECK(c.strands.size() == 2);
        for (const Strand& s : c.strands) {
            const bool pos = gx(s[0]) > 0;
            for (const Vec2& p : s) CHECK((gx(p) > 0) == pos);
        }
        double nearest = 1e9;                          // bisection reaches the asymptote
        for (const Strand& s : c.strands)
            for (const Vec2& p : s) nearest = std::min(nearest, std::fabs(gx(p)));
        CHECK(nearest < 1e-4);
    }
    {
        Curve c;
        CHECK(formulaCurve("tan(x)", c));
        CHECK(c.strands.size() >= 90);                 // ~95 branches in [-150, 150]
        CHECK(allPoints(c, [](double x, double y) { return near_(y, std::tan(x), 1e-6); }, 1000));
    }
    {
        Curve c;                                       // 0.01*tan: poles are small, still broken
        CHECK(formulaCurve("0.01*tan(x)", c));
        CHECK(c.strands.size() >= 90);
    }
    {
        Curve c;                                       // many poles: every branch is still resolved
        CHECK(formulaCurve("tan(5*x)", c));
        CHECK(c.strands.size() >= 470);
        std::size_t points = 0;
        for (const Strand& s : c.strands) points += s.size();
        CHECK(points < 400000);
        for (const Strand& s : c.strands) CHECK(s.size() >= 20);   // none starved of its refinement
    }
    {
        Curve c;                                       // a steep smooth curve is not over-sampled off screen
        CHECK(formulaCurve("tan(x)", c));
        std::size_t points = 0;
        for (const Strand& s : c.strands) points += s.size();
        CHECK(points < 100000);
    }
    {
        Curve c;                                       // domain boundary at x = 0.01 (not on the sample grid)
        CHECK(formulaCurve("sqrt(x-0.01)", c));
        double lowest = 1e9;
        for (const Strand& s : c.strands)
            for (const Vec2& p : s) lowest = std::min(lowest, gx(p));
        CHECK(lowest >= 0.01 - 1e-9 && lowest < 0.01 + 1e-3);
    }
    {
        Curve c;                                       // jumps are not joined
        CHECK(formulaCurve("floor(x)", c));
        int flat = 0;
        for (const Strand& s : c.strands) {
            if (std::fabs(gy(s[0])) > 60) continue;    // far above/below the screen the steps are not worth separating
            ++flat;
            for (const Vec2& p : s) CHECK(near_(p.y, s[0].y, 1e-9));   // every visible step is a flat piece
        }
        CHECK(flat >= 110);
    }
    {
        Curve c;                                       // fast oscillation stays bounded
        CHECK(formulaCurve("sin(200x)", c));
        std::size_t points = 0;
        for (const Strand& s : c.strands) points += s.size();
        CHECK(points > 9000 && points < 600000);
    }
    {
        Curve c;                                       // huge values are clamped, never inf
        CHECK(formulaCurve("1e300*x", c));
        for (const Strand& s : c.strands)
            for (const Vec2& p : s) CHECK(std::isfinite(p.x) && std::isfinite(p.y) && std::fabs(p.y) <= 1e5);
    }
    {
        Curve c;
        CHECK(!formulaCurve("sqrt(-1-x*x)", c));       // nothing defined anywhere -> rejected
        CHECK(formulaCurve("5", c));                   // constant: a horizontal line
        CHECK(near_(gy(c.strands[0][0]), 5, 1e-9));
    }
    {
        Curve c;                                       // x^2 does not pile up off-screen points
        CHECK(formulaCurve("x^2", c));
        std::size_t points = 0;
        for (const Strand& s : c.strands) points += s.size();
        CHECK(points < 40000);
    }
}

// ---------------------------------------------------------------------------------
// screens, input, undo/redo, mouse
// ---------------------------------------------------------------------------------
struct Leaf { const char* path; const char* values; Family fam; };
static const Leaf kLeaves[] = {
    {"11", "2 -3", Family::Line}, {"12", "4 5", Family::Line}, {"13", "1 2 0.5", Family::Line},
    {"21", "1 -2 -3", Family::Quadratic}, {"22", "-0.5 2 3", Family::Quadratic}, {"23", "2 -1 4", Family::Quadratic},
    {"311", "1 2 3", Family::Circle}, {"312", "-1 -2 -4", Family::Circle},
    {"321", "0.5 1 -2", Family::Parabola}, {"322", "0.5 -2 1", Family::Parabola},
    {"33", "1 -1 4 2", Family::Ellipse}, {"34", "1 2 -1 3", Family::Hyperbola},
    {"41", "1", Family::ExpE}, {"42", "2", Family::ExpNegE}, {"43", "1 2", Family::ExpBase}, {"44", "3 1.5", Family::ExpNegBase},
    {"51", "0 1 1 0", Family::Log10}, {"52", "1 2 1 3", Family::LogE},
    {"61", "0 2 1 0", Family::Sin}, {"62", "0 2 1 0", Family::Cos}, {"63", "1 1 1 0", Family::Tan},
    {"64", "0 1 1 0", Family::Cosec}, {"65", "0 1 1 0", Family::Sec}, {"66", "0 1 1 0", Family::Cot},
    {"71", "0 1 0.5 0", Family::ArcSin}, {"72", "0 1 0.5 0", Family::ArcCos}, {"73", "0 2 1 0", Family::ArcTan},
    {"74", "0 1 0.5 0", Family::ArcCosec}, {"75", "0 1 0.5 0", Family::ArcSec}, {"76", "0 1 0.5 0", Family::ArcCot},
    {"8", "2*sin(x)+1", Family::Formula},
};

static void testScreens() {
    App app;
    // the title screen swallows everything except the start button
    app.onKey('1'); click(app, MouseButton::Right, 100, 100); click(app, MouseButton::Left, 1310, 640);
    app.onKey(kCtrlZ);
    CHECK(app.screen == Screen::Plot && !app.darkMode && app.titleVisible);
    click(app, MouseButton::Left, 500, 230);
    CHECK(!app.titleVisible);

    for (const Leaf& l : kLeaves) {
        CHECK(addVia(app, l.path, l.values));
        CHECK(app.screen == Screen::Plot);
        CHECK(app.curves.back().family == l.fam);
    }
    CHECK(app.curves.size() == sizeof(kLeaves) / sizeof(kLeaves[0]));

    // every screen in the table is reachable and has a panel
    CHECK(findSpec(Screen::Plot) == nullptr);
    CHECK(findSpec(Screen::FormulaInput) != nullptr && findSpec(Screen::FormulaInput)->formula);
    CHECK(findSpec(Screen::MainMenu)->choices.size() == 8);
    CHECK(findSpec(Screen::MainMenu)->choices.back() == Screen::FormulaInput);

    // bad numbers and formulas are rejected with a message and keep the screen
    const std::size_t before = app.curves.size();
    struct Bad { const char* path; const char* text; };
    const Bad bad[] = {{"11", ""}, {"11", "abc"}, {"11", "1"}, {"11", "1 nan"}, {"11", "inf 2"}, {"21", "0 1 1"},
                       {"312", "0 0 1"}, {"33", "1 1 0 2"}, {"34", "0 0 0 0"}, {"43", "1 0"}, {"12", "0 5"},
                       {"8", ""}, {"8", "2*"}, {"8", "foo(x)"}, {"8", "sin x"}, {"8", "sqrt(-1-x*x)"}};
    for (const Bad& b : bad) {
        click(app, MouseButton::Right, 100, 100);
        for (const char* d = b.path; *d; ++d) { app.onKey(static_cast<unsigned char>(*d)); app.onKey('\r'); }
        const Screen leaf = app.screen;
        typeText(app, b.text);
        app.onKey('\r');
        CHECK(app.screen == leaf);
        CHECK(!app.error.empty() && app.error.size() <= 72);
        CHECK(app.curves.size() == before);
    }

    // bad menu choices
    click(app, MouseButton::Right, 100, 100);
    for (const char* t : {"", "9", "0", "12", "a"}) {
        typeText(app, t);
        app.onKey('\r');
        CHECK(app.screen == Screen::MainMenu && !app.error.empty() && app.input.empty());
    }

    // editing
    typeText(app, "1x");
    app.onKey(8);
    CHECK(app.input == "1");
    for (int i = 0; i < 3; ++i) app.onKey(8);
    CHECK(app.input.empty());
    for (int i = 0; i < 500; ++i) app.onKey('7');
    CHECK(app.input.size() == kMaxInputChars);
    app.onKey(1); app.onKey(200); app.onKey(27);
    CHECK(app.input.size() == kMaxInputChars);         // control / non-ASCII ignored
    app.showScreen(Screen::FormulaInput);
    for (int i = 0; i < 500; ++i) app.onKey('x');
    CHECK(app.input.size() == 72);                     // formula line fits the 600 px panel
    app.showScreen(Screen::Plot);

    // Ctrl+Z / Ctrl+Y only act on the plot, never on a panel
    const std::size_t n = app.curves.size();
    app.showScreen(Screen::MainMenu);
    app.onKey(kCtrlZ);
    CHECK(app.curves.size() == n && app.input.empty());
    app.showScreen(Screen::Plot);

    // the limit
    App full = startedApp();
    for (std::size_t i = 0; i < kMaxCurvesPerFamily + 5; ++i) addVia(full, "11", "1 1");
    CHECK(full.countOf(Family::Line) == kMaxCurvesPerFamily);
    CHECK(full.error.find("Ctrl+Z") != std::string::npos);
}

static void testUndoRedoHomeEnd() {
    App app = startedApp();
    CHECK(!app.undo() && !app.redo());                 // nothing to do, no crash

    CHECK(addVia(app, "11", "1 0"));                   // line  (slot 0)
    CHECK(addVia(app, "311", "0 0 2"));                // circle
    CHECK(addVia(app, "8", "x^2"));                    // formula
    CHECK(addVia(app, "11", "2 0"));                   // second line (slot 1)
    CHECK(app.curves.size() == 4);
    CHECK(app.curves[0].colourSlot == 0 && app.curves[3].colourSlot == 1);

    app.onKey(kCtrlZ);                                 // undo removes the most recent curve only
    CHECK(app.curves.size() == 3 && app.undone.size() == 1);
    CHECK(app.curves.back().family == Family::Formula);
    app.onKey(kCtrlZ);
    CHECK(app.curves.size() == 2 && app.curves.back().family == Family::Circle);
    app.onKey(kCtrlY);                                 // redo brings it back, colour intact
    CHECK(app.curves.size() == 3 && app.curves.back().family == Family::Formula);
    app.onKey(kCtrlY);
    CHECK(app.curves.size() == 4 && app.curves.back().colourSlot == 1);
    app.onKey(kCtrlY);                                 // nothing left to redo
    CHECK(app.curves.size() == 4);

    app.onKey(kCtrlZ); app.onKey(kCtrlZ);              // undo two, then add something new:
    CHECK(addVia(app, "41", "1"));                     // the redo chain is gone
    CHECK(app.undone.empty());
    app.onKey(kCtrlY);
    CHECK(app.curves.size() == 3);

    for (int i = 0; i < 10; ++i) app.onKey(kCtrlZ);    // undo everything
    CHECK(app.curves.empty());

    // Home only snaps the view back; curves stay
    CHECK(addVia(app, "11", "1 0"));
    app.panX = 321; app.panY = -45;
    CHECK(!app.onSpecialKey(SpecialKey::Home));
    CHECK(app.panX == 0 && app.panY == 0 && app.curves.size() == 1);

    // End: panel -> plot -> title -> quit
    app.showScreen(Screen::MainMenu);
    CHECK(!app.onSpecialKey(SpecialKey::End) && app.screen == Screen::Plot && !app.titleVisible);
    CHECK(!app.onSpecialKey(SpecialKey::End) && app.titleVisible);
    app.panX = 9;
    CHECK(!app.onSpecialKey(SpecialKey::Home) && app.panX == 9);   // ignored on the title screen
    CHECK(app.onSpecialKey(SpecialKey::End));                       // asks the caller to quit
}

static void testMouse() {
    App app = startedApp();
    click(app, MouseButton::Left, 1310, 640); CHECK(app.darkMode);
    click(app, MouseButton::Left, 1310, 640); CHECK(!app.darkMode);

    click(app, MouseButton::Left, 25, 635);   CHECK(app.screen == Screen::MainMenu);   // menu button
    click(app, MouseButton::Left, 25, 635);   CHECK(app.screen == Screen::MainMenu);   // not through the panel
    click(app, MouseButton::Left, 580, 630);  CHECK(app.screen == Screen::Plot);       // back button

    click(app, MouseButton::Right, 300, 300);                       // a drag while a panel is open
    app.onMouseDown(MouseButton::Left, 100, 100);
    app.onMouseDrag(110, 105);
    app.onMouseDrag(120, 105);
    CHECK(near_(app.panX, -20) && near_(app.panY, -5));             // no jump

    app.panX = 0; app.panY = 250;                                   // recentre with a purely vertical pan
    click(app, MouseButton::Left, 1310, 520);
    CHECK(app.panX == 0 && app.panY == 0);
}

// ---------------------------------------------------------------------------------
// rendering
// ---------------------------------------------------------------------------------
static std::vector<double> sorted(std::vector<double> v) {
    std::sort(v.begin(), v.end());
    return v;
}

// every visible grid line, found the slow way (test each of the 10,000), must be drawn - and
// nothing else
static void testGrid() {
    const double pans[][2] = {{0, 0}, {500, 300}, {-800, 100}, {1200, -400}, {3000, 3000},
                              {-3000, -3000}, {37, -11}, {9999, 20}, {-362 * 30, 0}, {0, -400000}};
    for (const auto& p : pans) {
        App app = startedApp();
        app.panX = p[0];
        app.panY = p[1];
        const Recorder rec = drawFrame(app);
        CHECK(rec.batches.size() >= 2);

        std::vector<double> wantX, wantY, gotX, gotY;
        for (int i = 0; i < 10000; ++i) {
            const double x = -10125.0 + 30.0 * i - p[0];
            if (x >= -1 && x <= kWindowW + 1) {
                wantX.push_back(x);
                if (i % 5 == 0) wantX.push_back(x + 0.5);
            }
            const double y = -10023.0 + 30.0 * i - p[1];
            if (y >= -1 && y <= kWindowH + 1) {
                wantY.push_back(y);
                if (i % 5 == 0) wantY.push_back(y + 1);
            }
        }
        const std::vector<Vec2>& grid = rec.batches[0].verts;
        for (std::size_t k = 0; k + 1 < grid.size(); k += 2) {
            if (grid[k].x == grid[k + 1].x) gotX.push_back(grid[k].x);
            else if (grid[k].y == grid[k + 1].y) gotY.push_back(grid[k].y);
        }
        CHECK(sorted(gotX) == sorted(wantX));
        CHECK(sorted(gotY) == sorted(wantY));
        CHECK(gotX.size() <= 60 && gotY.size() <= 30);   // ~46 + ~23 lines, not 20,000
    }
}

static void testAxisNumbers() {
    const double pans[][2] = {{0, 0}, {300, 100}, {-250, -80}, {600, 0}};   // axes stay on screen
    for (const auto& p : pans) {
        App app = startedApp();
        app.panX = p[0];
        app.panY = p[1];
        const Recorder rec = drawFrame(app);
        char s[16];
        int expected = 0;
        for (int i = 1; i < 10000; ++i) {              // numbers along the x-axis
            const double y = kOriginY - 20 - p[1];
            const double xp = kOriginX + 150.0 * i - 5 - p[0], xn = kOriginX - 150.0 * i - 15 - p[0];
            if (xp >= 0 && xp <= kWindowW) { std::snprintf(s, sizeof s, "%d", 5 * i); CHECK(rec.hasText(s, xp, y)); ++expected; }
            if (xn >= 0 && xn <= kWindowW) { std::snprintf(s, sizeof s, "%d", -5 * i); CHECK(rec.hasText(s, xn, y)); ++expected; }
        }
        for (int i = 0; i < 10000; ++i) {              // numbers along the y-axis
            const double yp = kOriginY + 150.0 * i - 19.5 - p[1], yn = kOriginY - 150.0 * i - 12.5 - p[1];
            if (yp >= 0 && yp <= kWindowH) { std::snprintf(s, sizeof s, "%d", 5 * i); CHECK(rec.hasText(s, kOriginX - 10 - p[0], yp)); ++expected; }
            if (i > 0 && yn >= 0 && yn <= kWindowH) { std::snprintf(s, sizeof s, "%d", -5 * i); CHECK(rec.hasText(s, kOriginX - 15 - p[0], yn)); ++expected; }
        }
        CHECK(expected > 5);
        CHECK(rec.texts.size() <= static_cast<std::size_t>(expected) + 14);   // few extras (margins)
    }
}

static void testBatching() {
    App app = startedApp();
    const Recorder empty = drawFrame(app);
    CHECK(empty.batches.size() == 2);                  // grid + axes: one call each
    CHECK(empty.segments() < 120);                     // was 24,006 iLine calls

    addVia(app, "11", "0.5 -2");
    addVia(app, "8", "2*sin(x)+1");
    addVia(app, "311", "0 0 4");
    addVia(app, "311", "500 500 1");                   // far off screen: nothing to draw
    const Recorder rec = drawFrame(app);
    CHECK(rec.batches.size() == 2 + 3);                // one call per visible curve, none for the off-screen one
    for (const auto& b : rec.batches) CHECK(b.verts.size() % 2 == 0);

    // colours: first curve of each family is slot 0 (black on white, white on black)
    CHECK(rec.batches[2].colour.r == 0 && rec.batches[2].colour.g == 0);
    app.darkMode = true;
    const Recorder dark = drawFrame(app);
    CHECK(dark.batches[2].colour.r == 255 && dark.batches[2].colour.g == 255);

    // undo takes a curve off the screen; redo puts it back
    app.darkMode = false;
    app.onKey(kCtrlZ);
    app.onKey(kCtrlZ);
    CHECK(drawFrame(app).batches.size() == 2 + 2);
    app.onKey(kCtrlY);
    CHECK(drawFrame(app).batches.size() == 2 + 3);

    // images: the title screen is drawn on top, buttons depend on the state
    App fresh;
    const Recorder title = drawFrame(fresh);
    CHECK(title.images.size() == 2 + 6);               // dark toggle + menu arrow + six title images
    CHECK(title.images.back() == Image::StartButton);
    app.panX = 10;
    const Recorder panned = drawFrame(app);
    CHECK(std::find(panned.images.begin(), panned.images.end(), Image::Recenter) != panned.images.end());
    app.showScreen(Screen::MainMenu);
    CHECK(std::find(drawFrame(app).images.begin(), drawFrame(app).images.end(), Image::BackArrow) != drawFrame(app).images.end());
}

static void testPanel() {
    App app = startedApp();
    app.showScreen(Screen::FormulaInput);
    typeText(app, "2*sin(x)");
    Recorder rec = drawFrame(app);
    CHECK(rec.hasText("2*sin(x)", 5, 570));
    CHECK(rec.rects == 2);                              // background + panel
    app.onKey('\r');                                    // ok -> curve added
    app.showScreen(Screen::FormulaInput);
    typeText(app, "2*");
    app.onKey('\r');
    rec = drawFrame(app);
    bool errorShown = false;
    for (const auto& t : rec.texts) errorShown = errorShown || t.str.find("column") != std::string::npos;
    CHECK(errorShown);

    app.showScreen(Screen::MainMenu);                   // 8 entries + title, echo line below them
    rec = drawFrame(app);
    CHECK(rec.hasText("8. Any formula  y = f(x)", 5, 500));
    CHECK(rec.hasText("", 5, 480));
}

int main() {
    testExpression();
    testBuilders();
    testFormulaSampler();
    testScreens();
    testUndoRedoHomeEnd();
    testMouse();
    testGrid();
    testAxisNumbers();
    testBatching();
    testPanel();
    std::printf("%d checks, %d failures\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
