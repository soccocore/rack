#include "motive.hpp"
#include "motive_rhythm.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace motive {

bool validMetricStructure(const Score& score) {
    const auto& tree = score.metric;
    if (tree.count < 1 || tree.count > kMaxMetricNodes ||
        tree.nodes[0].parent != -1 || tree.nodes[0].nextSibling != -1 ||
        tree.nodes[0].depth != 0 || tree.nodes[0].onset != RationalBeat() ||
        tree.nodes[0].duration != score.written.length || tree.nodes[0].importance != 1.f)
        return false;
    std::array<int, kMaxMetricNodes> visits{};
    visits[0] = 1;
    try {
        for (int i = 0; i < tree.count; ++i) {
            const auto& node = tree.nodes[i];
            if (node.duration <= RationalBeat() || node.onset < RationalBeat() ||
                node.onset + node.duration > score.written.length ||
                node.depth > kMaxHierarchyDepth || !std::isfinite(node.importance) ||
                node.importance < 0.f || node.importance > 1.f ||
                (i && (node.parent < 0 || node.parent >= i)) ||
                node.repeatOf < -1 || node.repeatOf >= i ||
                node.firstChild < -1 || node.firstChild >= tree.count ||
                node.nextSibling < -1 || node.nextSibling >= tree.count)
                return false;
            RationalBeat cursor = node.onset;
            int child = node.firstChild, traversed = 0;
            while (child >= 0) {
                if (++traversed > tree.count || child <= i || child >= tree.count ||
                    ++visits[child] != 1)
                    return false;
                const auto& part = tree.nodes[child];
                if (part.parent != i || part.depth != node.depth + 1 || part.onset != cursor)
                    return false;
                cursor = cursor + part.duration;
                child = part.nextSibling;
            }
            if (node.firstChild >= 0 && cursor != node.onset + node.duration)
                return false;
        }
    }
    catch (const std::overflow_error&) {
        return false;
    }
    for (int i = 0; i < tree.count; ++i)
        if (visits[i] != 1) return false;
    return true;
}

bool buildMetricStructure(Score& score, bool inferred) {
    auto& tree = score.metric;
    tree = MetricStructure{};
    tree.inferred = inferred;
    tree.count = 1;
    tree.nodes[0].duration = score.written.length;
    tree.nodes[0].importance = 1.f;
    const auto hierarchy = score.plan.rhythm.hierarchy;
    std::uint32_t seed = score.plan.rhythm.metricSeed ? score.plan.rhythm.metricSeed : 1;
    auto next = [&]() {
        seed ^= seed << 13;
        seed ^= seed >> 17;
        seed ^= seed << 5;
        return seed;
    };
    int widths[3] = {4, 4, 4}, widthCount = 1;
    switch (hierarchy) {
    case MetricHierarchy::Ternary:
        widths[0] = (next() & 1) ? 6 : 12;
        break;
    case MetricHierarchy::Mixed:
        widths[0] = 6; widths[1] = 8; widthCount = 2;
        if (next() & 1) std::swap(widths[0], widths[1]);
        break;
    case MetricHierarchy::Additive223: widths[0] = 2; widths[1] = 2; widths[2] = 3; widthCount = 3; break;
    case MetricHierarchy::Additive232: widths[0] = 2; widths[1] = 3; widths[2] = 2; widthCount = 3; break;
    case MetricHierarchy::Additive322: widths[0] = 3; widths[1] = 2; widths[2] = 2; widthCount = 3; break;
    case MetricHierarchy::Additive34: widths[0] = 3; widths[1] = 4; widthCount = 2; break;
    case MetricHierarchy::Additive43: widths[0] = 4; widths[1] = 3; widthCount = 2; break;
    default: {
        const int alternatives[] = {2, 4, 6, 8, 10, 12, 16};
        widths[0] = alternatives[next() % 7];
        break;
    }
    }
    const int total = int(std::llround(score.length * 2.));
    std::array<int, kMaxMetricNodes> lastChild{};
    lastChild.fill(-1);
    auto append = [&](int parent, const RationalBeat& onset, const RationalBeat& duration,
                      int depth, float importance, bool abbreviated) {
        if (tree.count >= kMaxMetricNodes) return -1;
        const int index = tree.count++;
        auto& node = tree.nodes[index];
        node.parent = std::int16_t(parent);
        node.depth = std::uint8_t(depth);
        node.onset = onset;
        node.duration = duration;
        node.importance = importance;
        node.abbreviated = abbreviated;
        if (tree.nodes[parent].firstChild < 0)
            tree.nodes[parent].firstChild = std::int16_t(index);
        else
            tree.nodes[lastChild[parent]].nextSibling = std::int16_t(index);
        lastChild[parent] = index;
        return index;
    };

    int start = 0, group = 0, previousPattern[3] = {-1, -1, -1};
    while (start < total) {
        const int fullWidth = widths[group % widthCount] * 2;
        const int width = std::min(fullWidth, total - start);
        const float groupImportance = group == 0 ? 1.f :
            float(.58 + .24 * double(next() % 1000) / 999.);
        const int index = append(0, RationalBeat(start, 2), RationalBeat(width, 2), 1,
                                 groupImportance, width != fullWidth);
        if (index < 0) return false;
        const int patternIndex = group % widthCount;
        if (group >= widthCount && width == fullWidth)
            tree.nodes[index].repeatOf = std::int16_t(previousPattern[patternIndex]);
        if (width == fullWidth)
            previousPattern[patternIndex] = index;

        int offset = 0;
        while (offset < width) {
            const int slice = std::min(2, width - offset);
            const RationalBeat beatOnset(start + offset, 2);
            const RationalBeat beatDuration(slice, 2);
            const float beatImportance = offset == 0 ? groupImportance :
                groupImportance * float(.48 + .16 * ((offset / 2) % 2));
            const int beat = append(index, beatOnset, beatDuration, 2, beatImportance, slice != 2);
            if (beat < 0) return false;

            int parts = 2;
            if (hierarchy == MetricHierarchy::Ternary ||
                (hierarchy == MetricHierarchy::Mixed && ((start + offset) / 2) % 2))
                parts = 3;
            else if (score.plan.rhythm.complexity > .8 && (next() % 9 == 0))
                parts = 5;
            if (tree.count + parts <= kMaxMetricNodes) {
                for (int subdivision = 0; subdivision < parts; ++subdivision) {
                    const RationalBeat unit = beatDuration / RationalBeat(parts);
                    const RationalBeat subOnset = beatOnset + unit * RationalBeat(subdivision);
                    const float weight = subdivision == 0 ? .56f :
                        float(.12 + .22 * double(parts - subdivision) / parts);
                    if (append(beat, subOnset, unit, 3,
                               beatImportance * weight, false) < 0)
                        return false;
                }
            }
            offset += slice;
        }
        start += width;
        ++group;
    }
    return validMetricStructure(score);
}

namespace {

int oddPart(std::int64_t value) {
    while (value > 0 && value % 2 == 0) value /= 2;
    return int(value);
}

int beatOf(const Score& score, const RationalBeat& onset) {
    const int leaf = metricContaining(score, onset);
    return leaf >= 0 && score.metric.nodes[leaf].depth > 2 ? score.metric.nodes[leaf].parent : leaf;
}

void link(Score& score, int parent, int index, int& lastChild) {
    auto& tree = score.gestural;
    if (lastChild < 0) tree.nodes[parent].firstChild = std::int16_t(index);
    else tree.nodes[lastChild].nextSibling = std::int16_t(index);
    lastChild = index;
}

int appendNode(Score& score, int parent, int first, int end, int gesture, int depth,
               GesturalNodeKind kind, int& lastChild) {
    auto& tree = score.gestural;
    if (tree.count >= kMaxGesturalNodes) return -1;
    const int index = tree.count++;
    auto& node = tree.nodes[index];
    node = GesturalNode{};
    node.parent = std::int16_t(parent);
    node.depth = std::uint8_t(depth);
    node.firstWritten = std::int16_t(first);
    node.endWritten = std::int16_t(end);
    node.gesture = std::int16_t(gesture);
    node.source = gesture >= 0 ? score.plan.gestures[gesture].source : -1;
    node.kind = kind;
    node.inferred = tree.inferred;
    for (int i = first; i < end; ++i)
        node.attacks += score.written.events[i].kind == WrittenEventKind::Note;
    link(score, parent, index, lastChild);
    if (kind == GesturalNodeKind::Note || kind == GesturalNodeKind::Rest)
        score.written.events[first].hierarchy = std::int16_t(index);
    return index;
}

int appendLeaf(Score& score, int parent, int written, int gesture, int depth, int& lastChild) {
    const auto kind = score.written.events[written].kind == WrittenEventKind::Note ?
        GesturalNodeKind::Note : GesturalNodeKind::Rest;
    return appendNode(score, parent, written, written + 1, gesture, depth, kind, lastChild);
}

}

int appendGestureGroup(Score& score, int gesture, int first, int end, int& previousGroup) {
    return appendNode(score, 0, first, end, gesture, 1, GesturalNodeKind::Group, previousGroup);
}

// Beat-level segments: the written events of a gesture that begin in the same metric beat form
// one subdivision (the beaming unit). A segment of equal notes completing a binary span is an
// exact tuplet (3:2, 5:4, 6:4 or 7:4).
bool appendGestureSegments(Score& score, int group, int first, int end, int gesture) {
    auto& tree = score.gestural;
    int starts[kMaxWrittenEvents], segments = 0;
    for (int e = first; e < end; ++e)
        if (e == first || !score.metric.count ||
            beatOf(score, score.written.events[e].onset) != beatOf(score, score.written.events[e - 1].onset))
            starts[segments++] = e;
    const bool nested = score.metric.count && segments >= 2 && segments < end - first;
    int lastChild = -1;
    try {
        for (int segment = 0; segment < (nested ? segments : 1); ++segment) {
            const int from = nested ? starts[segment] : first;
            const int to = nested ? (segment + 1 < segments ? starts[segment + 1] : end) : end;
            if (!nested || to - from == 1) {
                for (int e = from; e < to; ++e)
                    if (appendLeaf(score, group, e, gesture, 2, lastChild) < 0) return false;
                continue;
            }
            const int sub = appendNode(score, group, from, to, gesture, 2,
                                       GesturalNodeKind::Subdivision, lastChild);
            if (sub < 0) return false;
            const auto& w = score.written;
            const RationalBeat d = w.events[from].duration;
            const RationalBeat span = (to < w.count ? w.events[to].onset : w.length) - w.events[from].onset;
            bool equalNotes = true;
            for (int e = from; e < to; ++e)
                equalNotes &= w.events[e].kind == WrittenEventKind::Note && w.events[e].duration == d;
            const int m = to - from;
            if (equalNotes && (m == 3 || m == 5 || m == 6 || m == 7) && oddPart(d.denominator()) > 1 &&
                oddPart(span.denominator()) == 1 && oddPart(span.numerator()) == 1 &&
                d * RationalBeat(m) == span) {
                auto& node = tree.nodes[sub];
                node.actual = std::uint8_t(m);
                node.normal = std::uint8_t(m == 3 ? 2 : 4);
                node.nominalUnit = span / RationalBeat(node.normal);
            }
            int inner = -1;
            for (int e = from; e < to; ++e)
                if (appendLeaf(score, sub, e, gesture, 3, inner) < 0) return false;
        }
    }
    catch (const std::overflow_error&) {
        return false;
    }
    return true;
}

bool validGesturalStructure(const Score& score) {
    const auto& tree = score.gestural;
    const auto& timeline = score.written;
    if (!validWrittenTimeline(score) || tree.count < 1 || tree.count > kMaxGesturalNodes ||
        tree.nodes[0].parent != -1 || tree.nodes[0].nextSibling != -1 ||
        tree.nodes[0].depth != 0 || tree.nodes[0].firstWritten != 0 ||
        tree.nodes[0].endWritten != timeline.count)
        return false;
    std::array<int, kMaxWrittenEvents + 1> attacks{};
    for (int i = 0; i < timeline.count; ++i)
        attacks[i + 1] = attacks[i] + (timeline.events[i].kind == WrittenEventKind::Note);
    std::array<int, kMaxGesturalNodes> visits{};
    visits[0] = 1;
    for (int i = 0; i < tree.count; ++i) {
        const auto& node = tree.nodes[i];
        if (node.firstWritten < 0 || node.endWritten > timeline.count ||
            node.firstWritten >= node.endWritten || node.depth > kMaxHierarchyDepth ||
            node.attacks != attacks[node.endWritten] - attacks[node.firstWritten] ||
            node.kind >= GesturalNodeKind::Count ||
            node.gesture < -1 || node.gesture >= score.plan.groups ||
            node.source < -1 || (node.source >= 0 && (node.gesture < 0 || node.source >= node.gesture)) ||
            (i && (node.parent < 0 || node.parent >= i)) ||
            node.firstChild < -1 || node.firstChild >= tree.count ||
            node.nextSibling < -1 || node.nextSibling >= tree.count ||
            ((node.actual == 0) != (node.normal == 0)) ||
            node.nominalUnit < RationalBeat() ||
            (node.actual && (node.actual < 2 || node.nominalUnit <= RationalBeat())))
            return false;
        const bool leaf = node.kind == GesturalNodeKind::Note || node.kind == GesturalNodeKind::Rest;
        if (leaf) {
            if (node.firstChild != -1 || node.endWritten != node.firstWritten + 1 || node.actual)
                return false;
            const auto& written = timeline.events[node.firstWritten];
            if (written.hierarchy != i ||
                (node.kind == GesturalNodeKind::Note) != (written.kind == WrittenEventKind::Note) ||
                (written.kind == WrittenEventKind::Note && node.gesture >= 0 &&
                 written.gesture >= 0 && node.gesture != written.gesture))
                return false;
        }
        else if (node.firstChild < 0) return false;
        int cursor = node.firstWritten, child = node.firstChild, traversed = 0;
        while (child >= 0) {
            if (++traversed > tree.count || child <= i || child >= tree.count ||
                ++visits[child] != 1)
                return false;
            const auto& part = tree.nodes[child];
            if (part.parent != i || part.depth != node.depth + 1 || part.firstWritten != cursor)
                return false;
            cursor = part.endWritten;
            child = part.nextSibling;
        }
        if (!leaf && cursor != node.endWritten)
            return false;
        if (node.actual) {
            if (traversed != node.actual) return false;
            try {
                const RationalBeat begin = timeline.events[node.firstWritten].onset;
                const RationalBeat end = node.endWritten == timeline.count ? timeline.length :
                    timeline.events[node.endWritten].onset;
                if (end - begin != node.nominalUnit * RationalBeat(node.normal))
                    return false;
            }
            catch (const std::overflow_error&) {
                return false;
            }
        }
    }
    for (int i = 0; i < tree.count; ++i)
        if (visits[i] != 1) return false;
    return true;
}

bool buildGesturalStructure(Score& score, bool inferred) {
    if (!validWrittenTimeline(score) || !validPlan(score)) return false;
    auto& tree = score.gestural;
    tree = GesturalStructure{};
    tree.inferred = inferred;
    tree.count = 1;
    tree.nodes[0].endWritten = std::int16_t(score.written.count);
    tree.nodes[0].attacks = std::int16_t(score.count);
    tree.nodes[0].inferred = inferred;
    int previousGroup = -1;
    for (int group = 0; group < score.plan.groups; ++group) {
        const int first = score.written.attackToWritten[score.plan.gestures[group].first];
        const int end = group + 1 < score.plan.groups ?
            score.written.attackToWritten[score.plan.gestures[group + 1].first] : score.written.count;
        const int index = appendGestureGroup(score, group, first, end, previousGroup);
        if (index < 0 || !appendGestureSegments(score, index, first, end, group)) return false;
    }
    return validGesturalStructure(score);
}

// Valid metric children tile the parent in sibling order. All coincident
// boundaries are ancestors of the leaf containing this position.
static int metricPath(const Score& score, const RationalBeat& position, double& importance) {
    const auto& tree = score.metric;
    if (!tree.count || position < RationalBeat() || position >= tree.nodes[0].duration) return -1;
    int current = 0;
    for (int visits = 0; visits < tree.count; ++visits) {
        const auto& node = tree.nodes[current];
        if (node.onset == position)
            importance = std::max(importance, double(node.importance));
        int child = node.firstChild;
        if (child < 0) return current;
        while (child < tree.count) {
            const int next = tree.nodes[child].nextSibling;
            if (next < 0 || next >= tree.count || tree.nodes[next].onset > position) break;
            if (++visits >= tree.count) return -1;
            child = next;
        }
        if (child >= tree.count) return -1;
        current = child;
    }
    return -1;
}

int metricContaining(const Score& score, const RationalBeat& position) {
    double importance = 0.;
    return metricPath(score, position, importance);
}

double metricImportanceAt(const Score& score, const RationalBeat& position) {
    double result = 0.;
    const int node = metricPath(score, position, result);
    if (result == 0. && node >= 0)
        result = .42 * score.metric.nodes[node].importance;
    return result;
}

bool metricBoundaryAt(const Score& score, const RationalBeat& position) {
    if (position == score.written.length) return true;
    for (int i = 0; i < score.metric.count; ++i)
        if (score.metric.nodes[i].onset == position) return true;
    return false;
}

bool distanceToMetricBoundary(const Score& score, const RationalBeat& position, RationalBeat& distance) {
    if (position < RationalBeat() || position >= score.written.length) return false;
    RationalBeat next = score.written.length;
    for (int i = 0; i < score.metric.count; ++i) {
        const auto& onset = score.metric.nodes[i].onset;
        if (onset > position && onset < next) next = onset;
    }
    distance = next - position;
    return true;
}

}
