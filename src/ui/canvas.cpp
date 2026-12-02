#include "ui/canvas.hpp"

#include <algorithm>
#include <cmath>

namespace aeternum::ui {

// ---------------------------------------------------------------- RendererCanvas

void RendererCanvas::rect(const Rect& r, Rgba color, float radius) {
    const Rect p = render::to_framebuffer(r, scale_);
    if (radius > 0) r_.overlay_rounded_rect(p.x, p.y, p.w, p.h, radius * scale_, color);
    else r_.overlay_rect(p.x, p.y, p.w, p.h, color);
}

void RendererCanvas::frame(const Rect& r, float width, Rgba color, float radius) {
    const Rect p = render::to_framebuffer(r, scale_);
    // A hairline stays one whole pixel at every scale.
    const float w = std::max(1.0f, std::round(width * scale_));
    r_.overlay_rounded_frame(p.x, p.y, p.w, p.h, radius * scale_, w, color);
}

void RendererCanvas::line(float x0, float y0, float x1, float y1, float width, Rgba color) {
    r_.overlay_line(x0 * scale_, y0 * scale_, x1 * scale_, y1 * scale_, std::max(1.0f, width * scale_), color);
}

void RendererCanvas::triangle(float x0, float y0, float x1, float y1, float x2, float y2, Rgba color) {
    r_.overlay_triangle(x0 * scale_, y0 * scale_, x1 * scale_, y1 * scale_, x2 * scale_, y2 * scale_, color);
}

void RendererCanvas::text(Face face, float size, const std::string& s, float x, float baseline, Rgba color, bool tabular) {
    const float px = std::max(6.0f, std::round(size * scale_));
    const render::FontAtlas& atlas = fonts_.atlas(face, px);
    // Pen and baseline on whole pixels: the glyphs were baked for that.
    r_.overlay_font_text(atlas, s, std::round(x * scale_), std::round(baseline * scale_), px, 0.0f, color, Rgba{0, 0, 0, 0}, tabular);
}

void RendererCanvas::image(gl::GLuint texture, const Rect& r, const UvRect& uv, float alpha, Rgba tint) {
    const Rect p = render::to_framebuffer(r, scale_);
    r_.overlay_image_part(texture, p.x, p.y, p.w, p.h, uv.u0, uv.v0, uv.u1, uv.v1, alpha, tint);
}

void RendererCanvas::push_clip(const Rect& r) { r_.push_overlay_clip(render::to_framebuffer(r, scale_)); }
void RendererCanvas::pop_clip() { r_.pop_overlay_clip(); }
void RendererCanvas::flush() { r_.flush_overlay(); }

// ---------------------------------------------------------------- RecordingCanvas

void RecordingCanvas::add(Command c) {
    if (!clips_.empty()) {
        c.clip = clips_.back();
        c.clipped = true;
    }
    commands.push_back(std::move(c));
}

void RecordingCanvas::rect(const Rect& r, Rgba color, float radius) {
    Command c{Command::Kind::Rect};
    c.rect = r, c.color = color, c.radius = radius;
    add(std::move(c));
}

void RecordingCanvas::frame(const Rect& r, float width, Rgba color, float radius) {
    Command c{Command::Kind::Frame};
    c.rect = r, c.color = color, c.radius = radius, c.width = width;
    add(std::move(c));
}

void RecordingCanvas::line(float x0, float y0, float x1, float y1, float width, Rgba color) {
    Command c{Command::Kind::Line};
    c.rect = Rect{std::min(x0, x1), std::min(y0, y1), std::fabs(x1 - x0), std::fabs(y1 - y0)};
    c.color = color, c.width = width;
    add(std::move(c));
}

void RecordingCanvas::triangle(float x0, float y0, float x1, float y1, float x2, float y2, Rgba color) {
    Command c{Command::Kind::Triangle};
    const float l = std::min({x0, x1, x2}), t = std::min({y0, y1, y2});
    c.rect = Rect{l, t, std::max({x0, x1, x2}) - l, std::max({y0, y1, y2}) - t};
    c.color = color;
    add(std::move(c));
}

void RecordingCanvas::text(Face face, float size, const std::string& s, float x, float baseline, Rgba color, bool tabular) {
    Command c{Command::Kind::Text};
    c.rect = Rect{x, baseline, 0, 0};
    c.color = color, c.size = size, c.face = face, c.text = s, c.tabular = tabular;
    add(std::move(c));
}

void RecordingCanvas::image(gl::GLuint, const Rect& r, const UvRect& uv, float alpha, Rgba tint) {
    Command c{Command::Kind::Image};
    c.rect = r, c.color = tint, c.width = alpha, c.uv = uv;
    add(std::move(c));
}

void RecordingCanvas::push_clip(const Rect& r) {
    Command c{Command::Kind::PushClip};
    c.rect = r;
    add(std::move(c));
    clips_.push_back(r);
    max_clip_depth = std::max(max_clip_depth, clip_depth());
}

void RecordingCanvas::pop_clip() {
    if (!clips_.empty()) clips_.pop_back();
    add(Command{Command::Kind::PopClip});
}

void RecordingCanvas::flush() { add(Command{Command::Kind::Flush}); }

}  // namespace aeternum::ui
