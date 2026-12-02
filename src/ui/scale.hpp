#pragma once
// The one interface scale (phase 2.2C; PHASE_2_2_DESIGN_SYSTEM.md §4):
//   effective_scale = display_content_scale × user_ui_scale
// display_content_scale comes from SDL (SDL_GetWindowDisplayScale: pixel density times the system's content scale,
// 1.5 on a Windows display at 150%); user_ui_scale is the player's preference, one of the steps of the tokens
// (85%–150%). Layout, text, hit areas, icons, scroll bars, tooltips and modals all use the same value: they are laid
// out in logical units and multiplied once, by the canvas.
// Persisting the preference is phase 2.3's; here it is a value in memory (command line, scripts).

#include <vector>

namespace aeternum::ui {

class UiScale {
public:
    // The user steps of the tokens (scale.user_steps); these if the theme has none.
    static const std::vector<float>& default_steps();

    void set_steps(std::vector<float> steps);
    [[nodiscard]] const std::vector<float>& steps() const { return steps_.empty() ? default_steps() : steps_; }
    // The nearest step to `value` (0.87 → 0.85, 1.22 → 1.20).
    [[nodiscard]] float snap(float value) const;
    void set_user(float value) { user_ = snap(value); }
    void set_display(float value) { display_ = value > 0.25f ? value : 1.0f; }
    // One step up or down (the next preference).
    void step(int direction);
    [[nodiscard]] float user() const { return user_; }
    [[nodiscard]] float display() const { return display_; }
    [[nodiscard]] float effective() const { return display_ * user_; }

private:
    std::vector<float> steps_;
    float user_ = 1.0f, display_ = 1.0f;
};

}  // namespace aeternum::ui
