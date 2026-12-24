#include "../src/motive_r5b.hpp"

#include <cassert>
#include <cmath>
#include <iostream>
#include <memory>

using namespace motive;

namespace {

bool close(double a, double b, double tolerance = 1e-4) {
    return std::abs(a - b) <= tolerance;
}

void mathematicalMeasures() {
    const double expected[] = {0., 1., 2.6666666667, 2., 6.4, 3.6666666667,
        10.2857142857, 3., 5.3333333333, 7.4, 18.1818181818, 4.6666666667,
        22.1538461538, 4.};
    const unsigned values[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 16};
    for (unsigned i = 0; i < sizeof(values) / sizeof(values[0]); ++i)
        assert(close(r5b::integerIndigestibility(values[i]), expected[i]));
    assert(close(r5b::tenneyHeight(RationalBeat(1, 2), RationalBeat(1, 3)),
                 std::log2(6.)));
    assert(close(r5b::tenneyHeight(RationalBeat(2, 4), RationalBeat(2, 6)),
                 r5b::tenneyHeight(RationalBeat(1, 2), RationalBeat(1, 3))));
    RationalBeat equal[] = {RationalBeat(1), RationalBeat(1), RationalBeat(1), RationalBeat(1)};
    RationalBeat alternating[] = {RationalBeat(1), RationalBeat(2), RationalBeat(1), RationalBeat(2)};
    RationalBeat wide[] = {RationalBeat(1), RationalBeat(3), RationalBeat(1), RationalBeat(3)};
    assert(close(r5b::nPvi(equal, 4), 0.));
    assert(close(r5b::nPvi(alternating, 4), 66.6666667));
    assert(close(r5b::nPvi(wide, 4), 100.));
    assert(close(r5b::nPvi(equal, 1), 0.));
}

void generatedTimelineAndSpace() {
    Settings settings;
    settings.length = 4.;
    settings.density = 10.;
    settings.complexity = 6.;
    settings.character.metricAttachment = .6;
    double noSpace = 0., highSpace = 0.;
    int diverseConstructions = 0, diverseRelationships = 0, diverseDevelopments = 0;
    int diverseTrajectories = 0;
    bool nonLegacyDuration = false;
    bool nestedGesturalStructure = false;
    for (unsigned seed = 1; seed <= 240; ++seed) {
        Engine engine(seed * 2654435761u);
        settings.character.space = 0.;
        engine.reset(settings);
        const Score& dry = engine.base;
        assert(validScore(dry) && validWrittenTimeline(dry));
        assert(dry.count == 16);
        assert(dry.written.events[0].kind == WrittenEventKind::Note);
        assert(dry.written.events[0].onset == RationalBeat());
        for (int i = 0; i < dry.written.count; ++i)
            assert(dry.written.events[i].kind == WrittenEventKind::Note);
        const auto dryMeasure = r5b::measure(dry);
        assert(close(dryMeasure.silence, 0.));
        assert(dryMeasure.occupancy == 1.);
        noSpace += dryMeasure.silence;

        settings.character.space = 1.;
        engine.reset(settings);
        const Score& spaced = engine.base;
        assert(validScore(spaced) && validWrittenTimeline(spaced));
        assert(spaced.count == 16);
        const auto spacedMeasure = r5b::measure(spaced);
        assert(spacedMeasure.rests > 0);
        assert(spacedMeasure.silence > 0.);
        assert(close(spacedMeasure.silence + spacedMeasure.occupancy, 1.));
        assert(spacedMeasure.silence <= spacedMeasure.feasibleSilence + 1e-9);
        highSpace += spacedMeasure.silence;
        for (int i = 0; i < spaced.count; ++i) {
            int tick = 0;
            const auto& written = spaced.written.events[spaced.written.attackToWritten[i]];
            nonLegacyDuration |= !written.duration.legacyTicks(tick);
        }
        diverseConstructions |= 1 << int(spaced.plan.rhythm.construction);
        diverseRelationships |= 1 << int(spaced.plan.rhythm.relationship);
        diverseDevelopments |= 1 << int(spaced.plan.rhythm.development);
        diverseTrajectories |= 1 << int(spaced.plan.rhythm.complexityTrajectory);
        assert(spaced.plan.rhythm.targetComplexity >= 0. &&
               spaced.plan.rhythm.targetComplexity <= .9);
        assert(spaced.plan.rhythm.localComplexityCeiling >=
               spaced.plan.rhythm.targetComplexity);
        assert(spaced.metric.count > 1 && validMetricStructure(spaced));
        assert(spaced.gestural.count > spaced.count && validGesturalStructure(spaced));
        nestedGesturalStructure |= spaced.gestural.count >
            1 + spaced.plan.groups + spaced.written.count;
        assert(spacedMeasure.overall >= 0. && spacedMeasure.overall <= 1.);
        assert(spacedMeasure.coherence >= 0. && spacedMeasure.coherence <= 1.);
    }
    assert(noSpace == 0.);
    assert(highSpace / 240. > .25);
    assert(nonLegacyDuration);
    // R6: rhythmic labels describe what was composed rather than being drawn independently,
    // so every label value need not occur at one setting (R5b required all of them). Several
    // distinct temporal constructions must still be realized at this setting.
    int constructions = 0;
    for (int bit = 0; bit < int(TemporalConstruction::Count); ++bit)
        constructions += (diverseConstructions >> bit) & 1;
    assert(constructions >= 3);
    (void)diverseRelationships;
    (void)diverseDevelopments;
    (void)diverseTrajectories;
    assert(nestedGesturalStructure);

    Settings sparse;
    sparse.length = 4.;
    sparse.density = -10.;
    sparse.complexity = 10.;
    sparse.character.space = 1.;
    for (unsigned seed = 1; seed <= 30; ++seed) {
        Engine engine(seed * 97u);
        engine.reset(sparse);
        assert(engine.base.count == 1);
        assert(engine.base.written.count == 1);
        assert(engine.base.written.events[0].kind == WrittenEventKind::Note);
        assert(engine.base.written.events[0].duration == RationalBeat(4));
    }

    // R6.1 supersedes R5b: written rests are suppressed at or below -6 V Complexity (Space's
    // influence returns above it), so high Space at -10 V now yields continuous material.
    Settings lowComplexity;
    lowComplexity.length = 4.;
    lowComplexity.density = 0.;
    lowComplexity.complexity = -10.;
    lowComplexity.character.space = .8;
    bool lowComplexityRest = false;
    for (unsigned seed = 1; seed <= 80 && !lowComplexityRest; ++seed) {
        Engine engine(seed * 131u);
        engine.reset(lowComplexity);
        for (int i = 0; i < engine.base.written.count; ++i)
            lowComplexityRest |= engine.base.written.events[i].kind == WrittenEventKind::Rest;
    }
    assert(!lowComplexityRest);
    lowComplexity.complexity = -4.;
    for (unsigned seed = 1; seed <= 80 && !lowComplexityRest; ++seed) {
        Engine engine(seed * 131u);
        engine.reset(lowComplexity);
        for (int i = 0; i < engine.base.written.count; ++i)
            lowComplexityRest |= engine.base.written.events[i].kind == WrittenEventKind::Rest;
    }
    assert(lowComplexityRest);

    Settings maximum;
    maximum.length = 16.;
    maximum.density = 10.;
    maximum.complexity = 10.;
    maximum.character.space = 1.;
    bool subdividedMetricTree = false;
    for (unsigned seed = 1; seed <= 30; ++seed) {
        Engine engine(seed * 65537u);
        engine.reset(maximum);
        assert(validScore(engine.base));
        assert(validMetricStructure(engine.base));
        assert(validGesturalStructure(engine.base));
        assert(engine.base.metric.count <= kMaxMetricNodes);
        assert(engine.base.gestural.count <= kMaxGesturalNodes);
        for (int i = 0; i < engine.base.metric.count; ++i)
            subdividedMetricTree |= engine.base.metric.nodes[i].depth >= 3;
    }
    assert(subdividedMetricTree);
}

void hierarchyAndAttachment() {
    Settings settings;
    settings.length = 7.5;
    settings.density = 0.;
    settings.complexity = 4.;
    int reinforceAtHigh = 0, reinforceAtLow = 0, highSamples = 0, lowSamples = 0;
    bool distinctMeters = false;
    MetricStructure firstTree;
    for (unsigned seed = 1; seed <= 240; ++seed) {
        Engine high(seed * 747796405u);
        settings.character.metricAttachment = 1.;
        high.reset(settings);
        assert(validMetricStructure(high.base));
        ++highSamples;
        reinforceAtHigh += high.base.plan.rhythm.relationship == MetricRelationship::Reinforcing;
        Engine low(seed * 747796405u);
        settings.character.metricAttachment = 0.;
        low.reset(settings);
        assert(validMetricStructure(low.base));
        ++lowSamples;
        reinforceAtLow += low.base.plan.rhythm.relationship == MetricRelationship::Reinforcing;
        if (seed == 1) {
            firstTree = high.base.metric;
            Score repeated = high.base;
            assert(buildMetricStructure(repeated, false));
            assert(repeated.metric == firstTree);
        }
        else
            distinctMeters |= !(high.base.metric == firstTree);
    }
    assert(reinforceAtHigh > reinforceAtLow);
    assert(highSamples == lowSamples);
    assert(distinctMeters);
}

void boundedRationalSilenceAllocation() {
    Settings settings;
    settings.length = 16.;
    settings.density = -6.;
    settings.complexity = 2.;
    settings.character.metricAttachment = 1.;
    settings.character.space = .6;
    Engine engine(1283678488u);
    engine.reset(settings);
    assert(validScore(engine.base));
    assert(engine.base.written.length == RationalBeat(16));
    // The attack count may fall anywhere in the Density budget; R5b's assertion of the exact
    // target held only for this seed's draw.
    assert(engine.base.count >= engine.base.budget.minimum &&
           engine.base.count <= engine.base.budget.maximum);
    for (int i = 0; i < engine.base.written.count; ++i) {
        const auto& event = engine.base.written.events[i];
        assert(event.duration >= RationalBeat(1, 16));
        assert(event.onset + event.duration <= engine.base.written.length);
    }
}

void metricAttachmentControlsOnsetPlacement() {
    Settings settings;
    settings.length = 4.;
    settings.density = 0.;
    settings.complexity = -10.;
    settings.character.space = 0.;
    double attachedAlignment = 0., independentAlignment = 0.;
    int matched = 0;
    for (unsigned seed = 1; seed <= 5000 && matched < 100; ++seed) {
        settings.character.metricAttachment = 1.;
        std::unique_ptr<Engine> attached(new Engine(seed * 2654435761u));
        attached->reset(settings);
        settings.character.metricAttachment = 0.;
        std::unique_ptr<Engine> independent(new Engine(seed * 2654435761u));
        independent->reset(settings);
        if (attached->base.count != 9 || independent->base.count != 9)
            continue;
        attachedAlignment += r5b::measure(attached->base).alignment;
        independentAlignment += r5b::measure(independent->base).alignment;
        ++matched;
    }
    assert(matched == 100);
    assert(attachedAlignment / matched > independentAlignment / matched + .05);
}

void metricAttachmentPreservesOnsetsWithSpace() {
    Settings settings;
    settings.length = 4.;
    settings.density = 0.;
    settings.complexity = 2.;
    settings.character.metricAttachment = 1.;
    settings.character.space = .3;
    double attachedAlignment = 0., independentAlignment = 0.;
    int withRests = 0, matched = 0;
    for (unsigned seed = 1; seed <= 120; ++seed) {
        Engine engine(seed * 2246822519u);
        engine.reset(settings);
        const Score& score = engine.base;
        assert(validScore(score));
        bool hasRest = false;
        for (int i = 0; i < score.written.count; ++i)
            hasRest |= score.written.events[i].kind == WrittenEventKind::Rest;
        withRests += hasRest;
        assert(score.written.events[0].onset == RationalBeat());
        settings.character.metricAttachment = 0.;
        Engine independent(seed * 2246822519u);
        independent.reset(settings);
        settings.character.metricAttachment = 1.;
        if (score.count != independent.base.count) continue;
        attachedAlignment += r5b::measure(score).alignment;
        independentAlignment += r5b::measure(independent.base).alignment;
        ++matched;
    }
    assert(withRests > 0);
    assert(matched >= 30);
    assert(attachedAlignment / matched > independentAlignment / matched + .03);
}

}

int main() {
    mathematicalMeasures();
    generatedTimelineAndSpace();
    hierarchyAndAttachment();
    boundedRationalSilenceAllocation();
    metricAttachmentControlsOnsetPlacement();
    metricAttachmentPreservesOnsetsWithSpace();
    std::cout << "R5b mathematical, hierarchy, rational-time, and written-space tests passed.\n";
}
