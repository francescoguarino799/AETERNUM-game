#include "ui/scale.hpp"

#include <algorithm>
#include <cmath>

namespace aeternum::ui {

const std::vector<float>& UiScale::default_steps() {
    static const std::vector<float> steps = {0.85f, 0.90f, 0.95f, 1.00f, 1.05f, 1.10f, 1.15f, 1.20f, 1.30f, 1.40f, 1.50f};
    return steps;
}

void UiScale::set_steps(std::vector<float> steps) {
    std::sort(steps.begin(), steps.end());
    steps_ = std::move(steps);
    user_ = snap(user_);
}

float UiScale::snap(float value) const {
    const auto& s = steps();
    float best = s.front();
    for (const float v : s) {
        if (std::fabs(v - value) < std::fabs(best - value)) best = v;
    }
    return best;
}

void UiScale::step(int direction) {
    const auto& s = steps();
    auto it = std::find_if(s.begin(), s.end(), [&](float v) { return std::fabs(v - user_) < 1e-4f; });
    std::ptrdiff_t i = it == s.end() ? 0 : it - s.begin();
    i = std::clamp<std::ptrdiff_t>(i + (direction > 0 ? 1 : direction < 0 ? -1 : 0), 0, static_cast<std::ptrdiff_t>(s.size()) - 1);
    user_ = s[static_cast<std::size_t>(i)];
}

}  // namespace aeternum::ui
