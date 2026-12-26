// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cerrno>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>

namespace panel {
inline bool audible(bool muted, int volume) {
    return !muted && volume > 0;
}

// The display groups whole credits using a 32-bit unsigned magnitude.
inline double creditAmount(double value) {
    return std::isfinite(value) && std::fabs(value) <= UINT32_MAX ? value : NAN;
}

// Only accept a complete decimal number. strtod alone also accepts hex,
// numeric prefixes and non-finite values, and returns zero for empty strings.
inline double creditAmount(const char* text, size_t length) {
    if (!text || !length) return NAN;
    for (size_t i = 0; i < length; ++i) {
        char c = text[i];
        if ((c < '0' || c > '9') && c != '.' && c != '+' && c != '-' && c != 'e' && c != 'E')
            return NAN;
    }
    char* end;
    errno = 0;
    double value = std::strtod(text, &end);
    return errno == ERANGE || end != text + length ? NAN : creditAmount(value);
}

class BannerTimer {
    uint32_t started = 0;
    bool active = false;
public:
    void start(uint32_t now) {
        started = now;
        active = true;
    }
    bool visible(uint32_t now) {
        // Retire the banner permanently. An expired absolute deadline can
        // become "future" again after half a millis() cycle.
        if (active && now - started >= 10000u) active = false;
        return active;
    }
};
}
