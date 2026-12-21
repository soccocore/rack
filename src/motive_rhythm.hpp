#pragma once

#include "motive.hpp"
#include "motive_notation.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace motive {
namespace rhythm {

int selectAttackCount(const AttackBudget& budget, double length, const MotivePlan& plan, Rng& rng);

inline double bounded(double x) { return std::max(0., std::min(1., x)); }

inline int gcd(int a, int b) {
    while (b) { int r = a % b; a = b; b = r; }
    return a;
}

inline double tenney(int a, int b) {
    if (a <= 0 || b <= 0) return 0.;
    const int divisor = gcd(a, b);
    return std::log2(double(std::uint64_t(a / divisor) * std::uint64_t(b / divisor)));
}

inline double tolerantTenney(int a, int b) {
    if (a <= 0 || b <= 0) return 0.;
    if (a == b) return 0.;
    int divisor = gcd(a, b);
    std::uint64_t best = std::uint64_t(a / divisor) * std::uint64_t(b / divisor);
    const double ratio = double(a) / b;
    for (int q = 1; q <= 8; ++q) {
        int p = std::max(1, std::min(8, int(std::round(ratio * q))));
        if (std::abs(ratio - double(p) / q) <= .035 * double(p) / q) {
            int common = gcd(p, q);
            best = std::min(best, std::uint64_t(p / common) * std::uint64_t(q / common));
        }
    }
    return std::log2(double(best));
}

inline double npvi(const int* spans, int count) {
    if (count < 2) return 0.;
    double sum = 0.;
    for (int i = 1; i < count; ++i)
        if (spans[i] + spans[i - 1] > 0)
            sum += 2. * std::abs(spans[i] - spans[i - 1]) / (spans[i] + spans[i - 1]);
    return 100. * sum / (count - 1);
}

inline double entropy(const int* values, int count, int& distinct) {
    distinct = 0;
    if (count <= 0) return 0.;
    int frequencies[kMaxEvents] = {};
    int categories[kMaxEvents] = {};
    for (int i = 0; i < count; ++i) {
        int j = 0;
        while (j < distinct && categories[j] != values[i]) ++j;
        if (j == distinct) categories[distinct++] = values[i];
        ++frequencies[j];
    }
    double result = 0.;
    for (int i = 0; i < distinct; ++i) {
        double p = double(frequencies[i]) / count;
        result -= p * std::log2(p);
    }
    return result;
}

inline double metricImportance(MetricHierarchy hierarchy, int tick) {
    if (tick <= 0) return 1.;
    const int beat = tick / notation::ticksPerBeat;
    if (tick % notation::ticksPerBeat == 0) {
        switch (hierarchy) {
        case MetricHierarchy::Ternary:
            return beat % 3 == 0 ? .9 : .58;
        case MetricHierarchy::Mixed:
            return beat % 6 == 0 ? .9 : beat % 3 == 0 ? .8 : beat % 2 == 0 ? .68 : .55;
        case MetricHierarchy::Additive223: case MetricHierarchy::Additive232:
        case MetricHierarchy::Additive322: {
            const int pos = beat % 7;
            const int first = hierarchy == MetricHierarchy::Additive322 ? 3 : 2;
            const int second = hierarchy == MetricHierarchy::Additive232 ? 5 : 4 +
                (hierarchy == MetricHierarchy::Additive322 ? 1 : 0);
            return pos == 0 ? .9 : (pos == first || pos == second) ? .78 : .5;
        }
        case MetricHierarchy::Additive34: case MetricHierarchy::Additive43: {
            int pos = beat % 7;
            return pos == 0 ? .9 : pos == (hierarchy == MetricHierarchy::Additive34 ? 3 : 4) ? .78 : .5;
        }
        default:
            return beat % 4 == 0 ? .9 : beat % 2 == 0 ? .8 : .6;
        }
    }
    if (hierarchy == MetricHierarchy::Ternary || hierarchy == MetricHierarchy::Mixed) {
        if (tick % 32 == 0) return .42;
        if (tick % 16 == 0) return .23;
        if (tick % 8 == 0) return .12;
    }
    if (tick % 48 == 0) return .4;
    if (tick % 24 == 0) return .2;
    if (tick % 12 == 0) return .1;
    if (tick % 6 == 0) return .05;
    return 0.;
}

struct SubdivisionNode {
    int parent = -1, firstChild = -1, children = 0;
    int start = 0, duration = 0, first = 0, attacks = 0, depth = 0;
};

struct SubdivisionPlan {
    int count = 0;
    std::array<SubdivisionNode, 2 * kMaxEvents> nodes{};
};

struct Measures {
    double npvi = 0., tenney = 0., proportional = 0., entropy = 0., categoryEntropy = 0.;
    double alignment = 0., syncopation = 0., pulseClarity = 0., pulseAmbiguity = 0., pulseStability = 0.;
    double balance = 0., evenness = 0., centroid = 0., centroidDisplacement = 0.;
    double recurrence = 0., transformedRecurrence = 0., coherence = 0.;
    double quarterCoverage = 0., contrast = 0., subdivision = 0.;
    int distinct = 0, categories = 0, dotted = 0, triplets = 0;
    int completeTripletEvents = 0, incompleteTripletEvents = 0;
    double meanSubdivisionDepth = 0.;
    int maxSubdivisionDepth = 0, binarySubdivisions = 0, ternarySubdivisions = 0;
    int unclassifiedSubdivisions = 0;
};

inline int subdivisionDepth(int tick, bool& ternary) {
    const int phase = tick % notation::ticksPerBeat;
    ternary = false;
    if (phase == 0) return 0;
    for (int depth = 1, unit = 48; depth <= 4; ++depth, unit /= 2)
        if (phase % unit == 0) return depth;
    for (int depth = 1, unit = 32; depth <= 3; ++depth, unit /= 2)
        if (phase % unit == 0) { ternary = true; return depth; }
    return -1;
}

inline double localSyncopation(const Score& s, int index) {
    const int begin = int(std::round(s.events[index].onset * notation::ticksPerBeat));
    const int end = index + 1 < s.count ?
        int(std::round(s.events[index + 1].onset * notation::ticksPerBeat)) :
        int(std::round(s.length * notation::ticksPerBeat));
    const double own = metricImportance(s.plan.rhythm.hierarchy, begin);
    double strongest = own;
    int nextSix = (begin / 6 + 1) * 6;
    int nextEight = (begin / 8 + 1) * 8;
    for (int tick = std::min(nextSix, nextEight); tick < end;
         tick = std::min(nextSix, nextEight)) {
        strongest = std::max(strongest, metricImportance(s.plan.rhythm.hierarchy, tick));
        if (tick == nextSix) nextSix += 6;
        if (tick == nextEight) nextEight += 8;
    }
    return strongest - own;
}

// Compare normalized onset sets, allowing different event counts and reversal.
inline double gestureSimilarity(const Score& s, const GesturePlan& a,
                                const GesturePlan& b, bool reverse) {
    if (a.size < 2 || b.size < 2) return 0.;
    const double aStart = s.events[a.first].onset;
    const double bStart = s.events[b.first].onset;
    const double aEnd = a.first + a.size < s.count ? s.events[a.first + a.size].onset : s.length;
    const double bEnd = b.first + b.size < s.count ? s.events[b.first + b.size].onset : s.length;
    double error = 0.;
    for (int direction = 0; direction < 2; ++direction) {
        const GesturePlan& x = direction ? b : a;
        const GesturePlan& y = direction ? a : b;
        const double xs = direction ? bStart : aStart, xe = direction ? bEnd : aEnd;
        const double ys = direction ? aStart : bStart, ye = direction ? aEnd : bEnd;
        const int step = reverse ? -1 : 1;
        int j = reverse ? y.size - 1 : 1;
        const auto separation = [&](double position, int at) {
            double other = (s.events[y.first + at].onset - ys) / (ye - ys);
            return std::abs(position - (reverse ? 1. - other : other));
        };
        for (int i = 1; i < x.size; ++i) {
            double position = (s.events[x.first + i].onset - xs) / (xe - xs);
            double closest = separation(position, j);
            while (j + step > 0 && j + step < y.size) {
                const double next = separation(position, j + step);
                if (next > closest) break;
                closest = next;
                j += step;
            }
            error += closest / (direction ? b.size - 1 : a.size - 1);
        }
    }
    return bounded(1. - 4. * error);
}

inline void measurePulseAndRecurrence(const Score& s, Measures& m);

inline Measures measure(const Score& s, bool detailed = true) {
    Measures m;
    if (s.count <= 0 || s.count > kMaxEvents || s.length <= 0.) return m;
    int spans[kMaxEvents], categories[kMaxEvents];
    const double pi = 3.14159265358979323846;
    double re = 0., im = 0., evenRe = 0., evenIm = 0., totalHeight = 0., tolerantHeight = 0.;
    int beatsCovered = 0;
    for (int i = 0; i < s.count; ++i) {
        const auto& e = s.events[i];
        spans[i] = std::max(1, int(std::round(e.span * notation::ticksPerBeat)));
        const auto& symbol = notation::firstSymbol(spans[i]);
        categories[i] = symbol.ticks;
        m.dotted += symbol.dots != 0;
        m.triplets += symbol.tuplet != 0;
        const int tick = int(std::round(e.onset * notation::ticksPerBeat));
        if (detailed) {
            bool ternary = false;
            int depth = subdivisionDepth(tick, ternary);
            if (depth < 0) ++m.unclassifiedSubdivisions;
            else {
                m.meanSubdivisionDepth += depth;
                m.maxSubdivisionDepth = std::max(m.maxSubdivisionDepth, depth);
                if (depth > 0) {
                    if (ternary) ++m.ternarySubdivisions;
                    else ++m.binarySubdivisions;
                }
            }
        }
        m.alignment += metricImportance(s.plan.rhythm.hierarchy, tick);
        m.syncopation += localSyncopation(s, i);
        beatsCovered += tick % notation::ticksPerBeat == 0;
        double x = e.onset / s.length;
        if (detailed) {
            double angle = 2. * pi * x;
            double evenAngle = 2. * pi * (x - double(i) / s.count);
            re += std::cos(angle); im += std::sin(angle);
            evenRe += std::cos(evenAngle); evenIm += std::sin(evenAngle);
        }
        m.centroid += x;
        if (i) {
            totalHeight += tenney(spans[i - 1], spans[i]);
            tolerantHeight += tolerantTenney(spans[i - 1], spans[i]);
        }
        m.subdivision += bounded(std::log2(std::max(1., 96. / spans[i])) / 4.);
    }
    m.npvi = npvi(spans, s.count);
    m.contrast = m.npvi / 200.;
    m.tenney = s.count > 1 ? totalHeight / (s.count - 1) : 0.;
    m.proportional = s.count > 1 ? tolerantHeight / (s.count - 1) : 0.;
    if (detailed) {
        m.entropy = entropy(spans, s.count, m.distinct);
        m.categoryEntropy = entropy(categories, s.count, m.categories);
    }
    for (int i = 0; detailed && i < s.count;) {
        const auto& symbol = notation::firstSymbol(spans[i]);
        if (!symbol.tuplet) { ++i; continue; }
        int onset = int(std::round(s.events[i].onset * notation::ticksPerBeat));
        if (symbol.ticks == spans[i] && i + 2 < s.count &&
            spans[i + 1] == spans[i] && spans[i + 2] == spans[i] &&
            onset % (3 * spans[i]) == 0) {
            m.completeTripletEvents += 3;
            i += 3;
        }
        else {
            ++m.incompleteTripletEvents;
            ++i;
        }
    }
    m.alignment /= s.count;
    if (detailed && s.count > m.unclassifiedSubdivisions)
        m.meanSubdivisionDepth /= s.count - m.unclassifiedSubdivisions;
    m.syncopation /= s.count;
    m.subdivision /= s.count;
    if (detailed) {
        m.balance = bounded(1. - std::hypot(re, im) / s.count);
        m.evenness = bounded(std::hypot(evenRe, evenIm) / s.count);
    }
    m.centroid /= s.count;
    m.centroidDisplacement = m.centroid - double(s.count - 1) / (2 * s.count);
    m.quarterCoverage = double(beatsCovered) / std::ceil(s.length);

    measurePulseAndRecurrence(s, m);
    double simplicity = bounded(1. - m.tenney / 8.);
    double directional = bounded(2. * std::abs(m.centroidDisplacement) + .25);
    m.coherence = bounded(.35 * m.pulseClarity + .3 * m.transformedRecurrence +
                          .2 * simplicity + .15 * std::max(directional, m.balance));
    return m;
}

inline void measurePulseAndRecurrence(const Score& s, Measures& m) {
    // Periods are evaluated with both hit precision and expected-pulse coverage.
    const int periods[] = {192, 144, 96, 72, 48, 32};
    double best = 0., second = 0., bestStability = 0.;
    const int total = int(std::round(s.length * notation::ticksPerBeat));
    for (int period : periods) {
        if (total < period * 2) continue;
        int hits[4] = {}, early[4] = {}, late[4] = {};
        const int phaseStep = period / 4;
        for (int i = 0; i < s.count; ++i) {
            int tick = int(std::round(s.events[i].onset * notation::ticksPerBeat));
            int rem = tick % period;
            int phase = ((rem + phaseStep / 2) / phaseStep) % 4;
            int delta = std::abs(rem - phase * phaseStep);
            if (std::min(delta, period - delta) <= 3) {
                ++hits[phase];
                if (tick < total / 2) ++early[phase]; else ++late[phase];
            }
        }
        for (int i = 0; i < 4; ++i) {
            int phase = i * phaseStep;
            int matched = hits[i];
            const int opportunities = phase >= total ? 0 : 1 + (total - 1 - phase) / period;
            const double precision = double(matched) / s.count;
            const double coverage = opportunities ? std::min(1., double(matched) / opportunities) : 0.;
            const double value = std::sqrt(precision * coverage);
            if (value > best) { second = best; best = value;
                bestStability = matched ? 2. * std::min(early[i], late[i]) / matched : 0.; }
            else if (value > second) second = value;
        }
    }
    double confidence = bounded((s.count - 1.) / 5.) * bounded(s.length / 4.);
    m.pulseClarity = best * confidence;
    m.pulseAmbiguity = best > 0. ? second / best * confidence : 0.;
    m.pulseStability = bestStability * confidence;
    int related = 0;
    for (int k = 1; k < s.plan.groups; ++k) {
        const auto& g = s.plan.gestures[k];
        if (g.source < 0 || g.source >= k) continue;
        const auto& original = s.plan.gestures[g.source];
        double direct = gestureSimilarity(s, original, g, false);
        double reversed = gestureSimilarity(s, original, g, true);
        m.recurrence += direct;
        m.transformedRecurrence += std::max(direct, reversed);
        ++related;
    }
    if (related) { m.recurrence /= related; m.transformedRecurrence /= related; }
}

// The R5b selector needs these three pulse/recurrence measures and balance,
// not the legacy notation, entropy or harmonic-distance diagnostics.
inline Measures pulseAndRecurrence(const Score& s) {
    Measures m;
    double re = 0., im = 0.;
    for (int i = 0; i < s.count; ++i) {
        const double angle = 6.28318530717958647692 * (s.events[i].onset / s.length);
        re += std::cos(angle);
        im += std::sin(angle);
    }
    m.balance = bounded(1. - std::hypot(re, im) / s.count);
    measurePulseAndRecurrence(s, m);
    return m;
}

inline double mathematicalComplexity(const Score& s, const Measures& m) {
    if (s.count < 2) return 0.;
    const double vocabulary = m.distinct > 1 ?
        m.entropy / std::log2(double(std::min(s.count, 8))) : 0.;
    return bounded(.4 * bounded(m.proportional / 5.) + .25 * m.contrast +
                   .2 * vocabulary + .15 * m.subdivision);
}

inline double selectionScore(const Score& s, const Measures& m) {
    if (s.count <= 1) return 0.;
    const auto& p = s.plan.rhythm;
    const double freedom = bounded((s.count - 1.) / 6.);
    const double target = p.complexity * freedom;
    const double vocabulary = m.distinct > 1 ?
        m.entropy / std::log2(double(std::min(s.count, 8))) : 0.;
    const double mathematical = mathematicalComplexity(s, m);
    double score = -.8 * std::abs(mathematical - .6 * target);
    double metricTarget = .65;
    switch (p.character) {
    case RhythmCharacter::RegularMetric: metricTarget = .68; break;
    case RhythmCharacter::SyncopatedMetric: metricTarget = .53; score += .3 * m.syncopation; break;
    case RhythmCharacter::Additive: metricTarget = .62; break;
    case RhythmCharacter::Proportional: score += .2 * bounded(m.proportional / 5.); break;
    case RhythmCharacter::WellFormed: score += .2 * (1. - bounded((m.distinct - 2.) / 5.)); break;
    case RhythmCharacter::BalancedIrregular:
        score += (s.count >= 4 ? .2 * m.balance : 0.) + .1 * m.contrast; break;
    case RhythmCharacter::Gestural: score += .2 * bounded(3. * std::abs(m.centroidDisplacement)); break;
    case RhythmCharacter::Fragmented: score += .15 * m.transformedRecurrence + .1 * vocabulary; break;
    case RhythmCharacter::Nonmetrical: metricTarget = .35; break;
    default: break;
    }
    score -= .35 * p.metricStrength * std::abs(m.alignment - metricTarget);
    score += .35 * freedom * m.coherence;
    return score;
}

inline void wellFormed(int total, int count, int largeCount, int contrast, int rotation,
                       std::array<int, kMaxEvents>& spans) {
    if (count <= 0 || count > kMaxEvents) return;
    largeCount = std::max(0, std::min(count, largeCount));
    contrast = std::max(1, contrast);
    const int weights = count + largeCount * (contrast - 1);
    int consumed = 0, cumulativeWeight = 0;
    for (int i = 0; i < count; ++i) {
        int position = (i + rotation) % count;
        bool large = (position + 1) * largeCount / count != position * largeCount / count;
        cumulativeWeight += large ? contrast : 1;
        int next = int(std::round(double(total) * cumulativeWeight / weights));
        spans[i] = next - consumed;
        consumed = next;
    }
}

} // namespace rhythm
} // namespace motive
