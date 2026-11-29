// Shared constants and small value types. No dependencies.
#pragma once

#include <vector>

namespace plotter {

constexpr int    kWindowW  = 1350;
constexpr int    kWindowH  = 680;
constexpr int    kConsoleH = 650;                  // the graph origin is placed
constexpr double kOriginX  = kWindowW / 2.0;       // from this height, not from
constexpr double kOriginY  = kConsoleH / 2.0;      // the window height
constexpr double kUnit     = 30.0;                 // pixels per graph unit
constexpr double kPi       = 3.14159265358979323846;

struct Vec2 {
    double x, y;
};

using Strand = std::vector<Vec2>;                  // one connected polyline

struct Rgb {
    unsigned char r, g, b;
};

const Rgb kBlack = {0, 0, 0};
const Rgb kWhite = {255, 255, 255};

inline double clampTo(double v, double lo, double hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

}  // namespace plotter
