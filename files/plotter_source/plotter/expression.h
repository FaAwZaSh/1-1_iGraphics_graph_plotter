// A small formula parser:  "2*sin(x)+1",  "x^2/4 - 3",  "1/x",  "abs(x)*0.5"
//
//   operators  + - * / ^        (^ is right-associative, -x^2 means -(x^2))
//   implicit multiplication     2x   3sin(x)   (x+1)(x-1)   x(x+1)   2pi
//   variable   x
//   constants  pi  e
//   functions  sin cos tan csc cosec sec cot  asin acos atan acsc asec acot
//              (arc... spellings too)  sinh cosh tanh  exp ln log(base 10)
//              sqrt cbrt abs floor ceil sign
//   An optional leading "y =" is ignored. Case does not matter. Angles are in radians.
#pragma once

#include <string>
#include <vector>

namespace plotter {

class Expression {
public:
    // On success fills `out` and returns true. On failure returns false and sets
    // `error` to a short message that includes the column of the problem.
    static bool parse(const std::string& text, Expression& out, std::string& error);

    // NaN or +-inf where the formula is undefined at x.
    double eval(double x) const;

private:
    class Parser;

    enum Kind { kNumber, kVariable, kNegate, kAdd, kSubtract, kMultiply, kDivide, kPower, kCall };

    struct Node {
        Kind kind;
        double value;                              // kNumber
        int a, b;                                  // operand node indices (-1 = none)
        double (*fn)(double);                      // kCall
    };

    double evalNode(int index, double x) const;

    std::vector<Node> nodes_;
    int root_ = -1;
};

}  // namespace plotter
