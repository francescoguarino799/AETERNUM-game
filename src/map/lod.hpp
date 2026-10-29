#pragma once
// Level-of-detail selection for the Natural Earth scales.

#include <string_view>

namespace aeternum::map {

enum class DetailLevel { Coarse110m = 0, Medium50m = 1, Fine10m = 2 };

// Thresholds in screen pixels per degree of longitude. 1:110m is enough while
// a degree spans a few pixels; 1:10m is used from regional zoom onwards.
inline constexpr double kMediumFromPixelsPerDegree = 5.0;
inline constexpr double kFineFromPixelsPerDegree = 22.0;

[[nodiscard]] constexpr DetailLevel choose_detail(double pixels_per_degree) {
    if (pixels_per_degree >= kFineFromPixelsPerDegree) return DetailLevel::Fine10m;
    if (pixels_per_degree >= kMediumFromPixelsPerDegree) return DetailLevel::Medium50m;
    return DetailLevel::Coarse110m;
}

[[nodiscard]] constexpr std::string_view detail_name(DetailLevel level) {
    switch (level) {
        case DetailLevel::Coarse110m: return "1:110m";
        case DetailLevel::Medium50m: return "1:50m";
        case DetailLevel::Fine10m: return "1:10m";
    }
    return "?";
}

}  // namespace aeternum::map
