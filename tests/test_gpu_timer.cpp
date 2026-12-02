// Phase 2.8: the ring of GPU timer queries (render/gpu_timer.hpp) against fake queries: results read only when they
// are back, never waiting; frames not back in time dropped and counted; nothing issued when off or unsupported;
// every query object released.

#include <gtest/gtest.h>

#include <map>
#include <memory>
#include <set>

#include "render/gpu_timer.hpp"

using aeternum::render::GpuQueries;
using aeternum::render::GpuTimer;

namespace {

// A GPU whose results come back `latency` frames after they were issued; each timestamp is 1 ms after the previous one.
struct FakeGpu {
    bool supported = true;
    int latency = 1;
    int frame = 0;
    std::uint64_t clock = 0;
    unsigned next_id = 1;
    std::set<unsigned> live;
    std::map<unsigned, std::pair<std::uint64_t, int>> results;  // id -> value, frame it was issued
    unsigned elapsed_open = 0;
    std::uint64_t elapsed_from = 0;
    int issued = 0, waits = 0;
};

class FakeQueries final : public GpuQueries {
public:
    explicit FakeQueries(FakeGpu& g) : g_(g) {}
    [[nodiscard]] bool supported() const override { return g_.supported; }
    void create(int count, unsigned* ids) override {
        for (int i = 0; i < count; ++i) g_.live.insert(ids[i] = g_.next_id++);
    }
    void destroy(int count, const unsigned* ids) override {
        for (int i = 0; i < count; ++i) g_.live.erase(ids[i]);
    }
    void begin_elapsed(unsigned id) override {
        g_.elapsed_open = id;
        g_.elapsed_from = g_.clock;
        ++g_.issued;
    }
    void end_elapsed() override { g_.results[g_.elapsed_open] = {g_.clock - g_.elapsed_from, g_.frame}; }
    void timestamp(unsigned id) override {
        g_.clock += 1000000;  // 1 ms
        g_.results[id] = {g_.clock, g_.frame};
        ++g_.issued;
    }
    [[nodiscard]] bool available(unsigned id) override {
        const auto it = g_.results.find(id);
        return it != g_.results.end() && g_.frame - it->second.second >= g_.latency;
    }
    [[nodiscard]] std::uint64_t result(unsigned id) override {
        if (!available(id)) ++g_.waits;  // reading a result not back would wait for the GPU
        return g_.results.at(id).first;
    }

private:
    FakeGpu& g_;
};

void run_frame(GpuTimer& t, FakeGpu& g) {
    t.begin_frame();
    t.mark(GpuTimer::Offscreen);
    t.mark(GpuTimer::Map);
    t.mark(GpuTimer::MapOverlay);
    t.mark(GpuTimer::Interface);
    t.end_frame();
    ++g.frame;
}

}  // namespace

TEST(GpuTimer, ResultsAreReadWhenBackAndNeverWaitedFor) {
    FakeGpu g;
    g.latency = 2;
    {
        GpuTimer t(std::make_unique<FakeQueries>(g));
        ASSERT_TRUE(t.supported());
        ASSERT_TRUE(t.enabled());
        for (int i = 0; i < 10; ++i) run_frame(t, g);
        const auto samples = t.take();
        EXPECT_EQ(g.waits, 0) << "no blocking read";
        EXPECT_GE(samples.size(), 7u) << "frames in flight are still measured with a latency of two frames";
        EXPECT_EQ(t.dropped(), 0) << "four slots are enough for two frames of latency";
        for (const auto& s : samples) {
            for (const double p : s.part_ms) EXPECT_NEAR(p, 1.0, 1e-9) << "one millisecond between the marks";
            EXPECT_NEAR(s.frame_ms, 5.0, 1e-9) << "the elapsed query around the five marks";
        }
    }
    EXPECT_TRUE(g.live.empty()) << "every query object is released";
}

TEST(GpuTimer, AFrameNotBackInTimeIsDroppedNotWaitedFor) {
    FakeGpu g;
    g.latency = 6;  // longer than the ring
    GpuTimer t(std::make_unique<FakeQueries>(g));
    for (int i = 0; i < 12; ++i) run_frame(t, g);
    (void)t.take();
    EXPECT_EQ(g.waits, 0);
    EXPECT_GT(t.dropped(), 0) << "the slot came round again before the result";
}

TEST(GpuTimer, OffOrUnsupportedIssuesNothing) {
    FakeGpu off;
    {
        GpuTimer t(std::make_unique<FakeQueries>(off));
        t.set_enabled(false);
        for (int i = 0; i < 5; ++i) run_frame(t, off);
        EXPECT_TRUE(t.take().empty());
        EXPECT_EQ(off.issued, 0);
    }
    FakeGpu none;
    none.supported = false;
    GpuTimer u(std::make_unique<FakeQueries>(none));
    EXPECT_FALSE(u.enabled());
    for (int i = 0; i < 5; ++i) run_frame(u, none);
    EXPECT_TRUE(u.take().empty());
    EXPECT_EQ(none.issued, 0) << "CPU times only";
    EXPECT_TRUE(none.live.empty());
    GpuTimer missing(nullptr);  // no queries at all
    EXPECT_FALSE(missing.supported());
    missing.begin_frame();
    missing.end_frame();
}

TEST(GpuTimer, SwitchingOffForgetsTheFramesInFlightAndOnStartsAgain) {
    FakeGpu g;
    g.latency = 1;
    GpuTimer t(std::make_unique<FakeQueries>(g));
    run_frame(t, g);
    t.set_enabled(false);
    run_frame(t, g);
    EXPECT_TRUE(t.take().empty()) << "the frame in flight is forgotten";
    t.set_enabled(true);
    for (int i = 0; i < 4; ++i) run_frame(t, g);
    EXPECT_FALSE(t.take().empty());
    EXPECT_EQ(g.waits, 0);
}

TEST(GpuTimer, APartNotDrawnCountsZero) {
    FakeGpu g;
    g.latency = 1;
    GpuTimer t(std::make_unique<FakeQueries>(g));
    for (int i = 0; i < 3; ++i) {
        t.begin_frame();
        t.mark(GpuTimer::Map);  // no offscreen mark, no labels mark
        t.end_frame();
        ++g.frame;
    }
    const auto samples = t.take();
    ASSERT_FALSE(samples.empty());
    EXPECT_EQ(samples.front().part_ms[0], 0.0);
    EXPECT_NEAR(samples.front().part_ms[1], 1.0, 1e-9);
    EXPECT_EQ(samples.front().part_ms[2], 0.0);
    EXPECT_NEAR(samples.front().part_ms[3], 1.0, 1e-9) << "the end mark set by end_frame";
}
