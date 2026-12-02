#pragma once
// Where the interface draws (phase 2.2b). ui::Context records what the components draw, layer by layer, and replays
// it into a Canvas at the end of the frame. Coordinates given to a canvas are logical units.
// - RendererCanvas draws with render::MapRenderer's overlay: it multiplies by the effective scale (display density
//   times the user's interface scale) and bakes text at the pixel size it is drawn at.
// - RecordingCanvas keeps the commands, for the tests: what was drawn, where, in which clip.

#include <string>
#include <vector>

#include "render/map_renderer.hpp"
#include "ui/fonts.hpp"
#include "ui/geometry.hpp"

namespace aeternum::ui {

using render::Rgba;

// The part u0..u1, v0..v1 of a texture.
struct UvRect {
    float u0 = 0, v0 = 0, u1 = 1, v1 = 1;
};

class Canvas {
public:
    virtual ~Canvas() = default;
    virtual void rect(const Rect& r, Rgba color, float radius) = 0;
    virtual void frame(const Rect& r, float width, Rgba color, float radius) = 0;  // an outline inside r
    virtual void line(float x0, float y0, float x1, float y1, float width, Rgba color) = 0;
    virtual void triangle(float x0, float y0, float x1, float y1, float x2, float y2, Rgba color) = 0;
    // tabular: digits of equal width, so that figures line up in columns.
    virtual void text(Face face, float size, const std::string& text, float x, float baseline, Rgba color, bool tabular) = 0;
    virtual void image(gl::GLuint texture, const Rect& r, const UvRect& uv, float alpha, Rgba tint) = 0;
    // `r` is already intersected with the clips below it.
    virtual void push_clip(const Rect& r) = 0;
    virtual void pop_clip() = 0;
    // The end of a layer: what follows covers it.
    virtual void flush() = 0;
};

class RendererCanvas final : public Canvas {
public:
    RendererCanvas(render::MapRenderer& renderer, Fonts& fonts, float scale) : r_(renderer), fonts_(fonts), scale_(scale) {}
    void rect(const Rect& r, Rgba color, float radius) override;
    void frame(const Rect& r, float width, Rgba color, float radius) override;
    void line(float x0, float y0, float x1, float y1, float width, Rgba color) override;
    void triangle(float x0, float y0, float x1, float y1, float x2, float y2, Rgba color) override;
    void text(Face face, float size, const std::string& text, float x, float baseline, Rgba color, bool tabular) override;
    void image(gl::GLuint texture, const Rect& r, const UvRect& uv, float alpha, Rgba tint) override;
    void push_clip(const Rect& r) override;
    void pop_clip() override;
    void flush() override;

private:
    render::MapRenderer& r_;
    Fonts& fonts_;
    float scale_;
};

class RecordingCanvas final : public Canvas {
public:
    struct Command {
        enum class Kind { Rect, Frame, Line, Triangle, Text, Image, PushClip, PopClip, Flush } kind;
        explicit Command(Kind k) : kind(k) {}
        Rect rect{};      // the shape's box (a line's or triangle's bounds), or the clip
        Rgba color{};
        float radius = 0, width = 0, size = 0;
        Face face = Face::Ui;
        std::string text;
        bool tabular = false;
        UvRect uv{};
        Rect clip{};      // the clip in force when it was drawn
        bool clipped = false;
    };
    void rect(const Rect& r, Rgba color, float radius) override;
    void frame(const Rect& r, float width, Rgba color, float radius) override;
    void line(float x0, float y0, float x1, float y1, float width, Rgba color) override;
    void triangle(float x0, float y0, float x1, float y1, float x2, float y2, Rgba color) override;
    void text(Face face, float size, const std::string& text, float x, float baseline, Rgba color, bool tabular) override;
    void image(gl::GLuint texture, const Rect& r, const UvRect& uv, float alpha, Rgba tint) override;
    void push_clip(const Rect& r) override;
    void pop_clip() override;
    void flush() override;

    std::vector<Command> commands;
    int max_clip_depth = 0;
    [[nodiscard]] int clip_depth() const { return static_cast<int>(clips_.size()); }

private:
    void add(Command c);
    std::vector<Rect> clips_;
};

}  // namespace aeternum::ui
