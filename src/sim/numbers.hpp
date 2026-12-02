#pragma once
// Numbers read from the rules (P0.3.5, docs/audit/ECONOMY_REBALANCING_REPORT.md): every rule
// value is a decimal in JSON and an integer in the simulation. A value that is not finite or
// would not fit is an error of the rules file, reported where the file is loaded (the loaders
// catch std::exception), never rounded into something arbitrary.

#include <cmath>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>

namespace aeternum::sim {

// v x scale, rounded to the nearest integer; throws on NaN, infinity or a result beyond `limit`.
[[nodiscard]] inline std::int64_t scaled_rule_value(double v, double scale, std::int64_t limit = std::numeric_limits<std::int64_t>::max() / 4) {
    const double x = v * scale;
    if (!std::isfinite(x) || std::fabs(x) > static_cast<double>(limit))
        throw std::runtime_error("valore numerico non valido nelle regole: " + std::to_string(v));
    return static_cast<std::int64_t>(std::llround(x));
}
// The same into an int (permille rates, counts).
[[nodiscard]] inline int scaled_rule_int(double v, double scale) {
    return static_cast<int>(scaled_rule_value(v, scale, std::numeric_limits<int>::max()));
}

}  // namespace aeternum::sim
