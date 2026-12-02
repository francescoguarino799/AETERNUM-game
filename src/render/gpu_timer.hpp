#pragma once
// GPU timing of the frame (phase 2.8, docs/interface.md "Misure"): asynchronous OpenGL queries in a ring of frames.
// Each frame has one GL_TIME_ELAPSED query (the whole frame) and GL_TIMESTAMP marks between its parts; the results are
// read only when GL_QUERY_RESULT_AVAILABLE says so, a few frames later, so the CPU never waits for the GPU (no
// glFinish, no blocking read). A frame whose results are not back when its slot comes round again is dropped and
// counted. Without timer queries (or switched off) nothing is issued and only the CPU is measured.
//
// The OpenGL calls go through GpuQueries, so the ring is tested without a GPU (tests/test_gpu_timer.cpp).

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace aeternum::render {

class GpuQueries {
public:
    virtual ~GpuQueries() = default;
    [[nodiscard]] virtual bool supported() const = 0;
    virtual void create(int count, unsigned* ids) = 0;
    virtual void destroy(int count, const unsigned* ids) = 0;
    virtual void begin_elapsed(unsigned id) = 0;
    virtual void end_elapsed() = 0;
    virtual void timestamp(unsigned id) = 0;
    [[nodiscard]] virtual bool available(unsigned id) = 0;
    [[nodiscard]] virtual std::uint64_t result(unsigned id) = 0;  // nanoseconds
};

// The real queries (the timer entry points of render/gl.hpp); unsupported when any is missing or the timestamp
// counter has no bits.
std::unique_ptr<GpuQueries> opengl_queries();

class GpuTimer {
public:
    static constexpr int kSlots = 4;  // frames in flight
    // The marks of a frame, in order: its start, then the end of each part.
    enum Mark : int { FrameStart, Offscreen, Map, MapOverlay, Interface, kMarks };
    static constexpr int kParts = kMarks - 1;
    struct Sample {
        double frame_ms = 0;                 // GL_TIME_ELAPSED of the whole frame
        std::array<double, kParts> part_ms{};  // between consecutive timestamps: offscreen maps, map, labels and armies, interface
    };

    explicit GpuTimer(std::unique_ptr<GpuQueries> queries);
    ~GpuTimer();
    GpuTimer(const GpuTimer&) = delete;
    GpuTimer& operator=(const GpuTimer&) = delete;

    [[nodiscard]] bool supported() const { return supported_; }
    [[nodiscard]] bool enabled() const { return enabled_ && supported_; }
    // Off: no query is issued; the frames in flight are forgotten.
    void set_enabled(bool on);

    // Collects the frames whose results are back (never waits), then starts this frame's slot.
    void begin_frame();
    void mark(Mark m);  // the end of a part (FrameStart is set by begin_frame)
    void end_frame();

    // The frames measured since the last call, oldest first.
    [[nodiscard]] std::vector<Sample> take();
    [[nodiscard]] const Sample& last() const { return last_; }
    [[nodiscard]] int dropped() const { return dropped_; }  // results not back in time: the slot was reused
    [[nodiscard]] int measured() const { return measured_; }
    void reset_counts() { dropped_ = measured_ = 0; }

private:
    struct Slot {
        unsigned elapsed = 0;
        std::array<unsigned, kMarks> stamps{};
        std::array<bool, kMarks> issued{};
        bool pending = false;
    };
    void collect();
    std::unique_ptr<GpuQueries> q_;
    bool supported_ = false, enabled_ = true, in_frame_ = false, created_ = false;
    std::array<Slot, kSlots> slots_{};
    int current_ = -1;
    int dropped_ = 0, measured_ = 0;
    std::vector<Sample> samples_;
    Sample last_{};
};

}  // namespace aeternum::render
