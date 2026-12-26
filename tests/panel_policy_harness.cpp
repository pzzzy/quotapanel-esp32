// SPDX-License-Identifier: GPL-3.0-only
#include "../firmware/src/panel_policy.h"
#include "../firmware/src/battery_runtime.h"
#include <cassert>
#include <cstring>

int main() {
    using namespace panel;
    // Both JSON numbers and strings can carry a real zero.
    assert(creditAmount(0.0) == 0 && creditAmount("0", 1) == 0);
    assert(creditAmount(1234.5) == creditAmount("1234.50", 7));
    assert(creditAmount("1.25e3", 6) == 1250);
    assert(creditAmount("-20.75", 6) == -20.75);
    assert(creditAmount(UINT32_MAX) == UINT32_MAX);
    assert(std::isnan(creditAmount(nullptr, 0)));
    assert(std::isnan(creditAmount("1\0x", 3)));
    assert(std::isnan(creditAmount(INFINITY)));
    assert(std::isnan(creditAmount(NAN)));
    for (auto text : {"", "?", ".", "0x10", "1x", "5.2.3", "1e", "nan", "1e400", "1e-400", "4294967296"})
        assert(std::isnan(creditAmount(text, std::strlen(text))));

    // Silent samples cannot consume the battery warning. Raising the volume
    // makes the still-active warning eligible on the next sample.
    battery::WarningLatch latch;
    auto poll = [&](uint32_t now, bool muted, int volume) {
        int severity = latch.update(now, true, true, 3500);
        if (!severity || !audible(muted, volume)) return false;
        latch.commit(severity);
        return true;
    };
    assert(!poll(0, false, 0));
    assert(!poll(30000, false, 0) && latch.warned == 0);
    assert(!poll(35000, true, 100) && latch.warned == 0);
    assert(poll(40000, false, 1) && latch.warned == 3);
    assert(!poll(45000, false, 100));

    BannerTimer timer;
    assert(!timer.visible(0x80000001u)); // No blank banner after ~25 days.
    timer.start(100);
    assert(timer.visible(10099));
    assert(!timer.visible(10100));
    assert(!timer.visible(0x80003000u));
    assert(!timer.visible(100)); // Expired even at the same tick next cycle.
    timer.start(UINT32_MAX - 4999u);
    assert(timer.visible(4999));
    assert(!timer.visible(5000));
    timer.start(6000);
    timer.start(8000);
    assert(timer.visible(16000));
    assert(!timer.visible(18000));
}
