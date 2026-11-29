// =============================================================================
//  Graph Plotter  -  iGraphics entry point
//
//  This is the ONLY file that includes iGraphics.h (it defines functions and
//  globals, so including it from two .cpp files would break the link). It does
//  three things:
//    * implements plotter::Canvas on top of iGraphics / OpenGL,
//    * forwards the iGraphics callbacks to plotter::App,
//    * starts the program.
//
//  Controls
//    Left button drag ........ pan the graph
//    Right button ............ open the "what do you want to plot" menu
//    Arrow buttons (on screen) open / close the menu; the moon icon toggles dark
//                              mode; the crosshair icon re-centres the view
//    Menus ................... type the number of an entry, press Enter
//    Input screens ........... type the values (or the formula) and press Enter;
//                              Backspace edits the line
//    Ctrl+Z / Ctrl+Y ......... undo / redo the last curve
//    Home .................... snap the view back to the centre
//    End ..................... close menu -> title screen -> exit
//
//  Source files
//    geometry.h  canvas.h     shared types, the drawing interface
//    expression.*             formula parser            ("2*sin(x)+1")
//    curves.*                 curve model, all the maths, formula sampler
//    app.*                    application state, undo/redo, mouse and keyboard
//    screens.*                menu and input screens as a table, what Enter does
//    render.*                 draws the scene through a Canvas
//  Needs C++11.
// =============================================================================

#include "iGraphics.h"

#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "app.h"
#include "canvas.h"
#include "render.h"

namespace {

// ---- images: loaded once, kept as RGBA, drawn with glDrawPixels -----------------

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

const char* imageFile(plotter::Image which) {
    switch (which) {
        case plotter::Image::Background:  return "background.bmp";
        case plotter::Image::Title:       return "title.bmp";
        case plotter::Image::Design:      return "design.bmp";
        case plotter::Image::TitleName:   return "title_name.bmp";
        case plotter::Image::TitleId:     return "title_ID.bmp";
        case plotter::Image::StartButton: return "startpkmn.bmp";
        case plotter::Image::DarkToggle:  return "darkmode2.bmp";
        case plotter::Image::MenuArrow:   return "rightarrow.bmp";
        case plotter::Image::BackArrow:   return "leftarrow.bmp";
        case plotter::Image::Recenter:    return "center.bmp";
    }
    return "";
}

// ---- plotter::Canvas on top of iGraphics / OpenGL -----------------------------------

class GlutCanvas : public plotter::Canvas {
public:
    GlutCanvas() {
        const int count = static_cast<int>(plotter::Image::Recenter) + 1;
        for (int i = 0; i < count; ++i)
            sprites_.push_back(Sprite(imageFile(static_cast<plotter::Image>(i))));
    }

    void setColor(const plotter::Rgb& c) override { iSetColor(c.r, c.g, c.b); }

    void fillRect(double left, double bottom, double width, double height) override {
        iFilledRectangle(left, bottom, width, height);
    }

    // One glBegin/glEnd for the whole batch instead of one per segment.
    void lines(const std::vector<plotter::Vec2>& endpoints) override {
        glBegin(GL_LINES);
        for (const plotter::Vec2& p : endpoints) glVertex2d(p.x, p.y);
        glEnd();
    }

    void text(double x, double y, const char* str, plotter::Font font) override {
        // iText takes a non-const char* but never modifies the string
        iText(x, y, const_cast<char*>(str),
              font == plotter::Font::Label ? GLUT_BITMAP_HELVETICA_18 : GLUT_BITMAP_8_BY_13);
    }

    void image(plotter::Image which, int x, int y) override {
        sprites_[static_cast<std::size_t>(which)].draw(x, y);
    }

private:
    std::vector<Sprite> sprites_;
};

plotter::App g_app;
plotter::Renderer g_renderer;
GlutCanvas g_canvas;

}  // namespace

// =============================================================================
// iGraphics callbacks
// =============================================================================

void iDraw() {
    iClear();
    g_renderer.draw(g_app, g_canvas);
}

// Called while a mouse button is held down and the mouse moves.
void iMouseMove(int mx, int my) { g_app.onMouseDrag(mx, my); }

void iMouse(int button, int state, int mx, int my) {
    if (state != GLUT_DOWN) return;
    g_app.onMouseDown(button == GLUT_LEFT_BUTTON    ? plotter::MouseButton::Left
                      : button == GLUT_RIGHT_BUTTON ? plotter::MouseButton::Right
                                                    : plotter::MouseButton::Other,
                      mx, my);
}

void iKeyboard(unsigned char key) { g_app.onKey(key); }

void iSpecialKeyboard(unsigned char key) {
    const plotter::SpecialKey special = key == GLUT_KEY_HOME ? plotter::SpecialKey::Home
                                        : key == GLUT_KEY_END ? plotter::SpecialKey::End
                                                              : plotter::SpecialKey::Other;
    if (g_app.onSpecialKey(special)) std::exit(0);
}

int main() {
    iInitialize(plotter::kWindowW, plotter::kWindowH, "Graph Plotter");
    return 0;
}
