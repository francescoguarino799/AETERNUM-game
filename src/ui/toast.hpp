#pragma once
// Toasts (phase 2.5): short notices that come and go by themselves. Reusable by any screen: the queue is plain data
// (tests/test_ui_components.cpp), drawing goes through the Context.
// - severity: info, success, warning, error; each has its own icon and its own word, so it reads without colour;
// - a queue: at most kVisible on screen (fewer on a short window, set_limit); the others wait, the more severe
//   first, then the older;
// - no repeats: the same text with the same severity, shown or waiting, is counted ("×3") and its time starts over;
// - priority: a toast more severe than the mildest one shown takes its place, which goes back to waiting;
// - they close by themselves (4 s info and success, 7 s warnings, 9 s errors; not while the mouse is on them) or with
//   their button; a click on the body runs its action, if it has one;
// - they slide in only with the interface's animations on.

#include <cstdint>
#include <string>
#include <vector>

#include "ui/context.hpp"

namespace aeternum::ui {

enum class ToastSeverity { Info, Success, Warning, Error };

struct ToastSpec {
    std::string text;
    ToastSeverity severity = ToastSeverity::Info;
    std::string action;        // what a click on the body does (the caller's id); "" for none
    std::string action_label;  // said in the tooltip ("Apri i messaggi")
    double duration = 0;       // seconds; 0: by severity
};

struct Toast {
    std::uint64_t id = 0;
    ToastSpec spec;
    double since = 0;    // when it was pushed (or repeated)
    double expires = 0;  // only while shown
    int count = 1;
    float shown = 0;  // 0 → 1 as it slides in
};

class ToastQueue {
public:
    static constexpr std::size_t kVisible = 3;
    static constexpr std::size_t kWaiting = 16;  // beyond: the mildest and oldest waiting one is dropped

    std::uint64_t push(ToastSpec spec, double now);
    // Time passes: the expired leave, the waiting come in. `animations`: slide in, or appear at once.
    void update(double now, bool animations);
    void dismiss(std::uint64_t id);
    // The mouse is on it: it does not close before `seconds` from now.
    void hold(std::uint64_t id, double now, double seconds = 1.5);
    void clear();
    // How many may be on screen (1..kVisible): a short window shows fewer; the others wait.
    void set_limit(std::size_t n);
    [[nodiscard]] std::size_t limit() const { return limit_; }

    [[nodiscard]] const std::vector<Toast>& visible() const { return visible_; }
    [[nodiscard]] const std::vector<Toast>& waiting() const { return waiting_; }
    [[nodiscard]] static double duration_of(ToastSeverity s);
    [[nodiscard]] static int priority(ToastSeverity s);
    [[nodiscard]] static const char* word(ToastSeverity s);  // "Avviso"
    [[nodiscard]] static const char* icon(ToastSeverity s);  // a Lucide name

private:
    void show(Toast t, double now);
    std::vector<Toast> visible_, waiting_;
    std::size_t limit_ = kVisible;
    std::uint64_t next_ = 1;
    double last_update_ = 0;
};

// Draws the visible toasts in a column whose bottom edge is `bottom`, centred on `centre_x`, at most `width` wide, in
// the Overlay layer. Returns the action of the toast clicked this frame, or "".
std::string draw_toasts(Context& ctx, ToastQueue& queue, float centre_x, float bottom, float width);

}  // namespace aeternum::ui
