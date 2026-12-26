// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <ArduinoJson.h>
#include <cmath>

namespace quota {
// A successful HTTP response alone cannot rearm alerts or replace the
// previous readings. Code review and additional meters are separate quotas.
inline bool usableWindow(JsonVariantConst window) {
    if (!window.is<JsonObjectConst>() || !window["used_percent"].is<double>() ||
        !window["limit_window_seconds"].is<int>()) return false;
    double used = window["used_percent"].as<double>();
    return std::isfinite(used) && used >= 0 && used <= 100 &&
           window["limit_window_seconds"].as<int>() > 0 &&
           (window["reset_at"].isNull() || window["reset_at"].is<uint32_t>());
}

inline bool usable(JsonObjectConst usage, JsonObjectConst bank, const char* account) {
    if (!account || !*account || usage["account_id"] != account ||
        !bank["credits"].is<JsonArrayConst>() || !bank["available_count"].is<int>() ||
        bank["available_count"].as<int>() < 0) return false;
    auto limits = usage["rate_limit"];
    auto primary = limits["primary_window"], secondary = limits["secondary_window"];
    return !(primary.isNull() && secondary.isNull()) &&
           (primary.isNull() || usableWindow(primary)) &&
           (secondary.isNull() || usableWindow(secondary));
}
}
