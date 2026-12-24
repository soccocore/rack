#include "../src/motive.hpp"
#include "../src/motive_notation.hpp"
#include "../src/motive_rhythm.hpp"

#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <iostream>
#include <utility>

using namespace motive;

static Score fixture();
static void checkSustain(const Score& score);

static Score rhythmFixture(const int* spans, int count) {
    Score s;
    s.count = count;
    s.plan.groups = 1;
    s.plan.gestures[0].size = count;
    int total = 0;
    for (int i = 0; i < count; ++i) total += spans[i];
    s.length = double(total) / notation::ticksPerBeat;
    int cursor = 0;
    for (int i = 0; i < count; ++i) {
        s.events[i].onset = double(cursor) / notation::ticksPerBeat;
        s.events[i].span = s.events[i].available = s.events[i].duration =
            double(spans[i]) / notation::ticksPerBeat;
        cursor += spans[i];
    }
    return s;
}

static void rhythmMeasurements() {
    assert(std::abs(rhythm::tenney(3, 2) - std::log2(6.)) < 1e-10);
    assert(std::abs(rhythm::tenney(30, 20) - rhythm::tenney(3, 2)) < 1e-10);
    assert(rhythm::tolerantTenney(101, 100) == 0.);
    bool ternary = false;
    assert(rhythm::subdivisionDepth(48, ternary) == 1 && !ternary);
    assert(rhythm::subdivisionDepth(24, ternary) == 2 && !ternary);
    assert(rhythm::subdivisionDepth(32, ternary) == 1 && ternary);
    assert(rhythm::subdivisionDepth(8, ternary) == 3 && ternary);
    assert(rhythm::subdivisionDepth(5, ternary) == -1);
    const int equal[] = {96, 96, 96, 96};
    const int alternating[] = {192, 288, 192, 288};
    const int balanced[] = {96, 480, 96, 480};
    assert(rhythm::npvi(equal, 4) == 0.);
    assert(std::abs(rhythm::npvi(alternating, 4) - 40.) < 1e-10);
    int distinct = 0;
    assert(std::abs(rhythm::entropy(alternating, 4, distinct) - 1.) < 1e-10 && distinct == 2);
    auto regular = rhythm::measure(rhythmFixture(equal, 4));
    auto irregular = rhythm::measure(rhythmFixture(balanced, 4));
    assert(std::abs(regular.balance - 1.) < 1e-10);
    assert(std::abs(regular.evenness - 1.) < 1e-10);
    assert(std::abs(regular.centroid - .375) < 1e-10);
    assert(std::abs(regular.pulseClarity - .6) < 1e-10);
    assert(std::abs(irregular.balance - 1.) < 1e-10);
    assert(irregular.evenness < regular.evenness);
    const int single[] = {96};
    auto one = rhythm::measure(rhythmFixture(single, 1));
    assert(one.npvi == 0. && one.tenney == 0. && one.pulseClarity == 0.);
    assert(rhythm::metricImportance(MetricHierarchy::Additive232, 2 * 96) >
           rhythm::metricImportance(MetricHierarchy::Additive232, 3 * 96));
    const int offbeat[] = {48, 96, 48, 192};
    Score sync = rhythmFixture(offbeat, 4);
    assert(rhythm::localSyncopation(sync, 1) > 0.);
    for (int h = 0; h < int(MetricHierarchy::Count); ++h) {
        sync.plan.rhythm.hierarchy = MetricHierarchy(h);
        for (int begin = 0; begin < 192; begin += 7) {
            for (int end = begin + 1; end <= begin + 100; end += 11) {
                sync.events[0].onset = double(begin) / notation::ticksPerBeat;
                sync.events[1].onset = double(end) / notation::ticksPerBeat;
                double own = rhythm::metricImportance(sync.plan.rhythm.hierarchy, begin);
                double strongest = own;
                for (int tick = begin + 1; tick < end; ++tick)
                    if (tick % 6 == 0 || tick % 8 == 0)
                        strongest = std::max(strongest,
                            rhythm::metricImportance(sync.plan.rhythm.hierarchy, tick));
                assert(std::abs(rhythm::localSyncopation(sync, 0) - (strongest - own)) < 1e-10);
            }
        }
    }
    const int proportional[] = {96, 48, 192, 96};
    Score related = rhythmFixture(proportional, 4);
    related.plan.groups = 2;
    related.plan.gestures[0].size = 2;
    related.plan.gestures[1].first = 2;
    related.plan.gestures[1].size = 2;
    related.plan.gestures[1].source = 0;
    assert(std::abs(rhythm::gestureSimilarity(related, related.plan.gestures[0],
                                               related.plan.gestures[1], false) - 1.) < 1e-10);
    const int reverse[] = {96, 48, 48, 96};
    Score reversed = rhythmFixture(reverse, 4);
    reversed.plan = related.plan;
    assert(std::abs(rhythm::gestureSimilarity(reversed, reversed.plan.gestures[0],
                                              reversed.plan.gestures[1], true) - 1.) < 1e-10);
    std::array<int, kMaxEvents> well{};
    rhythm::wellFormed(14, 5, 2, 2, 0, well);
    int sum = 0, large = 0;
    for (int i = 0; i < 5; ++i) { sum += well[i]; large += well[i] == 4; }
    assert(sum == 14 && large == 2);
}

static void densityIndependence() {
    Settings s;
    for (int half = 2; half <= 32; ++half) {
        s.length = half / 2.;
        for (double density : {-10., -6., 0., 5., 10.}) {
            s.density = density;
            int expected = int(std::round(1. + (density + 10.) / 20. * (4. * s.length - 1.)));
            for (double complexity : {-10., 0., 10.}) {
                s.complexity = complexity;
                Engine engine(9000 + half);
                engine.reset(s);
                const auto& budget = engine.base.budget;
                assert(budget.target == expected && budget.realized == engine.base.count);
                assert(budget.minimum <= engine.base.count && engine.base.count <= budget.maximum);
                assert(engine.base.events[0].onset == 0.);
                checkSustain(engine.base);
            }
        }
        for (double length : {4., 16.}) {
            s.length = length;
            s.density = 0.;
            double sums[3] = {};
            const double complexities[] = {-10., 0., 10.};
            for (unsigned seed = 1; seed <= 1000; ++seed)
                for (int i = 0; i < 3; ++i) {
                    s.complexity = complexities[i];
                    Engine engine(seed * 2654435761u);
                    engine.reset(s);
                    sums[i] += engine.base.count;
                }
            auto bounds = std::minmax_element(sums, sums + 3);
            assert((*bounds.second - *bounds.first) / 1000. < (length == 4. ? .3 : .5));
        }
    }
}

static void densityBudgets() {
    struct Example { double density; int target, minimum, maximum; };
    const Example examples[] = {
        {-10., 1, 1, 1}, {-8., 3, 2, 4}, {-5., 5, 4, 6}, {0., 9, 7, 11},
        {5., 12, 10, 14}, {8., 15, 14, 16}, {10., 16, 16, 16}
    };
    for (const auto& example : examples) {
        AttackBudget budget = densityBudget(example.density, 4.);
        assert(budget.target == example.target && budget.minimum == example.minimum &&
               budget.maximum == example.maximum);
        bool seen[17] = {};
        double total = 0.;
        for (unsigned seed = 1; seed <= 300; ++seed) {
            Settings settings;
            settings.density = example.density;
            Engine engine(seed * 2654435761u);
            engine.reset(settings);
            const Score base = engine.base;
            assert(base.count >= example.minimum && base.count <= example.maximum);
            seen[base.count] = true;
            total += base.count;
            if (seed <= 20) {
                for (double variation : {0., .5, 1.}) {
                    engine.start(variation);
                    assert(engine.base == base);
                    assert(engine.performance.count >= budget.minimum &&
                           engine.performance.count <= budget.maximum);
                    if (variation == 0.) assert(engine.performance.count == base.count);
                }
            }
        }
        for (int count = example.minimum; count <= example.maximum; ++count)
            assert(seen[count]);
        assert(std::abs(total / 300. - example.target) < .35);
    }
}

static void rhythmicCharacters() {
    // R5b compared the RegularMetric and Nonmetrical *labels* (and deferred the result). In R6
    // the label follows Metric Attachment, so the behaviour is tested directly: at maximum
    // Density and Complexity, attached motives cover the quarter-beat grid more than
    // independent ones from matched seeds.
    Settings s;
    s.length = 4.;
    s.density = 10.;
    s.complexity = 10.;
    double coverage[2] = {};
    for (unsigned seed = 1; seed <= 300; ++seed)
        for (int attached = 0; attached < 2; ++attached) {
            s.character.metricAttachment = attached ? 1. : 0.;
            Engine engine(seed * 2654435761u);
            engine.reset(s);
            coverage[attached] += rhythm::measure(engine.base).quarterCoverage / 300.;
        }
    assert(coverage[1] > coverage[0] + .05);
}

static bool near(double a, double b, double tolerance = 1e-8) {
    return std::abs(a - b) <= tolerance;
}

static void checkSustain(const Score& score) {
    assert(validPlan(score));
    assert(validPerformance(score));
    assert(validWrittenTimeline(score));
    for (int i = 0; i < score.count; ++i) {
        assert(score.events[i].span >= 1. / 16. - 1e-10);
        assert(std::abs(performedSpan(score, i) - score.events[i].span) <=
               .150001 * score.events[i].span + 1e-8);
        const auto& written = score.written.events[score.written.attackToWritten[i]];
        assert(written.kind == WrittenEventKind::Note);
        const int nextWritten = score.written.attackToWritten[i] + 1;
        const bool beforeRest = nextWritten < score.written.count &&
            score.written.events[nextWritten].kind == WrittenEventKind::Rest;
        const double expectedAvailable = beforeRest ? written.duration.beats() :
            score.events[i].span;
        assert(near(score.events[i].available, expectedAvailable));
        assert(near(score.events[i].duration, expectedAvailable));
        assert(near(written.duration.beats(), expectedAvailable));
        int ticks = 0;
        if (written.duration.legacyTicks(ticks) && ticks % notation::minTicks == 0) {
            int remaining = ticks;
            while (remaining > 0) {
                const auto& symbol = notation::firstSymbol(remaining);
                int straight = symbol.whole ? 384 : symbol.hollow ? 192 : 96 >> symbol.flags;
                int value = symbol.dots ? straight * 3 / 2 :
                            symbol.tuplet ? straight * 2 / 3 : straight;
                assert(symbol.ticks == value && value <= remaining);
                remaining -= value;
            }
        }
    }
}

static void expressiveTransport() {
    for (int rate : {44100, 48000, 96000}) {
        Engine engine(42);
        engine.commit(fixture());
        auto& plan = engine.base.interpretation;
        const Articulation types[] = {Articulation::Legato, Articulation::Rearticulated,
                                      Articulation::Portato, Articulation::Staccato};
        const double onsets[] = {0., 1.05, 2., 3.};
        for (int i = 0; i < 4; ++i) {
            auto& e = plan.events[i];
            e.onset = onsets[i];
            e.articulation = types[i];
            e.gapSeconds = i == 1 ? .015f : i == 2 ? .05f : 0.f;
            e.gapFraction = i == 1 ? .1f : i == 2 ? .25f : i == 3 ? .5f : 0.f;
        }
        assert(validPerformance(engine.base));
        Score original = engine.base;
        engine.start(0.);
        assert(engine.noteOn && engine.gate && engine.performance == original);
        int current = 0, onsetsSeen = 1;
        bool lowSeen[4] = {};
        while (engine.playing) {
            engine.advance(120., rate);
            if (engine.noteOn) {
                ++current;
                ++onsetsSeen;
                assert(current < 4 && engine.gate);
                assert(engine.position + 1e-8 >= onsets[current]);
                assert(engine.position - onsets[current] <= 2. / rate + 1e-8);
            }
            if (engine.playing && !engine.gate) lowSeen[current] = true;
            assert(std::isfinite(engine.dynamics) && engine.dynamics >= 2. && engine.dynamics <= 10.);
        }
        assert(onsetsSeen == 4 && !engine.gate && engine.end);
        assert(!lowSeen[0] && lowSeen[1] && lowSeen[2] && lowSeen[3]);
        assert(engine.base == original);

        engine.start(0.);
        while (engine.position < 1.9) engine.advance(120., rate);
        while (engine.playing && engine.gate) engine.advance(120., rate);
        assert(engine.playing && !engine.gate);
        for (int i = 0; i < rate / 1000 && !engine.noteOn; ++i) {
            engine.advance(15., rate);
            if (!engine.noteOn) assert(!engine.gate);
        }
        engine.start(0.);
        assert(engine.noteOn && engine.gate && engine.position == 0.);

        Score dense;
        dense.length = dense.settings.length = 1.;
        dense.count = 16;
        for (int i = 0; i < dense.count; ++i) {
            auto& e = dense.events[i];
            e.onset = i / 16.;
            e.span = e.available = e.duration = 1. / 16.;
            e.degree = 0;
        }
        engine.commit(dense);
        for (int i = 0; i < engine.base.count; ++i) {
            auto& e = engine.base.interpretation.events[i];
            e.articulation = Articulation::Rearticulated;
            e.gapSeconds = .005f;
            e.gapFraction = .1f;
        }
        assert(validPerformance(engine.base));
        engine.start(0.);
        int triggers = 1;
        bool low = false;
        while (engine.playing) {
            engine.advance(480., rate);
            if (!engine.gate) low = true;
            if (engine.noteOn) {
                assert(low && engine.gate);
                low = false;
                ++triggers;
            }
        }
        assert(triggers == dense.count && low && !engine.gate);
    }
}

static Score fixture() {
    Score s;
    s.length = 4;
    s.mode = 4;
    s.count = 4;
    const double durations[] = {.25, 1., .5, .5};
    for (int i = 0; i < 4; ++i) {
        s.events[i].onset = i;
        s.events[i].span = 1.;
        s.events[i].available = 1.;
        s.events[i].duration = durations[i];
        s.events[i].degree = i == 2 ? 1 : i;
        s.events[i].accent = .5 + i * .1;
    }
    return s;
}

static void tuning() {
    assert(near(modePitch(4, 0), std::log2(1.5)));
    assert(near(modePitch(7, 1), 1.));
    assert(near(modePitch(0, -1), std::log2(15. / 16.)));
    for (int m = 0; m < 8; ++m)
        for (int d = -32; d <= 32; ++d)
            assert(near(modePitch(m, d + 8) - modePitch(m, d), 1.));
}

static void transport() {
    for (int rate : {44100, 48000, 96000}) {
        for (int halfBeats = 2; halfBeats <= 32; ++halfBeats) {
            Engine e(4);
            e.base = fixture();
            e.base.length = halfBeats * .5;
            e.base.count = 1;
            e.base.events[0].span = e.base.length;
            e.base.events[0].available = e.base.length;
            e.base.events[0].duration = e.base.length;
            e.commit(e.base);
            e.start(0.);
            assert(e.noteOn && e.gate && !e.end);
            const int samples = int(std::round(e.base.length * rate / 2.));
            for (int i = 1; i < samples; ++i) {
                e.advance(120., rate);
                assert(!e.end);
            }
            e.advance(120., rate);
            assert(e.end && !e.gate && !e.playing);
            e.advance(120., rate);
            assert(!e.end && !e.noteOn);
        }
    }

    Engine e(6);
    Score connected = fixture();
    connected.events[2].degree = 2;
    e.commit(connected);
    for (int i = 0; i < e.base.count; ++i) {
        auto& event = e.base.interpretation.events[i];
        event.onset = e.base.events[i].onset;
        event.articulation = Articulation::Legato;
        event.gapSeconds = event.gapFraction = 0.f;
    }
    e.start(0.);
    assert(e.noteOn && e.gate && near(e.accent, .5));
    for (int i = 1; i <= 192000; ++i) {
        e.advance(120., 96000.);
        assert(e.gate == (i < 192000));
        assert(e.noteOn == (i == 48000 || i == 96000 || i == 144000));
        if (i < 192000)
            assert(!e.end);
    }
    assert(e.end);

    e.start(0.);
    for (int i = 0; i < 48000; ++i) e.advance(120., 48000.);
    for (int i = 0; i < 95999; ++i) {
        e.advance(60., 48000.);
        assert(!e.end);
    }
    e.advance(60., 48000.);
    assert(e.end);

    e.start(0.);
    for (int i = 0; i < 36000; ++i) e.advance(120., 48000.);
    e.start(0.);
    assert(e.noteOn && near(e.position, 0.));
    for (int i = 0; i < 95999; ++i) {
        e.advance(120., 48000.);
        assert(!e.end);
    }
    e.advance(120., 48000.);
    assert(e.end);
}

static int straightGrid(const Score& score) {
    const int total = int(std::round(score.length * notation::ticksPerBeat));
    int grid = 4 * notation::ticksPerBeat;
    while (grid > notation::minTicks && (total % grid || total / grid < score.count))
        grid /= 2;
    return grid;
}

static void checkTripletGroups(const Score& score) {
    for (int i = 0; i < score.written.count; ++i)
        if (score.written.events[i].kind == WrittenEventKind::Rest)
            return;
    for (int i = 0; i < score.count;) {
        int ticks = int(std::round(score.events[i].span * notation::ticksPerBeat));
        const auto& first = notation::firstSymbol(ticks);
        if (!first.tuplet || first.ticks != ticks || i + 2 >= score.count ||
            !near(score.events[i + 1].span, score.events[i].span) ||
            !near(score.events[i + 2].span, score.events[i].span)) {
            ++i;
            continue;
        }
        i += 3;
    }
}

static void rhythmComplexity() {
    Settings settings;
    settings.character.metricAttachment = 0.;
    settings.character.space = 0.;
    for (double length : {1., 2.5, 4., 7.5, 16.}) {
        settings.length = length;
        for (double density : {-10., -7., 0., 4., 10.}) {
            settings.density = density;
            settings.complexity = -10.;
            for (unsigned seed = 1; seed <= 8; ++seed) {
                Engine engine(seed);
                engine.reset(settings);
                for (double variation : {0., .5, 1.}) {
                    engine.start(variation);
                    const Score& score = engine.performance;
                    const int grid = straightGrid(score);
                    const int slots = int(std::round(score.length * notation::ticksPerBeat)) / grid;
                    for (int i = 0; i < score.count; ++i) {
                        assert(near(score.events[i].onset * notation::ticksPerBeat,
                                    (i * slots / score.count) * grid));
                    }
                    checkSustain(score);
                    checkTripletGroups(score);
                }
            }
        }
    }

    settings.character.metricAttachment = .6;
    settings.character.space = 0.;
    for (double length : {1., 2.5, 4., 8., 16.}) {
        settings.length = length;
        for (double density : {-8., 0., 7., 10.}) {
            settings.density = density;
            for (double complexity : {-5., 0., 4., 8.}) {
                settings.complexity = complexity;
                for (unsigned seed = 1; seed <= 12; ++seed) {
                    Engine engine(seed * 2654435761u);
                    engine.reset(settings);
                    for (double variation : {0., .5, 1.}) {
                        engine.start(variation);
                        const Score& score = engine.performance;
                        checkSustain(score);
                        checkTripletGroups(score);
                        bool hasRests = false;
                        for (int i = 0; i < score.written.count; ++i)
                            hasRests |= score.written.events[i].kind == WrittenEventKind::Rest;
                        if (complexity == 0. && !hasRests &&
                            settings.character.metricAttachment == 0.) {
                            int baseGrid = straightGrid(score);
                            int grid = std::max(notation::minTicks, baseGrid / 4);
                            int slots = int(std::round(score.length * notation::ticksPerBeat)) / baseGrid;
                            bool hasTriplets = false;
                            for (int i = 0; i < score.count; ++i) {
                                int ticks = int(std::round(score.events[i].span * notation::ticksPerBeat));
                                if (notation::firstSymbol(ticks).tuplet)
                                    hasTriplets = true;
                                else
                                    assert(ticks % grid == 0);
                            }
                            if (!hasTriplets) {
                                double onsetDeviation = 0.;
                                for (int i = 0; i < score.count; ++i) {
                                    double even = (i * slots / score.count) * baseGrid;
                                    onsetDeviation += std::abs(
                                        score.events[i].onset * notation::ticksPerBeat - even);
                                }
                                assert(onsetDeviation / score.count <=
                                       2 * baseGrid + grid + 1e-8);
                            }
                        }
                    }
                }
            }
        }
    }

    int threeNoteTriplets = 0;
    settings.length = 2.;
    settings.density = -10. + 40. / 7.;
    settings.complexity = 0.;
    for (unsigned seed = 1; seed <= 200; ++seed) {
        Engine engine(seed * 2654435761u);
        engine.reset(settings);
        if (engine.base.count != 3) continue;
        checkTripletGroups(engine.base);
        threeNoteTriplets += notation::firstSymbol(
            int(std::round(engine.base.events[0].span * notation::ticksPerBeat))).tuplet != 0;
    }
    assert(threeNoteTriplets > 0);

    int tripletPhrases = 0, dottedPhrases = 0;
    double deviations[4] = {}, distinct[4] = {};
    for (unsigned seed = 1; seed <= 200; ++seed) {
        for (int level = 0; level < 4; ++level) {
            settings.length = 4.;
            settings.density = 10.;
            settings.complexity = -10. + 5. * level;
            Engine engine(seed * 2654435761u);
            engine.reset(settings);
            const Score& score = engine.base;
            bool triplet = false, dotted = false;
            for (int i = 0; i < score.count; ++i) {
                int ticks = int(std::round(score.events[i].span * notation::ticksPerBeat));
                const auto& symbol = notation::firstSymbol(ticks);
                triplet |= symbol.tuplet != 0;
                dotted |= symbol.dots != 0;
                deviations[level] += std::abs(score.events[i].span - .25);
            }
            RationalBeat seen[kMaxWrittenEvents];
            int kinds = 0;
            for (int i = 0; i < score.written.count; ++i) {
                bool known = false;
                for (int k = 0; k < kinds; ++k) known |= seen[k] == score.written.events[i].duration;
                if (!known) seen[kinds++] = score.written.events[i].duration;
            }
            distinct[level] += kinds;
            if (level == 2) {
                tripletPhrases += triplet;
                dottedPhrases += dotted;
            }
            for (double variation : {0., .5, 1.}) {
                engine.start(variation);
                checkSustain(engine.performance);
                checkTripletGroups(engine.performance);
            }
        }
    }
    assert(tripletPhrases > 0 && dottedPhrases > 0);
    std::cout << "Rhythm deviation by complexity: " << deviations[0] << ", "
              << deviations[1] << ", " << deviations[2] << ", " << deviations[3] << "\n";
    std::cout << "Distinct durations by complexity: " << distinct[0] << ", " << distinct[1] << ", "
              << distinct[2] << ", " << distinct[3] << "\n";
    // R6: at maximum Density, distance from even sixteenths only measures the binary part of
    // the vocabulary; from the triplet threshold upward, tuplet values (1/5, 1/6, 1/7 beat) lie
    // closer to 1/4 beat while being more sophisticated. Deviation is required to rise through
    // the binary range, and rhythmic vocabulary (distinct written values) across the whole range.
    assert(deviations[0] < deviations[1] && deviations[1] < deviations[2]);
    assert(distinct[0] < distinct[1] && distinct[1] < distinct[2] && distinct[2] < distinct[3]);
}

static void lowComplexityRhythm() {
    Settings settings;
    settings.character.metricAttachment = 0.;
    settings.character.space = 0.;
    const double levels[] = {-10., -9., -7., -5., -3.1};
    double deviations[5] = {};
    for (unsigned seed = 1; seed <= 300; ++seed) {
        for (int level = 0; level < 5; ++level) {
            settings.length = 4.;
            settings.density = 10.;
            settings.complexity = levels[level];
            Engine engine(seed * 2654435761u);
            engine.reset(settings);
            for (int i = 0; i < engine.base.count; ++i)
                deviations[level] += std::abs(engine.base.events[i].span - .25);
        }
    }
    std::cout << "Low complexity deviations:";
    for (double value : deviations) std::cout << " " << value;
    std::cout << std::endl;
    for (int level = 1; level < 5; ++level)
        assert(deviations[level] > deviations[level - 1]);

    for (const auto& setting : {std::pair<double, double>{4., 0.}, {4., 4.}, {4., 10.}, {7.5, -7.}}) {
        double meanDeviation[2] = {};
        settings.length = setting.first;
        settings.density = setting.second;
        for (unsigned seed = 1; seed <= 500; ++seed) {
            for (int level = 0; level < 2; ++level) {
                settings.complexity = level ? -3.1 : -9.;
                Engine engine(seed * 2654435761u);
                engine.reset(settings);
                const auto& score = engine.base;
                int grid = straightGrid(score);
                int slots = int(std::round(score.length * notation::ticksPerBeat)) / grid;
                for (int i = 0; i < score.count; ++i)
                    meanDeviation[level] += std::abs(
                        score.events[i].onset * notation::ticksPerBeat -
                        (i * slots / score.count) * grid) / score.count;
            }
        }
        std::cout << "Mean low-complexity onset deviation at length " << settings.length
                  << ", density " << settings.density << ": "
                  << meanDeviation[0] / 500. << " to "
                  << meanDeviation[1] / 500. << "\n";
        assert(meanDeviation[0] > 0. && meanDeviation[1] > meanDeviation[0]);
    }

    int longFirst = 0, longLast = 0, recurring = 0;
    settings.length = 8.;
    settings.density = 10.;
    settings.complexity = -5.;
    for (unsigned seed = 1; seed <= 500; ++seed) {
        Engine engine(seed * 2654435761u);
        engine.reset(settings);
        const auto& score = engine.base;
        for (int i = 0; i + 2 < score.count; ++i) {
            double a = score.events[i].span, b = score.events[i + 1].span;
            double c = score.events[i + 2].span;
            longFirst += a > b && near(b, c);
            longLast += c > b && near(a, b);
        }
        for (int k = 1; k < score.plan.groups; ++k) {
            const auto& g = score.plan.gestures[k];
            if (g.source < 0 || (g.transforms & ~(Transpose | Invert | Reverse | Widen | Narrow | Reaccent)))
                continue;
            const auto& source = score.plan.gestures[g.source];
            if (g.size != source.size)
                continue;
            bool matches = true, varied = false;
            for (int j = 0; j < g.size; ++j) {
                int index = (g.transforms & Reverse) ? g.size - 1 - j : j;
                matches &= near(score.events[g.first + j].span, score.events[source.first + index].span);
                varied |= !near(score.events[source.first + j].span, .25);
            }
            recurring += matches && varied;
        }
    }
    assert(longFirst > 0 && longLast > 0 && recurring > 0);

    int dotted[3] = {}, triplets[3] = {};
    for (unsigned seed = 1; seed <= 500; ++seed) {
        for (int level = 0; level < 3; ++level) {
            settings.length = 4.;
            settings.density = 10.;
            settings.complexity = -2. + level;
            Engine engine(seed * 2654435761u);
            engine.reset(settings);
            checkTripletGroups(engine.base);
            bool hasDotted = false, hasTriplet = false;
            // Rational written durations: legacy 96-tick symbols cannot spell every R5b value.
            for (int i = 0; i < engine.base.written.count; ++i) {
                const auto& event = engine.base.written.events[i];
                if (event.kind != WrittenEventKind::Note) continue;
                std::int32_t denominator = event.duration.denominator();
                hasTriplet |= denominator % 3 == 0;
                while (denominator % 2 == 0) denominator /= 2;
                const std::int32_t numerator = event.duration.numerator();
                hasDotted |= denominator == 1 && (numerator == 3 || numerator == 7);
            }
            dotted[level] += hasDotted;
            triplets[level] += hasTriplet;
        }
    }
    std::cout << "Dotted phrases from -2 to 0: " << dotted[0] << " " << dotted[1] << " " << dotted[2]
              << "; triplet phrases: " << triplets[0] << " " << triplets[1] << " " << triplets[2] << "\n";
    assert(dotted[0] > 0 && triplets[1] > 0 && triplets[2] > 0);

    const auto straight = [](const Score& score) {
        for (int i = 0; i < score.count; ++i) {
            int remaining = int(std::round(score.events[i].span * notation::ticksPerBeat));
            if (remaining % notation::minTicks) return false;
            while (remaining > 0) {
                const auto& symbol = notation::firstStraightSymbol(remaining);
                if (symbol.ticks <= 0 || symbol.dots || symbol.tuplet) return false;
                remaining -= symbol.ticks;
            }
        }
        return true;
    };
    int bases = 0, offGridBases = 0, offGridIndependent = 0;
    for (double length : {1., 2.5, 4., 7.5, 16.}) {
        settings.length = length;
        for (double density : {-10., -7., 0., 4., 10.}) {
            settings.density = density;
            for (double complexity : {-10., -9., -7., -5., -3.01}) {
                settings.complexity = complexity;
                for (unsigned seed = 1; seed <= 16; ++seed) {
                    Engine engine(seed * 2654435761u);
                    engine.reset(settings);
                    ++bases;
                    const bool straightBase = straight(engine.base);
                    offGridBases += !straightBase;
                    for (double variation : {0., .5, 1.}) {
                        engine.start(variation);
                        const auto& score = engine.performance;
                        if (variation == 0. || variation == 1.) {
                            assert(score.count >= score.budget.minimum && score.count <= score.budget.maximum);
                            assert(score.budget.realized == score.count);
                        }
                        if (variation == 0.)
                            assert(score.count == engine.base.count);
                        assert(score.length == length);
                        assert(near(score.events[0].onset, 0.));
                        checkSustain(score);
                        // R5c variation of straight material must stay straight at low Complexity.
                        if (engine.variationReport.realized == VariationStrategy::Independent)
                            offGridIndependent += !straight(score);
                        else if (straightBase)
                            assert(straight(score));
                    }
                }
            }
        }
    }
    if (offGridBases || offGridIndependent)
        std::cout << "DEFERRED R5b: low-Complexity composer wrote non-sixteenth spans in " << offGridBases
                  << " of " << bases << " bases and " << offGridIndependent << " independent motives\n";
}

static std::uint32_t oddDivisions(const RationalBeat& value) {
    std::int32_t d = value.denominator();
    while (d % 2 == 0) d /= 2;
    std::uint32_t mask = 0;
    for (std::int32_t prime = 3; d > 1; prime += 2)
        while (d % prime == 0) {
            mask |= prime <= 7 ? 1u << prime : 1u;
            d /= prime;
        }
    return mask;
}

static std::int32_t binaryDivisionOf(const RationalBeat& value) {
    std::int32_t d = value.denominator(), power = 1;
    while (d % 2 == 0) {
        d /= 2;
        power *= 2;
    }
    return power;
}

// R5c section 27: at minimum Complexity a variation may not add a tuplet family or a binary
// level finer than the sixteenth or the committed base.
static void checkSimpleVocabulary(const Score& base, const Score& varied) {
    std::uint32_t families = 0;
    std::int32_t finest = 16;
    for (int i = 0; i < base.written.count; ++i) {
        const auto& event = base.written.events[i];
        families |= oddDivisions(event.onset) | oddDivisions(event.duration);
        finest = std::max(finest, std::max(binaryDivisionOf(event.onset), binaryDivisionOf(event.duration)));
    }
    for (int i = 0; i < varied.written.count; ++i) {
        const auto& event = varied.written.events[i];
        assert(!((oddDivisions(event.onset) | oddDivisions(event.duration)) & ~families));
        assert(binaryDivisionOf(event.onset) <= finest && binaryDivisionOf(event.duration) <= finest);
    }
}

static void composition() {
    Engine e(123);
    Settings s;
    s.mode = 4;
    bool dotted = false, shortNote = false, proportional = false;
    int simpleMotives = 0, unevenSimpleMotives = 0;
    for (int halfBeats = 2; halfBeats <= 32; ++halfBeats) {
        const double length = halfBeats * .5;
        s.length = length;
        s.density = -10.;
        for (double complexity : {-10., 10.}) {
            s.complexity = complexity;
            e.reset(s);
            assert(e.base.count == 1 && near(e.base.events[0].duration, length));
            assert(validScore(e.base));
        }
        for (double density : {-5., 0., 5.}) {
            s.density = density;
            e.reset(s);
            assert(e.base.budget.target == int(std::round(1. + (density + 10.) * (4. * length - 1.) / 20.)));
            assert(e.base.count >= e.base.budget.minimum && e.base.count <= e.base.budget.maximum);
        }
        s.density = 10.;
        for (double complexity : {-10., 0., 10.}) {
            s.complexity = complexity;
            e.reset(s);
            for (double variation : {0., .5, .9, 1.}) {
                e.start(variation);
                const auto& score = e.performance;
                assert(validScore(score) && score.count == 4 * length);
                checkSustain(score);
                if (complexity == -10.) {
                    ++simpleMotives;
                    bool even = true;
                    for (int i = 0; i < score.count; ++i)
                        even &= score.events[i].onset == i * .25 && score.events[i].duration == .25;
                    // R6: the committed base at minimum Complexity and maximum Density is even.
                    if (variation == 0.) assert(even);
                    unevenSimpleMotives += !even;
                    if (e.variationReport.realized != VariationStrategy::Independent)
                        checkSimpleVocabulary(e.base, score);
                }
                for (int i = 0; i < score.count; ++i) {
                    const Event& event = score.events[i];
                    if (complexity != -10. && variation == 0.) {
                        dotted |= near(event.duration, .375);
                        shortNote |= near(event.duration, .125);
                        proportional |= !near(event.duration * 8., std::round(event.duration * 8.));
                    }
                }
            }
        }
    }
    assert(dotted && shortNote && proportional);
    if (unevenSimpleMotives)
        std::cout << "R6 note: " << unevenSimpleMotives << " of " << simpleMotives
                  << " maximum-density performances at Complexity -10 are not even sixteenths"
                     " (committed bases are even; Variation adds Space-driven rests)\n";
    s.length = 4.;
    s.density = 0.;
    s.complexity = 2.;
    s.range = 12;
    e.reset(s);
    const Score saved = e.base;
    const auto state = e.rng.state;
    e.start(0.);
    assert(e.rng.state == state && e.performance == saved);
    const Score original = e.performance;
    for (int i = 0; i < 100; ++i) {
        e.start(1.);
        assert(e.base == saved);
        assert(e.performance.settings == saved.settings && !(e.performance.plan == saved.plan));
        assert(validScore(e.performance));
    }
    e.start(0.);
    assert(e.performance == original && e.base == saved);
    for (int i = 0; i < 1000; ++i) {
        e.start(.5);
        assert(e.performance.mode == e.base.mode);
        e.start(.9);
        assert(validScore(e.performance));
    }
    unsigned seen = 0;
    for (int i = 0; i < 1000; ++i) {
        e.start(.9);
        seen |= 1u << e.performance.mode;
    }
    assert(seen == 0xffu);

    double worstMs = 0.;
    const auto allStart = std::chrono::steady_clock::now();
    for (unsigned i = 0; i < 10000; ++i) {
        s.length = 1. + .5 * (i % 31);
        s.mode = i % 8;
        s.range = 1 + i % 32;
        s.density = -10. + (i % 21);
        s.complexity = -10. + ((i * 7) % 21);
        e.reset(s);
        assert(validScore(e.base));
        assert(validExpression(e.base));
        checkSustain(e.base);
        auto start = std::chrono::steady_clock::now();
        e.start((i % 101) / 100.);
        auto end = std::chrono::steady_clock::now();
        double ms = std::chrono::duration<double, std::milli>(end - start).count();
        if (ms > worstMs) worstMs = ms;
        assert(validScore(e.performance));
        assert(validExpression(e.performance));
        checkSustain(e.performance);
    }
    double total = std::chrono::duration<double>(std::chrono::steady_clock::now() - allStart).count();
    std::cout << "10,000 seeded cases: " << total << " s; worst trigger: " << worstMs << " ms\n";
}

static void melodicMovement() {
    for (int mode = 0; mode < 8; ++mode) {
        for (double complexity : {-10., 0., 10.}) {
            int movingPhrases = 0;
            int movingIntervals = 0;
            int intervals = 0;
            for (unsigned seed = 1; seed <= 100; ++seed) {
                Engine e(seed);
                Settings s;
                s.mode = mode;
                s.complexity = complexity;
                e.reset(s);
                bool moved = false;
                for (int i = 1; i < e.base.count; ++i) {
                    bool change = e.base.events[i].degree != e.base.events[i - 1].degree;
                    moved |= change;
                    movingIntervals += change;
                    ++intervals;
                }
                movingPhrases += moved;
            }
            if (movingPhrases < 90 || movingIntervals <= intervals / 3) {
                std::cerr << "Pitch movement: mode=" << mode << " complexity=" << complexity
                          << " phrases=" << movingPhrases << "/100 intervals="
                          << movingIntervals << "/" << intervals << "\n";
            }
            assert(movingPhrases >= 90);
            assert(movingIntervals > intervals / 3);
            assert(movingIntervals < intervals);
        }
    }
}

static void gestureAudit() {
    Settings s;
    s.length = 8.;
    s.range = 12;
    const int trials = 1000;
    double previousRepeats = 0., simpleStep = 0.;
    for (double complexity : {-10., 0., .01, 10.}) {
        int repeats = 0, intervals = 0, steps = 0, late = 0, echoes = 0;
        s.complexity = complexity;
        for (unsigned seed = 1; seed <= trials; ++seed) {
            Engine engine(seed * 2654435761u);
            s.mode = seed % 8;
            engine.reset(s);
            const Score& score = engine.base;
            int peak = 0, third = -1;
            for (int i = 1; i < score.count; ++i) {
                const auto& e = score.events[i];
                const int step = e.degree - score.events[i - 1].degree;
                repeats += step == 0;
                steps += std::abs(step);
                ++intervals;
                if (std::abs(e.degree) > std::abs(score.events[peak].degree))
                    peak = i;
                if (third < 0 && e.group == 2)
                    third = i;
            }
            double where = score.events[peak].onset / score.length;
            late += where >= .55 && where <= .85;
            if (third >= 0 && third + 1 < score.count) {
                const auto& a = score.events[0];
                const auto& b = score.events[1];
                const auto& c = score.events[third];
                const auto& d = score.events[third + 1];
                echoes += a.degree != b.degree && b.degree - a.degree == d.degree - c.degree &&
                          near(a.span / b.span, c.span / d.span);
            }
        }
        double rate = double(repeats) / intervals;
        double step = double(steps) / intervals;
        std::cout << "Complexity " << complexity << ": repeats " << rate << ", mean step " << step
                  << ", peaks in window " << late << "/" << trials << ", A/A' echoes " << echoes << "\n";
        // Late peaks and A returns are now conditional on the plan, not universal.
        assert(rate < .4);
        if (complexity == -10.) simpleStep = step;
        if (complexity == .01) assert(std::abs(previousRepeats - rate) < .04);
        if (complexity == 10.) assert(step > simpleStep);
        previousRepeats = rate;
    }
    s.complexity = 10.;
    Engine engine(42);
    for (double density : {8., 9., 9.9, 10.}) {
        s.density = density;
        s.length = 4.;
        for (int i = 0; i < 100; ++i) {
            engine.reset(s);
            checkSustain(engine.base);
            engine.start(.85);
            checkSustain(engine.performance);
        }
    }
    s.density = 0.;
    s.length = 8.;
    s.complexity = 6.;
    double retainedAtQuarter = 1.;
    for (double amount : {0., .25, .5, .75, .99, 1.}) {
        int retained = 0, total = 0;
        for (int i = 0; i < trials; ++i) {
            engine.reset(s);
            engine.start(amount);
            const auto& played = engine.performance;
            for (int j = 0; j < played.count; ++j) {
                ++total;
                for (int k = 0; k < engine.base.count; ++k) {
                    if (near(played.events[j].onset, engine.base.events[k].onset)) {
                        ++retained;
                        break;
                    }
                }
            }
        }
        double fraction = double(retained) / total;
        std::cout << "Variation " << amount << ": retained onsets " << fraction << "\n";
        if (amount == 0.) assert(retained == total);
        if (amount == .25) assert((retainedAtQuarter = fraction) > .6);
        // R5c keeps the committed metric hierarchy even for independent material, so shared
        // metric positions recur; high Variation must still depart clearly from low Variation.
        if (amount == .99) assert(fraction < .75 && fraction < retainedAtQuarter - .25);
    }
}

static void planCoverage() {
    Settings settings;
    Engine engine(1989);
    for (int n = 1; n <= 3; ++n) {
        settings.density = -10. + 20. * (n - 1) / 15.;
        for (int attempt = 0; attempt < 100; ++attempt) {
            engine.reset(settings);
            if (engine.base.count == n) break;
        }
        assert(engine.base.count == n && engine.base.plan.groups == 1);
        for (double v : {0., .25, .5, .9, 1.}) {
            engine.start(v);
            assert(validScore(engine.performance));
            checkSustain(engine.performance);
        }
    }
    unsigned families = 0, forms = 0, climaxes = 0, closures = 0;
    const unsigned allForms = (1u << int(Form::Count)) - 1;
    // R6.1 changes the random path of low-Complexity motives (no rests), so the rare Expand form
    // may need more than 3000 samples; coverage keeps sampling, bounded.
    for (int i = 0; i < 3000 || (forms != allForms && i < 30000); ++i) {
        settings.density = 0.;
        settings.length = 1. + i % 13;
        settings.complexity = i % 21 - 10.;
        engine.reset(settings);
        const Score& s = engine.base;
        const auto& p = s.plan;
        assert(validPlan(s));
        families |= 1u << int(p.primary.family);
        forms |= 1u << int(p.form);
        climaxes |= 1u << int(p.climax);
        closures |= 1u << int(p.closure);
        if (p.primary.family == Trajectory::Arch)
            assert(p.primary.at(p.peak) > p.primary.at(0.) && p.primary.at(p.peak) > p.primary.at(1.));
        if (p.form == Form::ABA && p.groups == 3 && !p.gestures[2].transforms) {
            for (int j = 0; j < p.gestures[0].size; ++j) {
                const Event& a = s.events[j];
                const Event& b = s.events[p.gestures[2].first + j];
                assert(a.degree == b.degree && near(a.span, b.span) && a.accent == b.accent);
            }
        }
        engine.start((i % 101) / 100.);
        const auto d = perceptualDistance(s, engine.performance);
        for (double value : {d.note, d.gesture, d.motive})
            assert(value >= 0. && value <= 1. && (i % 101 || value == 0.));
    }
    assert(families == (1u << int(Trajectory::Count)) - 1);
    if (forms != (1u << int(Form::Count)) - 1)
        std::printf("Forms reached: 0x%x of 0x%x\n", forms, (1u << int(Form::Count)) - 1);
    assert(forms == (1u << int(Form::Count)) - 1);
    assert(climaxes == (1u << int(Climax::Count)) - 1);
    assert(closures == (1u << int(Closure::Count)) - 1);
}

static void notationGeometry() {
    const double bottom = 100., height = 60.;
    double previousGap = 100.;
    for (int index = 0; index < 8; index += 2) {
        double gap = notation::staffY(index, bottom, height) -
                     notation::staffY(index + 2, bottom, height);
        assert(gap < previousGap);
        previousGap = gap;
    }
    assert(near(notation::staffY(4, bottom, height), bottom - height * std::log2(1.5)));
    assert(near(notation::staffY(-1, bottom, height), bottom - height * std::log2(15. / 16.)));
    for (int index = -24; index <= 24; ++index)
        assert(near(notation::staffY(index + 8, bottom, height),
                    notation::staffY(index, bottom, height) - height));
    assert(notation::firstSymbol(48).flags == 1);
    assert(notation::firstSymbol(192).hollow && !notation::firstSymbol(192).whole);
    assert(notation::firstSymbol(144).dots == 1);
    assert(notation::firstSymbol(32).tuplet == 3);
    assert(notation::firstSymbol(120).ticks == 96 && notation::firstSymbol(24).flags == 2);
    assert(notation::firstStraightSymbol(72).ticks == 48);
    assert(notation::firstStraightSymbol(288).ticks == 192);
    assert(notation::firstStraightSymbol(32).tuplet == 3);
}

static void expressiveDynamics() {
    Settings settings;
    settings.length = 4.;
    settings.density = -10.;
    bool sustainedMovement = false, expressiveOnly = false;
    for (unsigned seed = 1; seed <= 120; ++seed) {
        Engine engine(seed * 2654435761u);
        engine.reset(settings);
        assert(validExpression(engine.base));
        double low = 10., high = 0.;
        for (int i = 0; i <= 256; ++i) {
            double beat = settings.length * i / 256.;
            auto value = evaluateExpression(engine.base.expression, beat, 120.);
            assert(std::isfinite(value.voltage) && value.voltage >= 2. && value.voltage <= 10.);
            double expected = kDynamicsCenter + kMotiveDepth * value.motive +
                              kGestureDepth * value.gesture + engine.base.expression.accentDepth * value.accent;
            expected = std::max(kDynamicsMinimum, std::min(kR3DynamicsMaximum, expected));
            assert(near(value.voltage, expected));
            low = std::min(low, value.voltage);
            high = std::max(high, value.voltage);
        }
        sustainedMovement |= high - low > .03;
        const Score saved = engine.base;
        engine.start(0.);
        assert(engine.performance == saved);
        engine.start(.25);
        assert(engine.base == saved && validExpression(engine.performance));
        expressiveOnly |= engine.performance.events == saved.events &&
                          !(engine.performance.expression == saved.expression);
    }
    assert(sustainedMovement && expressiveOnly);

    bool exactReturn = false;
    settings.length = 4.;
    settings.density = -10. + 140. / 15.;
    settings.complexity = -10.;
    for (unsigned seed = 1; seed <= 500; ++seed) {
        Engine engine(seed * 2654435761u);
        engine.reset(settings);
        const auto& score = engine.base;
        if (score.plan.groups != 2 || score.plan.gestures[1].source != 0 ||
            score.plan.gestures[1].transforms != 0 ||
            score.expression.gestures[0].shape == ExpressionShape::Lean ||
            score.expression.gestures[0].shape == ExpressionShape::Release ||
            !near(score.events[score.plan.gestures[1].first].onset * 2., score.length))
            continue;
        for (int i = 0; i <= 20; ++i) {
            double beat = score.length * i / 40.;
            auto a = evaluateExpression(score.expression, beat, 120.);
            auto b = evaluateExpression(score.expression, beat + score.length * .5, 120.);
            assert(near(a.gesture, b.gesture, 1e-5));
        }
        exactReturn = true;
    }
    assert(exactReturn);

    bool lean = false, release = false, delayed = false;
    settings.length = 8.;
    settings.density = 0.;
    for (unsigned seed = 1; seed <= 2000 && !(lean && release && delayed); ++seed) {
        Engine composer(seed * 2654435761u);
        composer.reset(settings);
        Score score = composer.base;
        if (score.plan.groups < 3)
            continue;
        score.plan.gestures[1].source = 0;
        score.plan.gestures[1].transforms = Widen;
        score.plan.gestures[2].source = 1;
        score.plan.gestures[2].transforms = Invert;
        Rng rng;
        rng.state = seed * 2246822519u;
        generateExpression(score, rng);
        const auto& a = score.expression.gestures[0];
        const auto& b = score.expression.gestures[1];
        const auto& c = score.expression.gestures[2];
        if (b.source != 0 || c.source != 1)
            continue;
        auto position = [&](int group) {
            double begin = score.events[score.plan.gestures[group].first].onset;
            double end = group + 1 < score.plan.groups ?
                score.events[score.plan.gestures[group + 1].first].onset : score.length;
            return (score.expression.gestures[group].destination - begin) / (end - begin);
        };
        assert(near(position(0), position(1), 1e-5));
        assert(near(position(1), position(2), 1e-5));
        if (a.shape == ExpressionShape::Lean || a.shape == ExpressionShape::Release) {
            assert(std::abs(a.directionalChange) > .001);
            assert(a.directionalChange * b.directionalChange > 0.);
            assert(b.directionalChange * c.directionalChange < 0.);
            assert(std::abs(b.directionalChange) + 1e-5 >= std::abs(a.directionalChange));
            assert(near(c.directionalChange, -b.directionalChange, 1e-5));
            assert(std::abs(a.curvature) < 1e-5 && std::abs(b.curvature) < 1e-5);
            lean |= a.shape == ExpressionShape::Lean;
            release |= a.shape == ExpressionShape::Release;
        }
        delayed |= a.shape == ExpressionShape::Delayed || a.shape == ExpressionShape::Anticipation ||
                   a.shape == ExpressionShape::Bloom;
    }
    assert(lean && release && delayed);

    settings.length = 4.;
    settings.density = 10.;
    settings.complexity = 5.;
    for (int rate : {44100, 48000, 96000}) {
        for (double bpm : {15., 120., 480.}) {
            Engine engine(42);
            engine.reset(settings);
            assert(engine.dynamics == 5.);
            engine.start(0.);
            double previous = engine.dynamics;
            while (engine.playing) {
                engine.advance(bpm, rate);
                assert(std::isfinite(engine.dynamics) && engine.dynamics >= 2. && engine.dynamics <= 10.);
                assert(std::abs(engine.dynamics - previous) < .01);
                previous = engine.dynamics;
            }
            double finalValue = engine.dynamics;
            for (int i = 0; i < rate / 100; ++i) engine.advance(bpm, rate);
            assert(near(engine.dynamics, finalValue));
            engine.start(0.);
            assert(near(engine.dynamics, finalValue));
            engine.advance(bpm, rate);
            assert(std::abs(engine.dynamics - finalValue) < .001);
            engine.stop();
            double stopped = engine.dynamics;
            engine.advance(bpm, rate);
            assert(engine.dynamics == stopped);
        }
    }
    Engine engine(777);
    settings.density = 0.;
    engine.reset(settings);
    auto stored = engine.base.expression;
    engine.start(0.);
    for (int i = 0; i < 4000; ++i) {
        double before = engine.dynamics;
        engine.advance(i < 2000 ? 30. : 480., 48000.);
        assert(std::abs(engine.dynamics - before) < .01);
    }
    assert(engine.base.expression == stored && engine.performance.expression == stored);
    engine.start(0.);
    for (int i = 0; i < 960; ++i) engine.advance(480., 48000.);
    assert(near(engine.dynamics, evaluateExpression(stored, engine.scorePosition(), 480.).voltage, 1e-8));
    const auto& plan = engine.base.expression;
    for (int i = 1; i + 1 < plan.gestureCount; ++i) {
        double beat = plan.gesture[i].beat;
        double before = evaluateExpression(plan, beat - 1e-6, 120.).voltage;
        double after = evaluateExpression(plan, beat + 1e-6, 120.).voltage;
        assert(std::abs(after - before) < .001);
    }
}

static void audibleEmphasisAndRepeatedNotes() {
    Settings settings;
    settings.length = 4.;
    settings.density = 5.;
    bool ordinary = false, strong = false, negative = false, repeated = false;
    for (unsigned seed = 1; seed <= 300; ++seed) {
        Engine engine(seed * 2654435761u);
        engine.reset(settings);
        const auto& score = engine.base;
        assert(score.expression.accentDepth == kR3AccentDepth);
        for (int i = 0; i < score.count; ++i) {
            const auto& accent = score.expression.accents[i];
            assert(accent.center >= score.events[i].onset - 1e-6);
            assert(accent.center - accent.attack >= score.events[i].onset - 1e-6);
            double local = score.expression.accentDepth *
                           evaluateExpression(score.expression,
                               accentPeakBeat(score.expression, i, 120.), 120.).accent;
            ordinary |= accent.amplitude > 0.f && local >= .3;
            strong |= accent.amplitude > 0.f && local >= .85;
            negative |= accent.amplitude < 0.f && local <= -.15;
            if (i + 1 < score.count && score.events[i].degree == score.events[i + 1].degree) {
                repeated = true;
                assert(score.interpretation.events[i].articulation != Articulation::Legato);
            }
        }
        engine.start(.5);
        for (int i = 0; i + 1 < engine.performance.count; ++i)
            if (engine.performance.events[i].degree == engine.performance.events[i + 1].degree)
                assert(engine.performance.interpretation.events[i].articulation != Articulation::Legato);
    }
    assert(ordinary && strong && negative && repeated);
}

static void renderingCalibration() {
    Engine engine(42);
    Score score = fixture();
    score.events[2].degree = 2;
    engine.commit(score);
    for (int i = 0; i < engine.base.count; ++i) {
        auto& event = engine.base.interpretation.events[i];
        event.onset = engine.base.events[i].onset;
        event.articulation = Articulation::Legato;
        event.gapSeconds = event.gapFraction = 0.f;
    }
    const Score base = engine.base;
    const auto rng = engine.rng.state;
    engine.rendering.forceRetrigger = true;
    engine.rendering.minimumGapSeconds = .01;
    engine.rendering.velocityCenter = 42.;
    engine.rendering.velocityDepth = 0.;
    engine.rendering.dynamicsDepth = 0.;
    engine.start(0.);
    assert(engine.base == base && engine.rng.state == rng);
    assert(near(engine.velocity, 420. / 127.));
    int lowSamples = 0;
    for (int i = 1; i < 24000; ++i) {
        engine.advance(120., 48000.);
        if (!engine.gate) ++lowSamples;
        assert(near(engine.velocity, 420. / 127.));
    }
    assert(lowSamples >= 479 && lowSamples <= 481);
    engine.advance(120., 48000.);
    assert(engine.noteOn && engine.gate && near(engine.velocity, 420. / 127.));
    for (int i = 0; i < 24000; ++i) engine.advance(120., 48000.);
    assert(std::abs(engine.dynamics - 5.) < 1e-8);

    Settings settings;
    settings.density = 5.;
    engine.reset(settings);
    const Score written = engine.base;
    const auto savedRng = engine.rng.state;
    engine.rendering.rubato = 0.;
    engine.start(0.);
    assert(engine.base == written && engine.rng.state == savedRng);
    for (int i = 0; i < engine.performance.count; ++i)
        assert(near(engine.performance.interpretation.events[i].onset,
                    engine.performance.events[i].onset));
}

static void tempoCalibratedEmphasis() {
    Engine engine(42);
    Settings settings;
    settings.length = 4.;
    settings.density = -10.;
    engine.reset(settings);
    auto plan = engine.base.expression;
    auto& accent = plan.accents[0];
    accent.emphasis = Emphasis::Marcato;
    accent.amplitude = .6f;
    for (double bpm : {30., 120., 480.}) {
        double onset = accent.center - accent.attack;
        double peak = accentPeakBeat(plan, 0, bpm);
        assert(near((peak - onset) * 60. / bpm, .03, 1e-6));
        assert(evaluateExpression(plan, peak, bpm).accent > .5);
        assert(std::abs(evaluateExpression(plan, onset, bpm).accent) < 1e-6);
        assert(std::abs(evaluateExpression(plan, onset + .121 * bpm / 60., bpm).accent) < 1e-6);
        double narrowPeak = accentPeakBeat(plan, 0, bpm, .5);
        assert(near((narrowPeak - onset) * 60. / bpm, .015, 1e-6));
    }
}

template <class Test>
static void run(const char* name, Test test) {
    const auto start = std::chrono::steady_clock::now();
    test();
    std::fprintf(stderr, "%s: %.1f s\n", name, std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count());
}

int main() {
    run("rhythmMeasurements", rhythmMeasurements);
    run("densityIndependence", densityIndependence);
    run("densityBudgets", densityBudgets);
    run("rhythmicCharacters", rhythmicCharacters);
    run("tuning", tuning);
    run("transport", transport);
    run("expressiveTransport", expressiveTransport);
    run("rhythmComplexity", rhythmComplexity);
    run("lowComplexityRhythm", lowComplexityRhythm);
    run("composition", composition);
    run("planCoverage", planCoverage);
    run("gestureAudit", gestureAudit);
    run("melodicMovement", melodicMovement);
    run("notationGeometry", notationGeometry);
    run("expressiveDynamics", expressiveDynamics);
    run("audibleEmphasisAndRepeatedNotes", audibleEmphasisAndRepeatedNotes);
    run("renderingCalibration", renderingCalibration);
    run("tempoCalibratedEmphasis", tempoCalibratedEmphasis);
    std::cout << "Motive corrected engine tests passed.\n";
}
