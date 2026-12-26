// SPDX-License-Identifier: GPL-3.0-only
#include "../firmware/src/quota_payload.h"
#include <cassert>

int main() {
    JsonDocument usage, bank;
    assert(!deserializeJson(usage, R"({"account_id":"test","rate_limit":{"primary_window":{"used_percent":0,"limit_window_seconds":18000,"reset_at":1800000000},"secondary_window":null}})"));
    assert(!deserializeJson(bank, R"({"credits":[],"available_count":0})"));
    auto healthy = [&] { return quota::usable(usage.as<JsonObjectConst>(), bank.as<JsonObjectConst>(), "test"); };
    assert(healthy());
    assert(!quota::usable(usage.as<JsonObjectConst>(), bank.as<JsonObjectConst>(), "another"));
    auto limits = usage["rate_limit"].as<JsonObject>();
    auto window = limits["primary_window"].as<JsonObject>();
    window["used_percent"]=100.0;
    assert(healthy());
    window["used_percent"]=100.1;
    assert(!healthy());
    window["used_percent"]=-0.25;
    assert(!healthy());
    window["used_percent"]="32";
    assert(!healthy());
    window["used_percent"]=nullptr;
    assert(!healthy());
    window["used_percent"]=33.5;
    window["reset_at"]="unknown";
    assert(!healthy());
    window["reset_at"]=nullptr;
    assert(healthy());
    window["limit_window_seconds"]=0;
    assert(!healthy());
    window["limit_window_seconds"]=18000;
    limits["secondary_window"]=false;
    assert(!healthy());
    limits["secondary_window"]=window;
    assert(healthy());
    usage["code_review_rate_limit"]=limits;
    limits.remove("primary_window");
    assert(healthy());
    limits.remove("secondary_window");
    assert(!healthy()); // Code review alone cannot make the Codex summary live.
    usage["rate_limit"]=usage["code_review_rate_limit"];
    assert(healthy());
    bank["available_count"]=-1;
    assert(!healthy());
    bank["available_count"]="1";
    assert(!healthy());
    bank["available_count"]=1;
    assert(healthy()); // Expiry list may be incomplete.
    bank["credits"]=nullptr;
    assert(!healthy());
}
