// R6 composer contracts: correctness requirements that hold at every setting, plus the
// compositional guarantees R6 introduces (metre first, truthful restatements, shared
// vocabulary, nested cells, determinism).
#include "../src/motive.hpp"
#include "../src/motive_composer.hpp"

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
            if (space <= 0.) assert(e.kind == WrittenEventKind::Note);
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

}

int main() {
    invariants();
    metreFirst();
    truthfulRestatements();
    vocabularyOrder();
    determinism();
    std::printf("Motive R6 composer tests passed.\n");
    return 0;
}
