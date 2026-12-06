// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <stdint.h>

namespace signInAlert {
enum class State : uint8_t { Unknown, Required, Healthy };
enum class Action : uint8_t { None, Announce, Rearm };

inline Action decide(State state, bool announced, bool audible) {
    if (state == State::Healthy && announced) return Action::Rearm;
    if (state == State::Required && !announced && audible) return Action::Announce;
    return Action::None;
}
}
