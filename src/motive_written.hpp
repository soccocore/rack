#pragma once

#include "motive_expression.hpp"
#include "motive_time.hpp"

#include <array>
#include <cstdint>

namespace motive {

constexpr int kMaxWrittenEvents = 2 * kMaxEvents;

enum class WrittenEventKind : std::uint8_t { Note, Rest };

struct WrittenEvent {
    RationalBeat onset;
    RationalBeat duration;
    WrittenEventKind kind = WrittenEventKind::Note;
    std::int16_t attack = -1;
    std::int16_t gesture = -1;
    std::int16_t hierarchy = -1;
};

inline bool operator==(const WrittenEvent& a, const WrittenEvent& b) {
    return a.onset == b.onset && a.duration == b.duration && a.kind == b.kind &&
           a.attack == b.attack && a.gesture == b.gesture && a.hierarchy == b.hierarchy;
}

struct WrittenTimeline {
    RationalBeat length;
    int count = 0;
    std::array<WrittenEvent, kMaxWrittenEvents> events{};
    std::array<std::uint16_t, kMaxEvents> attackToWritten{};
};

inline bool operator==(const WrittenTimeline& a, const WrittenTimeline& b) {
    if (a.length != b.length || a.count != b.count)
        return false;
    for (int i = 0; i < a.count; ++i)
        if (!(a.events[i] == b.events[i]))
            return false;
    return true;
}

}
