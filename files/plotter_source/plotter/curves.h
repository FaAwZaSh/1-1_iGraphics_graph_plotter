// The curve model and everything that turns user input into drawable curves.
// All the maths lives here; nothing in this module draws anything.
#pragma once

#include <vector>

#include "expression.h"
#include "geometry.h"

namespace plotter {

// Every kind of curve the user can add. The colour of a new curve is the number
// of curves of its family that already exist.
enum class Family {
    Line, Circle, Ellipse, Quadratic, Parabola,
    ExpE, ExpNegE, ExpBase, ExpNegBase,
    Hyperbola, Log10, LogE,
    Sin, Cos, Tan, Cosec, Sec, Cot,
    ArcSin, ArcCos, ArcTan, ArcCosec, ArcSec, ArcCot,
    Formula,
    Count
};

constexpr int kPaletteSize = 5;
constexpr int kMaxValues = 4;                      // most numbers any input screen takes

struct Curve {
    Family family = Family::Line;
    int colourSlot = 0;
    std::vector<Vec2> offsets;                     // drawn once per offset => thicker line
    std::vector<Strand> strands;                   // pixel space, before panning
};

// Builders for the numeric input screens: read `values`, fill `out`, return false
// if the numbers do not describe a curve that can be drawn.
using Builder = bool (*)(const double* values, Curve& out);

namespace build {
bool lineSlopeIntercept(const double* v, Curve& c);     // y = m x + c        {m, c}
bool lineIntercepts(const double* v, Curve& c);         // x/a + y/b = 1      {a, b}
bool linePointSlope(const double* v, Curve& c);         // y-y1 = m (x-x1)    {y1, x1, m}
bool quadStandard(const double* v, Curve& c);           // a x^2 + b x + c    {a, b, c}
bool quadVertex(const double* v, Curve& c);             // a (x-h)^2 + k      {a, h, k}
bool quadRoots(const double* v, Curve& c);              // a (x-R1)(x-R2)     {a, R1, R2}
bool circleCentreRadius(const double* v, Curve& c);     // {h, k, r}
bool circleGeneral(const double* v, Curve& c);          // x^2+y^2+2gx+2fy+c  {g, f, c}
bool parabolaVertical(const double* v, Curve& c);       // y = a (x-h)^2 + k  {a, h, k}
bool parabolaHorizontal(const double* v, Curve& c);     // x = a (y-k)^2 + h  {a, k, h}
bool ellipse(const double* v, Curve& c);                // {h, k, a, b}
bool hyperbola(const double* v, Curve& c);              // {h, a, k, b}
bool expE(const double* v, Curve& c);                   // y = k e^x          {k}
bool expNegE(const double* v, Curve& c);                // y = k e^-x         {k}
bool expBase(const double* v, Curve& c);                // y = k a^x          {k, a}
bool expNegBase(const double* v, Curve& c);             // y = k a^-x         {k, a}
bool logBase10(const double* v, Curve& c);              // y = k + a log(b x + c)   {k, a, b, c}
bool logNatural(const double* v, Curve& c);             // y = k + a ln(b x + c)
bool sine(const double* v, Curve& c);                   // y = k + a sin(b x + c)
bool cosine(const double* v, Curve& c);
bool tangent(const double* v, Curve& c);
bool cosecant(const double* v, Curve& c);
bool secant(const double* v, Curve& c);
bool cotangent(const double* v, Curve& c);
bool arcSine(const double* v, Curve& c);
bool arcCosine(const double* v, Curve& c);
bool arcTangent(const double* v, Curve& c);
bool arcCosecant(const double* v, Curve& c);
bool arcSecant(const double* v, Curve& c);
bool arcCotangent(const double* v, Curve& c);
}  // namespace build

// y = f(x) for any parsed formula. The sampler works at one sample per pixel and
// bisects wherever the curve is steep. Vertical asymptotes, jumps and places where
// the formula is undefined end the line instead of being joined across.
bool buildFormula(const Expression& f, Curve& out);

}  // namespace plotter
