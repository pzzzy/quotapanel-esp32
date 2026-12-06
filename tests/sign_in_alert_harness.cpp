// SPDX-License-Identifier: GPL-3.0-only
#include "../firmware/src/sign_in_alert.h"
#include <cassert>

int main() {
    using namespace signInAlert;
    assert(decide(State::Unknown, false, true) == Action::None);
    assert(decide(State::Required, false, false) == Action::None);
    assert(decide(State::Required, false, true) == Action::Announce);
    // The stored bit remains set during outages, repeated polls and reboot.
    assert(decide(State::Unknown, true, true) == Action::None);
    assert(decide(State::Required, true, true) == Action::None);
    // The other slot uses its own bit.
    assert(decide(State::Required, false, true) == Action::Announce);
    assert(decide(State::Healthy, true, false) == Action::Rearm);
    assert(decide(State::Healthy, false, true) == Action::None);
}
