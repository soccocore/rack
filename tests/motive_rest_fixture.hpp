#pragma once

#include "../src/motive.hpp"

namespace motive {
namespace fixtures {

inline void crossingRest(Score& score) {
    score.length = score.settings.length = 16.;
    score.count = 28;
    score.settings.complexity = -10.;
    score.written.length = RationalBeat(16);
    score.written.count = 29;
    for (int attack = 0; attack < score.count; ++attack) {
        const bool afterRest = attack >= 16;
        score.events[attack].degree = attack % 8 - 3;
        auto& event = score.written.events[attack + afterRest];
        event.kind = WrittenEventKind::Note;
        event.onset = RationalBeat(attack + (afterRest ? 36 : 0), 4);
        event.duration = RationalBeat(1, 4);
        event.attack = std::int16_t(attack);
    }
    auto& rest = score.written.events[16];
    rest.kind = WrittenEventKind::Rest;
    rest.onset = RationalBeat(4);
    rest.duration = RationalBeat(9);
    rest.attack = -1;
}

}
}
