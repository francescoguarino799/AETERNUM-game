#pragma once

#include <string>
#include <string_view>

namespace aeternum::map {

// UTF-8 to printable ASCII for the bitmap HUD font: Latin letters with
// diacritics lose them ("Città" -> "Citta", "Eğirdir" -> "Egirdir"), other
// characters become '?'. Invalid UTF-8 bytes become '?'.
[[nodiscard]] std::string ascii_fold(std::string_view utf8);

// "1.234.567" (Italian thousands separator).
[[nodiscard]] std::string group_thousands(long long value);

// "45.43 N, 12.33 E"
[[nodiscard]] std::string format_lonlat(double lon, double lat);

}  // namespace aeternum::map
