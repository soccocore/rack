#include "../src/motive.hpp"
#include "../src/motive_r5b.hpp"

#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>
#include <vector>

using namespace motive;

namespace {

struct Part {
    RationalBeat duration;
    int degree;
    int gesture;
    bool rest;
};

Part note(std::int64_t n, std::int64_t d, int degree, int gesture) {
    return Part{RationalBeat(n, d), degree, gesture, false};
}

Part rest(std::int64_t n, std::int64_t d, int gesture) {
    return Part{RationalBeat(n, d), 0, gesture, true};
}

struct FixtureSettings {
    double complexity = 10., space = .5, attachment = 0.;
};

// Commits an explicit written fixture through the normal Engine::commit path.
std::unique_ptr<Score> fixture(const std::vector<Part>& parts, FixtureSettings options = FixtureSettings()) {
    std::unique_ptr<Score> score(new Score);
    Score& s = *score;
    RationalBeat cursor;
    int attacks = 0, groups = 0;
    for (std::size_t i = 0; i < parts.size(); ++i) {
        auto& event = s.written.events[i];
        event.kind = parts[i].rest ? WrittenEventKind::Rest : WrittenEventKind::Note;
        event.onset = cursor;
        event.duration = parts[i].duration;
        event.gesture = std::int16_t(parts[i].gesture);
        event.attack = std::int16_t(parts[i].rest ? -1 : attacks);
        if (!parts[i].rest) {
            s.events[attacks].degree = parts[i].degree;
            s.events[attacks].group = parts[i].gesture;
            auto& g = s.plan.gestures[parts[i].gesture];
            if (!g.size) g.first = std::uint16_t(attacks);
            ++g.size;
            ++attacks;
        }
        groups = std::max(groups, parts[i].gesture + 1);
        cursor = cursor + parts[i].duration;
    }
    s.written.count = int(parts.size());
    s.written.length = cursor;
    s.count = attacks;
    s.length = s.settings.length = cursor.beats();
    s.settings.complexity = options.complexity;
    s.settings.character.space = options.space;
    s.settings.character.metricAttachment = options.attachment;
    s.plan.groups = groups;
    s.budget.minimum = std::max(1, attacks - 3);
    s.budget.target = s.budget.realized = attacks;
    s.budget.maximum = std::min(kMaxEvents, attacks + 4);
    assert(compileWrittenTimeline(s));
    std::unique_ptr<Engine> engine(new Engine(7));
    engine->commit(s);
    *score = engine->base;
    return score;
}

void checkStructure(const Score& base, const Score& varied, const VariationCorrespondence& c) {
    assert(preservesCommittedIdentity(base, varied));
    assert(validCorrespondence(base, varied, c));
    assert(validWrittenTimeline(varied));
    assert(validMetricStructure(varied));
    assert(validGesturalStructure(varied));
    assert(validMelodicSkeleton(varied));
    assert(varied.metric == base.metric);
    for (int i = 0; i < varied.written.count; ++i) {
        const int node = varied.written.events[i].hierarchy;
        assert(node >= 0 && node < varied.gestural.count);
        assert(varied.gestural.nodes[node].firstWritten == i);
    }
    for (int a = 0; a < varied.count; ++a)
        assert(varied.written.events[varied.written.attackToWritten[a]].attack == a);
}

// Completes a transformed composition the way Engine::start does and validates the result.
void interpret(const Score& base, Score& varied, const VariationCorrespondence& c, double amount,
               unsigned seed) {
    Rng rng;
    rng.state = seed;
    varyPerformance(varied, base, rng, amount, &c, false);
    varyExpression(varied, base, rng, amount, &c);
    bool rests = false;
    for (int i = 0; i < varied.written.count; ++i)
        rests |= varied.written.events[i].kind == WrittenEventKind::Rest;
    if (rests) assert(constrainPerformanceToWrittenPassages(varied));
    assert(validPerformance(varied));
    assert(validExpression(varied));
    assert(validScore(varied));
}

typedef bool (*Accept)(const Score& base, const Score& varied, const VariationCorrespondence& c);

bool tryOperation(const Score& base, Score& varied, VariationOperation operation, double v,
                  VariationCorrespondence& c, Accept accept = nullptr) {
    for (unsigned seed = 1; seed <= 200; ++seed) {
        Rng rng;
        rng.state = seed * 2654435761u;
        varied = base;
        std::uint32_t operations = 0;
        if (!applyVariationOperation(base, varied, operation, v, rng, c, operations)) continue;
        assert(operations >> int(operation) & 1u);
        checkStructure(base, varied, c);
        if (!accept || accept(base, varied, c)) return true;
    }
    return false;
}

std::vector<RationalBeat> durations(const Score& s, bool notesOnly = false) {
    std::vector<RationalBeat> out;
    for (int i = 0; i < s.written.count; ++i)
        if (!notesOnly || s.written.events[i].kind == WrittenEventKind::Note)
            out.push_back(s.written.events[i].duration);
    return out;
}

std::vector<int> degrees(const Score& s) {
    std::vector<int> out;
    for (int i = 0; i < s.count; ++i) out.push_back(s.events[i].degree);
    return out;
}

int rests(const Score& s) {
    int count = 0;
    for (int i = 0; i < s.written.count; ++i) count += s.written.events[i].kind == WrittenEventKind::Rest;
    return count;
}

bool sameOnsets(const Score& a, const Score& b) {
    if (a.count != b.count) return false;
    for (int i = 0; i < a.count; ++i)
        if (a.written.events[a.written.attackToWritten[i]].onset != b.written.events[b.written.attackToWritten[i]].onset)
            return false;
    return true;
}

RationalBeat gestureLength(const Score& s, int group) {
    RationalBeat total;
    bool inside = false;
    for (int i = 0; i < s.written.count; ++i) {
        const auto& e = s.written.events[i];
        if (e.kind == WrittenEventKind::Note) inside = s.events[e.attack].group == group;
        if (inside) total = total + e.duration;
    }
    return total;
}

std::vector<Part> runsAndLeaps() {
    return {note(1, 2, 0, 0), note(1, 4, 2, 0), note(1, 4, 4, 0), note(1, 1, 3, 0),
            note(1, 2, 2, 1), note(1, 4, 1, 1), note(1, 4, 0, 1), note(1, 1, -1, 1)};
}

std::vector<Part> restful() {
    return {note(1, 2, 0, 0), note(1, 2, 2, 0), rest(1, 2, 0), note(1, 2, 4, 0),
            note(1, 2, 3, 1), rest(1, 4, 1), note(1, 4, 2, 1), rest(1, 2, 1), note(1, 2, 0, 1)};
}

// ---- 56. Transformation fixtures ----------------------------------------------------------

void transformationFixtures() {
    std::unique_ptr<Score> varied(new Score);
    VariationCorrespondence c;
    const auto leaps = fixture(runsAndLeaps());
    const Score& base = *leaps;
    assert(base.count == 8 && base.plan.groups == 2);

    // Local rhythm reversal and duplet-triplet reversal.
    const auto mixed = fixture({note(1, 3, 0, 0), note(1, 3, 1, 0), note(1, 3, 2, 0), note(1, 2, 3, 0),
                                note(1, 2, 1, 0), note(2, 1, 0, 1)});
    assert(tryOperation(*mixed, *varied, VariationOperation::Reversal, .5, c));
    {
        const auto d = durations(*varied);
        assert(d[0] == RationalBeat(1, 2) && d[1] == RationalBeat(1, 2) && d[2] == RationalBeat(1, 3) &&
               d[3] == RationalBeat(1, 3) && d[4] == RationalBeat(1, 3) && d[5] == RationalBeat(2));
        assert(degrees(*varied) == degrees(*mixed));
        assert(realizedStrategy(*mixed, *varied, c) == VariationStrategy::Rhythmic);
        interpret(*mixed, *varied, c, .5, 1);
    }

    // Subdivision rotation: one run's durations are a cyclic rotation of the original.
    assert(tryOperation(base, *varied, VariationOperation::Rotation, .5, c));
    {
        const auto a = durations(base), b = durations(*varied);
        assert(a.size() == b.size() && a != b);
        bool rotated = false;
        for (int run = 0; run < 2 && !rotated; ++run) {
            const int first = 4 * run;
            for (int shift = 1; shift < 4 && !rotated; ++shift) {
                bool match = true;
                for (int i = 0; i < 4; ++i) match &= b[first + i] == a[first + (i + shift) % 4];
                rotated = match;
            }
        }
        assert(rotated);
        assert(realizedStrategy(base, *varied, c) == VariationStrategy::Rhythmic);
        interpret(base, *varied, c, .5, 2);
    }

    // Quintuplet replacement equalizes an unequal one-beat run into five quintuplet eighths.
    const auto five = fixture({note(1, 4, 0, 0), note(1, 4, 1, 0), note(1, 8, 2, 0), note(1, 8, 3, 0),
                               note(1, 4, 4, 0), note(1, 2, 2, 1), note(1, 2, 1, 1), note(2, 1, 0, 2)});
    assert(tryOperation(*five, *varied, VariationOperation::FamilyReplacement, .6, c,
        [](const Score&, const Score& v, const VariationCorrespondence&) {
            return v.written.events[0].duration == RationalBeat(1, 5);
        }));
    for (int i = 0; i < 5; ++i) assert(varied->written.events[i].duration == RationalBeat(1, 5));
    assert(varied->written.events[5].onset == RationalBeat(1));
    interpret(*five, *varied, c, .6, 3);
    // At minimum Complexity the quintuplet family is unavailable.
    FixtureSettings simple;
    simple.complexity = -10.;
    const auto plainFive = fixture({note(1, 4, 0, 0), note(1, 4, 1, 0), note(1, 8, 2, 0), note(1, 8, 3, 0),
                                    note(1, 4, 4, 0), note(1, 2, 2, 1), note(1, 2, 1, 1), note(2, 1, 0, 2)},
                                   simple);
    for (unsigned seed = 1; seed <= 60; ++seed) {
        Rng rng;
        rng.state = seed;
        *varied = *plainFive;
        std::uint32_t operations = 0;
        if (applyVariationOperation(*plainFive, *varied, VariationOperation::FamilyReplacement, .6, rng, c, operations))
            for (int i = 0; i < varied->written.count; ++i) {
                std::int32_t d = varied->written.events[i].duration.denominator();
                while (d % 2 == 0) d /= 2;
                assert(d == 1);
            }
    }

    // Augmented and diminished gestures exchange duration proportionally.
    assert(tryOperation(base, *varied, VariationOperation::Augmentation, .7, c));
    {
        const RationalBeat a0 = gestureLength(base, 0), a1 = gestureLength(base, 1);
        const RationalBeat b0 = gestureLength(*varied, 0), b1 = gestureLength(*varied, 1);
        assert(a0 + a1 == b0 + b1 && a0 != b0);
        for (int g = 0; g < 2; ++g) {
            const RationalBeat ratio = gestureLength(*varied, g) / gestureLength(base, g);
            for (int i = 0; i < base.count; ++i)
                if (base.events[i].group == g) {
                    const auto& eb = base.written.events[base.written.attackToWritten[i]];
                    const auto& ev = varied->written.events[varied->written.attackToWritten[i]];
                    assert(ev.duration == eb.duration * ratio);
                }
        }
        assert(degrees(*varied) == degrees(base));
        assert(realizedStrategy(base, *varied, c) == VariationStrategy::Rhythmic);
        interpret(base, *varied, c, .7, 4);
    }

    // Elaboration with an inserted passing tone between a leap.
    assert(tryOperation(base, *varied, VariationOperation::Passing, .5, c));
    {
        assert(varied->count == base.count + 1);
        int inserted = -1;
        for (int a = 0; a < varied->count; ++a)
            if (c.variedLink[a] == AttackLink::Elaborated) inserted = a;
        assert(inserted > 0 && c.variedOperation[inserted] == VariationOperation::Passing);
        const int source = c.variedSource[inserted];
        assert(c.baseLink[source] == AttackLink::Elaborated && c.baseTarget[source] == inserted - 1);
        const int from = varied->events[inserted - 1].degree, to = varied->events[inserted + 1].degree;
        const int passing = varied->events[inserted].degree;
        assert(std::min(from, to) < passing && passing < std::max(from, to));
        assert(realizedStrategy(base, *varied, c) == VariationStrategy::Elaborative);
        // Structural arrivals and functions survive elaboration.
        assert(varied->plan.skeletonCount == base.plan.skeletonCount);
        for (int k = 0; k < base.plan.skeletonCount; ++k) {
            assert(varied->plan.skeleton[k].function == base.plan.skeleton[k].function);
            assert(varied->plan.skeleton[k].degree == base.plan.skeleton[k].degree);
        }
        interpret(base, *varied, c, .5, 5);
    }

    // Elaboration with a repeated attack.
    assert(tryOperation(base, *varied, VariationOperation::Repetition, .5, c));
    {
        int inserted = -1;
        for (int a = 0; a < varied->count; ++a)
            if (c.variedLink[a] == AttackLink::Elaborated) inserted = a;
        assert(inserted > 0 && varied->events[inserted].degree == varied->events[inserted - 1].degree);
        assert(c.variedOperation[inserted] == VariationOperation::Repetition);
        assert(realizedStrategy(base, *varied, c) == VariationStrategy::Elaborative);
        interpret(base, *varied, c, .5, 6);
    }

    // Reduction of an ornamental pitch keeps structural arrivals.
    const auto ornament = fixture({note(1, 2, 0, 0), note(1, 4, 1, 0), note(1, 4, 0, 0), note(1, 1, 2, 0),
                                   note(1, 2, 3, 1), note(1, 4, 4, 1), note(1, 4, 3, 1), note(1, 1, 4, 1)});
    assert(tryOperation(*ornament, *varied, VariationOperation::Reduction, .5, c));
    {
        assert(varied->count == ornament->count - 1);
        int merged = -1;
        for (int b = 0; b < ornament->count; ++b)
            if (c.baseLink[b] == AttackLink::Merged) merged = b;
        assert(merged > 0 && c.baseTarget[merged] >= 0);
        assert(c.baseTarget[merged] == c.baseTarget[merged - 1]);
        for (int k = 0; k < ornament->plan.skeletonCount; ++k) {
            const auto function = ornament->plan.skeleton[k].function;
            if (function != StructuralFunction::PrincipalArrival && function != StructuralFunction::Destination)
                continue;
            bool kept = false;
            for (int j = 0; j < varied->plan.skeletonCount; ++j) kept |= varied->plan.skeleton[j].function == function;
            assert(kept);
        }
        assert(realizedStrategy(*ornament, *varied, c) == VariationStrategy::Reductive);
        interpret(*ornament, *varied, c, .5, 7);
    }
    // Structural arrivals survive every reduction the operation produces.
    for (unsigned seed = 1; seed <= 80; ++seed) {
        Rng rng;
        rng.state = seed * 40503u;
        *varied = *ornament;
        std::uint32_t operations = 0;
        if (!applyVariationOperation(*ornament, *varied, VariationOperation::Reduction, .5, rng, c, operations))
            continue;
        for (int k = 0; k < ornament->plan.skeletonCount; ++k) {
            const auto function = ornament->plan.skeleton[k].function;
            if (function != StructuralFunction::PrincipalArrival && function != StructuralFunction::Destination)
                continue;
            bool kept = false;
            for (int j = 0; j < varied->plan.skeletonCount; ++j) kept |= varied->plan.skeleton[j].function == function;
            assert(kept);
        }
    }

    // Structural-function preservation with a changed structural pitch.
    assert(tryOperation(base, *varied, VariationOperation::StructuralPitch, .9, c));
    {
        assert(varied->plan.skeletonCount == base.plan.skeletonCount);
        bool changed = false;
        for (int k = 0; k < base.plan.skeletonCount; ++k) {
            assert(varied->plan.skeleton[k].function == base.plan.skeleton[k].function);
            assert(varied->plan.skeleton[k].attack == base.plan.skeleton[k].attack);
            changed |= varied->plan.skeleton[k].degree != base.plan.skeleton[k].degree;
        }
        assert(changed && sameOnsets(base, *varied));
        assert(realizedStrategy(base, *varied, c) == VariationStrategy::Melodic);
        interpret(base, *varied, c, .9, 8);
    }

    const auto silent = fixture(restful());
    const double silence = writtenSilence(*silent);
    assert(rests(*silent) == 3);

    // Displaced written rest: same silence, the rest now follows a different attack.
    assert(tryOperation(*silent, *varied, VariationOperation::RestDisplacement, .5, c));
    assert(writtenSilence(*varied) == silence && rests(*varied) == 3 && varied->count == silent->count);
    assert(!(varied->written == silent->written) && degrees(*varied) == degrees(*silent));
    assert(realizedStrategy(*silent, *varied, c) == VariationStrategy::SilenceCentered);
    interpret(*silent, *varied, c, .5, 9);

    // Fragmented written silence.
    assert(tryOperation(*silent, *varied, VariationOperation::RestFragmentation, .5, c));
    assert(writtenSilence(*varied) == silence && rests(*varied) == 4 && varied->count == silent->count);
    assert(realizedStrategy(*silent, *varied, c) == VariationStrategy::SilenceCentered);
    interpret(*silent, *varied, c, .5, 10);

    // Consolidated written silence.
    assert(tryOperation(*silent, *varied, VariationOperation::RestConsolidation, .5, c));
    assert(writtenSilence(*varied) == silence && rests(*varied) == 2 && varied->count == silent->count);
    assert(realizedStrategy(*silent, *varied, c) == VariationStrategy::SilenceCentered);
    interpret(*silent, *varied, c, .5, 11);

    // Silence-only variation with unchanged attack positions.
    assert(tryOperation(*silent, *varied, VariationOperation::RestDuration, .5, c));
    assert(sameOnsets(*silent, *varied) && degrees(*silent) == degrees(*varied));
    assert(writtenSilence(*varied) != silence);
    assert(realizedStrategy(*silent, *varied, c) == VariationStrategy::SilenceCentered);
    interpret(*silent, *varied, c, .5, 12);

    // Terminal silence is classified, resists removal and is never lost at low Variation.
    const auto terminal = fixture({note(1, 1, 0, 0), note(1, 2, 2, 0), note(1, 2, 4, 0), note(1, 1, 2, 1),
                                   rest(1, 1, 1)});
    assert(classifyRest(*terminal, terminal->written.count - 1) == RestFunction::Terminal);
    for (unsigned seed = 1; seed <= 20; ++seed) {
        std::unique_ptr<Engine> engine(new Engine(seed));
        engine->commit(*terminal);
        engine->start(.2);
        const Score& p = engine->performance;
        assert(p.written.events[p.written.count - 1].kind == WrittenEventKind::Rest);
        assert(p.written.events[p.written.count - 1].onset + p.written.events[p.written.count - 1].duration ==
               terminal->written.length);
    }

    // Connected and detached articulation transformations.
    {
        bool connected = false, detached = false;
        for (unsigned seed = 1; seed <= 40 && !(connected && detached); ++seed) {
            Rng rng;
            rng.state = seed * 977u;
            *varied = base;
            transformArticulation(*varied, rng, .6);
            assert(validPerformance(*varied));
            for (int i = 0; i < base.count; ++i) {
                const int before = int(base.interpretation.events[i].articulation);
                const int after = int(varied->interpretation.events[i].articulation);
                connected |= after < before;
                detached |= after > before;
            }
        }
        assert(connected && detached);
    }

    // Related expressive interpretation: at zero amount every retained attack inherits its
    // source emphasis and inserted material carries no fresh emphasis.
    assert(tryOperation(base, *varied, VariationOperation::Passing, .5, c));
    {
        Rng rng;
        rng.state = 99;
        varyExpression(*varied, base, rng, 0., &c);
        assert(validExpression(*varied));
        for (int a = 0; a < varied->count; ++a) {
            const int b = c.variedSource[a];
            const auto& accent = varied->expression.accents[a];
            if (b >= 0 && c.baseTarget[b] == a)
                assert(accent.emphasis == base.expression.accents[b].emphasis);
            else if (b >= 0)
                assert(accent.emphasis == Emphasis::None || accent.emphasis == Emphasis::Light ||
                       accent.emphasis == Emphasis::Withdrawal);
            else
                assert(accent.emphasis == Emphasis::None || accent.emphasis == Emphasis::Withdrawal);
        }
    }
}

// ---- 57. Event correspondence --------------------------------------------------------------

void correspondence() {
    std::unique_ptr<Score> varied(new Score);
    VariationCorrespondence c;
    const auto leaps = fixture(runsAndLeaps());
    const Score& base = *leaps;

    // Equal attack counts: one-to-one.
    assert(tryOperation(base, *varied, VariationOperation::Redistribution, .5, c));
    assert(varied->count == base.count);
    for (int a = 0; a < base.count; ++a)
        assert(c.variedSource[a] == a && c.variedLink[a] == AttackLink::Retained && c.baseTarget[a] == a);

    // One-to-many and many-to-one.
    assert(tryOperation(base, *varied, VariationOperation::Repetition, .5, c));
    {
        int many = 0;
        for (int b = 0; b < base.count; ++b) {
            int targets = 0;
            for (int a = 0; a < varied->count; ++a) targets += c.variedSource[a] == b;
            if (targets > 1) {
                ++many;
                assert(c.baseLink[b] == AttackLink::Elaborated);
            }
        }
        assert(many == 1);
    }
    assert(tryOperation(base, *varied, VariationOperation::Reduction, .5, c));
    {
        int absorbed = 0;
        for (int b = 0; b < base.count; ++b)
            if (c.baseLink[b] == AttackLink::Merged) {
                ++absorbed;
                const int keeper = c.baseTarget[b];
                assert(keeper >= 0 && c.variedSource[keeper] != b);
            }
        assert(absorbed == 1);
    }

    // Structural anchors are preserved through every operation fixture.
    for (VariationOperation op : {VariationOperation::Reversal, VariationOperation::Redistribution,
                                  VariationOperation::Passing, VariationOperation::Reduction,
                                  VariationOperation::Augmentation}) {
        if (!tryOperation(base, *varied, op, .5, c)) continue;
        assert(varied->plan.skeleton[0].attack == 0 &&
               varied->plan.skeleton[0].function == StructuralFunction::Anchor);
        assert(c.baseTarget[0] == 0);
    }

    // Repeated identical pitches, separating rests and sparse material through alignment.
    const auto repeated = fixture({note(1, 2, 0, 0), note(1, 2, 0, 0), note(1, 2, 0, 0), note(1, 2, 0, 0),
                                   note(1, 2, 0, 1), note(1, 2, 2, 1), note(1, 2, 2, 1), note(1, 2, 0, 1)});
    const auto silent = fixture(restful());
    const auto single = fixture({note(4, 1, 0, 0)});
    const auto pair = fixture({note(1, 1, 0, 0), note(3, 1, 2, 0)});
    const Score* scores[] = {&base, repeated.get(), silent.get(), single.get(), pair.get()};
    for (const Score* a : scores)
        for (const Score* b : scores) {
            if (a->length != b->length) continue;
            alignAttacks(*a, *b, c);
            assert(c.aligned && validCorrespondence(*a, *b, c));
            const VariationDistance d = variationDistance(*a, *b, c);
            assert(d.overall >= 0. && d.overall <= 1.);
            if (a == b) assert(d.overall < 1e-9);
        }

    // Different gesture counts: independent recomposition aligned against the base.
    std::unique_ptr<Engine> engine(new Engine(31));
    engine->commit(base);
    for (int k = 0; k < 6; ++k) {
        engine->start(1.);
        assert(engine->variationReport.correspondence.aligned);
        assert(validCorrespondence(engine->base, engine->performance, engine->variationReport.correspondence));
    }

    // Sparse material varies safely at every setting.
    for (const Score* s : {single.get(), pair.get()}) {
        std::unique_ptr<Engine> sparse(new Engine(5));
        sparse->commit(*s);
        for (double v : {0., .2, .5, .8, 1.}) {
            sparse->start(v);
            assert(validScore(sparse->performance));
            assert(validCorrespondence(sparse->base, sparse->performance, sparse->variationReport.correspondence));
        }
    }
}

// ---- 55. Committed identity invariants -----------------------------------------------------

void checkIdentity(const Score& base, const Score& varied, double v) {
    assert(varied.length == base.length);
    assert(varied.written.length == base.written.length);
    assert(varied.written.count > 0 && varied.written.events[0].onset == RationalBeat());
    assert(varied.written.events[0].kind == WrittenEventKind::Note);
    // Complete hierarchy comparison, not only the hierarchy enum.
    assert(varied.metric.count == base.metric.count);
    for (int i = 0; i < base.metric.count; ++i) {
        const auto& a = base.metric.nodes[i];
        const auto& b = varied.metric.nodes[i];
        assert(a.onset == b.onset && a.duration == b.duration && a.parent == b.parent &&
               a.firstChild == b.firstChild && a.nextSibling == b.nextSibling &&
               a.repeatOf == b.repeatOf && a.depth == b.depth && a.abbreviated == b.abbreviated &&
               a.importance == b.importance);
    }
    assert(varied.plan.rhythm.hierarchy == base.plan.rhythm.hierarchy);
    assert(varied.plan.rhythm.metricSeed == base.plan.rhythm.metricSeed);
    assert(varied.count >= base.budget.minimum && varied.count <= base.budget.maximum);
    assert(varied.budget.minimum == base.budget.minimum && varied.budget.maximum == base.budget.maximum);
    assert(varied.settings == base.settings);
    const int low = -(base.settings.range / 2), high = low + base.settings.range;
    for (int i = 0; i < varied.count; ++i)
        assert(varied.events[i].degree >= low && varied.events[i].degree <= high);
    if (v <= .5) assert(varied.mode == base.mode);
    assert(validScore(varied));
    assert(validWrittenTimeline(varied) && validMetricStructure(varied) && validGesturalStructure(varied));
    assert(validMelodicSkeleton(varied));
    assert(validPerformance(varied) && validExpression(varied));
    if (base.settings.character.space <= 0.) assert(writtenSilence(varied) <= writtenSilence(base) + 1e-12);
}

void identityInvariants() {
    bool hierarchies[int(MetricHierarchy::Count)] = {};
    bool abbreviated = false;
    int independent = 0, maximum = 0, starts = 0, changed = 0;
    int realized[int(VariationStrategy::Count)] = {};
    const double variations[] = {0., .05, .15, .25, .35, .5, .6, .75, .9, .99, 1.};
    std::unique_ptr<Engine> engine(new Engine(1));
    std::unique_ptr<Score> base(new Score);
    for (double length : {1., 2.5, 3., 3.5, 4., 5., 6., 7.5, 9., 12.})
        for (double complexity : {-10., 0., 10.})
            for (double space : {0., .6})
                for (unsigned seed = 1; seed <= 4; ++seed) {
                    Settings settings;
                    settings.length = length;
                    settings.complexity = complexity;
                    settings.density = seed % 2 ? -3. : 6.;
                    settings.character.space = space;
                    settings.character.metricAttachment = seed % 3 ? .6 : .1;
                    engine.reset(new Engine(seed * 2654435761u + unsigned(length * 8.) + unsigned(complexity + 10.)));
                    engine->reset(settings);
                    *base = engine->base;
                    hierarchies[int(base->plan.rhythm.hierarchy)] = true;
                    for (int i = 0; i < base->metric.count; ++i) abbreviated |= base->metric.nodes[i].abbreviated;
                    for (double v : variations) {
                        const std::uint32_t state = engine->rng.state;
                        engine->start(v);
                        assert(*base == engine->base);
                        if (v == 0.) {
                            assert(engine->performance == *base);
                            assert(engine->rng.state == state);
                            assert(engine->variationReport.realized == VariationStrategy::Exact ||
                                   engine->variationReport.selected == VariationStrategy::Exact);
                        }
                        if (v == 1.) {
                            ++maximum;
                            independent += engine->variationReport.realized == VariationStrategy::Independent;
                        }
                        ++realized[int(engine->variationReport.realized)];
                        changed += !(engine->performance.written == base->written);
                        ++starts;
                        checkIdentity(*base, engine->performance, v);
                        assert(validCorrespondence(*base, engine->performance, engine->variationReport.correspondence));
                    }
                }
    assert(independent == maximum);
    std::fprintf(stderr, "identity: %d starts, %d with changed written timelines; realized:", starts, changed);
    for (int s = 0; s < int(VariationStrategy::Count); ++s)
        std::fprintf(stderr, " %s=%d", variationStrategyName(VariationStrategy(s)), realized[s]);
    std::fprintf(stderr, "; hierarchies:");
    for (int h = 0; h < int(MetricHierarchy::Count); ++h) std::fprintf(stderr, " %d", int(hierarchies[h]));
    std::fprintf(stderr, "\n");
    assert(abbreviated);
    assert(hierarchies[int(MetricHierarchy::Mixed)]);
    int additive = 0;
    for (MetricHierarchy h : {MetricHierarchy::Additive223, MetricHierarchy::Additive232,
                              MetricHierarchy::Additive322, MetricHierarchy::Additive34,
                              MetricHierarchy::Additive43})
        additive += hierarchies[int(h)];
    assert(additive > 0);
}

void preparedBase() {
    std::unique_ptr<Engine> reused(new Engine(123)), fresh(new Engine(123));
    Settings settings;
    settings.length = 16.;
    settings.density = 10.;
    settings.complexity = 10.;
    settings.character.space = .8;
    reused->reset(settings);
    reused->start(.7);
    for (int k = 0; k < 3; ++k) {
        settings.length = k == 1 ? 3.5 : 16.;
        settings.density = k == 1 ? -6. : 10.;
        settings.character.space = k == 2 ? 0. : .65;
        if (k == 1) {
            fresh->reset(settings);
            reused->commit(fresh->base);
        }
        else {
            reused->reset(settings);
            fresh->commit(reused->base);
        }
        const auto& base = reused->base;
        const auto full = r5b::measure(base);
        const auto selection = r5b::measure(base, r5b::MeasureScope::Selection);
        assert(r5b::selectionScore(base, full) == r5b::selectionScore(base, selection));
        VariationBaseline bl;
        measureVariationBaseline(base, bl);
        assert(bl.complexity == full.overall && bl.coherence == full.coherence &&
               bl.silence == full.silence && bl.alignment == full.alignment);
        for (double v : {.45, .9, .6, 1., 0.}) {
            fresh->rng = reused->rng;
            reused->start(v);
            fresh->start(v);
            assert(reused->performance == fresh->performance && reused->rng.state == fresh->rng.state);
            assert(reused->variationReport.cost == fresh->variationReport.cost);
            assert(reused->noteOn && reused->gate && reused->position == 0.);
            checkIdentity(base, reused->performance, v);
        }
    }
}

// ---- 58. Playback regression ---------------------------------------------------------------

void playback() {
    std::unique_ptr<Engine> engine(new Engine(17));
    std::unique_ptr<Score> base(new Score);
    int total = 0, rested = 0;
    for (unsigned seed = 1; seed <= 12; ++seed) {
        Settings settings;
        settings.length = seed % 3 ? 4. : 2.5;
        settings.density = seed % 4 ? 2. : -10.;
        settings.character.space = .7;
        engine.reset(new Engine(seed * 7919u));
        engine->reset(settings);
        *base = engine->base;
        for (double v : {0., .3, .6, .9, 1.}) {
            engine->start(v, 60.);
            const Score& p = engine->performance;
            int triggers = engine->noteOn ? 1 : 0;
            double velocity = engine->velocity;
            int steps = 0;
            // One beat per second at 1 kHz: performed onsets are never closer than one step.
            const int limit = int(std::ceil(p.length * 1000.)) + 20;
            while (engine->playing && !engine->end && steps < limit) {
                engine->advance(60., 1000.);
                ++steps;
                if (engine->noteOn) {
                    ++triggers;
                    velocity = engine->velocity;
                }
                else if (engine->gate)
                    assert(engine->velocity == velocity);
                if (engine->resting) {
                    assert(!engine->gate && engine->currentEvent() == -1);
                    ++rested;
                }
                assert(std::isfinite(engine->dynamics));
            }
            assert(triggers == p.count);
            total += triggers;
            assert(std::abs(steps - p.length * 1000.) <= 2.);
            assert(*base == engine->base);
        }
        // A single-attack budget keeps a single attack at every Variation.
        if (engine->base.budget.maximum == 1)
            for (double v : {.5, 1.}) {
                engine->start(v);
                assert(engine->performance.count == 1);
            }
    }
    std::fprintf(stderr, "playback: %d triggers, %d resting steps\n", total, rested);
    assert(rested > 0);
}

// Sections 44-47: interpretation reads the shared structural context, plays subordinate
// subdivisions lightly without treating every short note as ornamental, and keeps written
// rest boundaries and the principal downbeat exact.
void structuralExpression() {
    std::unique_ptr<Engine> engine;
    int ornamental = 0, ornamentalStrong = 0, arrivals = 0, arrivalsStrong = 0, shortSkeletal = 0;
    int restEntries = 0;
    for (unsigned seed = 1; seed <= 300; ++seed) {
        engine.reset(new Engine(seed * 7919u));
        Settings settings;
        settings.length = 2. + seed % 7;
        settings.density = -2. + seed % 9;
        settings.complexity = -6. + double(seed % 13);
        settings.character.consistency = 0.;
        engine->reset(settings);
        const Score& s = engine->base;
        assert(validMelodicSkeleton(s));
        std::vector<StructuralContext> context;
        double ornamentalCeiling = 0.;
        for (int i = 0; i < s.count; ++i) {
            context.push_back(structuralContext(s, i));
            const StructuralContext& c = context.back();
            assert(c.importance >= 0. && c.importance <= 1.);
            bool skeletal = false;
            for (int k = 0; k < s.plan.skeletonCount; ++k) skeletal |= s.plan.skeleton[k].attack == i;
            assert(skeletal == (c.function >= 0) && !(c.ornamental && skeletal));
            const Emphasis emphasis = s.expression.accents[i].emphasis;
            const bool strong = emphasis == Emphasis::Accent || emphasis == Emphasis::Strong ||
                                emphasis == Emphasis::Marcato;
            if (c.ornamental) {
                ++ornamental;
                ornamentalStrong += strong;
                ornamentalCeiling = std::max(ornamentalCeiling, c.importance);
            }
            if (c.function == int(StructuralFunction::PrincipalArrival)) {
                ++arrivals;
                arrivalsStrong += strong;
            }
            if (i && s.written.attackToWritten[i] > 0 &&
                s.written.events[s.written.attackToWritten[i] - 1].kind == WrittenEventKind::Rest) {
                ++restEntries;
                assert(std::abs(s.interpretation.events[i].onset - s.events[i].onset) < 1e-9);
            }
        }
        // A short skeletal note still outranks every ornamental note of the same motive.
        for (int i = 0; i < s.count; ++i)
            if (context[i].function >= 0 && i + 1 < s.count && s.events[i].span < s.events[i + 1].span &&
                ornamentalCeiling > 0.) {
                ++shortSkeletal;
                assert(context[i].importance > ornamentalCeiling);
            }
        assert(s.interpretation.events[0].onset == 0.);
    }
    std::fprintf(stderr, "structure: ornamental %d (strong %d), principal arrivals %d (strong %d), "
                 "short skeletal %d, rest entries %d\n", ornamental, ornamentalStrong, arrivals,
                 arrivalsStrong, shortSkeletal, restEntries);
    assert(ornamental > 0 && ornamentalStrong == 0 && arrivalsStrong > 0 && shortSkeletal > 0 && restEntries > 0);
}

}

template <class Test>
static void run(const char* name, Test test) {
    const auto start = std::chrono::steady_clock::now();
    test();
    std::fprintf(stderr, "%s: %.1f s\n", name,
                 std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count());
}

int main() {
    run("transformationFixtures", transformationFixtures);
    run("correspondence", correspondence);
    run("identityInvariants", identityInvariants);
    run("preparedBase", preparedBase);
    run("playback", playback);
    run("structuralExpression", structuralExpression);
    std::printf("Motive R5c variation tests passed.\n");
}
