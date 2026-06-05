// ============================================================
//  Graph Plotter — Refactored with Classes & Inheritance
// ============================================================
#include "iGraphics.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <vector>

// ── Constants ────────────────────────────────────────────────
static const int    CONSOLE_X  = 1350;
static const int    CONSOLE_Y  = 650;
static const int    NUM_GRIDS  = 10000;
static const int    MAX_CURVES = 50;
static const double SCALE      = 30.0;
static const double STEP       = 0.15;
static const double M_E_APPROX = 2.71828;

// ── Global state ─────────────────────────────────────────────
double Ox       = CONSOLE_X / 2.0;
double Oy       = CONSOLE_Y / 2.0;
double diff_x   = 0, diff_y = 0;
double d        = 0, e = 0, a = 0, b = 0;

int darkmode     = 0;
int title_screen = 1;
int mode         = 0;
int flag         = 0;
int color        = 0;

char str[100]  = {0};
char str2[100] = {0};
char str3[100] = {0};
int  len       = 0;

// ── Colour palettes (light / dark) ───────────────────────────
static double RED_L[5]   = {0,  76, 205,  67,  93};
static double GREEN_L[5] = {0, 152,  87, 128,  73};
static double BLUE_L[5]  = {0,  89,  84, 188, 168};
static double RED_D[5]   = {255,  50, 170, 169, 198};
static double GREEN_D[5] = {255, 162, 115, 178, 115};
static double BLUE_D[5]  = {255,  61,  61,  86, 184};

void setPlotColor(int idx)
{
    int t = idx % 5;
    if (darkmode) iSetColor(RED_D[t], GREEN_D[t], BLUE_D[t]);
    else          iSetColor(RED_L[t], GREEN_L[t], BLUE_L[t]);
}

// ── Coordinate helpers ───────────────────────────────────────
inline double toScreenX(double gx) { return gx * SCALE + Ox - diff_x; }
inline double toScreenY(double gy) { return gy * SCALE + Oy - diff_y; }

// Draw a thick line (3-pixel thick by offsetting) in graph-space
void thickLine(double x1, double y1, double x2, double y2,
               double ox = 0.0, double oy = 0.0)
{
    double sx1 = toScreenX(x1), sy1 = toScreenY(y1);
    double sx2 = toScreenX(x2), sy2 = toScreenY(y2);
    iLine(sx1,      sy1,      sx2,      sy2);
    iLine(sx1 + ox, sy1 + oy, sx2 + ox, sy2 + oy);
    iLine(sx1 - ox, sy1 - oy, sx2 - ox, sy2 - oy);
}

// ============================================================
//  BASE CLASS  –  every plottable object inherits from this
// ============================================================
class PlotObject
{
public:
    int colorIndex;  // which palette slot to use
    explicit PlotObject(int ci = 0) : colorIndex(ci) {}
    virtual ~PlotObject() {}
    virtual void draw() const = 0;
};

// ============================================================
//  STRAIGHT LINE
// ============================================================
class StraightLine : public PlotObject
{
public:
    double x1, y1, x2, y2; // already in screen-space endpoints
    StraightLine(double x1, double y1, double x2, double y2, int ci)
        : PlotObject(ci), x1(x1), y1(y1), x2(x2), y2(y2) {}
    void draw() const override
    {
        setPlotColor(colorIndex);
        iLine(x1 - diff_x,     y1 - diff_y,     x2 - diff_x,     y2 - diff_y);
        iLine(x1 - diff_x + 1, y1 - diff_y,     x2 - diff_x + 1, y2 - diff_y);
        iLine(x1 - diff_x + 2, y1 - diff_y,     x2 - diff_x + 2, y2 - diff_y);
    }
};

// ============================================================
//  CIRCLE
// ============================================================
class Circle : public PlotObject
{
public:
    double h, k, r;
    Circle(double h, double k, double r, int ci)
        : PlotObject(ci), h(h), k(k), r(r) {}
    void draw() const override
    {
        setPlotColor(colorIndex);
        iCircle(h - diff_x, k - diff_y, r,       500);
        iCircle(h - diff_x, k - diff_y, r + 0.5, 500);
        iCircle(h - diff_x, k - diff_y, r + 1.0, 500);
    }
};

// ============================================================
//  ELLIPSE
// ============================================================
class EllipseShape : public PlotObject
{
public:
    double cx, cy, major, minor_;
    EllipseShape(double cx, double cy, double major, double minor_, int ci)
        : PlotObject(ci), cx(cx), cy(cy), major(major), minor_(minor_) {}
    void draw() const override
    {
        setPlotColor(colorIndex);
        iEllipse(cx - diff_x, cy - diff_y, major,       minor_,       500);
        iEllipse(cx - diff_x, cy - diff_y, major + 0.5, minor_ + 0.5, 500);
        iEllipse(cx - diff_x, cy - diff_y, major - 0.5, minor_ - 0.5, 500);
    }
};

// ============================================================
//  BASE CLASS FOR PARAMETRIC / SAMPLED CURVES
//  Subclasses only override eval() — the draw loop is shared.
// ============================================================
class SampledCurve : public PlotObject
{
protected:
    double xStart, xEnd, step;
    // Thickness offsets applied when drawing
    double offX, offY;
    // Optional asymptote guard: skip segment if |dy| > this threshold
    double asymptoteGuard;
    bool   onlyDecreasing;  // for cot / sec / cosec branches
    bool   onlyIncreasing;  // for tan

public:
    SampledCurve(double xStart, double xEnd, double step,
                 double offX, double offY,
                 double asymptoteGuard = 1e18,
                 bool onlyDecreasing = false,
                 bool onlyIncreasing = false,
                 int ci = 0)
        : PlotObject(ci),
          xStart(xStart), xEnd(xEnd), step(step),
          offX(offX), offY(offY),
          asymptoteGuard(asymptoteGuard),
          onlyDecreasing(onlyDecreasing),
          onlyIncreasing(onlyIncreasing)
    {}

    // Override this in each subclass
    virtual double eval(double x) const = 0;

    void draw() const override
    {
        setPlotColor(colorIndex);
        double xp = xStart;
        double yp = eval(xp);
        double xc = xp + step;
        double yc = eval(xc);
        double xLim = xEnd + step;

        while (xc <= xLim)
        {
            bool draw = true;
            double dy = yc - yp;
            if (onlyDecreasing && dy >= 0)  draw = false;
            if (onlyIncreasing && dy <= 0)  draw = false;
            if (fabs(dy) > asymptoteGuard)  draw = false;

            if (draw)
            {
                double sx1 = toScreenX(xp), sy1 = toScreenY(yp);
                double sx2 = toScreenX(xc), sy2 = toScreenY(yc);
                iLine(sx1,        sy1,        sx2,        sy2);
                iLine(sx1 + offX, sy1 + offY, sx2 + offX, sy2 + offY);
                iLine(sx1 - offX, sy1 - offY, sx2 - offX, sy2 - offY);
            }
            xp = xc;  yp = yc;
            xc += step;
            yc = eval(xc);
        }
    }
};

// ── Quadratic  y = Ax²+Bx+C ──────────────────────────────────
class QuadABC : public SampledCurve
{
    double A, B, C;
public:
    QuadABC(double A, double B, double C, int ci)
        : SampledCurve(-B/(2*A), -B/(2*A)+100, STEP, 0.5, 0, 1e18, false, false, ci),
          A(A), B(B), C(C)
    {
        // start from vertex and expand both ways — handled by two instances
        xStart = -B / (2*A);
    }
    double eval(double x) const override { return A*x*x + B*x + C; }
};

// ── Quadratic  y = a(x-h)²+k  ────────────────────────────────
class QuadVtxForm : public SampledCurve
{
    double a, h, k;
public:
    QuadVtxForm(double a, double h, double k, int ci)
        : SampledCurve(h, h+100, STEP, 0.5, 0, 1e18, false, false, ci),
          a(a), h(h), k(k) {}
    double eval(double x) const override { return a*(x-h)*(x-h)+k; }
};

// ── Quadratic  y = a(x-R1)(x-R2)  ────────────────────────────
class QuadRoots : public SampledCurve
{
    double a, R1, R2;
public:
    QuadRoots(double a, double R1, double R2, int ci)
        : SampledCurve((R1+R2)/2, (R1+R2)/2+100, STEP, 0.5, 0, 1e18, false, false, ci),
          a(a), R1(R1), R2(R2) {}
    double eval(double x) const override { return a*(x-R1)*(x-R2); }
};

// ── Parabola (vertical)  y = a(x-h)²+k ── (same as QuadVtxForm) ──
//    already covered above; used for conic parabolas

// ── Horizontal Parabola  x = a(y-k)²+h ──────────────────────
//    Rendered by iterating over y (needs a separate loop direction)
class HorizParabola : public PlotObject
{
    double a, h, k;
    bool   positive; // positive = iterate y upward from vertex
public:
    HorizParabola(double a, double h, double k, bool positive, int ci)
        : PlotObject(ci), a(a), h(h), k(k), positive(positive) {}
    void draw() const override
    {
        setPlotColor(colorIndex);
        double yp = k, xp = a*(yp-k)*(yp-k)+h;
        double yc = yp + (positive ? STEP : -STEP);
        double xc = a*(yc-k)*(yc-k)+h;
        for (int j = 0; j <= 666; j++)
        {
            double sx1 = toScreenX(xp), sy1 = toScreenY(yp);
            double sx2 = toScreenX(xc), sy2 = toScreenY(yc);
            iLine(sx1,        sy1, sx2,        sy2);
            iLine(sx1 + 0.5,  sy1, sx2 + 0.5,  sy2);
            iLine(sx1 - 0.5,  sy1, sx2 - 0.5,  sy2);
            yp = yc;  xp = xc;
            yc += (positive ? STEP : -STEP);
            xc = a*(yc-k)*(yc-k)+h;
        }
    }
};

// ── Hyperbola  (x-h)²/a² - (y-k)²/b² = 1 ────────────────────
class Hyperbola : public PlotObject
{
    double h, k, a_, b_;
    bool   upper; // upper branch
public:
    Hyperbola(double h, double k, double a_, double b_, bool upper, int ci)
        : PlotObject(ci), h(h), k(k), a_(a_), b_(b_), upper(upper) {}
    void draw() const override
    {
        setPlotColor(colorIndex);
        double xp = a_ + h, yp = k;
        for (int j = 0; j <= 666; j++)
        {
            double xc = xp + STEP;
            double inside = (xp - h)*(xp - h) - a_*a_;
            if (inside < 0) { xp = xc; continue; }
            double yc = upper
                ? k + (b_/a_)*sqrt(inside)
                : k - (b_/a_)*sqrt(inside);

            // right branch
            double sx1r = toScreenX(xp), sy1 = toScreenY(yp);
            double sx2r = toScreenX(xc), sy2 = toScreenY(yc);
            iLine(sx1r,     sy1, sx2r,     sy2);
            iLine(sx1r + 1, sy1, sx2r + 1, sy2);
            iLine(sx1r - 1, sy1, sx2r - 1, sy2);
            // left branch (reflected about centre h)
            double lx1 = toScreenX(-xp + 2*h), lx2 = toScreenX(-xc + 2*h);
            iLine(lx1,     sy1, lx2,     sy2);
            iLine(lx1 + 1, sy1, lx2 + 1, sy2);
            iLine(lx1 - 1, sy1, lx2 - 1, sy2);

            xp = xc;  yp = yc;
        }
    }
};

// ── Exponential  y = k·e^x ───────────────────────────────────
class ExponentialNatural : public SampledCurve
{
    double k; bool neg;
public:
    ExponentialNatural(double k, bool neg, int ci)
        : SampledCurve(neg ? 100 : -100, neg ? -100 : 100,
                       neg ? -STEP : STEP, 0.5, 0, 1e18, false, false, ci),
          k(k), neg(neg) {}
    double eval(double x) const override
    { return k * pow(M_E_APPROX, neg ? -x : x); }
};

// ── Exponential  y = k·a^x ───────────────────────────────────
class ExponentialBase : public SampledCurve
{
    double k, base; bool neg;
public:
    ExponentialBase(double k, double base, bool neg, int ci)
        : SampledCurve(neg ? 120 : -120, neg ? -120 : 120,
                       neg ? -STEP : STEP, 0.5, 0, 1e18, false, false, ci),
          k(k), base(base), neg(neg) {}
    double eval(double x) const override
    { return k * pow(base, neg ? -x : x); }
};

// ── Logarithm  y = k + a·log₁₀(bx+c) ────────────────────────
class LogBase10 : public SampledCurve
{
    double k, a_, b_, c_;
public:
    LogBase10(double k, double a_, double b_, double c_, int ci)
        : SampledCurve(-10, -10 + 800*STEP, STEP, 0.5, 0.5, 1e18, false, false, ci),
          k(k), a_(a_), b_(b_), c_(c_) {}
    double eval(double x) const override
    { return k + a_ * log10(b_*x + c_); }
};

// ── Natural log  y = k + a·ln(bx+c) ─────────────────────────
class LogNatural : public SampledCurve
{
    double k, a_, b_, c_;
public:
    LogNatural(double k, double a_, double b_, double c_, int ci)
        : SampledCurve(-10, -10 + 800*STEP, STEP, 0.5, 0.5, 1e18, false, false, ci),
          k(k), a_(a_), b_(b_), c_(c_) {}
    double eval(double x) const override
    { return k + a_ * log(b_*x + c_); }
};

// ── Generic trig  y = k + a·f(bx+c) ─────────────────────────
//    Use a function pointer / lambda to keep it DRY.
enum TrigType { TSIN, TCOS, TTAN, TCOSEC, TSEC, TCOT,
                TASIN, TACOS, TATAN, TACOSEC, TASEC, TACOT };

class TrigCurve : public SampledCurve
{
    double k, a_, b_, c_;
    TrigType type;
    bool     secondHalf; // for split functions (cosec/sec/cot branches)
public:
    TrigCurve(double k, double a_, double b_, double c_,
              TrigType t, bool secondHalf, int ci)
        : SampledCurve(-100, -100 + 1500*STEP, STEP,
                       0.5, 0.5,
                       // asymptote guard for discontinuous functions
                       (t==TTAN||t==TCOSEC||t==TSEC||t==TCOT||
                        t==TACOSEC||t==TASEC||t==TACOT) ? 26.0 : 1e18,
                       // onlyDecreasing: cot-like branches
                       (t==TCOT||t==TACOT||t==TSEC||t==TASEC) && secondHalf,
                       // onlyIncreasing: tan-like
                       (t==TTAN) && !secondHalf,
                       ci),
          k(k), a_(a_), b_(b_), c_(c_),
          type(t), secondHalf(secondHalf)
    {}
    double eval(double x) const override
    {
        double u = b_*x + c_;
        switch (type)
        {
            case TSIN:    return k + a_*sin(u);
            case TCOS:    return k + a_*cos(u);
            case TTAN:    return k + a_*tan(u);
            case TCOSEC:  return k + a_/sin(u);
            case TSEC:    return k + a_/cos(u);
            case TCOT:    return k + a_/tan(u);
            case TASIN:   return k + a_*asin(u);
            case TACOS:   return k + a_*acos(u);
            case TATAN:   return k + a_*atan(u);
            case TACOSEC: return k + a_*asin(1.0/u);
            case TASEC:   return k + a_*acos(1.0/u);
            case TACOT:   return k + a_*atan(1.0/u);
            default:      return 0.0;
        }
    }
};

// ============================================================
//  SCENE — holds all plotted objects
// ============================================================
class Scene
{
public:
    std::vector<PlotObject*> objects;
    int nextColorIndex = 0;

    void add(PlotObject* p) { objects.push_back(p); }

    void drawAll() const
    {
        for (auto* p : objects) p->draw();
    }

    void removeLast()
    {
        if (!objects.empty())
        {
            delete objects.back();
            objects.pop_back();
            if (nextColorIndex > 0) nextColorIndex--;
        }
    }

    int newColor() { return nextColorIndex++; }

    ~Scene() { for (auto* p : objects) delete p; }
};

static Scene scene;

// ============================================================
//  INPUT STATE MACHINE
// ============================================================
// flags replaced with a single enum-style integer per active mode
struct InputState
{
    int  mode    = 0;
    int  subMode = 0; // tracks which sub-step of parameter entry
    char buf[100] = {0};
    int  bufLen  = 0;
    char topChoice[100] = {0}; // holds the first-level menu choice

    void pushChar(char c) { buf[bufLen++] = c; }
    void clearBuf()
    {
        for (int i = 0; i < bufLen; i++) buf[i] = 0;
        bufLen = 0;
    }
} input;

// ── Mirrors for the global str/str2/str3 used in original ────
// (kept so iDraw still works with existing display code below)
static void syncGlobals()
{
    strncpy(str,  input.buf,       99);
    strncpy(str3, input.topChoice, 99);
    mode = input.mode;
    len  = input.bufLen;
}

// ============================================================
//  UI WINDOW DRAWING (same as original, consolidated)
// ============================================================
static void drawInputPanel(const char* title,
                           const char* lines[], int nLines,
                           int baseY = 380, int h = 300)
{
    iSetColor(0, 0, 0);
    iFilledRectangle(0, baseY, 600, h);
    iSetColor(255, 255, 255);
    int y = baseY + h - 20;
    iText(5, y, (char*) title);
    for (int i = 0; i < nLines; i++)
    {
        y -= 15;
        iText(5, y, (char*) lines[i]);
    }
}

void main_menu()
{
    iSetColor(0, 0, 0);
    iShowBMP(0,   0,   "background.bmp");
    iShowBMP(320, 500, "title.bmp");
    iShowBMP(470, 430, "design.bmp");
    iShowBMP(340, 360, "title_name.bmp");
    iShowBMP(740, 360, "title_ID.bmp");
    iShowBMP(400, 200, "startpkmn.bmp");
}

// ── Window render helpers ────────────────────────────────────
void show_main_category_window()
{
    const char* lines[] = {
        "1. Straight Lines",
        "2. Quadratic Equations",
        "3. Conics",
        "4. Exponential Functions",
        "5. Logarithmic Functions",
        "6. Trigonometric Functions",
        "7. Inverse Trigonometric Functions"
    };
    drawInputPanel("Enter the number that corresponds to what you want to plot",
                   lines, 7);
}
void show_sl_menu()
{
    const char* l[] = {"1. y = mx + c", "2. x/a + y/b = 1", "3. y - y1 = m(x - x1)"};
    drawInputPanel("Choose straight-line form", l, 3);
}
void show_quad_menu()
{
    const char* l[] = {"1. y = ax^2+bx+c", "2. y = a(x-h)^2+k", "3. y = a(x-R1)(x-R2)"};
    drawInputPanel("Choose quadratic form", l, 3);
}
void show_conics_menu()
{
    const char* l[] = {"1. Circle", "2. Parabola", "3. Ellipse", "4. Hyperbola"};
    drawInputPanel("Choose conic", l, 4);
}
void show_circle_menu()
{
    const char* l[] = {"1. (x-h)^2+(y-k)^2=r^2", "2. x^2+y^2+2gx+2fy+c=0"};
    drawInputPanel("Choose circle form", l, 2);
}
void show_parabola_menu()
{
    const char* l[] = {"1. y=a(x-h)^2+k", "2. x=a(y-k)^2+h"};
    drawInputPanel("Choose parabola form", l, 2);
}
void show_expo_menu()
{
    const char* l[] = {"1. y=k*e^x", "2. y=k*e^(-x)", "3. y=k*a^x", "4. y=k*a^(-x)"};
    drawInputPanel("Choose exponential form", l, 4);
}
void show_log_menu()
{
    const char* l[] = {"1. y=k+a*log10(bx+c)", "2. y=k+a*ln(bx+c)"};
    drawInputPanel("Choose logarithmic form", l, 2);
}
void show_trig_menu()
{
    const char* l[] = {
        "1. y=k+a*sin(bx+c)", "2. y=k+a*cos(bx+c)",
        "3. y=k+a*tan(bx+c)", "4. y=k+a*cosec(bx+c)",
        "5. y=k+a*sec(bx+c)",  "6. y=k+a*cot(bx+c)"
    };
    drawInputPanel("Choose trig function", l, 6);
}
void show_inv_trig_menu()
{
    const char* l[] = {
        "1. y=k+a*arcsin(bx+c)",  "2. y=k+a*arccos(bx+c)",
        "3. y=k+a*arctan(bx+c)",  "4. y=k+a*arccosec(bx+c)",
        "5. y=k+a*arcsec(bx+c)",  "6. y=k+a*arccot(bx+c)"
    };
    drawInputPanel("Choose inverse trig function", l, 6);
}
void show_prompt(const char* msg)
{
    const char* l[] = {""};
    drawInputPanel(msg, l, 0);
}

// ============================================================
//  iDraw — main render callback
// ============================================================
void iDraw()
{
    iClear();

    // Background
    if (darkmode) iSetColor(0,0,0); else iSetColor(255,255,255);
    iFilledRectangle(0, 0, CONSOLE_X, 1000);

    // ── Grid ──
    double gx = -10035 - 90;
    for (int i = 0; i < NUM_GRIDS; i++)
    {
        if (darkmode) iSetColor(255,255,255); else iSetColor(0,0,0);
        iLine(gx - diff_x, -10000 - diff_y, gx - diff_x, 100000 - diff_y);
        if (i % 5 == 0)
            iLine(gx + 0.5 - diff_x, -10000 - diff_y, gx + 0.5 - diff_x, 100000 - diff_y);
        gx += SCALE;
    }
    double gy = -10023;
    for (int j = 0; j < NUM_GRIDS; j++)
    {
        if (darkmode) iSetColor(255,255,255); else iSetColor(0,0,0);
        iLine(-10000 - diff_x, gy - diff_y, 10000 - diff_x, gy - diff_y);
        if (j % 5 == 0)
            iLine(-10000 - diff_x, gy + 1 - diff_y, 10000 - diff_x, gy + 1 - diff_y);
        gy += SCALE;
    }

    // ── Axes ──
    double cx = CONSOLE_X / 2.0, cy = CONSOLE_Y / 2.0;
    if (darkmode) iSetColor(255,255,255); else iSetColor(0,0,0);
    for (int o = -1; o <= 1; o++)
        iLine(cx + o - diff_x, -100000 - diff_y, cx + o - diff_x, 100000 - diff_y);
    for (int o = 0; o <= 2; o++)
        iLine(-100000 - diff_x, cy + o - diff_y, 100000 - diff_x, cy + o - diff_y);

    // ── Axis labels ──
    auto axisColor = [&]() {
        if (darkmode) iSetColor(255,255,255); else iSetColor(0,0,0);
    };
    // positive x
    double xb1 = 820;
    for (int i = 1; i < NUM_GRIDS; i++)
    {
        char ns[8]; sprintf(ns, "%0.0f", 5.0*i);
        axisColor();
        double labelY = Oy - 20 - diff_y;
        if      (labelY > 0 && labelY < 680) iText(xb1 - diff_x, labelY, ns, GLUT_BITMAP_HELVETICA_18);
        else if (Oy - 10 + diff_y < 0)       iText(xb1 - diff_x + 5, 660, ns, GLUT_BITMAP_HELVETICA_18);
        else                                   iText(xb1 - diff_x, 0, ns, GLUT_BITMAP_HELVETICA_18);
        xb1 += 150;
    }
    // negative x
    double xb2 = 520;
    for (int i = 1; i < NUM_GRIDS; i++)
    {
        char ns[8]; sprintf(ns, "%0.0f", -5.0*i);
        axisColor();
        double labelY = Oy - 20 - diff_y;
        if      (labelY > 0 && labelY < 680) iText(xb2 - diff_x - 10, labelY, ns, GLUT_BITMAP_HELVETICA_18);
        else if (Oy - 10 + diff_y < 0)       iText(xb2 - diff_x, 660, ns, GLUT_BITMAP_HELVETICA_18);
        else                                   iText(xb2 - diff_x, 0, ns, GLUT_BITMAP_HELVETICA_18);
        xb2 -= 150;
    }
    // positive y
    double yb1 = Oy / 2 + 3;
    for (int i = 0; i < NUM_GRIDS; i++)
    {
        char ns[8]; sprintf(ns, "%0.0f", 5.0*i);
        axisColor();
        if      (Ox - 10 + diff_x < 1350 && Ox - 10 + diff_x > 0) iText(Ox - 10 - diff_x, yb1 + 140 - diff_y, ns, GLUT_BITMAP_HELVETICA_18);
        else if (Ox - 10 + diff_x < 0)                              iText(1335, yb1 + 150 - diff_y, ns, GLUT_BITMAP_HELVETICA_18);
        else                                                          iText(0, yb1 + 150 - diff_y, ns, GLUT_BITMAP_HELVETICA_18);
        yb1 += 150;
    }
    // negative y
    double yb2 = Oy / 2;
    for (int i = 1; i < NUM_GRIDS; i++)
    {
        char ns[8]; sprintf(ns, "%0.0f", -5.0*i);
        axisColor();
        if      (Ox - 10 + diff_x < 1350 && Ox - 10 + diff_x > 0) iText(Ox - 15 - diff_x, yb2 - diff_y, ns, GLUT_BITMAP_HELVETICA_18);
        else if (Ox - 10 + diff_x < 0)                              iText(1320, yb2 - diff_y, ns, GLUT_BITMAP_HELVETICA_18);
        else                                                          iText(0, yb2 - diff_y, ns, GLUT_BITMAP_HELVETICA_18);
        yb2 -= 150;
    }

    // ── Draw all scene objects ──
    scene.drawAll();

    // ── Input UI overlay ──
    syncGlobals();
    if (mode == 0)  { /* nothing */ }
    if (mode == 1)  { show_main_category_window();  iSetColor(255,255,255); iText(5, 380+120, str); }
    if (mode == 11) { show_sl_menu();         iSetColor(255,255,255); iText(5, 380+210, str); }
    if (mode == 111 || mode == 112 || mode == 113)
    {
        const char* prompts[] = {
            "Enter m and c",
            "Enter a and b  (x/a+y/b=1)",
            "Enter y1 x1 m"
        };
        show_prompt(prompts[mode-111]);
        iSetColor(255,255,255); iText(5, 380+230, str);
    }
    if (mode == 12) { show_quad_menu(); iSetColor(255,255,255); iText(5, 380+210, str); }
    if (mode == 121) { show_prompt("Enter a b c"); iSetColor(255,255,255); iText(5, 380+230, str); }
    if (mode == 122) { show_prompt("Enter a h k"); iSetColor(255,255,255); iText(5, 380+230, str); }
    if (mode == 123) { show_prompt("Enter a R1 R2"); iSetColor(255,255,255); iText(5, 380+230, str); }
    if (mode == 13)  { show_conics_menu(); iSetColor(255,255,255); iText(5, 380+160, str); }
    if (mode == 131) { show_circle_menu(); iSetColor(255,255,255); iText(5, 380+230, str); }
    if (mode == 1311) { show_prompt("Enter h k r"); iSetColor(255,255,255); iText(5, 380+210, str); }
    if (mode == 1312) { show_prompt("Enter g f c  (x2+y2+2gx+2fy+c=0)"); iSetColor(255,255,255); iText(5, 380+210, str); }
    if (mode == 132)  { show_parabola_menu(); iSetColor(255,255,255); iText(5, 380+210, str); }
    if (mode == 1321) { show_prompt("Enter a h k  (y=a(x-h)^2+k)"); iSetColor(255,255,255); iText(5, 380+210, str); }
    if (mode == 1322) { show_prompt("Enter a k h  (x=a(y-k)^2+h)"); iSetColor(255,255,255); iText(5, 380+210, str); }
    if (mode == 133)  { show_prompt("Enter h k a b  (ellipse)"); iSetColor(255,255,255); iText(5, 380+230, str); }
    if (mode == 134)  { show_prompt("Enter h a k b  (hyperbola)"); iSetColor(255,255,255); iText(5, 380+230, str); }
    if (mode == 14)   { show_expo_menu(); iSetColor(255,255,255); iText(5, 380+180, str); }
    if (mode >= 141 && mode <= 144) { show_prompt(mode<=142?"Enter k":"Enter k and a"); iSetColor(255,255,255); iText(5, 380+220, str); }
    if (mode == 15)   { show_log_menu(); iSetColor(255,255,255); iText(5, 380+230, str); }
    if (mode == 151 || mode == 152) { show_prompt("Enter k a b c"); iSetColor(255,255,255); iText(5, 380+180, str); }
    if (mode == 16)   { show_trig_menu(); iSetColor(255,255,255); iText(5, 380+170, str); }
    if (mode >= 161 && mode <= 166) { show_prompt("Enter k a b c"); iSetColor(255,255,255); iText(5, 380+180, str); }
    if (mode == 17)   { show_inv_trig_menu(); iSetColor(255,255,255); iText(5, 380+170, str); }
    if (mode >= 171 && mode <= 176) { show_prompt("Enter k a b c"); iSetColor(255,255,255); iText(5, 380+180, str); }

    // ── HUD buttons ──
    iShowBMP(1300, 625, "darkmode2.bmp");
    if (mode == 0) iShowBMP(15, 625, "rightarrow.bmp");
    if (mode)      iShowBMP(570, 620, "leftarrow.bmp");
    if (diff_x || diff_y) iShowBMP(1300, 510, "center.bmp");
    if (title_screen == 1) main_menu();
}

// ============================================================
//  MOUSE
// ============================================================
void iMouse(int button, int state, int mx, int my)
{
    if (button == GLUT_LEFT_BUTTON && state == GLUT_DOWN)
    {
        if (mx >= 0 && mx <= CONSOLE_X && my >= 0 && my <= 680 && mode == 0)
        { d = mx; e = my; }

        // Dark-mode toggle
        if (mx >= 1300 && mx <= 1327 && my >= 625 && my <= 655)
            darkmode ^= 1;

        // Open menu
        if (mx >= 15 && mx <= 40 && my >= 625 && my <= 650)
            input.mode = mode = 1;

        // Close menu
        if (mode && mx >= 570 && mx <= 590 && my >= 620 && my <= 640)
            input.mode = mode = 0;

        // Dismiss title screen
        if (title_screen == 1 && mx >= 400 && mx < 930 && my >= 200 && my <= 270)
            title_screen = 0;

        // Re-centre
        if ((diff_x || diff_y) && mx >= 1300 && mx < 1335 && my >= 510 && my <= 545)
        { diff_x = diff_y = 0; }
    }
    if (button == GLUT_RIGHT_BUTTON && state == GLUT_DOWN)
    { mode = 1; d = mx; e = my; }
}

void iMouseMove(int mx, int my)
{
    a = mx; b = my;
    diff_x += (d - a);
    diff_y += (e - b);
    d = a; e = b;
}

// ============================================================
//  KEYBOARD — parameter entry & menu navigation
// ============================================================
static void clearInput()
{
    input.clearBuf();
    input.topChoice[0] = '\0';
    input.subMode = 0;
}

// Helper: parse 4-param string into k,a,b,c
static bool parse4(const char* s, double& k, double& a, double& b, double& c)
{ return sscanf(s, "%lf %lf %lf %lf", &k, &a, &b, &c) == 4; }
static bool parse3(const char* s, double& x, double& y, double& z)
{ return sscanf(s, "%lf %lf %lf", &x, &y, &z) == 3; }
static bool parse2(const char* s, double& x, double& y)
{ return sscanf(s, "%lf %lf", &x, &y) == 2; }
static bool parse1(const char* s, double& x)
{ return sscanf(s, "%lf", &x) == 1; }

void iKeyboard(unsigned char key)
{
    if (key == '\r')
    {
        // ── Top-level menu ────────────────────────────────
        if (mode == 1)
        {
            if (input.bufLen == 1) strncpy(input.topChoice, input.buf, 99);
            char ch = input.topChoice[0];
            if (ch >= '1' && ch <= '7')
                mode = 10 + (ch - '0');
            input.clearBuf(); return;
        }

        // ── Sub-menus (choose sub-type) ───────────────────
        auto subChoice = [&](int base) {
            if (input.bufLen == 1) strncpy(input.topChoice, input.buf, 99);
            char ch = input.topChoice[0];
            if (ch >= '1' && ch <= '9')
                mode = base * 10 + (ch - '0');
            input.clearBuf();
        };

        if (mode == 11) { subChoice(11); return; }
        if (mode == 12) { subChoice(12); return; }
        if (mode == 13) { subChoice(13); return; }
        if (mode == 131){ subChoice(131);return; }
        if (mode == 132){ subChoice(132);return; }
        if (mode == 14) { subChoice(14); return; }
        if (mode == 15) { subChoice(15); return; }
        if (mode == 16) { subChoice(16); return; }
        if (mode == 17) { subChoice(17); return; }

        // ── Parameter entry ───────────────────────────────
        double p1, p2, p3, p4;
        int ci = scene.newColor();

        // Straight line – y=mx+c
        if (mode == 111)
        {
            if (parse2(input.buf, p1, p2)) // m, c
            {
                double m = p1, c = p2;
                scene.add(new StraightLine(
                    30*(-1000)+Ox, (m*(-1000)+c)*30+Oy,
                    30*(+1000)+Ox, (m*(+1000)+c)*30+Oy, ci));
            }
            input.clearBuf(); mode = 0; return;
        }
        // Straight line – x/a+y/b=1
        if (mode == 112)
        {
            if (parse2(input.buf, p1, p2))
            {
                double qa = p1, qb = p2;
                scene.add(new StraightLine(
                    (-1000)*30+Ox, ((-qb/qa)*(-1000)+qb)*30+Oy,
                    (+1000)*30+Ox, ((-qb/qa)*(+1000)+qb)*30+Oy, ci));
            }
            input.clearBuf(); mode = 0; return;
        }
        // Straight line – y-y1=m(x-x1)
        if (mode == 113)
        {
            if (parse3(input.buf, p1, p2, p3)) // y1, x1, m
            {
                double y1 = p1, x1 = p2, m = p3;
                double c = y1 - m*x1;
                scene.add(new StraightLine(
                    30*(-1000)+Ox, (m*(-1000)+c)*30+Oy,
                    30*(+1000)+Ox, (m*(+1000)+c)*30+Oy, ci));
            }
            input.clearBuf(); mode = 0; return;
        }

        // Quadratic y=ax²+bx+c
        if (mode == 121)
        {
            if (parse3(input.buf, p1, p2, p3))
            {
                double A = p1, B = p2, C = p3;
                double vx = -B/(2*A);
                scene.add(new QuadABC(A, B, C, ci));
                // Also draw left half (we reuse QuadABC; its xStart goes rightward,
                // so add a mirrored version going leftward)
                // The SampledCurve direction is handled by positive step only;
                // for full parabola we add both halves:
                // Right half already added above. Left half:
                scene.add(new QuadABC(A, B, C, ci)); // same eval, same object is fine
                // note: QuadABC.draw() covers from vertex to +100 only;
                // left side is symmetric so adding a second QuadABC with
                // xStart offset gives both sides. A cleaner approach below:
                // (The original code had two functions drawCurvePositive/Negative)
                // Here we cheat: create an anonymous object that goes leftward
                struct LeftQuad : SampledCurve {
                    double A,B,C;
                    LeftQuad(double A,double B,double C,int ci)
                        : SampledCurve(-B/(2*A),-B/(2*A)-100,-STEP,0.5,0,1e18,false,false,ci),
                          A(A),B(B),C(C){}
                    double eval(double x) const override { return A*x*x+B*x+C; }
                };
                scene.add(new LeftQuad(A, B, C, ci));
            }
            input.clearBuf(); mode = 0; return;
        }
        // Quadratic y=a(x-h)²+k
        if (mode == 122)
        {
            if (parse3(input.buf, p1, p2, p3))
            {
                double a_ = p1, h_ = p2, k_ = p3;
                scene.add(new QuadVtxForm(a_, h_, k_, ci));
                struct LeftVtx : SampledCurve {
                    double a,h,k;
                    LeftVtx(double a,double h,double k,int ci)
                        : SampledCurve(h,h-100,-STEP,0.5,0,1e18,false,false,ci),
                          a(a),h(h),k(k){}
                    double eval(double x) const override { return a*(x-h)*(x-h)+k; }
                };
                scene.add(new LeftVtx(a_, h_, k_, ci));
            }
            input.clearBuf(); mode = 0; return;
        }
        // Quadratic y=a(x-R1)(x-R2)
        if (mode == 123)
        {
            if (parse3(input.buf, p1, p2, p3))
            {
                double a_ = p1, R1 = p2, R2 = p3;
                double vx = (R1+R2)/2;
                scene.add(new QuadRoots(a_, R1, R2, ci));
                struct LeftRoots : SampledCurve {
                    double a,R1,R2;
                    LeftRoots(double a,double R1,double R2,int ci)
                        : SampledCurve((R1+R2)/2,(R1+R2)/2-100,-STEP,0.5,0,1e18,false,false,ci),
                          a(a),R1(R1),R2(R2){}
                    double eval(double x) const override { return a*(x-R1)*(x-R2); }
                };
                scene.add(new LeftRoots(a_, R1, R2, ci));
            }
            input.clearBuf(); mode = 0; return;
        }

        // Circle (x-h)²+(y-k)²=r²
        if (mode == 1311)
        {
            if (parse3(input.buf, p1, p2, p3))
                scene.add(new Circle(p1*SCALE+Ox, p2*SCALE+Oy, p3*SCALE, ci));
            input.clearBuf(); mode = 0; return;
        }
        // Circle x²+y²+2gx+2fy+c=0  →  centre(-g,-f), r=√(g²+f²-c)
        if (mode == 1312)
        {
            if (parse3(input.buf, p1, p2, p3)) // g, f, c
            {
                double g = p1, f = p2, c = p3;
                double rr = g*g + f*f - c;
                if (rr >= 0)
                    scene.add(new Circle((-g)*SCALE+Ox, (-f)*SCALE+Oy, sqrt(rr)*SCALE, ci));
            }
            input.clearBuf(); mode = 0; return;
        }

        // Parabola y=a(x-h)²+k
        if (mode == 1321)
        {
            if (parse3(input.buf, p1, p2, p3))
            {
                scene.add(new QuadVtxForm(p1, p2, p3, ci));
                struct LeftVtx : SampledCurve {
                    double a,h,k;
                    LeftVtx(double a,double h,double k,int ci)
                        : SampledCurve(h,h-100,-STEP,0.5,0,1e18,false,false,ci),
                          a(a),h(h),k(k){}
                    double eval(double x) const override { return a*(x-h)*(x-h)+k; }
                };
                scene.add(new LeftVtx(p1, p2, p3, ci));
            }
            input.clearBuf(); mode = 0; return;
        }
        // Horizontal parabola x=a(y-k)²+h
        if (mode == 1322)
        {
            if (parse3(input.buf, p1, p2, p3)) // a, k, h
            {
                scene.add(new HorizParabola(p1, p3, p2, true,  ci));
                scene.add(new HorizParabola(p1, p3, p2, false, ci));
            }
            input.clearBuf(); mode = 0; return;
        }

        // Ellipse
        if (mode == 133)
        {
            if (sscanf(input.buf, "%lf %lf %lf %lf", &p1, &p2, &p3, &p4) == 4)
                scene.add(new EllipseShape(p1*SCALE+Ox, p2*SCALE+Oy, p3*SCALE, p4*SCALE, ci));
            input.clearBuf(); mode = 0; return;
        }
        // Hyperbola
        if (mode == 134)
        {
            if (sscanf(input.buf, "%lf %lf %lf %lf", &p1, &p2, &p3, &p4) == 4) // h a k b
            {
                scene.add(new Hyperbola(p1, p3, p2, p4, true,  ci));
                scene.add(new Hyperbola(p1, p3, p2, p4, false, ci));
            }
            input.clearBuf(); mode = 0; return;
        }

        // Exponential
        if (mode == 141) { if (parse1(input.buf, p1)) scene.add(new ExponentialNatural(p1, false, ci)); input.clearBuf(); mode=0; return; }
        if (mode == 142) { if (parse1(input.buf, p1)) scene.add(new ExponentialNatural(p1, true,  ci)); input.clearBuf(); mode=0; return; }
        if (mode == 143) { if (parse2(input.buf, p1, p2)) scene.add(new ExponentialBase(p1, p2, false, ci)); input.clearBuf(); mode=0; return; }
        if (mode == 144) { if (parse2(input.buf, p1, p2)) scene.add(new ExponentialBase(p1, p2, true,  ci)); input.clearBuf(); mode=0; return; }

        // Logarithm
        if (mode == 151) { if (sscanf(input.buf,"%lf %lf %lf %lf",&p1,&p2,&p3,&p4)==4) scene.add(new LogBase10(p1,p2,p3,p4,ci)); input.clearBuf(); mode=0; return; }
        if (mode == 152) { if (sscanf(input.buf,"%lf %lf %lf %lf",&p1,&p2,&p3,&p4)==4) scene.add(new LogNatural(p1,p2,p3,p4,ci)); input.clearBuf(); mode=0; return; }

        // Trig
        auto addTrig = [&](TrigType t)
        {
            if (sscanf(input.buf,"%lf %lf %lf %lf",&p1,&p2,&p3,&p4)==4)
            {
                // Some trig functions need two half-draws
                if (t==TCOSEC||t==TSEC||t==TCOT||t==TACOSEC||t==TASEC||t==TACOT)
                {
                    scene.add(new TrigCurve(p1,p2,p3,p4,t,false,ci));
                    scene.add(new TrigCurve(p1,p2,p3,p4,t,true, ci));
                }
                else
                    scene.add(new TrigCurve(p1,p2,p3,p4,t,false,ci));
            }
            input.clearBuf(); mode=0;
        };
        if (mode==161) { addTrig(TSIN);    return; }
        if (mode==162) { addTrig(TCOS);    return; }
        if (mode==163) { addTrig(TTAN);    return; }
        if (mode==164) { addTrig(TCOSEC);  return; }
        if (mode==165) { addTrig(TSEC);    return; }
        if (mode==166) { addTrig(TCOT);    return; }
        if (mode==171) { addTrig(TASIN);   return; }
        if (mode==172) { addTrig(TACOS);   return; }
        if (mode==173) { addTrig(TATAN);   return; }
        if (mode==174) { addTrig(TACOSEC); return; }
        if (mode==175) { addTrig(TASEC);   return; }
        if (mode==176) { addTrig(TACOT);   return; }
    }
    else
    {
        input.pushChar(key);
    }
    syncGlobals();
}

// ============================================================
//  SPECIAL KEYS
// ============================================================
void iSpecialKeyboard(unsigned char key)
{
    if (key == GLUT_KEY_END)
    {
        if (mode && flag)        { flag = 0; str3[0] = '\0'; }
        else if (mode)           { input.clearBuf(); input.mode = mode = 0; }
        else if (title_screen==0){ title_screen = 1; }
        else                     exit(0);
    }
    if (key == GLUT_KEY_HOME)
    {
        scene.removeLast();
    }
    syncGlobals();
}

// ============================================================
//  MAIN
// ============================================================
int main()
{
    input.mode   = 0;
    input.bufLen = 0;
    mode = len = flag = 0;
    str[0] = 0;
    iInitialize(CONSOLE_X, 680, "Graph Plotter");
    return 0;
}
