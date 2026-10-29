#include "render/offscreen.hpp"

#include <algorithm>
#include <cstring>

namespace aeternum::render {

OffscreenTarget::~OffscreenTarget() {
    if (gl::DeleteFramebuffers == nullptr) return;
    const gl::GLuint fbos[2] = {msaa_fbo_, resolve_fbo_};
    const gl::GLuint rbos[2] = {msaa_color_, resolve_color_};
    gl::DeleteFramebuffers(2, fbos);
    gl::DeleteRenderbuffers(2, rbos);
    gl::DeleteRenderbuffers(1, &msaa_depth_);
}

std::string OffscreenTarget::create(int width, int height, int samples) {
    width_ = width;
    height_ = height;
    auto make = [&](gl::GLuint& fbo, gl::GLuint& color, int sample_count) -> bool {
        gl::GenFramebuffers(1, &fbo);
        gl::BindFramebuffer(gl::kFramebuffer, fbo);
        gl::GenRenderbuffers(1, &color);
        gl::BindRenderbuffer(gl::kRenderbuffer, color);
        if (sample_count > 1) {
            gl::RenderbufferStorageMultisample(gl::kRenderbuffer, sample_count, gl::kRgba8, width, height);
        } else {
            gl::RenderbufferStorage(gl::kRenderbuffer, gl::kRgba8, width, height);
        }
        gl::FramebufferRenderbuffer(gl::kFramebuffer, gl::kColorAttachment0, gl::kRenderbuffer, color);
        if (&fbo == &msaa_fbo_) {  // the target drawn into has a depth buffer, as the window
            gl::GenRenderbuffers(1, &msaa_depth_);
            gl::BindRenderbuffer(gl::kRenderbuffer, msaa_depth_);
            if (sample_count > 1) gl::RenderbufferStorageMultisample(gl::kRenderbuffer, sample_count, gl::kDepthComponent24, width, height);
            else gl::RenderbufferStorage(gl::kRenderbuffer, gl::kDepthComponent24, width, height);
            gl::FramebufferRenderbuffer(gl::kFramebuffer, gl::kDepthAttachment, gl::kRenderbuffer, msaa_depth_);
        }
        return gl::CheckFramebufferStatus(gl::kFramebuffer) == gl::kFramebufferComplete;
    };
    if (!make(msaa_fbo_, msaa_color_, samples) || !make(resolve_fbo_, resolve_color_, 1)) {
        unbind();
        return "offscreen framebuffer is incomplete";
    }
    unbind();
    return {};
}

void OffscreenTarget::bind() const { gl::BindFramebuffer(gl::kFramebuffer, msaa_fbo_); }

void OffscreenTarget::unbind() { gl::BindFramebuffer(gl::kFramebuffer, 0); }

std::vector<std::uint8_t> OffscreenTarget::read_rgba() const {
    gl::BindFramebuffer(gl::kReadFramebuffer, msaa_fbo_);
    gl::BindFramebuffer(gl::kDrawFramebuffer, resolve_fbo_);
    gl::BlitFramebuffer(0, 0, width_, height_, 0, 0, width_, height_, gl::kColorBufferBit, gl::kNearest);
    gl::BindFramebuffer(gl::kReadFramebuffer, resolve_fbo_);
    const auto row = static_cast<std::size_t>(width_) * 4;
    std::vector<std::uint8_t> pixels(row * static_cast<std::size_t>(height_));
    gl::PixelStorei(gl::kPackAlignment, 1);
    gl::ReadPixels(0, 0, width_, height_, gl::kRgba, gl::kUnsignedByte, pixels.data());
    unbind();
    // OpenGL returns the bottom row first.
    std::vector<std::uint8_t> flipped(pixels.size());
    for (int y = 0; y < height_; ++y) {
        std::memcpy(flipped.data() + static_cast<std::size_t>(y) * row,
                    pixels.data() + static_cast<std::size_t>(height_ - 1 - y) * row, row);
    }
    return flipped;
}

}  // namespace aeternum::render
