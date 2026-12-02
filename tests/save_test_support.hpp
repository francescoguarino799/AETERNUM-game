#pragma once
// Phase 2.13: a test that changes a save by hand to reach a check deeper than the integrity (the invariants, a
// migration) seals it again, as a writer would: the SHA-256 of the content with the integrity field empty
// (src/sim/save.cpp, content_digest). A file changed and not sealed is refused before (test_save_system.cpp).

#include <nlohmann/json.hpp>

#include "provinces/sha256.hpp"

namespace aeternum::test {

inline void reseal_save(nlohmann::json& save) {
    save["meta"]["integrity"] = "";
    save["meta"]["integrity"] = provinces::sha256_hex(save.dump());
}

}  // namespace aeternum::test
