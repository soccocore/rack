#pragma once

#include "motive.hpp"

#include <algorithm>
#include <cmath>

namespace motive {
namespace notation {

inline int octaveOf(int index) {
    return index >= 0 ? index / 8 : -((-index + 7) / 8);
}

inline double staffY(int index, double bottom, double octaveHeight) {
    return bottom - octaveHeight * harmonicVoltage(index);
}

constexpr int ticksPerBeat = 96;
constexpr int maxTicks = 16 * ticksPerBeat;
constexpr int minTicks = ticksPerBeat / 16;

struct Rhythm {
    int ticks = 0;
    int flags = 0;
    int dots = 0;
    int tuplet = 0;
    bool hollow = false;
    bool whole = false;
};

// First symbol of the shortest exact tied spelling of a duration.
const Rhythm& firstSymbol(int ticks);
// Use straight symbols and ties when the duration permits it.
const Rhythm& firstStraightSymbol(int ticks);

// Keep short excursions on ledger lines; fold longer/high-register passages.
inline int octaveShift(const Score& score, int first, int last) {
    int lowest = 100, highest = -100;
    for (int i = first; i < last; ++i) {
        int index = score.mode + score.events[i].degree;
        lowest = std::min(lowest, index);
        highest = std::max(highest, index);
    }
    if (lowest >= 8 && highest > 12)
        return std::min(2, octaveOf(lowest));
    if (highest < 0 && lowest < -4)
        return std::max(-2, octaveOf(highest));
    return 0;
}

}
}
