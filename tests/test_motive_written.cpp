#include "../src/motive.hpp"

#include <cassert>
#include <iostream>

using namespace motive;

static void put(WrittenTimeline& timeline, int index, WrittenEventKind kind,
                RationalBeat onset, RationalBeat duration, int attack) {
    auto& event = timeline.events[index];
    event.kind = kind;
    event.onset = onset;
    event.duration = duration;
    event.attack = std::int16_t(attack);
    event.gesture = 0;
}

static Score fixture() {
    Score score;
    score.count = 4;
    score.plan.groups = 1;
    score.plan.gestures[0].size = 4;
    auto& timeline = score.written;
    timeline.length = RationalBeat(4);
    timeline.count = 6;
    put(timeline, 0, WrittenEventKind::Note, RationalBeat(0), RationalBeat(1, 2), 0);
    put(timeline, 1, WrittenEventKind::Rest, RationalBeat(1, 2), RationalBeat(1, 2), -1);
    put(timeline, 2, WrittenEventKind::Note, RationalBeat(1), RationalBeat(1), 1);
    put(timeline, 3, WrittenEventKind::Note, RationalBeat(2), RationalBeat(1, 2), 2);
    put(timeline, 4, WrittenEventKind::Rest, RationalBeat(5, 2), RationalBeat(1, 2), -1);
    put(timeline, 5, WrittenEventKind::Note, RationalBeat(3), RationalBeat(1), 3);
    return score;
}

static void playback() {
    Score score = fixture();
    assert(compileWrittenTimeline(score));
    Engine engine(42);
    engine.commit(score);
    for (int i = 0; i < engine.base.count; ++i) {
        auto& event = engine.base.interpretation.events[i];
        event.articulation = Articulation::Legato;
        event.gapFraction = event.gapSeconds = 0.f;
    }
    engine.rendering.forceRetrigger = true;
    engine.rendering.minimumGapSeconds = .1;
    engine.start(0., 60.);
    assert(engine.noteOn && engine.gate);
    assert(engine.performance == engine.base);
    double pitch = engine.pitch, velocity = engine.velocity;
    for (int step = 1; step <= 400; ++step) {
        engine.advance(60., 100.);
        bool expectedGate = step < 50 || (step >= 100 && step < 190) ||
                            (step >= 200 && step < 250) ||
                            (step >= 300 && step < 400);
        assert(engine.gate == expectedGate);
        assert(engine.noteOn == (step == 100 || step == 200 || step == 300));
        if ((step >= 50 && step < 100) || (step >= 250 && step < 300)) {
            assert(engine.pitch == pitch && engine.velocity == velocity);
            assert(engine.playing && !engine.end && engine.resting && engine.currentEvent() == -1);
        }
        else if (engine.noteOn) {
            pitch = engine.pitch;
            velocity = engine.velocity;
        }
        assert(engine.end == (step == 400));
    }
    const Score committed = engine.base;
    for (double amount : {.1, .5, .9}) {
        engine.start(amount, 60.);
        assert(engine.base == committed);
        // R5c: variation may transform rhythm and silence, but never the committed frame.
        assert(engine.performance.written.length == committed.written.length);
        assert(engine.performance.metric == committed.metric);
        assert(validWrittenTimeline(engine.performance));
        assert(validScore(engine.performance));
    }

    score.written.events[5].duration = RationalBeat(1, 2);
    score.written.count = 7;
    put(score.written, 6, WrittenEventKind::Rest, RationalBeat(7, 2), RationalBeat(1, 2), -1);
    assert(compileWrittenTimeline(score));
    engine.commit(score);
    engine.start(0., 60.);
    for (int step = 1; step <= 400; ++step) {
        engine.advance(60., 100.);
        if (step >= 350 && step < 400)
            assert(!engine.gate && !engine.noteOn && engine.playing && !engine.end);
        assert(engine.end == (step == 400));
    }
}

static void preserveRationalVariation() {
    Score score;
    score.length = score.settings.length = 1.;
    score.count = 5;
    score.plan.groups = 1;
    score.plan.gestures[0].size = score.count;
    score.written.length = RationalBeat(1);
    score.written.count = score.count;
    for (int i = 0; i < score.count; ++i)
        put(score.written, i, WrittenEventKind::Note, RationalBeat(i, 5), RationalBeat(1, 5), i);
    assert(compileWrittenTimeline(score));
    int rationalKept = 0;
    for (unsigned seed = 1; seed <= 30; ++seed) {
        Engine engine(seed * 2654435761u);
        engine.commit(score);
        const Score committed = engine.base;
        for (double amount : {.1, .5, .9}) {
            engine.start(amount, 60.);
            const Score& varied = engine.performance;
            assert(engine.base == committed);
            assert(varied.written.length == committed.written.length);
            assert(validWrittenTimeline(varied));
            assert(validScore(varied));
            bool nonLegacy = false;
            for (int i = 0; i < varied.count; ++i) {
                const auto& written = varied.written.events[varied.written.attackToWritten[i]];
                assert(varied.events[i].onset == written.onset.beats());
                int ticks = 0;
                nonLegacy |= !written.onset.legacyTicks(ticks);
            }
            // Quintuplet material is transformed exactly, never quantized to the legacy grid.
            rationalKept += nonLegacy;
        }
    }
    assert(rationalKept > 0);
}

static void variationKeepsCommittedMeter() {
    Settings settings;
    settings.length = 7.5;
    settings.density = 0.;
    settings.complexity = 6.;
    settings.character.metricAttachment = .35;
    settings.character.space = .4;
    int lowTotal = 0, lowKept = 0;
    for (unsigned seed = 1; seed <= 24; ++seed) {
        Engine engine(seed * 747796405u);
        engine.reset(settings);
        const Score committed = engine.base;
        const std::uint32_t initialRng = engine.rng.state;
        engine.start(0.);
        assert(engine.rng.state == initialRng);
        assert(engine.performance == committed);
        for (double amount : {.1, .25, .5, .75, .9, 1.}) {
            engine.start(amount);
            assert(engine.base == committed);
            assert(engine.performance.metric == committed.metric);
            assert(engine.performance.plan.rhythm.hierarchy ==
                   committed.plan.rhythm.hierarchy);
            assert(engine.performance.plan.rhythm.metricSeed ==
                   committed.plan.rhythm.metricSeed);
            if (amount < 1.) {
                assert(validMelodicSkeleton(engine.performance));
                if (amount <= .25)
                    for (int i = 0; i < committed.plan.skeletonCount; ++i) {
                        const auto& note = committed.plan.skeleton[i];
                        ++lowTotal;
                        for (int j = 0; j < engine.performance.plan.skeletonCount; ++j) {
                            const auto& kept = engine.performance.plan.skeleton[j];
                            if (kept.function == note.function && kept.degree == note.degree) {
                                ++lowKept;
                                break;
                            }
                        }
                    }
            }
            assert(engine.performance.count >= committed.budget.minimum);
            assert(engine.performance.count <= committed.budget.maximum);
            assert(engine.performance.length == committed.length);
            assert(engine.performance.written.events[0].onset == RationalBeat());
            assert(validScore(engine.performance));
        }
    }
    // Low Variation preserves almost all structural functions and pitches (spec section 22).
    assert(lowTotal > 0 && lowKept >= .85 * lowTotal);
}

static void staccatoBeforeRest() {
    Score score = fixture();
    score.count = 2;
    score.written.length = RationalBeat(4);
    score.written.count = 3;
    put(score.written, 0, WrittenEventKind::Note, RationalBeat(0), RationalBeat(1, 2), 0);
    put(score.written, 1, WrittenEventKind::Rest, RationalBeat(1, 2), RationalBeat(3, 2), -1);
    put(score.written, 2, WrittenEventKind::Note, RationalBeat(2), RationalBeat(2), 1);
    assert(compileWrittenTimeline(score));

    Engine engine(42);
    engine.commit(score);
    auto& first = engine.base.interpretation.events[0];
    first.articulation = Articulation::Staccato;
    first.gapFraction = .4f;
    first.gapSeconds = 0.f;
    auto& second = engine.base.interpretation.events[1];
    second.articulation = Articulation::Legato;
    second.gapFraction = second.gapSeconds = 0.f;
    engine.start(0., 60.);
    assert(engine.gate && engine.noteOn);
    const double pitch = engine.pitch;
    const double velocity = engine.velocity;
    for (int step = 1; step <= 400; ++step) {
        engine.advance(60., 100.);
        assert(engine.gate == (step < 30 || (step >= 200 && step < 400)));
        assert(engine.noteOn == (step == 200));
        assert(engine.resting == (step >= 50 && step < 200));
        if (step < 200)
            assert(engine.pitch == pitch && engine.velocity == velocity);
        assert(engine.end == (step == 400));
    }
}

static void expressiveTimingAroundRests() {
    Score score;
    score.count = 5;
    score.plan.groups = 1;
    score.plan.gestures[0].size = score.count;
    score.written.length = RationalBeat(4);
    score.written.count = 6;
    put(score.written, 0, WrittenEventKind::Note, RationalBeat(0), RationalBeat(1, 2), 0);
    put(score.written, 1, WrittenEventKind::Note, RationalBeat(1, 2), RationalBeat(1, 2), 1);
    put(score.written, 2, WrittenEventKind::Note, RationalBeat(1), RationalBeat(1, 2), 2);
    put(score.written, 3, WrittenEventKind::Rest, RationalBeat(3, 2), RationalBeat(1, 2), -1);
    put(score.written, 4, WrittenEventKind::Note, RationalBeat(2), RationalBeat(1, 2), 3);
    put(score.written, 5, WrittenEventKind::Note, RationalBeat(5, 2), RationalBeat(3, 2), 4);
    assert(compileWrittenTimeline(score));

    Engine engine(42);
    engine.commit(score);
    const auto& timing = engine.base.interpretation;
    assert(timing.events[0].onset == 0.);
    assert(timing.events[3].onset == 2.);
    assert(timing.events[1].onset > timing.events[0].onset);
    assert(timing.events[2].onset > timing.events[1].onset);
    assert(timing.events[2].onset < 1.5);
    assert(timing.events[4].onset > timing.events[3].onset);
    assert(timing.events[4].onset < 4.);
    assert(timing.events[1].onset != .5 || timing.events[2].onset != 1. ||
           timing.events[4].onset != 2.5);

    engine.rendering.rubato = 1.5;
    engine.start(.7, 60.);
    assert(engine.performance.interpretation.events[0].onset == 0.);
    assert(engine.performance.interpretation.events[3].onset == 2.);
    assert(engine.performance.interpretation.events[2].onset < 1.5);
    assert(engine.performance.interpretation.events[4].onset < 4.);
    assert(validPerformance(engine.performance));

    assert(performedNoteEnd(engine.performance, 2) == 1.5);
    assert(performedNoteEnd(engine.performance, 1) ==
           engine.performance.interpretation.events[2].onset);
    for (int sample = 1; sample < 200; ++sample) {
        engine.advance(60., 100.);
        if (engine.currentEvent() == 2)
            assert(engine.scorePosition() < 1.5);
        if (sample >= 150) {
            assert(engine.resting);
            assert(engine.scorePosition() == engine.position);
        }
    }
}

static void explicitRestAndSeptupletFixtures() {
    {
        Score grouped;
        grouped.count = 2;
        grouped.plan.groups = 1;
        grouped.plan.gestures[0].size = 2;
        grouped.written.length = RationalBeat(4);
        grouped.written.count = 3;
        put(grouped.written, 0, WrittenEventKind::Note, RationalBeat(0), RationalBeat(1), 0);
        put(grouped.written, 1, WrittenEventKind::Rest, RationalBeat(1), RationalBeat(1), -1);
        put(grouped.written, 2, WrittenEventKind::Note, RationalBeat(2), RationalBeat(2), 1);
        Engine groupedEngine(21);
        groupedEngine.commit(grouped);
        assert(metricBoundaryAt(groupedEngine.base, RationalBeat(1)));
        assert(metricBoundaryAt(groupedEngine.base, RationalBeat(2)));
        assert(groupedEngine.base.written.events[1].kind == WrittenEventKind::Rest);
        assert(groupedEngine.base.gestural.nodes[
            groupedEngine.base.written.events[1].hierarchy].attacks == 0);
    }

    {
        Score crossing;
        crossing.count = 2;
        crossing.plan.groups = 1;
        crossing.plan.gestures[0].size = 2;
        crossing.written.length = RationalBeat(4);
        crossing.written.count = 3;
        put(crossing.written, 0, WrittenEventKind::Note, RationalBeat(0), RationalBeat(3, 2), 0);
        put(crossing.written, 1, WrittenEventKind::Rest, RationalBeat(3, 2), RationalBeat(1, 2), -1);
        put(crossing.written, 2, WrittenEventKind::Note, RationalBeat(2), RationalBeat(2), 1);
        Engine crossingEngine(22);
        crossingEngine.commit(crossing);
        assert(metricBoundaryAt(crossingEngine.base, RationalBeat(1)));
        assert(crossingEngine.base.written.events[0].onset == RationalBeat(0));
        assert(crossingEngine.base.written.events[0].duration == RationalBeat(3, 2));
        assert(crossingEngine.base.written.events[1].onset == RationalBeat(3, 2));
    }

    Score septuplet;
    septuplet.length = septuplet.settings.length = 1.;
    septuplet.count = 7;
    septuplet.plan.groups = 1;
    septuplet.plan.gestures[0].size = septuplet.count;
    septuplet.written.length = RationalBeat(1);
    septuplet.written.count = septuplet.count;
    for (int i = 0; i < septuplet.count; ++i)
        put(septuplet.written, i, WrittenEventKind::Note, RationalBeat(i, 7),
            RationalBeat(1, 7), i);
    assert(compileWrittenTimeline(septuplet));
    assert(buildMetricStructure(septuplet, false));
    auto& tree = septuplet.gestural;
    tree.count = 9;
    tree.nodes[0].endWritten = 7;
    tree.nodes[0].attacks = 7;
    tree.nodes[0].firstChild = 1;
    auto& group = tree.nodes[1];
    group.parent = 0;
    group.depth = 1;
    group.firstWritten = 0;
    group.endWritten = 7;
    group.attacks = 7;
    group.firstChild = 2;
    group.kind = GesturalNodeKind::Subdivision;
    group.actual = 7;
    group.normal = 4;
    group.nominalUnit = RationalBeat(1, 4);
    for (int i = 0; i < 7; ++i) {
        auto& leaf = tree.nodes[2 + i];
        leaf.parent = 1;
        leaf.depth = 2;
        leaf.firstWritten = i;
        leaf.endWritten = i + 1;
        leaf.attacks = 1;
        leaf.gesture = 0;
        leaf.kind = GesturalNodeKind::Note;
        leaf.nextSibling = i == 6 ? -1 : 3 + i;
        septuplet.written.events[i].hierarchy = 2 + i;
    }
    assert(validGesturalStructure(septuplet));
}

static void hierarchy() {
    Score score = fixture();
    assert(compileWrittenTimeline(score));
    Engine engine(42);
    engine.commit(score);
    const Score& base = engine.base;
    assert(validMetricStructure(base) && validGesturalStructure(base));
    assert(metricBoundaryAt(base, RationalBeat(1, 2)));
    assert(!metricBoundaryAt(base, RationalBeat(1, 5)));
    assert(metricImportanceAt(base, RationalBeat(0)) == 1.);
    assert(metricContaining(base, RationalBeat(3, 4)) >= 0);
    RationalBeat distance;
    assert(distanceToMetricBoundary(base, RationalBeat(1, 5), distance));
    assert(distance == RationalBeat(3, 10));
    for (int i = 0; i < base.written.count; ++i) {
        int leaf = base.written.events[i].hierarchy;
        assert(leaf >= 0 && leaf < base.gestural.count);
        assert(base.gestural.nodes[leaf].attacks ==
               (base.written.events[i].kind == WrittenEventKind::Note));
    }
    Score ternary = base;
    ternary.plan.rhythm.hierarchy = MetricHierarchy::Ternary;
    assert(buildMetricStructure(ternary, false));
    assert(metricBoundaryAt(ternary, RationalBeat(1, 3)));
    assert(!metricBoundaryAt(ternary, RationalBeat(1, 2)));
    ternary.plan.rhythm.hierarchy = MetricHierarchy::Mixed;
    assert(buildMetricStructure(ternary, false));
    assert(metricBoundaryAt(ternary, RationalBeat(1, 2)));
    assert(metricBoundaryAt(ternary, RationalBeat(4, 3)));

    for (double length : {3.5, 5.5, 7.5}) {
        Settings settings;
        settings.length = length;
        settings.complexity = 10.;
        engine.reset(settings);
        assert(validMetricStructure(engine.base));
        assert(engine.base.metric.nodes[0].duration == RationalBeat(int(length * 2), 2));
    }
    const auto checkMetric = [&](double length, MetricHierarchy hierarchy,
                                 std::initializer_list<RationalBeat> boundaries) {
        Settings settings;
        settings.length = length;
        Engine generated(42);
        generated.reset(settings);
        generated.base.plan.rhythm.hierarchy = hierarchy;
        assert(buildMetricStructure(generated.base, false));
        for (const auto& boundary : boundaries)
            assert(metricBoundaryAt(generated.base, boundary));
        const auto& tree = generated.base.metric;
        for (int i = 0; i < tree.count; ++i) {
            const auto& node = tree.nodes[i];
            if (node.firstChild >= 0) continue;
            const auto middle = node.onset + node.duration / RationalBeat(2);
            assert(metricContaining(generated.base, middle) == i);
            assert(metricImportanceAt(generated.base, middle) == .42 * node.importance);
            double strongest = 0.;
            for (int j = 0; j < tree.count; ++j)
                if (tree.nodes[j].onset == node.onset)
                    strongest = std::max(strongest, double(tree.nodes[j].importance));
            assert(metricImportanceAt(generated.base, node.onset) == strongest);
        }
        assert(metricContaining(generated.base, generated.base.written.length) == -1);
    };
    checkMetric(7.5, MetricHierarchy::Additive223,
                {RationalBeat(2), RationalBeat(4), RationalBeat(6)});
    checkMetric(7.5, MetricHierarchy::Additive232,
                {RationalBeat(2), RationalBeat(5), RationalBeat(7)});
    checkMetric(7.5, MetricHierarchy::Additive322,
                {RationalBeat(3), RationalBeat(5), RationalBeat(7)});
    checkMetric(3.5, MetricHierarchy::Additive34, {RationalBeat(3)});
    checkMetric(5.5, MetricHierarchy::Additive43, {RationalBeat(4)});
    bool retained = false;
    Settings settings;
    settings.length = 4.;
    settings.complexity = 10.;
    for (unsigned seed = 1; seed <= 300 && !retained; ++seed) {
        Engine generated(seed * 2654435761u);
        generated.reset(settings);
        assert(validMetricStructure(generated.base) && validGesturalStructure(generated.base));
        retained = !generated.base.gestural.inferred;
    }
    assert(retained);

    Score nested;
    nested.length = nested.settings.length = 1.;
    nested.count = 7;
    nested.plan.groups = 1;
    nested.plan.gestures[0].size = 7;
    nested.written.length = RationalBeat(1);
    nested.written.count = 7;
    RationalBeat cursor;
    for (int i = 0; i < nested.count; ++i) {
        RationalBeat duration = i < 2 ? RationalBeat(1, 3) : RationalBeat(1, 15);
        put(nested.written, i, WrittenEventKind::Note, cursor, duration, i);
        cursor = cursor + duration;
    }
    assert(compileWrittenTimeline(nested));
    assert(buildMetricStructure(nested, false));
    auto& tree = nested.gestural;
    tree.count = 10;
    tree.nodes[0].endWritten = 7;
    tree.nodes[0].attacks = 7;
    tree.nodes[0].firstChild = 1;
    auto& triplet = tree.nodes[1];
    triplet.parent = 0;
    triplet.depth = 1;
    triplet.firstChild = 2;
    triplet.endWritten = 7;
    triplet.attacks = 7;
    triplet.kind = GesturalNodeKind::Subdivision;
    triplet.actual = 3;
    triplet.normal = 2;
    triplet.nominalUnit = RationalBeat(1, 2);
    for (int i = 0; i < 2; ++i) {
        auto& leaf = tree.nodes[2 + i];
        leaf.parent = 1;
        leaf.depth = 2;
        leaf.firstWritten = i;
        leaf.endWritten = i + 1;
        leaf.attacks = 1;
        leaf.kind = GesturalNodeKind::Note;
        leaf.nextSibling = 3 + i;
        nested.written.events[i].hierarchy = 2 + i;
    }
    auto& quintuplet = tree.nodes[4];
    quintuplet.parent = 1;
    quintuplet.depth = 2;
    quintuplet.firstChild = 5;
    quintuplet.firstWritten = 2;
    quintuplet.endWritten = 7;
    quintuplet.attacks = 5;
    quintuplet.kind = GesturalNodeKind::Subdivision;
    quintuplet.actual = 5;
    quintuplet.normal = 4;
    quintuplet.nominalUnit = RationalBeat(1, 12);
    for (int i = 0; i < 5; ++i) {
        auto& leaf = tree.nodes[5 + i];
        leaf.parent = 4;
        leaf.depth = 3;
        leaf.firstWritten = 2 + i;
        leaf.endWritten = 3 + i;
        leaf.attacks = 1;
        leaf.kind = GesturalNodeKind::Note;
        leaf.nextSibling = i == 4 ? -1 : 6 + i;
        nested.written.events[2 + i].hierarchy = 5 + i;
    }
    assert(validGesturalStructure(nested));
    Score invalid = nested;
    invalid.gestural.nodes[4].parent = 4;
    assert(!validGesturalStructure(invalid));
    invalid = nested;
    invalid.gestural.nodes[5].nextSibling = 5;
    assert(!validGesturalStructure(invalid));
    invalid = nested;
    invalid.gestural.nodes[4].normal = 3;
    assert(!validGesturalStructure(invalid));
    invalid = nested;
    invalid.metric.nodes[1].duration = RationalBeat(1, 3);
    assert(!validMetricStructure(invalid));
}

static void contrastingHierarchies() {
    const auto check = [](const RationalBeat& length,
                          std::initializer_list<std::initializer_list<int>> groups) {
        Score score;
        score.length = score.settings.length = length.beats();
        score.written.length = length;
        auto& metric = score.metric;
        metric.count = 1;
        metric.nodes[0].duration = length;
        metric.nodes[0].importance = 1.f;
        int previousGroup = -1;
        RationalBeat cursor;
        for (const auto& parts : groups) {
            const int index = metric.count++;
            auto& group = metric.nodes[index];
            group.parent = 0;
            group.depth = 1;
            group.onset = cursor;
            if (previousGroup < 0) metric.nodes[0].firstChild = index;
            else metric.nodes[previousGroup].nextSibling = index;
            previousGroup = index;
            int previousPart = -1;
            for (int eighths : parts) {
                const int leaf = metric.count++;
                auto& part = metric.nodes[leaf];
                part.parent = index;
                part.depth = 2;
                part.onset = cursor;
                part.duration = RationalBeat(eighths, 2);
                cursor = cursor + part.duration;
                if (previousPart < 0) group.firstChild = leaf;
                else metric.nodes[previousPart].nextSibling = leaf;
                previousPart = leaf;
            }
            group.duration = cursor - group.onset;
        }
        assert(cursor == length && validMetricStructure(score));
        RationalBeat next;
        assert(distanceToMetricBoundary(score, RationalBeat(), next));
        assert(next == RationalBeat(*groups.begin()->begin(), 2));
        return metric.nodes[metric.nodes[0].firstChild].duration;
    };
    assert(check(RationalBeat(4), {{2, 2}, {2, 2}}) == RationalBeat(2));
    check(RationalBeat(7, 2), {{2}, {2}, {3}});
    check(RationalBeat(7, 2), {{3}, {2}, {2}});
    assert(check(RationalBeat(11, 2), {{2, 3}, {3, 3}}) == RationalBeat(5, 2));
    assert(check(RationalBeat(15, 2), {{8}, {2, 2, 3}}) == RationalBeat(4));
    check(RationalBeat(4), {{1, 3}, {2, 2}});

    auto makeGesture = [](int firstGroupCount) {
        Score score;
        score.length = score.settings.length = 2.;
        score.count = score.written.count = 5;
        score.written.length = RationalBeat(2);
        score.plan.groups = 1;
        score.plan.gestures[0].size = 5;
        auto& tree = score.gestural;
        tree.count = 8;
        tree.nodes[0].firstChild = 1;
        tree.nodes[0].endWritten = tree.nodes[0].attacks = 5;
        int attack = 0;
        RationalBeat onset;
        for (int group = 0; group < 2; ++group) {
            const int index = group + 1;
            const int count = group ? 5 - firstGroupCount : firstGroupCount;
            auto& node = tree.nodes[index];
            node.kind = GesturalNodeKind::Subdivision;
            node.parent = 0;
            node.depth = 1;
            node.firstChild = 3 + attack;
            node.nextSibling = group ? -1 : 2;
            node.firstWritten = attack;
            node.endWritten = attack + count;
            node.attacks = count;
            if (count == 3) {
                node.actual = 3;
                node.normal = 2;
                node.nominalUnit = RationalBeat(1, 2);
            }
            for (int i = 0; i < count; ++i, ++attack) {
                const RationalBeat duration(1, count);
                put(score.written, attack, WrittenEventKind::Note, onset, duration, attack);
                onset = onset + duration;
                score.written.events[attack].hierarchy = 3 + attack;
                auto& leaf = tree.nodes[3 + attack];
                leaf.kind = GesturalNodeKind::Note;
                leaf.parent = index;
                leaf.depth = 2;
                leaf.firstWritten = attack;
                leaf.endWritten = attack + 1;
                leaf.attacks = 1;
                leaf.nextSibling = i + 1 < count ? 4 + attack : -1;
            }
        }
        assert(compileWrittenTimeline(score) && validGesturalStructure(score));
        return score;
    };
    const Score dupletFirst = makeGesture(2), tripletFirst = makeGesture(3);
    assert(dupletFirst.count == tripletFirst.count &&
           dupletFirst.written.length == tripletFirst.written.length);
    assert(!(dupletFirst.gestural == tripletFirst.gestural));
    assert(dupletFirst.written.events[2].onset == RationalBeat(1));
    assert(tripletFirst.written.events[3].onset == RationalBeat(1));
}

int main() {
    Score score = fixture();
    assert(validWrittenTimeline(score));
    assert(compileWrittenTimeline(score));
    const int writtenIndices[] = {0, 2, 3, 5};
    for (int i = 0; i < score.count; ++i) {
        assert(score.written.attackToWritten[i] == writtenIndices[i]);
        assert(score.events[i].onset == i);
        assert(score.events[i].span == 1.);
    }
    assert(score.events[0].duration == .5 && score.events[2].duration == .5);

    Score invalid = score;
    invalid.written.events[0].kind = WrittenEventKind::Rest;
    assert(!validWrittenTimeline(invalid));
    invalid = score;
    invalid.written.events[1].attack = 0;
    assert(!validWrittenTimeline(invalid));
    invalid = score;
    invalid.written.events[2].attack = 2;
    assert(!validWrittenTimeline(invalid));
    invalid = score;
    invalid.written.events[1].duration = RationalBeat(1, 3);
    assert(!validWrittenTimeline(invalid));
    invalid = score;
    invalid.written.events[1].duration = RationalBeat(0);
    assert(!validWrittenTimeline(invalid));
    invalid = score;
    invalid.written.events[5].duration = RationalBeat(1, 2);
    assert(!validWrittenTimeline(invalid));
    invalid = score;
    invalid.written.events[1].gesture = 1;
    assert(!validWrittenTimeline(invalid));

    Score rational = score;
    rational.count = 2;
    rational.written.count = 3;
    put(rational.written, 0, WrittenEventKind::Note, RationalBeat(0), RationalBeat(1, 5), 0);
    put(rational.written, 1, WrittenEventKind::Rest, RationalBeat(1, 5), RationalBeat(4, 5), -1);
    put(rational.written, 2, WrittenEventKind::Note, RationalBeat(1), RationalBeat(3), 1);
    assert(compileWrittenTimeline(rational));
    assert(rational.events[0].duration == RationalBeat(1, 5).beats());
    assert(rational.events[0].span == 1.);
    int ticks = 0;
    assert(!rational.written.events[0].duration.legacyTicks(ticks));

    Score legacy;
    legacy.count = 3;
    legacy.plan.groups = 1;
    legacy.events[0].onset = 0.;
    legacy.events[1].onset = .25;
    legacy.events[2].onset = 1.;
    assert(writtenFromLegacy(legacy));
    assert(legacy.written.events[0].duration == RationalBeat(1, 4));
    assert(legacy.written.events[1].duration == RationalBeat(3, 4));
    assert(legacy.written.events[2].duration == RationalBeat(3));
    legacy.events[1].onset = .2;
    assert(!writtenFromLegacy(legacy));
    playback();
    preserveRationalVariation();
    variationKeepsCommittedMeter();
    staccatoBeforeRest();
    expressiveTimingAroundRests();
    explicitRestAndSeptupletFixtures();
    hierarchy();
    contrastingHierarchies();
    std::cout << "WrittenEvent=" << sizeof(WrittenEvent) << " Timeline=" << sizeof(WrittenTimeline)
              << " Score=" << sizeof(Score) << " Engine=" << sizeof(Engine) << " bytes\n";
}
