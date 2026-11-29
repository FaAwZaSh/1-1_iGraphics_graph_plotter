#include "curves.h"

#include <cmath>
#include <cstddef>
#include <iterator>
#include <utility>

namespace plotter {

namespace {

// ---- sampling constants (graph units unless noted) -----------------------------
constexpr double kSampleStep = 0.15;               // between samples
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
constexpr double kMaxCoord     = 1.0e5;            // pixel clamp for very steep curves
constexpr double kMaxLinePixel = 1.0e9;

// ---- formula sampler constants --------------------------------------------------
constexpr double kFormulaFrom   = -150.0;
constexpr double kFormulaTo     = 150.0;
constexpr double kRefinePx      = 20.0;            // split intervals taller than this
constexpr int    kMaxDepth      = 20;              // down to 1 px / 1,000,000
constexpr int    kRefineBudget  = 300000;          // bisections per curve
constexpr double kFarOffscreenPx = 2000.0;         // ~3 screen heights: beyond this, don't refine

// ---- line thickness: the curve is drawn once per offset --------------------------
const std::vector<Vec2> kOffsetsSingle   = {{0, 0}};
const std::vector<Vec2> kOffsetsLine     = {{0, 0}, {1, 0}, {2, 0}};
const std::vector<Vec2> kOffsetsConic    = {{0, 0}, {0.75, 0}, {0.25, 0}, {0.5, 0}};
const std::vector<Vec2> kOffsetsHyperbola = {{0, 0}, {1, 0}, {-1, 0}};
const std::vector<Vec2> kOffsetsExpo     = {{0, 0}, {0.5, 0}, {-0.5, 0}};
const std::vector<Vec2> kOffsetsDiagonal = {{0, 0}, {0.5, 0.5}, {-0.5, -0.5}};
const std::vector<Vec2> kOffsetsInverse  = {{0, 0}, {0.75, 0.75}, {-0.75, -0.75}};

// Graph units -> pixels (before panning). Very steep curves are clamped so the
// coordinates stay inside what OpenGL handles well.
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

// Samples t = t0 + i*dt, i = 0..steps. `eval(t)` returns the graph-space point, or a
// point with a NaN/inf coordinate where the curve is undefined.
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

// ---- straight lines ----------------------------------------------------------------

template <typename F>
bool makeLine(Curve& c, F f) {
    const double y0 = f(-kLineHalfSpan) * kUnit + kOriginY;
    const double y1 = f(kLineHalfSpan) * kUnit + kOriginY;
    if (!std::isfinite(y0) || !std::isfinite(y1) ||
        std::fabs(y0) > kMaxLinePixel || std::fabs(y1) > kMaxLinePixel)
        return false;
    c.family = Family::Line;
    c.offsets = kOffsetsLine;
    c.strands.push_back(Strand{Vec2{-kLineHalfSpan * kUnit + kOriginX, y0},
                               Vec2{kLineHalfSpan * kUnit + kOriginX, y1}});
    return true;
}

// ---- quadratics and parabolas ------------------------------------------------------

template <typename Eval>
bool makeConicArms(Curve& c, Family family, Eval eval) {
    c.family = family;
    c.offsets = kOffsetsConic;
    c.strands = traceArms(eval);
    return !c.strands.empty();
}

// ---- circle, ellipse ---------------------------------------------------------------

bool makeCircle(Curve& c, double h, double k, double r) {
    if (!(r > 0.0) || !std::isfinite(h) || !std::isfinite(k) || !std::isfinite(r)) return false;
    c.family = Family::Circle;
    c.offsets = kOffsetsSingle;
    const double cx = h * kUnit + kOriginX, cy = k * kUnit + kOriginY, rp = r * kUnit;
    addRound(c, cx, cy, rp, rp);
    addRound(c, cx, cy, rp + 0.5, rp + 0.5);
    addRound(c, cx, cy, rp + 1.0, rp + 1.0);
    return true;
}

// ---- exponentials -------------------------------------------------------------------

template <typename F>
bool makeExpo(Curve& c, Family family, double x0, double dx, int steps, F f) {
    c.family = family;
    c.offsets = kOffsetsExpo;
    c.strands = trace(x0, dx, steps, [=](double x) { return Vec2{x, f(x)}; }, noPole);
    return !c.strands.empty();
}

// ---- y = k + a * g(b x + c): logarithms, trigonometric and inverse functions -----------

template <typename G, typename Pole>
bool makeKabc(const double* v, Curve& c, Family family, const std::vector<Vec2>& offsets,
              double x0, int steps, G g, Pole poleOfU) {
    const double k = v[0], a = v[1], b = v[2], cc = v[3];
    c.family = family;
    c.offsets = offsets;
    c.strands = trace(x0, kSampleStep, steps,
                      [=](double x) { return Vec2{x, k + a * g(b * x + cc)}; },
                      [=](double x) { return poleOfU(b * x + cc); });
    return !c.strands.empty();
}

template <typename G>
bool makeLog(const double* v, Curve& c, Family family, G g) {
    return makeKabc(v, c, family, kOffsetsDiagonal, kLogStart, kLogSteps, g, noPole);
}

template <typename G, typename Pole>
bool makeTrig(const double* v, Curve& c, Family family, G g, Pole pole) {
    return makeKabc(v, c, family, kOffsetsDiagonal, kTrigStart, kTrigSteps, g, pole);
}

template <typename G, typename Pole>
bool makeInverseTrig(const double* v, Curve& c, Family family, G g, Pole pole) {
    return makeKabc(v, c, family, kOffsetsInverse, kTrigStart, kTrigSteps, g, pole);
}

// ---- adaptive sampler for formulas ----------------------------------------------------
//
// Starts with one sample per pixel. An interval whose two ends are more than kRefinePx
// apart vertically (or where one end is defined and the other is not) is bisected, down
// to a millionth of a pixel. Whatever is still too tall at that size is a jump or an
// asymptote, so the line is broken there; an undefined end ends the line too.
class FormulaSampler {
public:
    explicit FormulaSampler(const Expression& f) : f_(f), budget_(kRefineBudget) {}

    std::vector<Strand> run() {
        const int steps = static_cast<int>((kFormulaTo - kFormulaFrom) * kUnit);
        const double dx = (kFormulaTo - kFormulaFrom) / steps;
        double x0 = kFormulaFrom, y0 = f_.eval(x0);
        if (std::isfinite(y0)) run_.push_back(toPixel(x0, y0));
        for (int i = 1; i <= steps; ++i) {
            const double x1 = kFormulaFrom + dx * i;
            const double y1 = f_.eval(x1);
            interval(x0, y0, x1, y1, 0);
            x0 = x1;
            y0 = y1;
        }
        flush();
        return std::move(strands_);
    }

private:
    void flush() {
        if (run_.size() >= 2) strands_.push_back(std::move(run_));
        run_.clear();
    }

    static bool tooSteep(double y0, double y1) { return std::fabs(y1 - y0) * kUnit > kRefinePx; }

    // Both ends far above (or far below) the screen: a steep line out there is not worth
    // refining. An asymptote still gets resolved, because its two sides have opposite signs.
    static bool sameSideFarOffscreen(double y0, double y1) {
        const double limit = kFarOffscreenPx / kUnit;
        return (y0 > limit && y1 > limit) || (y0 < -limit && y1 < -limit);
    }

    // Invariant: on entry run_ ends with the point for (x0, y0) if y0 is defined;
    // on exit it ends with the point for (x1, y1) if y1 is defined (else run_ is empty).
    void interval(double x0, double y0, double x1, double y1, int depth) {
        const bool defined0 = std::isfinite(y0), defined1 = std::isfinite(y1);
        if (defined0 && defined1 && sameSideFarOffscreen(y0, y1)) {   // nothing to see, don't refine
            run_.push_back(toPixel(x1, y1));
            return;
        }
        if (depth < kMaxDepth && budget_ > 0 &&
            ((defined0 && defined1 && tooSteep(y0, y1)) || defined0 != defined1)) {
            --budget_;
            const double xm = 0.5 * (x0 + x1), ym = f_.eval(xm);
            interval(x0, y0, xm, ym, depth + 1);
            interval(xm, ym, x1, y1, depth + 1);
            return;
        }
        const bool joined = defined0 && defined1 && !tooSteep(y0, y1);
        if (!joined) flush();
        if (defined1) run_.push_back(toPixel(x1, y1));
    }

    const Expression& f_;
    int budget_;
    Strand run_;
    std::vector<Strand> strands_;
};

}  // namespace

// =====================================================================================
// Public builders
// =====================================================================================

namespace build {

bool lineSlopeIntercept(const double* v, Curve& c) {
    const double m = v[0], k = v[1];
    return makeLine(c, [=](double x) { return m * x + k; });
}

bool lineIntercepts(const double* v, Curve& c) {
    const double p = v[0], q = v[1];
    if (p == 0.0) return false;
    return makeLine(c, [=](double x) { return q - (q / p) * x; });
}

bool linePointSlope(const double* v, Curve& c) {
    const double y1 = v[0], x1 = v[1], m = v[2];
    return makeLine(c, [=](double x) { return y1 + m * (x - x1); });
}

bool quadStandard(const double* v, Curve& c) {
    const double a = v[0], b = v[1], k = v[2];
    if (a == 0.0) return false;
    const double apex = -b / (2.0 * a);
    return makeConicArms(c, Family::Quadratic, [=](double t) {
        const double x = apex + t;
        return Vec2{x, (a * x + b) * x + k};
    });
}

bool quadVertex(const double* v, Curve& c) {
    const double a = v[0], h = v[1], k = v[2];
    return makeConicArms(c, Family::Quadratic,
                         [=](double t) { return Vec2{h + t, a * t * t + k}; });
}

bool quadRoots(const double* v, Curve& c) {
    const double a = v[0], r1 = v[1], r2 = v[2];
    const double apex = (r1 + r2) / 2.0;
    return makeConicArms(c, Family::Quadratic, [=](double t) {
        const double x = apex + t;
        return Vec2{x, a * (x - r1) * (x - r2)};
    });
}

bool parabolaVertical(const double* v, Curve& c) {
    const double a = v[0], h = v[1], k = v[2];
    return makeConicArms(c, Family::Parabola,
                         [=](double t) { return Vec2{h + t, a * t * t + k}; });
}

bool parabolaHorizontal(const double* v, Curve& c) {
    const double a = v[0], k = v[1], h = v[2];
    return makeConicArms(c, Family::Parabola,
                         [=](double t) { return Vec2{a * t * t + h, k + t}; });
}

bool circleCentreRadius(const double* v, Curve& c) { return makeCircle(c, v[0], v[1], v[2]); }

bool circleGeneral(const double* v, Curve& c) {
    const double g = v[0], f = v[1], k = v[2];
    return makeCircle(c, -g, -f, std::sqrt(g * g + f * f - k));
}

bool ellipse(const double* v, Curve& c) {
    const double h = v[0], k = v[1], a = v[2] * kUnit, b = v[3] * kUnit;
    if (!(a > 0.0) || !(b > 0.0)) return false;
    c.family = Family::Ellipse;
    c.offsets = kOffsetsSingle;
    const double cx = h * kUnit + kOriginX, cy = k * kUnit + kOriginY;
    addRound(c, cx, cy, a, b);
    addRound(c, cx, cy, a + 0.5, b + 0.5);
    addRound(c, cx, cy, a - 0.5, b - 0.5);
    return true;
}

bool hyperbola(const double* v, Curve& c) {
    const double h = v[0], a = std::fabs(v[1]), k = v[2], b = std::fabs(v[3]);
    if (a == 0.0 || b == 0.0) return false;
    c.family = Family::Hyperbola;
    c.offsets = kOffsetsHyperbola;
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

bool expE(const double* v, Curve& c) {
    const double k = v[0];
    return makeExpo(c, Family::ExpE, -kExpStart, kSampleStep, kExpSteps,
                    [=](double x) { return k * std::exp(x); });
}

bool expNegE(const double* v, Curve& c) {
    const double k = v[0];
    return makeExpo(c, Family::ExpNegE, kExpStart, -kSampleStep, kExpSteps,
                    [=](double x) { return k * std::exp(-x); });
}

bool expBase(const double* v, Curve& c) {
    const double k = v[0], a = v[1];
    if (!(a > 0.0)) return false;
    return makeExpo(c, Family::ExpBase, -kBaseStart, kSampleStep, kBaseSteps,
                    [=](double x) { return k * std::pow(a, x); });
}

bool expNegBase(const double* v, Curve& c) {
    const double k = v[0], a = v[1];
    if (!(a > 0.0)) return false;
    return makeExpo(c, Family::ExpNegBase, kBaseStart, -kSampleStep, kBaseSteps,
                    [=](double x) { return k * std::pow(a, -x); });
}

bool logBase10(const double* v, Curve& c) {
    return makeLog(v, c, Family::Log10, [](double u) { return std::log10(u); });
}
bool logNatural(const double* v, Curve& c) {
    return makeLog(v, c, Family::LogE, [](double u) { return std::log(u); });
}

bool sine(const double* v, Curve& c) {
    return makeTrig(v, c, Family::Sin, [](double u) { return std::sin(u); }, noPole);
}
bool cosine(const double* v, Curve& c) {
    return makeTrig(v, c, Family::Cos, [](double u) { return std::cos(u); }, noPole);
}
bool tangent(const double* v, Curve& c) {
    return makeTrig(v, c, Family::Tan, [](double u) { return std::tan(u); }, poleAtOddHalfPi);
}
bool cosecant(const double* v, Curve& c) {
    return makeTrig(v, c, Family::Cosec, [](double u) { return 1.0 / std::sin(u); },
                    poleAtMultiplesOfPi);
}
bool secant(const double* v, Curve& c) {
    return makeTrig(v, c, Family::Sec, [](double u) { return 1.0 / std::cos(u); },
                    poleAtOddHalfPi);
}
bool cotangent(const double* v, Curve& c) {
    return makeTrig(v, c, Family::Cot, [](double u) { return std::cos(u) / std::sin(u); },
                    poleAtMultiplesOfPi);
}

bool arcSine(const double* v, Curve& c) {
    return makeInverseTrig(v, c, Family::ArcSin, [](double u) { return std::asin(u); }, noPole);
}
bool arcCosine(const double* v, Curve& c) {
    return makeInverseTrig(v, c, Family::ArcCos, [](double u) { return std::acos(u); }, noPole);
}
bool arcTangent(const double* v, Curve& c) {
    return makeInverseTrig(v, c, Family::ArcTan, [](double u) { return std::atan(u); }, noPole);
}
bool arcCosecant(const double* v, Curve& c) {
    return makeInverseTrig(v, c, Family::ArcCosec, [](double u) { return std::asin(1.0 / u); },
                           poleAtZero);
}
bool arcSecant(const double* v, Curve& c) {
    return makeInverseTrig(v, c, Family::ArcSec, [](double u) { return std::acos(1.0 / u); },
                           poleAtZero);
}
bool arcCotangent(const double* v, Curve& c) {
    return makeInverseTrig(v, c, Family::ArcCot, [](double u) { return std::atan(1.0 / u); },
                           poleAtZero);
}

}  // namespace build

bool buildFormula(const Expression& f, Curve& out) {
    out.family = Family::Formula;
    out.offsets = kOffsetsDiagonal;
    out.strands = FormulaSampler(f).run();
    return !out.strands.empty();
}

}  // namespace plotter
