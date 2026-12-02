// Private memory of the process, for the script command "bench" (phase 2.2C). Windows only; 0 elsewhere.
#include "app/process_memory.hpp"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>
#endif

namespace aeternum::app {

std::size_t private_memory_bytes() {
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS_EX pmc{};
    pmc.cb = sizeof pmc;
    if (K32GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc), sizeof pmc) != 0) return pmc.PrivateUsage;
#endif
    return 0;
}

}  // namespace aeternum::app
