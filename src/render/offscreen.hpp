#pragma once
// Offscreen framebuffer (multisampled, resolved on read) for screenshots and
// automated rendering checks: works even when the window is hidden.

#include <cstdint>
#include <string>
#include <vector>

#include "render/gl.hpp"

namespace aeternum::render {

class OffscreenTarget {
public:
    OffscreenTarget() = default;
    OffscreenTarget(const OffscreenTarget&) = delete;
    OffscreenTarget& operator=(const OffscreenTarget&) = delete;
    ~OffscreenTarget();

    // Returns "" on success.
    [[nodiscard]] std::string create(int width, int height, int samples);
    void bind() const;
    static void unbind();
    // Resolves the multisampled image and returns RGBA8 rows, top row first.
    [[nodiscard]] std::vector<std::uint8_t> read_rgba() const;

    [[nodiscard]] int width() const { return width_; }
    [[nodiscard]] int height() const { return height_; }

private:
    gl::GLuint msaa_fbo_ = 0, msaa_color_ = 0, resolve_fbo_ = 0, resolve_color_ = 0;
    gl::GLuint msaa_depth_ = 0;  // depth of the drawing target (the 3D miniatures need it)
    int width_ = 0, height_ = 0;
};

}  // namespace aeternum::render
