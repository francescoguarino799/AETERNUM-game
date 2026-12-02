#include "render/gpu_timer.hpp"

#include "render/gl.hpp"

namespace aeternum::render {

namespace {

class OpenGlQueries final : public GpuQueries {
public:
    OpenGlQueries() {
        if (!gl::has_timer_queries()) return;
        gl::GLint bits = 0;
        gl::GetQueryiv(gl::kTimestamp, gl::kQueryCounterBits, &bits);
        supported_ = bits > 0;
    }
    [[nodiscard]] bool supported() const override { return supported_; }
    void create(int count, unsigned* ids) override { gl::GenQueries(count, ids); }
    void destroy(int count, const unsigned* ids) override { gl::DeleteQueries(count, ids); }
    void begin_elapsed(unsigned id) override { gl::BeginQuery(gl::kTimeElapsed, id); }
    void end_elapsed() override { gl::EndQuery(gl::kTimeElapsed); }
    void timestamp(unsigned id) override { gl::QueryCounter(id, gl::kTimestamp); }
    [[nodiscard]] bool available(unsigned id) override {
        gl::GLint ready = 0;
        gl::GetQueryObjectiv(id, gl::kQueryResultAvailable, &ready);
        return ready != 0;
    }
    [[nodiscard]] std::uint64_t result(unsigned id) override {
        gl::GLuint64 ns = 0;
        gl::GetQueryObjectui64v(id, gl::kQueryResult, &ns);  // available already: does not wait
        return ns;
    }

private:
    bool supported_ = false;
};

}  // namespace

std::unique_ptr<GpuQueries> opengl_queries() { return std::make_unique<OpenGlQueries>(); }

GpuTimer::GpuTimer(std::unique_ptr<GpuQueries> queries) : q_(std::move(queries)) { supported_ = q_ != nullptr && q_->supported(); }

GpuTimer::~GpuTimer() {
    if (!created_) return;
    for (Slot& s : slots_) {
        q_->destroy(1, &s.elapsed);
        q_->destroy(kMarks, s.stamps.data());
    }
}

void GpuTimer::set_enabled(bool on) {
    if (in_frame_) end_frame();
    enabled_ = on;
    if (!on)
        for (Slot& s : slots_) s.pending = false;
}

void GpuTimer::collect() {
    for (Slot& s : slots_) {
        if (!s.pending) continue;
        // The elapsed query ends after the last timestamp: when both are back, all the frame's are.
        if (!q_->available(s.elapsed) || !q_->available(s.stamps[kMarks - 1])) continue;
        Sample out;
        out.frame_ms = static_cast<double>(q_->result(s.elapsed)) / 1e6;
        std::uint64_t previous = q_->result(s.stamps[FrameStart]);
        for (int m = 1; m < kMarks; ++m) {
            const auto i = static_cast<std::size_t>(m);
            if (!s.issued[i]) continue;  // a part not drawn this frame: 0, and the next part counts from the last mark
            const std::uint64_t now = q_->result(s.stamps[i]);
            out.part_ms[i - 1] = now >= previous ? static_cast<double>(now - previous) / 1e6 : 0.0;
            previous = now;
        }
        s.pending = false;
        samples_.push_back(out);
        last_ = out;
        ++measured_;
    }
}

void GpuTimer::begin_frame() {
    if (!enabled()) return;
    if (!created_) {
        for (Slot& s : slots_) {
            q_->create(1, &s.elapsed);
            q_->create(kMarks, s.stamps.data());
        }
        created_ = true;
    }
    if (in_frame_) end_frame();
    collect();
    current_ = (current_ + 1) % kSlots;
    Slot& s = slots_[static_cast<std::size_t>(current_)];
    if (s.pending) {  // its results never came back in time: the slot is reused, that frame is not measured
        s.pending = false;
        ++dropped_;
    }
    s.issued.fill(false);
    q_->begin_elapsed(s.elapsed);
    q_->timestamp(s.stamps[FrameStart]);
    s.issued[FrameStart] = true;
    in_frame_ = true;
}

void GpuTimer::mark(Mark m) {
    if (!in_frame_ || m <= FrameStart || m >= kMarks) return;
    Slot& s = slots_[static_cast<std::size_t>(current_)];
    q_->timestamp(s.stamps[static_cast<std::size_t>(m)]);
    s.issued[static_cast<std::size_t>(m)] = true;
}

void GpuTimer::end_frame() {
    if (!in_frame_) return;
    Slot& s = slots_[static_cast<std::size_t>(current_)];
    if (!s.issued[kMarks - 1]) {
        q_->timestamp(s.stamps[kMarks - 1]);
        s.issued[kMarks - 1] = true;
    }
    q_->end_elapsed();
    s.pending = true;
    in_frame_ = false;
}

std::vector<GpuTimer::Sample> GpuTimer::take() {
    if (enabled()) collect();
    std::vector<Sample> out;
    out.swap(samples_);
    return out;
}

}  // namespace aeternum::render
