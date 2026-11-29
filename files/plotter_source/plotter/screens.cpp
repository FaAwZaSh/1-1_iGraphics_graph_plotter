#include "screens.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>

namespace plotter {

namespace {

// ---- table row helpers ------------------------------------------------------------

ScreenSpec menu(Screen id, std::vector<const char*> lines, int spacing, int echoY,
                std::vector<Screen> choices) {
    return ScreenSpec{id, std::move(lines), spacing, echoY, std::move(choices), 0, nullptr,
                      false, kMaxInputChars};
}

ScreenSpec numbers(Screen id, const char* prompt, int echoY, int count, Builder build) {
    return ScreenSpec{id, {prompt}, 15, echoY, {}, count, build, false, kMaxInputChars};
}

ScreenSpec formula(Screen id, std::vector<const char*> lines, int echoY) {
    return ScreenSpec{id, std::move(lines), 15, echoY, {}, 0, nullptr, true, 72};
}

const std::vector<ScreenSpec>& table() {
    static const std::vector<ScreenSpec> rows = {
        menu(Screen::MainMenu,
             {"Enter the number that corresponds to what you want to plot",
              "1. Straight Lines", "2. Quadratic Equations", "3. Conics",
              "4. Exponential Functions", "5. Logarithmic Functions",
              "6. Trigonometric Functions", "7. Inverse Trigonometric Functions",
              "8. Any formula  y = f(x)"},
             20, 480,
             {Screen::LineMenu, Screen::QuadMenu, Screen::ConicMenu, Screen::ExpMenu,
              Screen::LogMenu, Screen::TrigMenu, Screen::InvTrigMenu, Screen::FormulaInput}),

        // ---- any formula
        formula(Screen::FormulaInput,
                {"Type a formula for y in terms of x, then press Enter",
                 "Examples:  2*sin(x)+1     x^2/4 - 3     1/x     abs(x)*0.5",
                 "Functions: sin cos tan csc sec cot asin acos atan sinh cosh tanh",
                 "           exp ln log sqrt cbrt abs floor ceil sign    Constants: pi e",
                 "(log is base 10, angles are in radians, 2x means 2*x)"},
                570),

        // ---- straight lines
        menu(Screen::LineMenu,
             {"Enter the number that corresponds to the equation of your straight line",
              "1. y = mx + c", "2. x/a + y/b = 1", "3. y - y1 = m (x - x1)"},
             15, 590, {Screen::LineSlopeIntercept, Screen::LineIntercepts, Screen::LinePointSlope}),
        numbers(Screen::LineSlopeIntercept, "Please enter the value of m and c", 610, 2,
                build::lineSlopeIntercept),
        numbers(Screen::LineIntercepts, "Please enter the values of a and b", 610, 2,
                build::lineIntercepts),
        numbers(Screen::LinePointSlope, "Please enter the values of y1, x1 and m", 610, 3,
                build::linePointSlope),

        // ---- quadratics
        menu(Screen::QuadMenu,
             {"Enter the number of the type of quadratic equation you want to plot",
              "1. y = ax^2 + bx + c", "2. y = a(x - h)^2 + k", "3. y = a(x - R1)(x - R2)"},
             15, 590, {Screen::QuadStandard, Screen::QuadVertex, Screen::QuadRoots}),
        numbers(Screen::QuadStandard, "Please enter the values of a, b, c", 610, 3,
                build::quadStandard),
        numbers(Screen::QuadVertex, "Please enter the values of a, h and k", 610, 3,
                build::quadVertex),
        numbers(Screen::QuadRoots, "Please enter the values of a, R1 and R2", 610, 3,
                build::quadRoots),

        // ---- conics
        menu(Screen::ConicMenu,
             {"Enter the number that corresponds to the conic you want to draw",
              "1. Circle", "2. Parabola", "3. Ellipse", "4. Hyperbola"},
             25, 540,
             {Screen::CircleMenu, Screen::ParabolaMenu, Screen::EllipseInput, Screen::HyperbolaInput}),
        menu(Screen::CircleMenu,
             {"Enter the number that corresponds to the form you want to input parameters",
              "1. (x - h)^2 + (y - k)^2 = r^2", "2. x^2 + y^2 + 2gx + 2fy + c = 0"},
             15, 610, {Screen::CircleCentreRadius, Screen::CircleGeneral}),
        numbers(Screen::CircleCentreRadius, "Please enter the values of h, k and r", 590, 3,
                build::circleCentreRadius),
        numbers(Screen::CircleGeneral, "Please enter the values of g, f and c", 590, 3,
                build::circleGeneral),
        menu(Screen::ParabolaMenu,
             {"Enter the number that corresponds to the form you want to input parameters",
              "1. y = a(x-h)^2+k", "2. x = a(y-k)^2 +h"},
             15, 590, {Screen::ParabolaVertical, Screen::ParabolaHorizontal}),
        numbers(Screen::ParabolaVertical, "Please enter the values of a, h, k in y = a(x-h)^2+k",
                590, 3, build::parabolaVertical),
        numbers(Screen::ParabolaHorizontal, "Please enter the values of a, k, h in x = a(y-k)^2 +h",
                590, 3, build::parabolaHorizontal),
        numbers(Screen::EllipseInput,
                "Please enter the values of h, k, a and b in (x-h)^2 /a^2 + (y-k)^2/ b^2 =1",
                610, 4, build::ellipse),
        numbers(Screen::HyperbolaInput,
                "Enter the values of h, a, k and b in (x-h)^2 /a^2 - (y-k)^2/ b^2 =1",
                610, 4, build::hyperbola),

        // ---- exponentials
        menu(Screen::ExpMenu,
             {"Enter the number of the exponential equation",
              "1. y = k*e^x", "2. y = k*e^(-x)", "3. y = k*a^x", "4. y = k*a^(-x)"},
             15, 560, {Screen::ExpE, Screen::ExpNegE, Screen::ExpBase, Screen::ExpNegBase}),
        numbers(Screen::ExpE, "Enter the value of k", 600, 1, build::expE),
        numbers(Screen::ExpNegE, "Enter the value of k", 600, 1, build::expNegE),
        numbers(Screen::ExpBase, "Enter the value of k and a", 600, 2, build::expBase),
        numbers(Screen::ExpNegBase, "Enter the value of k and a", 600, 2, build::expNegBase),

        // ---- logarithms
        menu(Screen::LogMenu,
             {"Enter the number of the logarithmic function",
              "1. y = k + a*log(b*x + c)", "2. y = k + a*ln(b*x + c)"},
             15, 560, {Screen::Log10Input, Screen::LnInput}),
        numbers(Screen::Log10Input, "Enter the values of k, a, b, c", 560, 4, build::logBase10),
        numbers(Screen::LnInput, "Enter the values of k, a, b, c", 560, 4, build::logNatural),

        // ---- trigonometric
        menu(Screen::TrigMenu,
             {"Enter the number of the trigonometric function",
              "1. y = k + a*sin(b*x+c)", "2. y = k + a*cos(b*x+c)", "3. y = k + a*tan(b*x+c)",
              "4. y = k + a*cosec(b*x+c)", "5. y = k + a*sec(b*x+c)", "6. y = k + a*cot(b*x+c)"},
             15, 550,
             {Screen::SinInput, Screen::CosInput, Screen::TanInput, Screen::CosecInput,
              Screen::SecInput, Screen::CotInput}),
        numbers(Screen::SinInput, "Enter the values of k, a, b and c", 560, 4, build::sine),
        numbers(Screen::CosInput, "Enter the values of k, a, b and c", 560, 4, build::cosine),
        numbers(Screen::TanInput, "Enter the values of k, a, b and c", 560, 4, build::tangent),
        numbers(Screen::CosecInput, "Enter the values of k, a, b and c", 560, 4, build::cosecant),
        numbers(Screen::SecInput, "Enter the values of k, a, b and c", 560, 4, build::secant),
        numbers(Screen::CotInput, "Enter the values of k, a, b and c", 560, 4, build::cotangent),

        // ---- inverse trigonometric
        menu(Screen::InvTrigMenu,
             {"Enter the number of the inverse trigonometric function",
              "1. y = k + a*arcsin(b*x+c)", "2. y = k + a*arccos(b*x+c)",
              "3. y = k + a*arctan(b*x+c)", "4. y = k + a*arccosec(b*x+c)",
              "5. y = k + a*arcsec(b*x+c)", "6. y = k + a*arccot(b*x+c)"},
             15, 550,
             {Screen::ArcSinInput, Screen::ArcCosInput, Screen::ArcTanInput, Screen::ArcCosecInput,
              Screen::ArcSecInput, Screen::ArcCotInput}),
        numbers(Screen::ArcSinInput, "Enter the values of k, a, b and c", 560, 4, build::arcSine),
        numbers(Screen::ArcCosInput, "Enter the values of k, a, b and c", 560, 4, build::arcCosine),
        numbers(Screen::ArcTanInput, "Enter the values of k, a, b and c", 560, 4, build::arcTangent),
        numbers(Screen::ArcCosecInput, "Enter the values of k, a, b and c", 560, 4, build::arcCosecant),
        numbers(Screen::ArcSecInput, "Enter the values of k, a, b and c", 560, 4, build::arcSecant),
        numbers(Screen::ArcCotInput, "Enter the values of k, a, b and c", 560, 4, build::arcCotangent),
    };
    return rows;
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

// Adds `curve` (or explains why not) and returns to the plot on success.
void finish(App& app, Curve&& curve) {
    if (app.addCurve(std::move(curve)))
        app.showScreen(Screen::Plot);
    else
        app.error = "Limit reached: press Ctrl+Z to remove the last curve";
}

}  // namespace

const ScreenSpec* findSpec(Screen id) {
    for (const ScreenSpec& spec : table())
        if (spec.id == id) return &spec;
    return nullptr;
}

void submitInput(App& app) {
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

    Curve curve;
    if (spec->formula) {                             // ---- formula y = f(x)
        Expression f;
        std::string problem;
        if (!Expression::parse(app.input, f, problem))
            app.error = problem;
        else if (!buildFormula(f, curve))
            app.error = "That formula has no points that can be drawn";
        else
            finish(app, std::move(curve));
        return;
    }

    double values[kMaxValues] = {0.0};               // ---- numbers: make a curve
    if (!parseNumbers(app.input, values, spec->valueCount)) {
        char message[64];
        snprintf(message, sizeof message, "Please enter %d number%s separated by spaces",
                      spec->valueCount, spec->valueCount == 1 ? "" : "s");
        app.error = message;
    } else if (!spec->build(values, curve)) {
        app.error = "Those values do not give a curve that can be drawn";
    } else {
        finish(app, std::move(curve));
    }
}

}  // namespace plotter
