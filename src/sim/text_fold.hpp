#pragma once
// Text for searching: lowercase and without accents (Latin letters of UTF-8): "Città" -> "citta", "Ōuchi" -> "ouchi".
// Other scripts are kept as they are. Used by the searches of the start screen, the saves and the chronicle (ED-3.7B);
// only the indices and the queries are folded, never the names kept.

#include <string>
#include <string_view>

namespace aeternum::sim {

[[nodiscard]] std::string fold_text(std::string_view text);

}  // namespace aeternum::sim
