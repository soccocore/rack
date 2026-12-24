// R6 composer contracts: correctness requirements that hold at every setting, plus the
// compositional guarantees R6 introduces (metre first, truthful restatements, shared
// vocabulary, nested cells, determinism).
#include "../src/motive.hpp"
#include "../src/motive_composer.hpp"
#include "../src/motive_performance.hpp"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <memory>

using namespace motive;

namespace {

int oddPart(std::int64_t d) {
    while (d > 0 && d % 2 == 0) d /= 2;
    return int(d);
}

Settings settingsFor(double length, double density, double complexity, int range, double attachment,
                     double space, int mode) {
    Settings s;
    s.length = length;
    s.density = density;
    s.complexity = complexity;
    s.range = range;
    s.mode = mode;
    s.character.metricAttachment = attachment;
    s.character.space = space;
    return s;
}

// Mandatory correctness at every setting of a broad grid.
void invariants() {
    int cases = 0;
    std::unique_ptr<Engine> engine;
    for (double length : {1., 2.5, 4., 7.5, 16.})
    for (double density : {-10., -5., 0., 5., 10.})
    for (double complexity : {-10., -4., 0., 4., 10.})
    for (int range : {1, 6, 32})
    for (double attachment : {0., 1.})
    for (double space : {0., .6})
    for (unsigned seed = 1; seed <= 2; ++seed) {
        const Settings s = settingsFor(length, density, complexity, range, attachment, space, int(seed % 8));
        engine.reset(new Engine(seed * 2654435761u + unsigned(cases)));
        engine->reset(s);
        const Score& b = engine->base;
        ++cases;
        assert(validScore(b) && validPlan(b) && validWrittenTimeline(b));
        assert(validMetricStructure(b) && validGesturalStructure(b) && validMelodicSkeleton(b));
        assert(b.count >= b.budget.minimum && b.count <= b.budget.maximum);
        assert(b.written.events[0].kind == WrittenEventKind::Note && b.written.events[0].onset == RationalBeat());
        if (density <= -10.) assert(b.count == 1 && b.written.count == 1);
        const double c = (complexity + 10.) / 20.;
        for (int i = 0; i < b.written.count; ++i) {
            const auto& e = b.written.events[i];
            if (space <= 0. || complexity <= -6.) assert(e.kind == WrittenEventKind::Note);
            assert(e.duration >= RationalBeat(1, 16));
            assert(kRhythmGrid % e.duration.denominator() == 0 && kRhythmGrid % e.onset.denominator() == 0);
            if (c < kTripletComplexity) {
                // Binary vocabulary on the 1/16-beat grid below the triplet threshold.
                assert(16 % e.duration.denominator() == 0 && 16 % e.onset.denominator() == 0);
            }
        }
        const int low = -(range / 2), high = low + range;
        for (int i = 0; i < b.count; ++i) assert(b.events[i].degree >= low && b.events[i].degree <= high);
    }
    std::printf("invariants: %d bases\n", cases);
}

// The metre is generated first, from its stored type and seed, and is reused exactly by
// independent recomposition at maximum Variation.
void metreFirst() {
    for (unsigned seed = 1; seed <= 60; ++seed) {
        Engine engine(seed * 747796405u);
        engine.reset(settingsFor(6., 2., double(seed % 21) - 10., 12, .5, .3, 0));
        Score rebuilt = engine.base;
        assert(buildMetricStructure(rebuilt, false));
        assert(rebuilt.metric == engine.base.metric);
        engine.commit(engine.base);
        engine.start(1.);
        assert(engine.performance.metric == engine.base.metric);
        assert(engine.performance.plan.rhythm.metricSeed == engine.base.plan.rhythm.metricSeed);
    }
}

// A restatement reported as literal (no transforms) is literally identical; one that the
// composer had to adjust reports the adjustment.
void truthfulRestatements() {
    int literal = 0, derived = 0;
    for (unsigned seed = 1; seed <= 1500; ++seed) {
        Engine engine(seed * 2654435761u);
        engine.reset(settingsFor(1. + seed % 12, double(seed % 7) - 3., double(seed % 21) - 10., 10, .6, .3,
                                 int(seed % 8)));
        const Score& s = engine.base;
        for (int k = 1; k < s.plan.groups; ++k) {
            const auto& g = s.plan.gestures[k];
            if (g.source < 0) continue;
            ++derived;
            if (g.transforms) continue;
            ++literal;
            const auto& a = s.plan.gestures[g.source];
            assert(g.size == a.size);
            for (int j = 0; j < g.size; ++j) {
                const Event& x = s.events[a.first + j];
                const Event& y = s.events[g.first + j];
                assert(x.degree == y.degree && std::abs(x.span - y.span) < 1e-12 && x.accent == y.accent);
            }
        }
    }
    assert(literal > 0 && derived > literal);
    std::printf("restatements: %d derived gestures, %d literal\n", derived, literal);
}

// Complexity opens subdivision families in order and never changes how many notes Density asks
// for; tuplets are absent below the triplet threshold and present above it.
void vocabularyOrder() {
    int tuplets[3] = {}, nested = 0;
    const double levels[] = {-4., 2., 10.};
    for (unsigned seed = 1; seed <= 400; ++seed)
        for (int level = 0; level < 3; ++level) {
            Engine engine(seed * 2246822519u);
            engine.reset(settingsFor(4., 4., levels[level], 10, .5, .2, 0));
            const Score& s = engine.base;
            bool odd = false;
            for (int i = 0; i < s.written.count; ++i) odd |= oddPart(s.written.events[i].duration.denominator()) > 1;
            tuplets[level] += odd;
            if (level == 2)
                for (int n = 0; n < s.gestural.count; ++n) {
                    const auto& node = s.gestural.nodes[n];
                    if (node.kind == GesturalNodeKind::Subdivision && node.parent >= 0 &&
                        s.gestural.nodes[node.parent].kind == GesturalNodeKind::Subdivision) {
                        ++nested;
                        break;
                    }
                }
        }
    assert(tuplets[0] == 0 && tuplets[1] > 0 && tuplets[2] > tuplets[1]);
    assert(nested > 0);
    std::printf("vocabulary: tuplet motives %d / %d / %d, nested %d\n", tuplets[0], tuplets[1], tuplets[2], nested);
}

// Composition is a function of the engine's RNG state and the settings.
void determinism() {
    for (unsigned seed = 1; seed <= 40; ++seed) {
        const Settings s = settingsFor(5., double(seed % 21) - 10., double(seed % 17) - 8., 14, .4, .5, 3);
        Engine a(seed), b(seed);
        a.reset(s);
        b.reset(s);
        assert(a.base == b.base && a.rng.state == b.rng.state);
    }
}

double silenceFraction(const Score& s) {
    RationalBeat rest;
    for (int i = 0; i < s.written.count; ++i)
        if (s.written.events[i].kind == WrittenEventKind::Rest) rest = rest + s.written.events[i].duration;
    return rest.beats() / s.length;
}

// R6.1 section 2: Complexity scales Space's influence, in composition and in Variation.
void complexityGatesSpace() {
    const double table[][2] = {{-10., 0.}, {-8., 0.}, {-6., 0.}, {-4., .25}, {-2., .5},
                               {0., .75}, {2., 1.}, {4., 1.}, {10., 1.}};
    for (const auto& row : table) {
        assert(std::abs(spaceInfluence(row[0]) - row[1]) < 1e-12);
        Settings s;
        s.complexity = row[0];
        s.character.space = .8;
        assert(std::abs(effectiveSpace(s) - .8 * row[1]) < 1e-12);
    }
    assert(std::abs(spaceInfluence(-5.) - .125) < 1e-12 && std::abs(spaceInfluence(1.) - .875) < 1e-12);

    std::printf("Complexity  mean silence (Space .3 / .7 / 1)  motives with rests\n");
    std::unique_ptr<Engine> engine, silent;
    double previous = -1.;
    for (int complexity = -10; complexity <= 10; complexity += 2) {
        double silence[3] = {0., 0., 0.};
        int withRests = 0, cases = 0;
        const double spaces[] = {.3, .7, 1.};
        for (int k = 0; k < 3; ++k)
        for (double length : {2., 4., 8., 16.})
        for (double density : {-8., -3., 0., 5., 10.})
        for (double attachment : {0., .6, 1.})
        for (unsigned seed = 1; seed <= 3; ++seed) {
            const Settings s = settingsFor(length, density, complexity, 8, attachment, spaces[k], int(seed % 8));
            const std::uint32_t state = seed * 2246822519u + unsigned(cases) * 31u;
            engine.reset(new Engine(state));
            engine->reset(s);
            const Score& b = engine->base;
            assert(b.written.events[0].kind == WrittenEventKind::Note);
            const double fraction = silenceFraction(b);
            silence[k] += fraction;
            withRests += fraction > 0.;
            ++cases;
            if (complexity <= -6) {
                // No written rests, and the composition is otherwise exactly the Space 0 one:
                // articulation and every other decision are untouched.
                assert(fraction == 0.);
                silent.reset(new Engine(state));
                Settings none = s;
                none.character.space = 0.;
                silent->reset(none);
                Score expected = silent->base;
                expected.settings.character.space = s.character.space;
                assert(expected == b);
                // Variation does not add rests either, at any Variation setting.
                for (double v : {.25, .5, .75, .95, 1.}) {
                    engine->start(v, 120.);
                    assert(silenceFraction(engine->performance) == 0.);
                    assert(engine->performance.written.events[0].kind == WrittenEventKind::Note);
                }
            }
        }
        for (double& value : silence) value /= cases / 3;
        std::printf("%+5d V     %.3f / %.3f / %.3f                   %d of %d\n", complexity,
                    silence[0], silence[1], silence[2], withRests, cases);
        if (complexity <= -6) assert(withRests == 0);
        else assert(withRests > 0 && silence[2] + 1e-9 >= .6 * previous);
        if (complexity > -6 && complexity <= 2) assert(silence[2] > previous);
        previous = silence[2];
    }
}

// Saved and committed material is recalled exactly even where new generation forbids rests.
void committedRestsPreserved() {
    int checked = 0;
    for (unsigned seed = 1; seed <= 40 && checked < 12; ++seed) {
        Engine composer(seed * 2654435761u);
        composer.reset(settingsFor(8., 3., 6., 10, .5, .8, int(seed % 8)));
        Score saved = composer.base;
        if (silenceFraction(saved) <= 0.) continue;
        saved.settings.complexity = -8.;  // An R6 motive with rests, saved at low Complexity.
        Engine engine(seed);
        engine.commit(saved);
        engine.start(0., 120.);
        assert(engine.performance == engine.base && silenceFraction(engine.base) == silenceFraction(saved));
        for (double v : {.25, .5, .75})
            for (int repeat = 0; repeat < 3; ++repeat) {
                engine.start(v, 120.);
                assert(silenceFraction(engine.performance) <= silenceFraction(saved) + 1e-12);
                assert(engine.base.written == saved.written);
            }
        ++checked;
    }
    assert(checked >= 6);
}

// R6.1 section 1: playback from 1 to 480 BPM, at 48 kHz, including tempo modulation.
void slowTempoPlayback() {
    Settings s = settingsFor(4., 2., 2., 10, .6, .5, 3);
    std::unique_ptr<Engine> engine;
    Score base;
    for (unsigned seed = 1; ; ++seed) {
        engine.reset(new Engine(seed * 362437u));
        engine->reset(s);
        if (engine->base.written.count > engine->base.count && engine->base.count >= 4) break;
    }
    base = engine->base;
    const double rate = 48000.;
    for (double bpm : {1., 2., 5., 10., 15., 60., 120., 480.}) {
        engine->commit(base);
        engine->start(0., bpm);
        const Score& p = engine->performance;
        const double samplesPerBeat = 60. * rate / bpm;
        long long sample = 0, gateOn = -1;
        int attacks = engine->noteOn ? 1 : 0, last = 0;
        double cursor = 0.;
        assert(engine->noteOn && engine->gate);
        while (engine->playing) {
            ++sample;
            engine->advance(bpm, rate);
            assert(std::isfinite(engine->position) && std::isfinite(engine->dynamics));
            const double score = engine->scorePosition();
            assert(score + 1e-9 >= cursor && score <= p.length + 1e-9);
            cursor = score;
            if (engine->noteOn) {
                // Each attack sounds on the first sample at or after its performed onset.
                const double onset = p.interpretation.events[attacks].onset * samplesPerBeat;
                assert(sample + 1e-10 * samplesPerBeat + 1e-6 >= onset && sample < onset + 1.0001);
                ++attacks;
                last = attacks - 1;
                gateOn = sample;
            }
            if (!engine->gate && gateOn >= 0) {
                // Gate releases inside the note, never after its performed end.
                assert(sample <= std::ceil(performedNoteEnd(p, last) * samplesPerBeat) + 1);
                gateOn = -1;
            }
        }
        assert(attacks == p.count && engine->end && !engine->gate);
        const double expected = p.length * samplesPerBeat;
        assert(std::abs(sample - expected) <= 1.0001);
        // The compensated position does not drift over tens of millions of samples.
        assert(std::abs(engine->position - p.length) < bpm / (60. * rate) + 1e-9);
        std::printf("%5.0f BPM: %lld samples (%.1f s) for %.1f beats, %d attacks\n", bpm, sample,
                    sample / rate, p.length, attacks);
    }
    // Continuous modulation between 1 and 480 BPM integrates exactly and completes.
    engine->commit(base);
    engine->start(0., 60.);
    double integral = 0.;
    long long sample = 0;
    while (engine->playing) {
        const double bpm = std::round(240.5 + 239.5 * std::sin(sample * 2. * 3.141592653589793 / (rate * 7.)));
        integral += bpm / (60. * rate);
        engine->advance(bpm, rate);
        ++sample;
        if (engine->playing) assert(std::abs(engine->position - integral) < 1e-9);
    }
    assert(engine->end && integral + 1e-9 >= base.length);
}

}

int main() {
    invariants();
    metreFirst();
    truthfulRestatements();
    vocabularyOrder();
    determinism();
    complexityGatesSpace();
    committedRestsPreserved();
    slowTempoPlayback();
    std::printf("Motive R6 and R6.1 composer tests passed.\n");
    return 0;
}
