#pragma once
#include <cstddef>

namespace aeternum::app {

// Bytes of private memory of this process (Windows); 0 where it is not measured.
[[nodiscard]] std::size_t private_memory_bytes();

}  // namespace aeternum::app
