#include "motive_r5b.hpp"
#include "motive_composer.hpp"
#include "motive_rhythm.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>

namespace motive {
namespace r5b {
namespace {


std::uint64_t gcd(std::uint64_t a, std::uint64_t b) {
    while (b) {
        std::uint64_t r = a % b;
        a = b;
        b = r;
    }
    return a;
}

int clampInt(int value, int low, int high) {
    return std::max(low, std::min(high, value));
}

double bounded(double value) {
    return std::max(0., std::min(1., value));
}

RationalBeat writtenGroupDuration(const Score& score, int group) {
    const auto& gesture = score.plan.gestures[group];
    const int first = score.written.attackToWritten[gesture.first];
    const int nextAttack = gesture.first + gesture.size;
    const RationalBeat start = score.written.events[first].onset;
    const RationalBeat end = nextAttack < score.count ?
        score.written.events[score.written.attackToWritten[nextAttack]].onset :
        score.written.length;
    return end - start;
}

double generatedSilenceFraction(double space, double variation) {
    static const double low[] = {0., 0., 0., .05, .10, .15, .20, .25, .35, .45, .55};
    static const double high[] = {0., .05, .12, .20, .25, .35, .45, .55, .65, .75, .85};
    const double position = std::max(0., std::min(10., space * 10.));
    const int index = std::min(9, int(position));
    const double t = position - index;
    const double smooth = t * t * (3. - 2. * t);
    const double a = low[index] + (low[index + 1] - low[index]) * smooth;
    const double b = high[index] + (high[index + 1] - high[index]) * smooth;
    return a + (b - a) * bounded(variation);
}

template <typename T>
double entropy(const std::array<T, kMaxWrittenEvents>& values, int count, bool approximate) {
    if (count < 2) return 0.;
    std::array<T, kMaxWrittenEvents> categories{};
    std::array<int, kMaxWrittenEvents> frequencies{};
    int distinct = 0;
    for (int i = 0; i < count; ++i) {
        const T key = values[i];
        int j = 0;
        while (j < distinct && categories[j] != key) ++j;
        if (j == distinct) categories[distinct++] = key;
        ++frequencies[j];
    }
    double result = 0.;
    for (int i = 0; i < distinct; ++i) {
        const double probability = double(frequencies[i]) / count;
        result -= probability * std::log2(probability);
    }
    const int vocabulary = std::min(count, approximate ? 12 : 32);
    return vocabulary > 1 ? result / std::log2(double(vocabulary)) : 0.;
}

double normalizedNpvI(const RationalBeat* durations, int count) {
    return std::min(1., nPvi(durations, count) / 200.);
}

}

double integerIndigestibility(std::uint32_t value) {
    if (value <= 1) return 0.;
    double result = 0.;
    std::uint32_t remaining = value;
    for (std::uint32_t prime = 2; std::uint64_t(prime) * prime <= remaining; ++prime) {
        if (remaining % prime) continue;
        int exponent = 0;
        do {
            remaining /= prime;
            ++exponent;
        } while (remaining % prime == 0);
        const double p = prime;
        result += 2. * exponent * (p - 1.) * (p - 1.) / p;
    }
    if (remaining > 1) {
        const double p = remaining;
        result += 2. * (p - 1.) * (p - 1.) / p;
    }
    return result;
}

double tenneyHeight(const RationalBeat& first, const RationalBeat& second) {
    if (first <= RationalBeat() || second <= RationalBeat()) return 0.;
    std::uint64_t a = std::uint64_t(first.numerator()) * second.denominator();
    std::uint64_t b = std::uint64_t(second.numerator()) * first.denominator();
    const std::uint64_t divisor = gcd(a, b);
    a /= divisor;
    b /= divisor;
    return std::log2(double(a)) + std::log2(double(b));
}

double nPvi(const RationalBeat* durations, int count) {
    if (!durations || count < 2) return 0.;
    double sum = 0.;
    for (int i = 1; i < count; ++i) {
        const double previous = durations[i - 1].beats();
        const double current = durations[i].beats();
        if (previous + current > 0.)
            sum += 200. * std::abs(current - previous) / (current + previous);
    }
    return sum / (count - 1);
}

double localComplexityTarget(const RhythmPlan& plan, double position) {
    const double t = bounded(position);
    double shape = .5;
    switch (plan.complexityTrajectory) {
    case ComplexityTrajectory::Increasing: shape = t; break;
    case ComplexityTrajectory::Decreasing: shape = 1. - t; break;
    case ComplexityTrajectory::Arch: shape = 1. - std::abs(2. * t - 1.); break;
    case ComplexityTrajectory::InvertedArch: shape = std::abs(2. * t - 1.); break;
    case ComplexityTrajectory::DelayedDisruption: shape = t > .62 ? 1. : .45 + .15 * t; break;
    case ComplexityTrajectory::Interruption: shape = t > .4 && t < .6 ? .05 : .75; break;
    case ComplexityTrajectory::Alternating: shape = int(t * 8.) % 2 ? .8 : .3; break;
    case ComplexityTrajectory::DepartureReturn: shape = .25 + .75 * std::abs(2. * t - 1.); break;
    default: break;
    }
    const double local = plan.targetComplexity + .32 * (shape - .5) *
                        std::min(1., plan.targetComplexity * 1.5);
    return std::min(plan.localComplexityCeiling, bounded(local));
}

double targetSilenceFraction(double space, double variation) {
    return generatedSilenceFraction(bounded(space), bounded(variation));
}

Measures measure(const Score& score, MeasureScope scope) {
    Measures result;
    if (!validWrittenTimeline(score)) return result;
    const bool diagnostics = scope == MeasureScope::Diagnostics;
    std::array<RationalBeat, kMaxEvents> notes{};
    std::array<RationalBeat, kMaxEvents> intervals{};
    std::array<std::uint64_t, kMaxWrittenEvents> exactDurations{};
    std::array<int, kMaxWrittenEvents> approximateDurations{};
    int noteCount = 0, timelineCount = 0;
    RationalBeat writtenSilence;
    RationalBeat writtenSound;
    for (int i = 0; i < score.written.count; ++i) {
        const auto& event = score.written.events[i];
        if (event.kind == WrittenEventKind::Rest) {
            writtenSilence = writtenSilence + event.duration;
            ++result.rests;
        }
        else {
            if (diagnostics) writtenSound = writtenSound + event.duration;
            notes[noteCount++] = event.duration;
        }
        exactDurations[timelineCount] =
            (std::uint64_t(std::uint32_t(event.duration.numerator())) << 32) |
            std::uint32_t(event.duration.denominator());
        approximateDurations[timelineCount] = int(std::llround(event.duration.beats() * 16.));
        ++timelineCount;
    }
    if (noteCount != score.count) return Measures{};
    for (int i = 0; i < noteCount; ++i) {
        const int written = score.written.attackToWritten[i];
        const RationalBeat onset = score.written.events[written].onset;
        const RationalBeat next = i + 1 < noteCount ?
            score.written.events[score.written.attackToWritten[i + 1]].onset : score.written.length;
        intervals[i] = next - onset;
    }
    result.npviNotes = nPvi(notes.data(), noteCount);
    result.npviIntervals = nPvi(intervals.data(), noteCount);
    std::array<RationalBeat, kMaxWrittenEvents> fullTimeline{};
    for (int i = 0; i < timelineCount; ++i)
        fullTimeline[i] = score.written.events[i].duration;
    result.npviTimeline = nPvi(fullTimeline.data(), timelineCount);
    if (diagnostics) result.durationEntropy = entropy(exactDurations, timelineCount, false);
    result.approximateEntropy = entropy(approximateDurations, timelineCount, true);

    double barlow = 0., height = 0., approximateHeight = 0.;
    int ratios = 0;
    for (int i = 1; i < noteCount; ++i) {
        const auto& a = notes[i - 1];
        const auto& b = notes[i];
        const std::uint64_t n1 = std::uint64_t(a.numerator()) * b.denominator();
        const std::uint64_t n2 = std::uint64_t(b.numerator()) * a.denominator();
        const std::uint64_t divisor = gcd(n1, n2);
        const std::uint64_t x = n1 / divisor, y = n2 / divisor;
        barlow += integerIndigestibility(std::uint32_t(std::min<std::uint64_t>(x, UINT32_MAX))) +
                  integerIndigestibility(std::uint32_t(std::min<std::uint64_t>(y, UINT32_MAX)));
        height += std::log2(double(x)) + std::log2(double(y));
        if (diagnostics)
            approximateHeight += rhythm::tolerantTenney(
                clampInt(int(std::llround(a.beats() * 4096.)), 1, 65535),
                clampInt(int(std::llround(b.beats() * 4096.)), 1, 65535));
        ++ratios;
    }
    result.barlow = ratios ? barlow / ratios : 0.;
    result.tenney = ratios ? height / ratios : 0.;
    result.approximateTenney = ratios ? approximateHeight / ratios : 0.;

    double depth = 0., depthVariance = 0., excessDepth = 0., tupleComplexity = 0.;
    int leaves = 0, changes = 0, previousDepth = -1;
    for (int i = 0; i < score.gestural.count; ++i) {
        const auto& node = score.gestural.nodes[i];
        if (node.kind == GesturalNodeKind::Note) {
            depth += node.depth;
            depthVariance += double(node.depth) * node.depth;
            ++leaves;
            result.maxDepth = std::max(result.maxDepth, int(node.depth));
            if (previousDepth >= 0 && previousDepth != node.depth) ++changes;
            previousDepth = node.depth;
            const int attacks = node.gesture >= 0 ?
                score.plan.gestures[node.gesture].size : score.count;
            int binaryDepth = 0;
            for (int remaining = std::max(1, attacks) - 1; remaining > 0; remaining >>= 1)
                ++binaryDepth;
            excessDepth += std::max(0, int(node.depth) - 2 - binaryDepth);
        }
        if (node.kind == GesturalNodeKind::Subdivision && node.actual > 2) {
            tupleComplexity += std::min(1., (integerIndigestibility(node.actual) +
                integerIndigestibility(node.normal)) / 20.);
        }
    }
    if (leaves) {
        const double meanDepth = depth / leaves;
        const double variance = std::max(0., depthVariance / leaves - meanDepth * meanDepth);
        result.hierarchy = bounded(.35 * excessDepth / leaves / 4. +
            .2 * std::sqrt(variance) / 3. +
            .2 * changes / std::max(1, leaves - 1) +
            .25 * tupleComplexity / leaves);
    }

    const double entropy = result.approximateEntropy;
    const double contrast = std::min(1., (std::min(1., result.npviNotes / 200.) +
        std::min(1., result.npviIntervals / 200.) + std::min(1., result.npviTimeline / 200.)) / 3.);
    const double tenney = 1. - std::exp(-std::max(0., result.tenney) / 5.);
    const double prime = 1. - std::exp(-std::max(0., result.barlow) / 7.);
    result.mathematical = bounded(.25 * prime + .25 * result.hierarchy +
        .20 * tenney + .15 * entropy + .15 * contrast);
    const double trajectory = std::min(1., std::abs(result.npviIntervals - result.npviNotes) / 100.);
    double alignment = 0.;
    if (score.metric.count) {
        for (int i = 0; i < noteCount; ++i)
            alignment += metricImportanceAt(score, score.written.events[
                score.written.attackToWritten[i]].onset);
        alignment /= noteCount;
    }
    else
        alignment = rhythm::measure(score, false).alignment;
    result.alignment = alignment;
    const auto oldMeasures = rhythm::pulseAndRecurrence(score);
    const double recurrence = oldMeasures.transformedRecurrence;
    const double pulse = oldMeasures.pulseClarity;
    const double balance = oldMeasures.balance;
    const double relationship = score.plan.rhythm.relationship == MetricRelationship::Independent ?
        1. - alignment : alignment;
    const double development = score.plan.rhythm.development == RhythmicDevelopment::Stable ?
        .12 : bounded(.25 + .65 * trajectory + .1 * recurrence);
    result.compositional = bounded(.20 * oldMeasures.recurrence +
        .25 * development + .20 * relationship + .15 * (score.plan.rhythm.construction !=
        TemporalConstruction::Divisive) + .20 * (1. - std::abs(pulse - recurrence)));
    result.overall = bounded(.5 * result.mathematical + .5 * result.compositional);
    result.coherence = bounded(.32 * pulse + .28 * recurrence +
        .20 * balance + .20 * (1. - trajectory));
    result.silence = writtenSilence.beats() / score.length;
    if (scope == MeasureScope::Variation) return result;
    result.occupancy = writtenSound.beats() / score.length;
    result.requestedSilence = targetSilenceFraction(effectiveSpace(score.settings), .5);
    RationalBeat feasibleSilence;
    for (int group = 0; group < score.plan.groups; ++group) {
        const auto& gesture = score.plan.gestures[group];
        const RationalBeat capacity = writtenGroupDuration(score, group) -
            RationalBeat(1, 16) * RationalBeat(gesture.size);
        if (capacity >= RationalBeat(1, 16))
            feasibleSilence = feasibleSilence + capacity;
    }
    if (score.settings.density <= -10. || score.count == 1)
        feasibleSilence = RationalBeat();
    result.feasibleSilence = std::max(0., feasibleSilence.beats() / score.length);
    result.targetSilence = std::min(result.requestedSilence, result.feasibleSilence);
    result.silenceAdapted = result.targetSilence + 1e-9 < result.requestedSilence;
    double localDurationWeighted = 0., localAttackWeighted = 0.;
    double localGestureMean = 0., targetDurationWeighted = 0., targetAttackWeighted = 0.;
    double targetGestureMean = 0.;
    for (int group = 0; group < score.plan.groups; ++group) {
        const auto& gesture = score.plan.gestures[group];
        int localTimelineCount = 0;
        std::array<RationalBeat, kMaxWrittenEvents> localTimeline;
        for (int i = 0; i < score.written.count; ++i)
            if (score.written.events[i].gesture == group)
                localTimeline[localTimelineCount++] = score.written.events[i].duration;
        const double localComplexity = bounded(.4 * normalizedNpvI(
                notes.data() + gesture.first, gesture.size) +
            .3 * normalizedNpvI(intervals.data() + gesture.first, gesture.size) +
            .3 * normalizedNpvI(localTimeline.data(), localTimelineCount));
        result.localComplexityMaximum = std::max(result.localComplexityMaximum, localComplexity);
        const double duration = writtenGroupDuration(score, group).beats();
        const double target = localComplexityTarget(score.plan.rhythm,
            (score.events[gesture.first].onset + duration / 2.) / score.length);
        localDurationWeighted += duration * localComplexity;
        localAttackWeighted += gesture.size * localComplexity;
        localGestureMean += localComplexity;
        targetDurationWeighted += duration * target;
        targetAttackWeighted += gesture.size * target;
        targetGestureMean += target;
    }
    result.localComplexity = .4 * localDurationWeighted / score.length +
        .3 * localAttackWeighted / score.count +
        .3 * localGestureMean / score.plan.groups;
    result.localComplexityTarget = .4 * targetDurationWeighted / score.length +
        .3 * targetAttackWeighted / score.count +
        .3 * targetGestureMean / score.plan.groups;
    return result;
}

double selectionScore(const Score& score, const Measures& measures) {
    const double complexityError = std::abs(measures.overall - score.plan.rhythm.targetComplexity);
    const double localComplexityError = std::abs(measures.localComplexity -
        measures.localComplexityTarget);
    const double localCeilingPenalty = std::max(0., measures.localComplexityMaximum -
        score.plan.rhythm.localComplexityCeiling);
    const double coherenceThreshold = .22 + .18 * score.plan.rhythm.targetComplexity;
    const double coherenceDeficit = std::max(0., coherenceThreshold - measures.coherence);
    const double attachment = bounded(score.settings.character.metricAttachment);
    const double attachmentError = std::abs(measures.alignment - (.25 + .45 * attachment));
    const double silenceError = std::abs(measures.silence - measures.targetSilence);
    const double stochasticTieBreak = 0.;
    return -1.1 * complexityError - .45 * localComplexityError - .7 * localCeilingPenalty -
        .9 * coherenceDeficit - 1.4 * attachment * attachmentError -
        .3 * silenceError + .08 * (measures.coherence >= coherenceThreshold) + stochasticTieBreak;
}

}
}
