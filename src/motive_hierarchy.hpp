#pragma once

#include "motive_written.hpp"

#include <array>
#include <cstdint>

namespace motive {

constexpr int kMaxMetricNodes = 256;
constexpr int kMaxGesturalNodes = 2 * kMaxWrittenEvents + 1;
constexpr int kMaxHierarchyDepth = 16;

struct MetricNode {
    RationalBeat onset, duration;
    std::int16_t parent = -1, firstChild = -1, nextSibling = -1, repeatOf = -1;
    std::uint8_t depth = 0;
    bool abbreviated = false;
    float importance = 0.f;
};

inline bool operator==(const MetricNode& a, const MetricNode& b) {
    return a.onset == b.onset && a.duration == b.duration &&
        a.parent == b.parent && a.firstChild == b.firstChild &&
        a.nextSibling == b.nextSibling && a.repeatOf == b.repeatOf &&
        a.depth == b.depth && a.abbreviated == b.abbreviated &&
        a.importance == b.importance;
}

struct MetricStructure {
    int count = 0;
    bool inferred = false;
    std::array<MetricNode, kMaxMetricNodes> nodes{};
};

inline bool operator==(const MetricStructure& a, const MetricStructure& b) {
    if (a.count != b.count || a.inferred != b.inferred) return false;
    for (int i = 0; i < a.count; ++i)
        if (!(a.nodes[i] == b.nodes[i])) return false;
    return true;
}

enum class GesturalNodeKind : std::uint8_t { Group, Subdivision, Note, Rest, Count };

// Gestural spans refer to exact written-event boundaries, not tick positions.
struct GesturalNode {
    std::int16_t parent = -1, firstChild = -1, nextSibling = -1;
    std::int16_t firstWritten = 0, endWritten = 0;
    std::int16_t gesture = -1, source = -1, attacks = 0;
    RationalBeat nominalUnit;
    std::uint16_t proportion = 0;
    std::uint8_t depth = 0, actual = 0, normal = 0;
    GesturalNodeKind kind = GesturalNodeKind::Group;
    bool inferred = false;
};

inline bool operator==(const GesturalNode& a, const GesturalNode& b) {
    return a.parent == b.parent && a.firstChild == b.firstChild &&
        a.nextSibling == b.nextSibling && a.firstWritten == b.firstWritten &&
        a.endWritten == b.endWritten && a.gesture == b.gesture &&
        a.source == b.source && a.attacks == b.attacks &&
        a.nominalUnit == b.nominalUnit && a.proportion == b.proportion &&
        a.depth == b.depth && a.actual == b.actual && a.normal == b.normal &&
        a.kind == b.kind && a.inferred == b.inferred;
}

struct GesturalStructure {
    int count = 0;
    bool inferred = false;
    std::array<GesturalNode, kMaxGesturalNodes> nodes{};
};

inline bool operator==(const GesturalStructure& a, const GesturalStructure& b) {
    if (a.count != b.count || a.inferred != b.inferred) return false;
    for (int i = 0; i < a.count; ++i)
        if (!(a.nodes[i] == b.nodes[i])) return false;
    return true;
}

}
