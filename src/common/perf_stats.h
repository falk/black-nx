#pragma once

#include <cstdlib>
#include <cstring>

namespace perfstats {

// Read after launch arguments have been installed. Existing diagnostic runs
// still request their counters, including dedicated ROI measurement builds.
inline bool Enabled() {
#if !defined(__SWITCH__) || defined(BLACK_ROI_BUILD) || defined(BLACK_RENDER_DIAGNOSTICS)
    return true;
#else
    static const bool enabled = [] {
        auto on = [](const char* key) {
            const char* value = std::getenv(key);
            return value && std::strcmp(value, "1") == 0;
        };
        return on("XBE_PERF_STATS") || on("BLACK_PERF_DIAG");
    }();
    return enabled;
#endif
}

}  // namespace perfstats
