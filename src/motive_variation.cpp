#include "motive_variation.hpp"
#include "motive.hpp"
#include "motive_r5b.hpp"
#include "motive_composer.hpp"
#include "motive_rhythm.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace motive {
namespace {

// Written durations stay on a grid that contains the R5b 1/960 unit and quintuplet and
// septuplet subdivisions so transformations cannot produce unbounded fractions.
constexpr std::int32_t kGrid = kRhythmGrid;

double unitValue(double x) { return std::max(0., std::min(1., x)); }

double bell(double x, double center, double width) {
    const double d = (x - center) / width;
    return std::exp(-d * d);
}

struct Item {
    RationalBeat duration;
    bool rest = false;
    std::int16_t degree = 0;
    float accent = 0.f;
    std::int16_t gesture = 0;
    std::int16_t source = -1;
    AttackLink link = AttackLink::Retained;
    VariationOperation operation = VariationOperation::None;
};

struct Work {
    int count = 0;
    std::uint32_t operations = 0;
    std::array<Item, kMaxWrittenEvents> items{};
    std::array<std::int16_t, kMaxEvents> mergedInto{};
    std::array<std::uint8_t, kMaxEvents> touched{}; // per base gesture: 1 rhythm, 2 pitch, 4 inverted, 8 transposed, 16 reversed
};

struct Context : VariationMaterial {
    const Score& base;
    Rng& rng;
    double v = 0.;
    int mode = 0;
    Context(const Score& s, Rng& r) : base(s), rng(r) {}
};

bool tripletsAvailable(const Context& x);

bool onGrid(const RationalBeat& value) {
    return value.denominator() > 0 && kGrid % value.denominator() == 0;
}

// Rhythmic family bits of a rational position or duration: 1 triplet, 2 nested triplet,
// 4 quintuplet, 8 septuplet, 16 any other odd division.
std::uint32_t rhythmicFamilies(const RationalBeat& value) {
    std::int32_t d = value.denominator();
    while (d > 0 && d % 2 == 0) d /= 2;
    std::uint32_t mask = 0;
    if (d % 3 == 0) mask |= 1;
    if (d % 9 == 0) mask |= 2;
    if (d % 5 == 0) mask |= 4;
    if (d % 7 == 0) mask |= 8;
    while (d % 3 == 0) d /= 3;
    while (d % 5 == 0) d /= 5;
    while (d % 7 == 0) d /= 7;
    if (d != 1) mask |= 16;
    return mask;
}

// The committed Complexity preference decides which rhythmic relationships a variation may
// introduce; families already present in the base remain available.
bool familiesAvailable(const Context& x, std::uint32_t mask) {
    static const double thresholds[] = {kTripletComplexity, kNestedTupletComplexity,
        kQuintupletComplexity, kSeptupletComplexity, 2.};
    const std::uint32_t fresh = mask & ~x.families;
    for (int bit = 0; bit < 5; ++bit)
        if ((fresh >> bit & 1u) && x.complexity < thresholds[bit]) return false;
    return true;
}

std::int32_t binaryDivision(const RationalBeat& value) {
    std::int32_t d = value.denominator(), power = 1;
    while (d > 0 && d % 2 == 0) {
        d /= 2;
        power *= 2;
    }
    return power;
}

// Fraction of rhythmic freedom available to rhythm-changing operations. At minimum
// Complexity the committed rhythm is maximally even and any rhythmic change would raise
// complexity, so only pitch, articulation and interpretation vary there.
bool tripletsAvailable(const Context& x) {
    return familiesAvailable(x, 1u);
}

double rhythmicFreedom(double complexity) {
    return unitValue(complexity / .1);
}

void mark(Work& w, Item& item, VariationOperation operation) {
    item.operation = operation;
    w.operations |= 1u << int(operation);
}

void touch(Work& w, int gesture, std::uint8_t flags) {
    if (gesture >= 0 && gesture < kMaxEvents) w.touched[gesture] |= flags;
}

void extract(const Score& s, Work& w) {
    w.count = s.written.count;
    w.operations = 0;
    w.mergedInto.fill(-1);
    w.touched.fill(0);
    int gesture = 0;
    for (int i = 0; i < s.written.count; ++i) {
        const auto& event = s.written.events[i];
        Item& item = w.items[i];
        item = Item{};
        item.duration = event.duration;
        if (event.kind == WrittenEventKind::Note) {
            const int attack = event.attack;
            item.degree = std::int16_t(s.events[attack].degree);
            item.accent = float(s.events[attack].accent);
            item.gesture = std::int16_t(gesture = s.events[attack].group);
            item.source = std::int16_t(attack);
        }
        else {
            item.rest = true;
            item.gesture = std::int16_t(gesture);
        }
    }
}

int noteCount(const Work& w) {
    int count = 0;
    for (int i = 0; i < w.count; ++i) count += !w.items[i].rest;
    return count;
}

RationalBeat silence(const Work& w) {
    RationalBeat total;
    for (int i = 0; i < w.count; ++i)
        if (w.items[i].rest) total = total + w.items[i].duration;
    return total;
}

bool insertItem(Work& w, int index, const Item& item) {
    if (w.count >= kMaxWrittenEvents || index < 0 || index > w.count) return false;
    for (int i = w.count; i > index; --i) w.items[i] = w.items[i - 1];
    w.items[index] = item;
    ++w.count;
    return true;
}

void eraseItem(Work& w, int index) {
    for (int i = index; i + 1 < w.count; ++i) w.items[i] = w.items[i + 1];
    --w.count;
}

int previousNote(const Work& w, int index) {
    for (int i = index - 1; i >= 0; --i) if (!w.items[i].rest) return i;
    return -1;
}

int nextNote(const Work& w, int index) {
    for (int i = index + 1; i < w.count; ++i) if (!w.items[i].rest) return i;
    return -1;
}

void prepare(const Score& s, VariationMaterial& x) {
    x.low = -(s.settings.range / 2);
    x.high = x.low + s.settings.range;
    x.complexity = unitValue((s.settings.complexity + 10.) / 20.);
    x.attachment = unitValue(s.settings.character.metricAttachment);
    x.space = unitValue(s.settings.character.space);
    x.floor = RationalBeat(1, 16);
    x.baseSilence = RationalBeat();
    x.families = 0;
    x.binaryLimit = 16;
    x.runs = x.splittable = false;
    for (int i = 0; i < s.written.count; ++i) {
        const auto& event = s.written.events[i];
        if (event.duration < x.floor) x.floor = event.duration;
        if (event.kind == WrittenEventKind::Rest) x.baseSilence = x.baseSilence + event.duration;
        else {
            x.runs |= i && s.written.events[i - 1].kind == WrittenEventKind::Note;
            x.splittable |= event.duration >= RationalBeat(1, 8);
        }
        x.families |= rhythmicFamilies(event.onset) | rhythmicFamilies(event.duration);
        x.binaryLimit = std::max(x.binaryLimit,
            std::max(binaryDivision(event.onset), binaryDivision(event.duration)));
    }
    // Simple committed motives keep simple subdivisions: below the triplet threshold a
    // variation may not introduce a binary level finer than the sixteenth or the base itself.
    // Above the triplet threshold one binary level finer than the committed base is available.
    if (x.complexity >= kTripletComplexity) x.binaryLimit *= 2;
    for (int i = 0; i < s.count; ++i) {
        const auto& e = s.events[i];
        const double metric = s.metric.count ?
            metricImportanceAt(s, s.written.events[s.written.attackToWritten[i]].onset) : .5;
        double value = .12 + .22 * metric + .12 * unitValue(e.span * s.count / s.length / 2.);
        if (i && e.degree == s.events[i - 1].degree) value *= .6;
        x.importance[i] = float(value);
        x.skeletal[i] = false;
    }
    for (int k = 0; k < s.plan.skeletonCount; ++k) {
        const auto& note = s.plan.skeleton[k];
        if (note.attack < s.count) {
            x.skeletal[note.attack] = true;
            x.importance[note.attack] = std::max(x.importance[note.attack], note.importance);
        }
    }
}

double tolerance(double v) {
    return .05 + .4 * v;
}

bool vocabularyAcceptable(const Context& x, const Work& w) {
    RationalBeat onset;
    for (int i = 0; i < w.count; ++i) {
        if (!familiesAvailable(x, rhythmicFamilies(onset) | rhythmicFamilies(w.items[i].duration)))
            return false;
        if (binaryDivision(onset) > x.binaryLimit || binaryDivision(w.items[i].duration) > x.binaryLimit)
            return false;
        onset = onset + w.items[i].duration;
    }
    return true;
}

bool silenceAcceptable(const Context& x, const Work& w) {
    const RationalBeat total = silence(w);
    const double s = total.beats(), b = x.baseSilence.beats();
    if (x.space <= 0. && s > b + 1e-12) return false;
    if (b <= 0.)
        return s <= x.base.length * r5b::targetSilenceFraction(x.space, x.v) * (.25 + x.v) + 1e-12;
    return std::abs(s - b) <= tolerance(x.v) * std::max(b, .125 * x.base.length) + 1e-12;
}

int pickWeighted(Rng& rng, const double* weights, int count) {
    double total = 0.;
    for (int i = 0; i < count; ++i) total += std::max(0., weights[i]);
    if (total <= 0.) return -1;
    double draw = rng.unit() * total;
    for (int i = 0; i < count; ++i) {
        draw -= std::max(0., weights[i]);
        if (draw < 0.) return i;
    }
    for (int i = count - 1; i >= 0; --i) if (weights[i] > 0.) return i;
    return -1;
}

// Otonal pitch choice: favours low Tenney height against the tonic and the neighbouring
// pitches, small motion and a distinct result.
int choosePitch(Context& x, int previous, int next, bool hasNext, int original, int reach) {
    int best = original;
    double bestCost = 1e9;
    for (int d = std::max(x.low, original - reach); d <= std::min(x.high, original + reach); ++d) {
        if (d == original) continue;
        double cost = .30 * tenneyHeight(x.mode, 0, d) / 12. +
                      .30 * tenneyHeight(x.mode, previous, d) / 12. +
                      .10 * std::abs(d - original) / std::max(1, reach) +
                      .15 * std::max(0, std::abs(d - previous) - 3) +
                      (d == previous ? .25 : 0.) + .25 * x.rng.unit();
        if (hasNext)
            cost += .20 * tenneyHeight(x.mode, d, next) / 12. +
                    .10 * std::max(0, std::abs(next - d) - 3) + (d == next ? .15 : 0.);
        if (cost < bestCost) {
            bestCost = cost;
            best = d;
        }
    }
    return best;
}

double sourceImportance(const Context& x, const Item& item) {
    return item.source >= 0 && item.source < x.base.count ? x.importance[item.source] : .2;
}

bool sourceSkeletal(const Context& x, const Item& item) {
    return item.source >= 0 && item.source < x.base.count && x.skeletal[item.source];
}

// ---- Melodic -----------------------------------------------------------------------------

bool opMelodic(Context& x, Work& w, double strength) {
    bool changed = false;
    const int reach = 1 + int(std::round(2. * x.v));
    for (int pass = 0; pass < 3 && !changed; ++pass) {
        for (int i = 0; i < w.count; ++i) {
            Item& item = w.items[i];
            if (item.rest) continue;
            const bool skeleton = sourceSkeletal(x, item);
            const double chance = skeleton ?
                1.6 * strength * strength * (1. - sourceImportance(x, item)) :
                .15 + .65 * strength;
            if (x.rng.unit() >= chance) continue;
            const int p = previousNote(w, i), n = nextNote(w, i);
            const int previous = p >= 0 ? w.items[p].degree : item.degree;
            const int degree = choosePitch(x, previous, n >= 0 ? w.items[n].degree : 0, n >= 0,
                                           item.degree, reach);
            if (degree == item.degree) continue;
            item.degree = std::int16_t(degree);
            mark(w, item, skeleton ? VariationOperation::StructuralPitch : VariationOperation::Pitch);
            touch(w, item.gesture, 2);
            changed = true;
        }
    }
    return changed;
}

bool opInversion(Context& x, Work& w) {
    int first[kMaxEvents], groups = 0;
    for (int i = 0; i < w.count && groups < kMaxEvents; ++i)
        if (!w.items[i].rest && (!groups || w.items[i].gesture != w.items[first[groups - 1]].gesture))
            first[groups++] = i;
    if (groups < 1) return false;
    const int g = groups > 1 ? 1 + int(x.rng.bounded(groups - 1)) : 0;
    const int gesture = w.items[first[g]].gesture;
    const int axis = w.items[first[g]].degree;
    bool changed = false;
    for (int i = first[g]; i < w.count && w.items[i].gesture == gesture; ++i) {
        Item& item = w.items[i];
        if (item.rest) continue;
        const int degree = 2 * axis - item.degree;
        if (degree < x.low || degree > x.high) return false;
        if (degree != item.degree) {
            item.degree = std::int16_t(degree);
            mark(w, item, VariationOperation::Inversion);
            changed = true;
        }
    }
    if (changed) touch(w, gesture, 2 | 4);
    return changed;
}

bool opTransposition(Context& x, Work& w) {
    int first[kMaxEvents], groups = 0;
    for (int i = 0; i < w.count && groups < kMaxEvents; ++i)
        if (!w.items[i].rest && (!groups || w.items[i].gesture != w.items[first[groups - 1]].gesture))
            first[groups++] = i;
    if (groups < 2) return false;
    const int g = 1 + int(x.rng.bounded(groups - 1));
    const int gesture = w.items[first[g]].gesture;
    const int reach = 1 + int(std::round(2. * x.v));
    const int shift = (1 + int(x.rng.bounded(reach))) * (x.rng.bounded(2) ? 1 : -1);
    for (int i = first[g]; i < w.count && w.items[i].gesture == gesture; ++i)
        if (!w.items[i].rest && (w.items[i].degree + shift < x.low || w.items[i].degree + shift > x.high))
            return false;
    for (int i = first[g]; i < w.count && w.items[i].gesture == gesture; ++i)
        if (!w.items[i].rest) {
            w.items[i].degree = std::int16_t(w.items[i].degree + shift);
            mark(w, w.items[i], VariationOperation::Transposition);
        }
    touch(w, gesture, 2 | 8);
    return true;
}

// ---- Rhythmic ----------------------------------------------------------------------------

// Runs of adjacent sounding notes within one gesture form the local subdivision groups.
int findRuns(const Work& w, int* begin, int* end, int minimum) {
    int count = 0;
    for (int i = 0; i < w.count;) {
        if (w.items[i].rest) { ++i; continue; }
        int j = i + 1;
        while (j < w.count && !w.items[j].rest && w.items[j].gesture == w.items[i].gesture) ++j;
        if (j - i >= minimum && count < kMaxEvents) {
            begin[count] = i;
            end[count] = j;
            ++count;
        }
        i = j;
    }
    return count;
}

bool equalDurations(const Work& w, int begin, int end) {
    for (int i = begin + 1; i < end; ++i)
        if (w.items[i].duration != w.items[begin].duration) return false;
    return true;
}

bool opRotate(Context& x, Work& w, bool reverse) {
    int begin[kMaxEvents], end[kMaxEvents];
    const int runs = findRuns(w, begin, end, 2);
    for (int attempt = 0; attempt < 4 && runs; ++attempt) {
        const int r = int(x.rng.bounded(runs));
        const int b = begin[r], e = end[r];
        if (equalDurations(w, b, e)) continue;
        RationalBeat durations[kMaxWrittenEvents];
        const int n = e - b;
        for (int i = 0; i < n; ++i) durations[i] = w.items[b + i].duration;
        bool same = true;
        if (reverse) {
            for (int i = 0; i < n; ++i) same &= durations[n - 1 - i] == durations[i];
            if (same) continue;
            for (int i = 0; i < n; ++i) w.items[b + i].duration = durations[n - 1 - i];
        }
        else {
            const int shift = x.rng.bounded(2) ? 1 : n - 1;
            for (int i = 0; i < n; ++i) w.items[b + i].duration = durations[(i + shift) % n];
        }
        for (int i = b; i < e; ++i)
            mark(w, w.items[i], reverse ? VariationOperation::Reversal : VariationOperation::Rotation);
        touch(w, w.items[b].gesture, reverse ? 1 | 16 : 1);
        return true;
    }
    return false;
}

bool opRedistribute(Context& x, Work& w) {
    int begin[kMaxEvents], end[kMaxEvents];
    const int runs = findRuns(w, begin, end, 2);
    static const RationalBeat quanta[] = {RationalBeat(1, 4), RationalBeat(1, 8), RationalBeat(1, 6),
                                          RationalBeat(1, 12), RationalBeat(1, 16), RationalBeat(1, 2)};
    for (int attempt = 0; attempt < 6 && runs; ++attempt) {
        const int r = int(x.rng.bounded(runs));
        const int k = begin[r] + int(x.rng.bounded(end[r] - begin[r] - 1));
        Item& a = w.items[k];
        Item& b = w.items[k + 1];
        RationalBeat da, db;
        if (a.duration != b.duration && x.rng.unit() < .35) {
            da = db = (a.duration + b.duration) / RationalBeat(2);
        }
        else {
            const int choices = x.attachment >= .5 ? 2 : (tripletsAvailable(x) ? 6 : 5);
            int pick = int(x.rng.bounded(choices));
            if (!tripletsAvailable(x) && (pick == 2 || pick == 3)) pick = 0;
            const RationalBeat q = quanta[pick];
            const bool forward = x.rng.bounded(2);
            da = forward ? a.duration + q : a.duration - q;
            db = forward ? b.duration - q : b.duration + q;
        }
        if (da < x.floor || db < x.floor || !onGrid(da) || !onGrid(db) ||
            (da == a.duration && db == b.duration))
            continue;
        a.duration = da;
        b.duration = db;
        mark(w, a, VariationOperation::Redistribution);
        mark(w, b, VariationOperation::Redistribution);
        touch(w, a.gesture, 1);
        return true;
    }
    return false;
}

bool familyAllowed(const Context& x, const RationalBeat& unit) {
    return familiesAvailable(x, rhythmicFamilies(unit));
}

bool opFamily(Context& x, Work& w) {
    int begin[kMaxEvents], end[kMaxEvents];
    const int runs = findRuns(w, begin, end, 2);
    for (int attempt = 0; attempt < 4 && runs; ++attempt) {
        const int r = int(x.rng.bounded(runs));
        const int b = begin[r], e = end[r], n = e - b;
        RationalBeat total;
        for (int i = b; i < e; ++i) total = total + w.items[i].duration;
        if (!equalDurations(w, b, e)) {
            const RationalBeat unit = total / RationalBeat(n);
            if (unit < x.floor || !onGrid(unit) || !familyAllowed(x, unit)) continue;
            for (int i = b; i < e; ++i) {
                w.items[i].duration = unit;
                mark(w, w.items[i], VariationOperation::FamilyReplacement);
            }
        }
        else {
            if (n < 2) continue;
            const RationalBeat unit = w.items[b].duration;
            const bool triplet = tripletsAvailable(x) && x.rng.bounded(2);
            const RationalBeat longer = triplet ? unit * RationalBeat(4, 3) : unit * RationalBeat(3, 2);
            const RationalBeat shorter = unit + unit - longer;
            if (shorter < x.floor || !onGrid(longer) || !onGrid(shorter)) continue;
            for (int i = b; i + 1 < e; i += 2) {
                w.items[i].duration = longer;
                w.items[i + 1].duration = shorter;
                mark(w, w.items[i], VariationOperation::FamilyReplacement);
                mark(w, w.items[i + 1], VariationOperation::FamilyReplacement);
            }
        }
        touch(w, w.items[b].gesture, 1);
        return true;
    }
    return false;
}

void gestureRanges(const Work& w, int* begin, int* end, int& groups) {
    groups = 0;
    for (int i = 0; i < w.count; ++i) {
        if (!groups || (!w.items[i].rest && w.items[i].gesture != w.items[begin[groups - 1]].gesture)) {
            if (groups) end[groups - 1] = i;
            begin[groups++] = i;
        }
    }
    if (groups) end[groups - 1] = w.count;
}

bool opGestureExchange(Context& x, Work& w) {
    int begin[kMaxEvents], end[kMaxEvents], groups = 0;
    gestureRanges(w, begin, end, groups);
    if (groups < 2) return false;
    static const RationalBeat quanta[] = {RationalBeat(1, 2), RationalBeat(1, 4), RationalBeat(1, 3),
                                          RationalBeat(1, 1)};
    for (int attempt = 0; attempt < 6; ++attempt) {
        const int a = int(x.rng.bounded(groups));
        int b = int(x.rng.bounded(groups - 1));
        if (b >= a) ++b;
        const int choices = tripletsAvailable(x) ? 4 : 2;
        int pick = int(x.rng.bounded(choices));
        if (pick == 3 && x.v < .6) pick = 0;
        const RationalBeat q = quanta[pick];
        RationalBeat pa, pb;
        for (int i = begin[a]; i < end[a]; ++i) pa = pa + w.items[i].duration;
        for (int i = begin[b]; i < end[b]; ++i) pb = pb + w.items[i].duration;
        if (pb <= q) continue;
        const RationalBeat fa = (pa + q) / pa, fb = (pb - q) / pb;
        bool valid = true;
        for (int i = begin[a]; valid && i < end[a]; ++i) {
            const RationalBeat d = w.items[i].duration * fa;
            valid = d >= x.floor && onGrid(d);
        }
        for (int i = begin[b]; valid && i < end[b]; ++i) {
            const RationalBeat d = w.items[i].duration * fb;
            valid = d >= x.floor && onGrid(d);
        }
        if (!valid) continue;
        for (int i = begin[a]; i < end[a]; ++i) {
            w.items[i].duration = w.items[i].duration * fa;
            mark(w, w.items[i], VariationOperation::Augmentation);
        }
        for (int i = begin[b]; i < end[b]; ++i) {
            w.items[i].duration = w.items[i].duration * fb;
            mark(w, w.items[i], VariationOperation::Diminution);
        }
        touch(w, w.items[begin[a]].gesture, 1);
        touch(w, w.items[begin[b]].gesture, 1);
        return true;
    }
    return false;
}

bool opRhythmic(Context& x, Work& w) {
    const double weights[] = {.9, .55 + .3 * x.v, 1., .25 + .6 * x.v, 1.4 * x.v * x.v};
    for (int attempt = 0; attempt < 5; ++attempt) {
        bool done = false;
        switch (pickWeighted(x.rng, weights, 5)) {
        case 0: done = opRotate(x, w, false); break;
        case 1: done = opRotate(x, w, true); break;
        case 2: done = opRedistribute(x, w); break;
        case 3: done = opFamily(x, w); break;
        case 4: done = opGestureExchange(x, w); break;
        default: break;
        }
        if (done) return true;
    }
    return false;
}

// ---- Silence -----------------------------------------------------------------------------

const RationalBeat& silenceQuantum(Context& x) {
    static const RationalBeat quanta[] = {RationalBeat(1, 4), RationalBeat(1, 8), RationalBeat(1, 2),
                                          RationalBeat(1, 16), RationalBeat(1, 6), RationalBeat(1, 3)};
    const int choices = tripletsAvailable(x) ? 6 : 4;
    return quanta[x.rng.bounded(choices)];
}

double restWeight(const Context& x, const Score& base, const Work& w, int item) {
    // Resistance comes from the rest's committed function when it is still in its base place.
    int written = -1;
    RationalBeat cursor;
    for (int i = 0; i < item; ++i) cursor = cursor + w.items[i].duration;
    for (int i = 0; i < base.written.count; ++i)
        if (base.written.events[i].kind == WrittenEventKind::Rest && base.written.events[i].onset == cursor) {
            written = i;
            break;
        }
    const double resistance = written >= 0 ? restResistance(classifyRest(base, written)) : .3;
    return .05 + (1. - resistance) + x.v * resistance;
}

bool opRestDuration(Context& x, Work& w) {
    double weights[kMaxWrittenEvents];
    int any = 0;
    for (int i = 0; i < w.count; ++i) {
        weights[i] = w.items[i].rest && i && !w.items[i - 1].rest ? restWeight(x, x.base, w, i) : 0.;
        any += weights[i] > 0.;
    }
    for (int attempt = 0; attempt < 5 && any; ++attempt) {
        const int r = pickWeighted(x.rng, weights, w.count);
        if (r < 1) return false;
        Item& note = w.items[r - 1];
        Item& rest = w.items[r];
        const RationalBeat q = silenceQuantum(x);
        const bool longer = x.rng.bounded(2);
        const RationalBeat dn = longer ? note.duration - q : note.duration + q;
        const RationalBeat dr = longer ? rest.duration + q : rest.duration - q;
        if (dn < x.floor || dr < x.floor || !onGrid(dn) || !onGrid(dr)) continue;
        note.duration = dn;
        rest.duration = dr;
        mark(w, rest, VariationOperation::RestDuration);
        touch(w, note.gesture, 1);
        return true;
    }
    return false;
}

bool opRestDisplacement(Context& x, Work& w) {
    int options[kMaxWrittenEvents], count = 0;
    for (int i = 1; i < w.count; ++i) {
        // [note][rest] -> [rest][note]: the rest moves earlier inside its gesture.
        if (w.items[i].rest && i >= 2 && !w.items[i - 1].rest && !w.items[i - 2].rest &&
            w.items[i - 1].gesture == w.items[i - 2].gesture)
            options[count++] = i;
        // [rest][note] -> [note][rest]: the rest moves later inside the same gesture.
        else if (w.items[i].rest && i + 1 < w.count && !w.items[i + 1].rest &&
                 w.items[i + 1].gesture == w.items[i - 1].gesture)
            options[count++] = -i;
    }
    if (!count) return false;
    const int pick = options[x.rng.bounded(count)];
    const int r = pick > 0 ? pick : -pick;
    const int other = pick > 0 ? r - 1 : r + 1;
    std::swap(w.items[r], w.items[other]);
    Item& rest = w.items[other];
    mark(w, rest, VariationOperation::RestDisplacement);
    mark(w, w.items[r], VariationOperation::RestDisplacement);
    touch(w, w.items[r].gesture, 1);
    return true;
}

bool opRestFragmentation(Context& x, Work& w) {
    int options[kMaxWrittenEvents], count = 0;
    for (int i = 1; i + 1 < w.count; ++i)
        if (w.items[i].rest && w.items[i].duration >= x.floor + x.floor && !w.items[i + 1].rest &&
            (i + 2 >= w.count || !w.items[i + 2].rest))
            options[count++] = i;
    for (int attempt = 0; attempt < 4 && count; ++attempt) {
        const int r = options[x.rng.bounded(count)];
        const RationalBeat whole = w.items[r].duration;
        RationalBeat second = silenceQuantum(x);
        if (x.rng.bounded(2)) second = whole / RationalBeat(2);
        const RationalBeat first = whole - second;
        if (first < x.floor || second < x.floor || !onGrid(first) || !onGrid(second)) continue;
        w.items[r].duration = first;
        Item rest = w.items[r];
        rest.duration = second;
        rest.gesture = w.items[r + 1].gesture;
        if (!insertItem(w, r + 2, rest)) return false;
        mark(w, w.items[r], VariationOperation::RestFragmentation);
        mark(w, w.items[r + 2], VariationOperation::RestFragmentation);
        touch(w, w.items[r + 1].gesture, 1);
        return true;
    }
    return false;
}

bool opRestConsolidation(Context& x, Work& w) {
    int options[kMaxWrittenEvents], count = 0;
    for (int i = 1; i + 2 < w.count; ++i)
        if (w.items[i].rest && !w.items[i + 1].rest && w.items[i + 2].rest)
            options[count++] = i;
    if (!count) return false;
    const int r = options[x.rng.bounded(count)];
    w.items[r].duration = w.items[r].duration + w.items[r + 2].duration;
    mark(w, w.items[r], VariationOperation::RestConsolidation);
    touch(w, w.items[r + 1].gesture, 1);
    eraseItem(w, r + 2);
    return true;
}

bool opRestIntroduction(Context& x, Work& w) {
    if (x.space <= 0.) return false;
    double weights[kMaxWrittenEvents];
    for (int i = 0; i < w.count; ++i) {
        weights[i] = 0.;
        if (w.items[i].rest || (i + 1 < w.count && w.items[i + 1].rest)) continue;
        const bool last = i + 1 >= w.count || w.items[i + 1].gesture != w.items[i].gesture;
        weights[i] = (last ? 1. : .25) * w.items[i].duration.beats();
    }
    for (int attempt = 0; attempt < 5; ++attempt) {
        const int n = pickWeighted(x.rng, weights, w.count);
        if (n < 0) return false;
        const RationalBeat q = silenceQuantum(x);
        const RationalBeat d = w.items[n].duration - q;
        if (d < x.floor || q < x.floor || !onGrid(d)) continue;
        w.items[n].duration = d;
        Item rest;
        rest.rest = true;
        rest.duration = q;
        rest.gesture = w.items[n].gesture;
        rest.source = -1;
        if (!insertItem(w, n + 1, rest)) return false;
        mark(w, w.items[n + 1], VariationOperation::RestIntroduction);
        touch(w, rest.gesture, 1);
        return true;
    }
    return false;
}

bool opRestRemoval(Context& x, Work& w) {
    double weights[kMaxWrittenEvents];
    for (int i = 0; i < w.count; ++i)
        weights[i] = w.items[i].rest && i && !w.items[i - 1].rest ?
            1.05 - restWeight(x, x.base, w, i) * .5 : 0.;
    const int r = pickWeighted(x.rng, weights, w.count);
    if (r < 1) return false;
    w.items[r - 1].duration = w.items[r - 1].duration + w.items[r].duration;
    mark(w, w.items[r - 1], VariationOperation::RestRemoval);
    touch(w, w.items[r - 1].gesture, 1);
    eraseItem(w, r);
    return true;
}

bool opSilence(Context& x, Work& w) {
    const bool rests = silence(w) > RationalBeat();
    const double s = silence(w).beats(), b = x.baseSilence.beats();
    const double lacking = x.space > 0. && s < b + 1e-9 ? 1. : .3;
    const double weights[] = {rests ? 1.2 : 0., rests ? .9 : 0., rests ? .45 + .4 * x.v : 0.,
                              rests ? .45 + .4 * x.v : 0., x.space > 0. ? (rests ? .35 : 1.) * lacking : 0.,
                              rests && x.v > .3 ? .25 * x.v : 0.};
    for (int attempt = 0; attempt < 6; ++attempt) {
        bool done = false;
        switch (pickWeighted(x.rng, weights, 6)) {
        case 0: done = opRestDuration(x, w); break;
        case 1: done = opRestDisplacement(x, w); break;
        case 2: done = opRestFragmentation(x, w); break;
        case 3: done = opRestConsolidation(x, w); break;
        case 4: done = opRestIntroduction(x, w); break;
        case 5: done = opRestRemoval(x, w); break;
        default: return false;
        }
        if (done) return true;
    }
    return false;
}

// ---- Elaboration and reduction -----------------------------------------------------------

bool opElaborate(Context& x, Work& w) {
    if (noteCount(w) >= x.base.budget.maximum && x.base.budget.realized) return false;
    double weights[kMaxWrittenEvents];
    for (int i = 0; i < w.count; ++i) {
        const Item& item = w.items[i];
        weights[i] = item.rest || item.duration < x.floor + x.floor ? 0. :
            item.duration.beats() * (.4 + .6 * sourceImportance(x, item));
    }
    static const RationalBeat ratios[] = {RationalBeat(1, 2), RationalBeat(2, 3), RationalBeat(1, 3),
                                          RationalBeat(3, 4), RationalBeat(1, 4)};
    for (int attempt = 0; attempt < 6; ++attempt) {
        const int i = pickWeighted(x.rng, weights, w.count);
        if (i < 0) return false;
        const int choices = tripletsAvailable(x) ? 5 : 2;
        int pick = int(x.rng.bounded(choices));
        if (!tripletsAvailable(x) && pick == 1) pick = 3;
        const RationalBeat whole = w.items[i].duration;
        const RationalBeat first = whole * ratios[pick];
        const RationalBeat second = whole - first;
        if (first < x.floor || second < x.floor || !onGrid(first) || !onGrid(second)) continue;
        const int n = nextNote(w, i);
        const int current = w.items[i].degree;
        const bool hasNext = n >= 0;
        const int next = hasNext ? w.items[n].degree : current;
        double techniques[] = {.8, hasNext && std::abs(next - current) >= 2 ? 1.2 : 0., .9,
                               hasNext && next != current ? .8 : 0.};
        int degree = current;
        VariationOperation operation = VariationOperation::Repetition;
        switch (pickWeighted(x.rng, techniques, 4)) {
        case 1: degree = current + (next > current ? 1 : -1); operation = VariationOperation::Passing; break;
        case 2: {
            const int direction = hasNext && next != current ? (next > current ? -1 : 1) :
                (x.rng.bounded(2) ? 1 : -1);
            degree = current + direction;
            if (degree < x.low || degree > x.high) degree = current - direction;
            operation = VariationOperation::Neighbor;
            break;
        }
        case 3: degree = next; operation = VariationOperation::Anticipation; break;
        default: break;
        }
        if (degree < x.low || degree > x.high) continue;
        w.items[i].duration = first;
        Item inserted = w.items[i];
        inserted.duration = second;
        inserted.degree = std::int16_t(degree);
        inserted.accent = float(.55 * w.items[i].accent);
        inserted.link = AttackLink::Elaborated;
        if (!insertItem(w, i + 1, inserted)) return false;
        mark(w, w.items[i + 1], operation);
        touch(w, inserted.gesture, 1 | 2);
        return true;
    }
    return false;
}

bool opReduce(Context& x, Work& w) {
    const int notes = noteCount(w);
    if (notes <= 1 || (x.base.budget.realized && notes <= x.base.budget.minimum)) return false;
    double weights[kMaxWrittenEvents];
    for (int i = 0; i < w.count; ++i) {
        weights[i] = 0.;
        const Item& item = w.items[i];
        if (item.rest || !i || w.items[i - 1].rest || w.items[i - 1].gesture != item.gesture ||
            item.link == AttackLink::Merged)
            continue;
        const Item& previous = w.items[i - 1];
        const int n = nextNote(w, i);
        double ornament = 0.;
        if (item.degree == previous.degree) ornament = 1.;
        else if (n >= 0 && w.items[n].degree == previous.degree &&
                 std::abs(item.degree - previous.degree) <= 2) ornament = .8;
        else if (n >= 0 && (item.degree - previous.degree) * (w.items[n].degree - item.degree) > 0 &&
                 std::abs(item.degree - previous.degree) <= 2) ornament = .7;
        const double resistance = sourceImportance(x, item) + (sourceSkeletal(x, item) ? .35 : 0.);
        weights[i] = std::max(.02, .2 + ornament - resistance) * (1. + .1 * item.duration.beats());
    }
    const int i = pickWeighted(x.rng, weights, w.count);
    if (i < 1) return false;
    Item& keep = w.items[i - 1];
    const Item removed = w.items[i];
    keep.duration = keep.duration + removed.duration;
    keep.link = keep.link == AttackLink::Elaborated ? AttackLink::Elaborated : AttackLink::Merged;
    keep.accent = std::max(keep.accent, removed.accent);
    mark(w, keep, VariationOperation::Reduction);
    if (removed.source >= 0 && keep.source >= 0 && removed.source != keep.source)
        w.mergedInto[removed.source] = keep.source;
    eraseItem(w, i);
    // Repair an unsupported leap created by removing a connecting tone.
    const int n = nextNote(w, i - 1);
    if (n >= 0 && std::abs(w.items[n].degree - keep.degree) > 5 && !sourceSkeletal(x, w.items[n])) {
        const int step = w.items[n].degree > keep.degree ? -1 : 1;
        w.items[n].degree = std::int16_t(w.items[n].degree + step);
        mark(w, w.items[n], VariationOperation::Pitch);
    }
    touch(w, keep.gesture, 1 | 2);
    return true;
}

// ---- Compilation -------------------------------------------------------------------------

void refreshGestureRelations(Score& out, const Work& w, const std::array<std::int16_t, kMaxEvents>& oldOf) {
    auto& p = out.plan;
    for (int k = 0; k < p.groups; ++k) {
        auto& g = p.gestures[k];
        const int old = oldOf[k];
        const std::uint8_t flags = old >= 0 ? w.touched[old] : std::uint8_t(1 | 2);
        if (!flags) continue;
        if (flags & 1)
            g.transforms &= std::uint16_t(~(Reverse | Augment | Diminish | Redistribute | Fragment | Extend));
        if (flags & 2) g.transforms |= Substitute;
        if (flags & 4) g.transforms ^= Invert;
        if (flags & 8) g.transforms |= Transpose;
        if (flags & 16) g.transforms |= Reverse;
        if (g.source < 0 || !(flags & 1)) continue;
        const auto& source = p.gestures[g.source];
        const double length = (k + 1 < p.groups ? out.events[p.gestures[k + 1].first].onset : out.length) -
                              out.events[g.first].onset;
        const double sourceLength = (g.source + 1 < p.groups ?
            out.events[p.gestures[g.source + 1].first].onset : out.length) - out.events[source.first].onset;
        if (length > sourceLength * 1.1) g.transforms |= Augment;
        else if (length < sourceLength / 1.1) g.transforms |= Diminish;
        if (g.size != source.size) g.transforms |= g.size > source.size ? Extend : Fragment;
        else
            for (int j = 0; j < g.size; ++j)
                if (std::abs(out.events[g.first + j].span - out.events[source.first + j].span) > 1e-8) {
                    g.transforms |= Redistribute;
                    break;
                }
    }
}

bool remapSkeleton(const Score& base, Score& out, const VariationCorrespondence& c) {
    const auto& from = base.plan;
    auto& to = out.plan;
    if (from.skeletonCount < 1) return false;
    int count = 0, previous = -1;
    for (int k = 0; k < from.skeletonCount; ++k) {
        const auto& note = from.skeleton[k];
        const int target = note.attack < base.count ? c.baseTarget[note.attack] : -1;
        if (target < 0) continue;
        if (target <= previous) {
            if (target == previous && note.importance > to.skeleton[count - 1].importance) {
                to.skeleton[count - 1].function = note.function;
                to.skeleton[count - 1].importance = note.importance;
            }
            continue;
        }
        auto& mapped = to.skeleton[count++];
        mapped = note;
        mapped.attack = std::uint16_t(target);
        previous = target;
    }
    if (!count || to.skeleton[0].attack != 0) {
        if (count >= kMaxEvents) return false;
        for (int k = count; k > 0; --k) to.skeleton[k] = to.skeleton[k - 1];
        to.skeleton[0] = MelodicSkeletonNote{};
        to.skeleton[0].function = StructuralFunction::Anchor;
        to.skeleton[0].importance = 1.f;
        ++count;
    }
    for (int k = 0; k < count; ++k) {
        auto& note = to.skeleton[k];
        note.gesture = std::int16_t(out.events[note.attack].group);
        note.degree = std::int8_t(out.events[note.attack].degree);
        note.position = float(std::min(1., out.events[note.attack].onset / out.length));
    }
    to.skeletonCount = count;
    to.skeletonInferred = from.skeletonInferred;
    return validMelodicSkeleton(out);
}

int nearestAttack(const Score& s, double position) {
    const double beat = position * s.length;
    int nearest = 0;
    for (int i = 1; i < s.count; ++i)
        if (std::abs(s.events[i].onset - beat) < std::abs(s.events[nearest].onset - beat)) nearest = i;
    return nearest;
}

void completeCorrespondence(const Score& base, const Work& w, VariationCorrespondence& c) {
    c.baseCount = base.count;
    c.aligned = false;
    for (int b = 0; b < base.count; ++b) {
        c.baseTarget[b] = -1;
        c.baseLink[b] = AttackLink::Removed;
    }
    for (int a = 0; a < c.variedCount; ++a) {
        const int b = c.variedSource[a];
        if (b < 0 || b >= base.count) continue;
        if (c.baseTarget[b] < 0) {
            c.baseTarget[b] = std::int16_t(a);
            c.baseLink[b] = AttackLink::Retained;
        }
        if (c.variedLink[a] == AttackLink::Elaborated) c.baseLink[b] = AttackLink::Elaborated;
    }
    for (int b = 0; b < base.count; ++b) {
        int root = b, guard = 0;
        while (w.mergedInto[root] >= 0 && guard++ < kMaxEvents) root = w.mergedInto[root];
        if (root != b && c.baseTarget[b] < 0 && c.baseTarget[root] >= 0) {
            c.baseTarget[b] = c.baseTarget[root];
            c.baseLink[b] = AttackLink::Merged;
        }
    }
}

bool compile(Context& x, const Work& w, Score& out, VariationCorrespondence& c,
             bool rebuildSkeleton) {
    const Score& base = x.base;
    if (w.count < 1 || w.count > kMaxWrittenEvents || w.items[0].rest) return false;
    const int notes = noteCount(w);
    if (notes < 1 || notes > kMaxEvents || notes > std::round(base.length * 16.)) return false;
    if (base.budget.realized && (notes < base.budget.minimum || notes > base.budget.maximum))
        return false;
    std::array<std::int16_t, kMaxEvents> newOf{}, oldOf{};
    newOf.fill(-1);
    oldOf.fill(-1);
    auto& p = out.plan;
    auto& t = out.written;
    p.peak = base.plan.peak;
    p.secondary = base.plan.secondary;
    p.groups = 0;
    t.count = 0;
    t.length = base.written.length;
    int attack = 0, current = -1, previousOld = -1;
    RationalBeat cursor;
    try {
        for (int i = 0; i < w.count; ++i) {
            const Item& item = w.items[i];
            if (item.duration < x.floor || item.duration <= RationalBeat()) return false;
            if (item.rest) {
                if (t.count && t.events[t.count - 1].kind == WrittenEventKind::Rest) {
                    t.events[t.count - 1].duration = t.events[t.count - 1].duration + item.duration;
                    cursor = cursor + item.duration;
                    continue;
                }
                auto& e = t.events[t.count++];
                e = WrittenEvent{};
                e.onset = cursor;
                e.duration = item.duration;
                e.kind = WrittenEventKind::Rest;
                e.attack = -1;
                e.gesture = std::int16_t(current);
            }
            else {
                if (current < 0 || item.gesture != previousOld) {
                    if (p.groups >= kMaxEvents) return false;
                    current = p.groups++;
                    auto& g = p.gestures[current];
                    const bool known = item.gesture >= 0 && item.gesture < base.plan.groups;
                    g = known ? base.plan.gestures[item.gesture] : GesturePlan{};
                    g.first = std::uint16_t(attack);
                    g.size = 0;
                    const int source = known ? base.plan.gestures[item.gesture].source : -1;
                    g.source = std::int16_t(source >= 0 && newOf[source] >= 0 && newOf[source] < current ?
                                            newOf[source] : -1);
                    if (known && newOf[item.gesture] < 0) {
                        newOf[item.gesture] = std::int16_t(current);
                        oldOf[current] = item.gesture;
                    }
                    else if (known && !(g.source >= 0)) {
                        g.source = newOf[item.gesture];
                        oldOf[current] = item.gesture;
                    }
                    previousOld = item.gesture;
                }
                ++p.gestures[current].size;
                Event& event = out.events[attack];
                event = Event{};
                event.degree = item.degree;
                event.accent = item.accent;
                event.group = current;
                auto& e = t.events[t.count++];
                e = WrittenEvent{};
                e.onset = cursor;
                e.duration = item.duration;
                e.kind = WrittenEventKind::Note;
                e.attack = std::int16_t(attack);
                e.gesture = std::int16_t(current);
                c.variedSource[attack] = item.source;
                c.variedLink[attack] = item.source < 0 ? AttackLink::Inserted : item.link;
                c.variedOperation[attack] = item.operation;
                ++attack;
            }
            cursor = cursor + item.duration;
        }
    }
    catch (const std::overflow_error&) {
        return false;
    }
    if (cursor != t.length || attack != notes) return false;
    out.count = attack;
    c.variedCount = attack;
    for (int k = 0; k < p.groups; ++k)
        p.gestures[k].target = std::int8_t(out.events[p.gestures[k].first].degree);
    if (base.budget.realized) out.budget.realized = attack;
    if (!compileWrittenTimeline(out)) return false;
    out.metric = base.metric;
    completeCorrespondence(base, w, c);
    // Climax positions follow the attacks that carried them in the base.
    if (base.count > 1) {
        const int peak = c.baseTarget[nearestAttack(base, base.plan.peak)];
        if (peak >= 0) p.peak = unitValue(out.events[peak].onset / out.length);
        const int secondary = c.baseTarget[nearestAttack(base, base.plan.secondary)];
        if (secondary >= 0) p.secondary = unitValue(out.events[secondary].onset / out.length);
    }
    refreshGestureRelations(out, w, oldOf);
    p.skeletonCount = 0;
    if (rebuildSkeleton || !remapSkeleton(base, out, c)) {
        if (!buildMelodicSkeleton(out, false)) return false;
    }
    // Both callers validate the complete score in preservesCommittedIdentity().
    if (!validPlan(out)) return false;
    // When the written rhythm and gesture structure are unchanged, the committed hierarchy
    // (including composed nested cells) still describes the performance exactly.
    bool sameRhythm = out.written.count == base.written.count && p.groups == base.plan.groups &&
                      base.gestural.count > 0;
    for (int i = 0; sameRhythm && i < out.written.count; ++i) {
        const auto& a = out.written.events[i];
        const auto& b = base.written.events[i];
        sameRhythm = a.kind == b.kind && a.onset == b.onset && a.duration == b.duration && a.gesture == b.gesture;
    }
    for (int k = 0; sameRhythm && k < p.groups; ++k)
        sameRhythm = p.gestures[k].first == base.plan.gestures[k].first &&
                     p.gestures[k].size == base.plan.gestures[k].size &&
                     p.gestures[k].source == base.plan.gestures[k].source;
    if (sameRhythm) {
        out.gestural = base.gestural;
        for (int i = 0; i < out.written.count; ++i)
            out.written.events[i].hierarchy = base.written.events[i].hierarchy;
        if (validGesturalStructure(out)) return true;
    }
    return buildGesturalStructure(out, false);
}

bool applyStrategy(Context& x, Work& w, VariationStrategy strategy) {
    const double v = x.v;
    switch (strategy) {
    case VariationStrategy::Melodic:
        return opMelodic(x, w, v);
    case VariationStrategy::Rhythmic: {
        bool changed = opRhythmic(x, w);
        if (changed && x.rng.unit() < v) opRhythmic(x, w);
        if (changed && x.rng.unit() < v * v) opGestureExchange(x, w);
        return changed;
    }
    case VariationStrategy::SilenceCentered: {
        bool changed = opSilence(x, w);
        if (changed && x.rng.unit() < v) opSilence(x, w);
        return changed;
    }
    case VariationStrategy::Elaborative: {
        const int room = x.base.budget.realized ? x.base.budget.maximum - noteCount(w) : 2;
        const int target = std::max(1, std::min(room, 1 + int(x.rng.bounded(1 + int(std::round(
            1.5 * v * std::max(1, x.base.count) / 6.))))));
        int added = 0;
        for (int k = 0; k < target; ++k) added += opElaborate(x, w);
        return added > 0;
    }
    case VariationStrategy::Reductive: {
        const int room = x.base.budget.realized ? noteCount(w) - x.base.budget.minimum : 1;
        const int target = std::max(1, std::min(room, 1 + int(x.rng.bounded(1 + int(std::round(
            1.2 * v * std::max(1, x.base.count) / 6.))))));
        int removed = 0;
        for (int k = 0; k < target; ++k) removed += opReduce(x, w);
        return removed > 0;
    }
    case VariationStrategy::Transformational: {
        const int operations = 2 + int(x.rng.bounded(1 + int(std::round(2. * v))));
        const bool rests = silence(w) > RationalBeat() || x.space > 0.;
        const double freedom = rhythmicFreedom(x.complexity);
        const double weights[] = {.8, .7, .9 * freedom, .9, 1. * freedom, rests ? .6 : 0.,
                                  .45 * freedom, .45 * freedom};
        int applied = 0;
        for (int k = 0, attempts = 0; k < operations && attempts < 12; ++attempts) {
            bool done = false;
            switch (pickWeighted(x.rng, weights, 8)) {
            case 0: done = opInversion(x, w); break;
            case 1: done = opTransposition(x, w); break;
            case 2: done = opGestureExchange(x, w); break;
            case 3: done = opMelodic(x, w, .5 + .5 * v); break;
            case 4: done = opRhythmic(x, w); break;
            case 5: done = opSilence(x, w); break;
            case 6: done = opElaborate(x, w); break;
            case 7: done = opReduce(x, w); break;
            default: break;
            }
            if (done) { ++applied; ++k; }
        }
        return applied >= 2 || (applied == 1 && operations == 1);
    }
    default:
        return false;
    }
}

int articulationRank(Articulation a) { return int(a); }

void setArticulation(PerformanceEvent& e, Articulation a, Rng& rng) {
    e.articulation = a;
    e.gapSeconds = e.gapFraction = 0.f;
    switch (a) {
    case Articulation::Rearticulated:
        e.gapSeconds = float(.015 + .03 * rng.unit());
        e.gapFraction = float(.08 + .12 * rng.unit());
        break;
    case Articulation::Portato:
        e.gapSeconds = float(.04 + .08 * rng.unit());
        e.gapFraction = float(.2 + .2 * rng.unit());
        break;
    case Articulation::Staccato:
        e.gapFraction = float(.45 + .25 * rng.unit());
        break;
    default: break;
    }
}

struct Pair { int varied, base; };

int primaryPairs(const VariationCorrespondence& c, Pair* pairs) {
    int count = 0;
    for (int a = 0; a < c.variedCount; ++a) {
        const int b = c.variedSource[a];
        if (b >= 0 && b < c.baseCount && c.baseTarget[b] == a) pairs[count++] = {a, b};
    }
    return count;
}

double gestureStart(const Score& s, int group) {
    return s.events[s.plan.gestures[group].first].onset;
}

double gestureEnd(const Score& s, int group) {
    return group + 1 < s.plan.groups ? gestureStart(s, group + 1) : s.length;
}

double relativeInGesture(const Score& s, int attack) {
    const int g = s.events[attack].group;
    const double begin = gestureStart(s, g), end = gestureEnd(s, g);
    return end > begin ? (s.events[attack].onset - begin) / (end - begin) : 0.;
}

struct Leaf { int family, depth; double position; };

Leaf leafOf(const Score& s, int attack) {
    Leaf leaf{0, 0, 0.};
    if (!s.gestural.count) return leaf;
    const int written = s.written.attackToWritten[attack];
    const int node = s.written.events[written].hierarchy;
    if (node < 0 || node >= s.gestural.count) return leaf;
    const auto& n = s.gestural.nodes[node];
    leaf.depth = n.depth;
    if (n.parent >= 0) {
        const auto& parent = s.gestural.nodes[n.parent];
        leaf.family = parent.actual ? parent.actual * 16 + parent.normal : 0;
        int index = 0, children = 0;
        for (int child = parent.firstChild; child >= 0; child = s.gestural.nodes[child].nextSibling) {
            if (child == node) index = children;
            ++children;
        }
        leaf.position = children > 1 ? double(index) / (children - 1) : 0.;
    }
    return leaf;
}

int restIntervals(const Score& s, double* begin, double* end) {
    int count = 0;
    for (int i = 0; i < s.written.count; ++i) {
        const auto& e = s.written.events[i];
        if (e.kind != WrittenEventKind::Rest) continue;
        const double b = e.onset.beats(), d = e.duration.beats();
        if (count && std::abs(end[count - 1] - b) < 1e-12) end[count - 1] = b + d;
        else {
            begin[count] = b;
            end[count] = b + d;
            ++count;
        }
    }
    return count;
}

double intersection(const double* ab, const double* ae, int an, const double* bb, const double* be, int bn) {
    double total = 0.;
    int i = 0, j = 0;
    while (i < an && j < bn) {
        const double lo = std::max(ab[i], bb[j]), hi = std::min(ae[i], be[j]);
        if (hi > lo) total += hi - lo;
        if (ae[i] < be[j]) ++i;
        else ++j;
    }
    return total;
}

double warpToBase(const Score& varied, const Score& base, const Pair* pairs, int count, double beat) {
    double x0 = 0., y0 = 0.;
    for (int k = 0; k <= count; ++k) {
        const double x1 = k < count ? varied.events[pairs[k].varied].onset : varied.length;
        const double y1 = k < count ? base.events[pairs[k].base].onset : base.length;
        if (beat <= x1) {
            if (x1 <= x0) return y1;
            return y0 + (beat - x0) / (x1 - x0) * (y1 - y0);
        }
        x0 = x1;
        y0 = y1;
    }
    return std::min(beat, base.length);
}

}

const char* variationStrategyName(VariationStrategy strategy) {
    static const char* names[] = {"exact", "interpretive", "articulative", "melodic", "rhythmic",
        "silence", "elaborative", "reductive", "transformational", "independent"};
    return strategy < VariationStrategy::Count ? names[int(strategy)] : "unknown";
}

const char* attackLinkName(AttackLink link) {
    static const char* names[] = {"retained", "elaborated", "merged", "inserted", "removed"};
    return link < AttackLink::Count ? names[int(link)] : "unknown";
}

const char* variationOperationName(VariationOperation operation) {
    static const char* names[] = {"none", "interpretation", "articulation", "pitch", "structural-pitch",
        "rotation", "reversal", "redistribution", "family-replacement", "augmentation", "diminution",
        "rest-duration", "rest-displacement", "rest-fragmentation", "rest-consolidation",
        "rest-introduction", "rest-removal", "repetition", "passing", "neighbor", "anticipation",
        "reduction", "inversion", "transposition", "independent"};
    return operation < VariationOperation::Count ? names[int(operation)] : "unknown";
}

const char* restFunctionName(RestFunction function) {
    static const char* names[] = {"none", "breath", "hesitation", "interruption", "punctuation",
        "separation", "structural", "terminal"};
    return function < RestFunction::Count ? names[int(function)] : "unknown";
}

RestFunction classifyRest(const Score& s, int written) {
    if (written < 0 || written >= s.written.count ||
        s.written.events[written].kind != WrittenEventKind::Rest)
        return RestFunction::None;
    const auto& rest = s.written.events[written];
    const double duration = rest.duration.beats();
    if (written + 1 >= s.written.count) return RestFunction::Terminal;
    int nextAttack = -1, previousAttack = -1;
    for (int i = written + 1; i < s.written.count && nextAttack < 0; ++i)
        if (s.written.events[i].kind == WrittenEventKind::Note) nextAttack = s.written.events[i].attack;
    for (int i = written - 1; i >= 0 && previousAttack < 0; --i)
        if (s.written.events[i].kind == WrittenEventKind::Note) previousAttack = s.written.events[i].attack;
    if (nextAttack < 0) return RestFunction::Terminal;
    const bool boundary = previousAttack >= 0 && s.events[nextAttack].group != s.events[previousAttack].group;
    bool arrival = false;
    for (int k = 0; k < s.plan.skeletonCount; ++k) {
        const auto& note = s.plan.skeleton[k];
        if (note.attack == previousAttack &&
            (note.function == StructuralFunction::PrincipalArrival ||
             note.function == StructuralFunction::Resolution ||
             note.function == StructuralFunction::LocalClimax))
            arrival = true;
    }
    const double beat = s.length > 0. ? duration : 0.;
    if (boundary && (beat >= .75 || arrival)) return RestFunction::Structural;
    if (boundary) return beat >= .25 ? RestFunction::Separation : RestFunction::Punctuation;
    if (arrival) return RestFunction::Punctuation;
    if (beat >= .5) return RestFunction::Hesitation;
    const double position = rest.onset.beats() / s.length;
    if (beat >= .25 || position > .5) return RestFunction::Interruption;
    return RestFunction::Breath;
}

double restResistance(RestFunction function) {
    switch (function) {
    case RestFunction::Breath: return .2;
    case RestFunction::Hesitation: return .5;
    case RestFunction::Interruption: return .5;
    case RestFunction::Punctuation: return .75;
    case RestFunction::Separation: return .8;
    case RestFunction::Structural: return .92;
    case RestFunction::Terminal: return .7;
    default: return 0.;
    }
}

double writtenSilence(const Score& s) {
    double total = 0.;
    for (int i = 0; i < s.written.count; ++i)
        if (s.written.events[i].kind == WrittenEventKind::Rest) total += s.written.events[i].duration.beats();
    return total;
}

StructuralContext structuralContext(const Score& s, int attack) {
    StructuralContext c;
    if (attack < 0 || attack >= s.count) return c;
    const Event& e = s.events[attack];
    const int written = s.written.count ? s.written.attackToWritten[attack] : -1;
    c.metric = s.metric.count && written >= 0 ?
        metricImportanceAt(s, s.written.events[written].onset) :
        rhythm::metricImportance(s.plan.rhythm.hierarchy, int(std::round(e.onset * notation::ticksPerBeat)));
    c.syncopation = rhythm::localSyncopation(s, attack);
    for (int k = 0; k < s.plan.skeletonCount; ++k)
        if (s.plan.skeleton[k].attack == attack) {
            c.function = int(s.plan.skeleton[k].function);
            c.skeleton = s.plan.skeleton[k].importance;
        }
    c.gestureBeginning = !attack || s.events[attack - 1].group != e.group;
    c.gestureEnding = attack + 1 == s.count || s.events[attack + 1].group != e.group;
    if (written >= 0 && s.gestural.count) {
        const Leaf leaf = leafOf(s, attack);
        c.depth = leaf.depth;
        c.family = leaf.family;
        c.position = leaf.position;
    }
    if (attack && e.span > 0. && s.events[attack - 1].span > 0.)
        c.acceleration = std::log(s.events[attack - 1].span / e.span);
    c.accelerationDestination = attack >= 2 &&
        s.events[attack - 1].span < s.events[attack - 2].span - 1e-9 &&
        e.span > s.events[attack - 1].span + 1e-9;
    c.recurrence = e.group >= 0 && e.group < s.plan.groups && s.plan.gestures[e.group].source >= 0;
    if (written > 0 && s.written.events[written - 1].kind == WrittenEventKind::Rest)
        c.restBefore = classifyRest(s, written - 1);
    if (written >= 0 && written + 1 < s.written.count &&
        s.written.events[written + 1].kind == WrittenEventKind::Rest)
        c.restAfter = classifyRest(s, written + 1);
    double mean = e.span;
    if (e.group >= 0 && e.group < s.plan.groups && s.plan.gestures[e.group].size > 0) {
        const auto& g = s.plan.gestures[e.group];
        const double end = g.first + g.size < s.count ? s.events[g.first + g.size].onset : s.length;
        mean = (end - s.events[g.first].onset) / g.size;
    }
    // A short note is ornamental only when nothing else marks it as structural.
    c.ornamental = c.function < 0 && !c.gestureBeginning && e.span < .75 * mean && c.metric < .5 &&
                   !c.accelerationDestination;
    double value = c.function >= 0 ? .4 + .5 * c.skeleton : .18;
    value += .18 * c.metric + .08 * c.syncopation;
    if (c.gestureBeginning) value += .06;
    if (c.accelerationDestination) value += .08;
    if (c.restBefore == RestFunction::Structural || c.restBefore == RestFunction::Separation ||
        c.restBefore == RestFunction::Punctuation)
        value += .04;
    if (c.restAfter != RestFunction::None && c.restAfter != RestFunction::Breath) value += .04;
    if (c.ornamental) value *= .55;
    c.importance = unitValue(value);
    return c;
}

void identityCorrespondence(int count, VariationCorrespondence& c) {
    c.baseCount = c.variedCount = count;
    c.aligned = false;
    for (int i = 0; i < count; ++i) {
        c.variedSource[i] = c.baseTarget[i] = std::int16_t(i);
        c.variedLink[i] = c.baseLink[i] = AttackLink::Retained;
        c.variedOperation[i] = VariationOperation::None;
    }
}

bool validCorrespondence(const Score& base, const Score& varied, const VariationCorrespondence& c) {
    if (c.baseCount != base.count || c.variedCount != varied.count) return false;
    int previous = -1;
    for (int a = 0; a < c.variedCount; ++a) {
        const int b = c.variedSource[a];
        if (b < -1 || b >= base.count || c.variedLink[a] >= AttackLink::Count ||
            c.variedLink[a] == AttackLink::Removed || c.variedOperation[a] >= VariationOperation::Count)
            return false;
        if ((b < 0) != (c.variedLink[a] == AttackLink::Inserted)) return false;
        if (b >= 0) {
            if (b < previous) return false;
            previous = b;
        }
    }
    for (int b = 0; b < c.baseCount; ++b) {
        const int a = c.baseTarget[b];
        if (a < -1 || a >= varied.count || c.baseLink[b] >= AttackLink::Count ||
            c.baseLink[b] == AttackLink::Inserted)
            return false;
        if ((a < 0) != (c.baseLink[b] == AttackLink::Removed)) return false;
        if (a >= 0 && c.baseLink[b] != AttackLink::Merged && c.variedSource[a] != b) return false;
    }
    return true;
}

void alignAttacks(const Score& base, const Score& varied, VariationCorrespondence& c) {
    // Banded dynamic programming over normalized time; the band bounds work to O(n * band).
    const int n = base.count, m = varied.count;
    constexpr int kBand = 24;
    constexpr double kGap = .55;
    // Only the previous cost row is needed; retain the band of back-pointers.
    // Per-call storage avoids shared sentinels and first-use TLS allocation in Rack.
    float cost[2][kMaxEvents + 1];
    std::uint8_t move[kMaxEvents + 1][2 * kBand + 1];
    double pitch[kMaxEvents], onset[kMaxEvents], logSpan[kMaxEvents], gap[kMaxEvents];
    for (int j = 0; j < m; ++j) {
        pitch[j] = modePitch(varied.mode, varied.events[j].degree);
        onset[j] = varied.events[j].onset / varied.length;
        logSpan[j] = std::log2(varied.events[j].span);
    }
    std::fill_n(gap, n, kGap * .75);
    for (int k = 0; k < base.plan.skeletonCount; ++k) {
        const auto& note = base.plan.skeleton[k];
        if (note.attack < n) gap[note.attack] = kGap * (.5 + note.importance);
    }
    c.baseCount = n;
    c.variedCount = m;
    c.aligned = true;
    auto center = [&](int i) { return n ? (i * m + n / 2) / n : 0; };
    const double inf = 1e30;
    int prevFirst = 0, prevLast = -1;
    for (int i = 0; i <= n; ++i) {
        const int mid = center(i);
        const int first = std::max(0, mid - kBand), last = std::min(m, mid + kBand);
        auto& row = cost[i % 2];
        const auto& prev = cost[1 - i % 2];
        const double time = i ? base.events[i - 1].onset / base.length : 0.;
        const double tone = i ? modePitch(base.mode, base.events[i - 1].degree) : 0.;
        const double span = i ? std::log2(base.events[i - 1].span) : 0.;
        for (int j = first; j <= last; ++j) {
            if (!i && !j) { row[0] = 0.f; continue; }
            double best = inf;
            std::uint8_t how = 0;
            if (j > prevFirst && j - 1 <= prevLast) {
                best = prev[j - 1] + 1.6 * std::abs(onset[j - 1] - time) +
                    .35 * unitValue(2. * std::abs(pitch[j - 1] - tone)) +
                    .15 * unitValue(std::abs(logSpan[j - 1] - span) / 2.);
                how = 1;
            }
            if (j >= prevFirst && j <= prevLast) {
                const double removed = prev[j] + gap[i - 1];
                if (removed < best) { best = removed; how = 2; }
            }
            if (j > first) {
                const double inserted = row[j - 1] + kGap * .6;
                if (inserted < best) { best = inserted; how = 3; }
            }
            row[j] = float(best);
            move[i][j - mid + kBand] = how;
        }
        prevFirst = first;
        prevLast = last;
    }
    for (int b = 0; b < n; ++b) { c.baseTarget[b] = -1; c.baseLink[b] = AttackLink::Removed; }
    for (int a = 0; a < m; ++a) {
        c.variedSource[a] = -1;
        c.variedLink[a] = AttackLink::Inserted;
        c.variedOperation[a] = VariationOperation::Independent;
    }
    int i = n, j = m;
    if (m > prevLast || cost[n % 2][m] >= float(inf) * .5) {
        // Outside the band: fall back to proportional ordered matching.
        for (int a = 0; a < m && n; ++a) {
            const int b = std::min(n - 1, int(double(a) * n / m));
            if (c.baseTarget[b] < 0) {
                c.variedSource[a] = std::int16_t(b);
                c.variedLink[a] = AttackLink::Retained;
                c.baseTarget[b] = std::int16_t(a);
                c.baseLink[b] = AttackLink::Retained;
            }
        }
        return;
    }
    while (i > 0 || j > 0) {
        const std::uint8_t how = move[i][j - center(i) + kBand];
        if (how == 1) {
            c.variedSource[j - 1] = std::int16_t(i - 1);
            c.variedLink[j - 1] = AttackLink::Retained;
            c.baseTarget[i - 1] = std::int16_t(j - 1);
            c.baseLink[i - 1] = AttackLink::Retained;
            --i;
            --j;
        }
        else if (how == 2) --i;
        else if (how == 3) --j;
        else break;
    }
}

VariationDistance variationDistance(const Score& base, const Score& varied,
                                    const VariationCorrespondence& c) {
    VariationDistance d;
    Pair pairs[kMaxEvents];
    const int count = primaryPairs(c, pairs);
    // Base importance for weighting removals and structural changes.
    std::array<float, kMaxEvents> importance{};
    std::array<int, kMaxEvents> baseFunction{}, variedFunction{};
    baseFunction.fill(-1);
    variedFunction.fill(-1);
    for (int b = 0; b < base.count; ++b) importance[b] = .25f;
    for (int k = 0; k < base.plan.skeletonCount; ++k) {
        const auto& note = base.plan.skeleton[k];
        if (note.attack < base.count) {
            importance[note.attack] = note.importance;
            baseFunction[note.attack] = int(note.function);
        }
    }
    for (int k = 0; k < varied.plan.skeletonCount; ++k) {
        const auto& note = varied.plan.skeleton[k];
        if (note.attack < varied.count) variedFunction[note.attack] = int(note.function);
    }

    double pitch = 0., displacement = 0., duration = 0., subdivision = 0., articulation = 0.;
    double accent = 0., timing = 0.;
    const bool performances = validPerformance(base) && varied.interpretation.count == varied.count;
    const bool expressions = base.expression.accentCount == base.count &&
                             varied.expression.accentCount == varied.count;
    for (int k = 0; k < count; ++k) {
        const int a = pairs[k].varied, b = pairs[k].base;
        const auto& e = varied.events[a];
        const auto& r = base.events[b];
        pitch += unitValue(2. * std::abs(modePitch(varied.mode, e.degree) - modePitch(base.mode, r.degree)));
        displacement += .5 * unitValue(std::abs(e.onset - r.onset) / std::max(.25, r.span)) +
                        .5 * unitValue(2. * std::abs(relativeInGesture(varied, a) - relativeInGesture(base, b)));
        duration += .5 * unitValue(std::abs(std::log2(e.duration / r.duration)) / 2.) +
                    .5 * unitValue(std::abs(std::log2(e.span / r.span)) / 2.);
        const Leaf x = leafOf(varied, a), y = leafOf(base, b);
        subdivision += .5 * (x.family != y.family) + .15 * std::min(3, std::abs(x.depth - y.depth)) / 3. +
                       .35 * std::abs(x.position - y.position);
        if (performances) {
            const auto& pe = varied.interpretation.events[a];
            const auto& pb = base.interpretation.events[b];
            articulation += std::abs(articulationRank(pe.articulation) - articulationRank(pb.articulation)) / 3. +
                            .25 * std::min(1., std::abs(double(pe.gapFraction) - pb.gapFraction) / .3);
            timing += unitValue(std::abs((pe.onset - e.onset) / e.span - (pb.onset - r.onset) / r.span) / .3);
        }
        if (expressions) {
            const auto& xa = varied.expression.accents[a];
            const auto& xb = base.expression.accents[b];
            accent += unitValue(3. * std::abs(double(xa.amplitude) - xb.amplitude)) * .6 +
                      .4 * (xa.emphasis != xb.emphasis);
        }
    }
    const double pairsWeight = std::max(1, count);
    d.pitch = pitch / pairsWeight;
    d.displacement = displacement / pairsWeight;
    d.duration = duration / pairsWeight;
    d.subdivision = unitValue(subdivision / pairsWeight);
    d.articulation = unitValue(articulation / pairsWeight);

    // Tree-level summary: tuplet families and rest leaves.
    auto summary = [](const Score& s, int& tuplets, int& rests, int& depth) {
        tuplets = rests = depth = 0;
        for (int i = 0; i < s.gestural.count; ++i) {
            const auto& node = s.gestural.nodes[i];
            tuplets += node.actual > 2;
            rests += node.kind == GesturalNodeKind::Rest;
            depth = std::max(depth, int(node.depth));
        }
    };
    int bt, br, bd, vt, vr, vd;
    summary(base, bt, br, bd);
    summary(varied, vt, vr, vd);
    d.subdivision = unitValue(.75 * d.subdivision + .1 * std::min(1., std::abs(bt - vt) / 2.) +
                              .1 * std::min(1., std::abs(br - vr) / 2.) + .05 * std::min(1., std::abs(bd - vd) / 2.));

    // Insertions and deletions weighted by musical function.
    double removed = 0., inserted = 0.;
    for (int b = 0; b < base.count; ++b) {
        if (c.baseLink[b] == AttackLink::Removed) { removed += importance[b]; ++d.removed; }
        else if (c.baseLink[b] == AttackLink::Merged) { removed += .6 * importance[b]; ++d.removed; }
    }
    for (int a = 0; a < varied.count; ++a) {
        if (c.variedLink[a] == AttackLink::Inserted) { inserted += .6; ++d.inserted; }
        else if (c.variedLink[a] == AttackLink::Elaborated &&
                 (c.variedSource[a] < 0 || c.baseTarget[c.variedSource[a]] != a)) {
            inserted += .3;
            ++d.inserted;
        }
    }
    d.insertion = unitValue((removed + inserted) / (.6 * std::max(1, base.count)));

    // Structural functions and skeleton pitch.
    double function = 0., skeletonPitch = 0., weight = 0.;
    for (int k = 0; k < base.plan.skeletonCount; ++k) {
        const auto& note = base.plan.skeleton[k];
        if (note.attack >= base.count) continue;
        const int a = c.baseTarget[note.attack];
        const double w = note.importance;
        weight += w;
        if (a < 0) {
            function += w;
            skeletonPitch += w;
            continue;
        }
        function += w * (variedFunction[a] < 0 ? .75 : variedFunction[a] == int(note.function) ? 0. : .5);
        skeletonPitch += w * unitValue(2. * std::abs(modePitch(varied.mode, varied.events[a].degree) -
                                                     modePitch(base.mode, base.events[note.attack].degree)));
    }
    d.function = weight > 0. ? function / weight : 0.;
    d.skeletonPitch = weight > 0. ? skeletonPitch / weight : 0.;

    // Gesture organization.
    {
        std::array<int, kMaxEvents> mapped{};
        mapped.fill(-1);
        int inconsistent = 0;
        for (int k = 0; k < count; ++k) {
            const int g = varied.events[pairs[k].varied].group;
            const int h = base.events[pairs[k].base].group;
            if (mapped[g] < 0) mapped[g] = h;
            else if (mapped[g] != h) ++inconsistent;
        }
        double durations = 0., contour = 0.;
        int compared = 0;
        for (int g = 0; g < varied.plan.groups; ++g) {
            const int h = mapped[g];
            if (h < 0 || h >= base.plan.groups) continue;
            const double vl = gestureEnd(varied, g) - gestureStart(varied, g);
            const double bl = gestureEnd(base, h) - gestureStart(base, h);
            durations += unitValue(std::abs(std::log2(vl / bl)));
            const auto& vg = varied.plan.gestures[g];
            const auto& bg = base.plan.gestures[h];
            const int vdir = varied.events[vg.first + vg.size - 1].degree - varied.events[vg.first].degree;
            const int bdir = base.events[bg.first + bg.size - 1].degree - base.events[bg.first].degree;
            contour += (vdir > 0) != (bdir > 0) || (vdir < 0) != (bdir < 0) ? 1. : 0.;
            ++compared;
        }
        const double groups = std::abs(varied.plan.groups - base.plan.groups) /
                              double(std::max(varied.plan.groups, base.plan.groups));
        d.gesture = unitValue(.25 * groups + .25 * double(inconsistent) / std::max(1, count) +
                              .3 * (compared ? durations / compared : 1.) +
                              .2 * (compared ? contour / compared : 1.));
    }

    // Silence.
    {
        double bb[kMaxWrittenEvents], be[kMaxWrittenEvents], vb[kMaxWrittenEvents], ve[kMaxWrittenEvents];
        const int bn = restIntervals(base, bb, be), vn = restIntervals(varied, vb, ve);
        double bs = 0., vs = 0.;
        for (int i = 0; i < bn; ++i) bs += be[i] - bb[i];
        for (int i = 0; i < vn; ++i) vs += ve[i] - vb[i];
        if (bn || vn) {
            const double shared = intersection(bb, be, bn, vb, ve, vn);
            const double symmetric = bs + vs - 2. * shared;
            const double scale = std::max(bs + vs, .125 * base.length);
            d.silence = unitValue(.7 * symmetric / scale + .3 * std::abs(vs - bs) / scale +
                                  .05 * std::abs(vn - bn));
        }
    }

    // Expression curves sampled on the warped time axis.
    double curve = 0.;
    if (validExpression(base) && validExpression(varied)) {
        for (int k = 0; k < 16; ++k) {
            const double beat = (k + .5) / 16. * varied.length;
            const double reference = warpToBase(varied, base, pairs, count, beat);
            const auto x = evaluateExpression(varied.expression, beat, 120.);
            const auto y = evaluateExpression(base.expression, reference, 120.);
            curve += .5 * std::abs(x.motive - y.motive) + .5 * std::abs(x.gesture - y.gesture);
        }
        curve /= 16.;
    }
    d.expression = unitValue(.35 * accent / pairsWeight + .25 * timing / pairsWeight + .4 * unitValue(1.5 * curve));

    d.surface = unitValue(.22 * d.pitch + .14 * d.displacement + .14 * d.duration + .10 * d.insertion +
                          .12 * d.silence + .14 * d.articulation + .14 * d.expression);
    d.gestural = unitValue(.30 * d.gesture + .30 * d.subdivision + .20 * d.displacement + .20 * d.insertion);
    d.structural = unitValue(.45 * d.function + .35 * d.skeletonPitch + .20 * d.gesture);
    d.overall = unitValue(.45 * d.surface + .35 * d.gestural + .20 * d.structural);
    return d;
}

static double weightFor(const Score& base, VariationStrategy strategy, double v,
                        const VariationMaterial& material) {
    if (v <= 0.) return strategy == VariationStrategy::Exact ? 1. : 0.;
    const double space = unitValue(base.settings.character.space);
    const bool rests = material.baseSilence > RationalBeat();
    const bool budgeted = base.budget.realized != 0;
    const int up = budgeted ? base.budget.maximum - base.count : 1;
    const int down = budgeted ? base.count - base.budget.minimum : (base.count > 1);
    const double freedom = rhythmicFreedom(material.complexity);
    switch (strategy) {
    case VariationStrategy::Interpretive: return .05 + 1.6 * (1. - v) * (1. - v);
    case VariationStrategy::Articulative: return base.count >= 2 ? .9 * bell(v, .25, .22) : 0.;
    case VariationStrategy::Melodic: return base.settings.range >= 1 ? 1.1 * bell(v, .4, .25) : 0.;
    case VariationStrategy::Rhythmic:
        return material.runs || base.plan.groups >= 2 ? 1.1 * freedom * bell(v, .45, .25) : 0.;
    case VariationStrategy::SilenceCentered:
        return rests || space > .05 ? bell(v, .45, .25) * (rests ? 1. : .2 + .6 * space) : 0.;
    case VariationStrategy::Elaborative:
        return up > 0 && material.splittable ? .9 * freedom * bell(v, .55, .25) : 0.;
    case VariationStrategy::Reductive:
        return down > 0 && base.count >= 2 ? .9 * freedom * bell(v, .55, .25) : 0.;
    case VariationStrategy::Transformational: return base.count >= 2 ? 1.2 * v * v : 0.;
    case VariationStrategy::Independent: return 1.5 * std::pow(v, 6.);
    default: return 0.;
    }
}

double strategyWeight(const Score& base, VariationStrategy strategy, double v) {
    VariationMaterial material;
    prepare(base, material);
    return weightFor(base, strategy, v, material);
}

VariationStrategy chooseVariationStrategy(const Score& base, double v, Rng& rng, std::uint32_t excluded,
                                          const VariationMaterial* material) {
    if (v <= 0.) return VariationStrategy::Exact;
    VariationMaterial local;
    if (!material) {
        prepare(base, local);
        material = &local;
    }
    double weights[int(VariationStrategy::Count)] = {};
    double total = 0.;
    for (int s = 1; s < int(VariationStrategy::Count); ++s) {
        if (excluded & (1u << s)) continue;
        weights[s] = weightFor(base, VariationStrategy(s), v, *material);
        total += weights[s];
    }
    if (total <= 0.) return VariationStrategy::Interpretive;
    const int pick = pickWeighted(rng, weights, int(VariationStrategy::Count));
    return pick > 0 ? VariationStrategy(pick) : VariationStrategy::Interpretive;
}

bool transformComposition(const Score& base, Score& varied, VariationStrategy strategy, double v,
                          Rng& rng, VariationCorrespondence& c, std::uint32_t& operations,
                          const VariationMaterial* material) {
    operations = 0;
    if (strategy == VariationStrategy::Exact || strategy == VariationStrategy::Interpretive ||
        strategy == VariationStrategy::Articulative) {
        identityCorrespondence(base.count, c);
        return true;
    }
    if (strategy == VariationStrategy::Independent || strategy >= VariationStrategy::Count ||
        !base.written.count || !base.metric.count)
        return false;
    Context x(base, rng);
    x.v = unitValue(v);
    x.mode = varied.mode;
    if (material) static_cast<VariationMaterial&>(x) = *material;
    else prepare(base, x);
    Work w;
    for (int attempt = 0; attempt < 3; ++attempt) {
        extract(base, w);
        if (!applyStrategy(x, w, strategy) || !silenceAcceptable(x, w) || !vocabularyAcceptable(x, w))
            continue;
        const bool rebuild = strategy == VariationStrategy::Transformational && rng.unit() < x.v * x.v * x.v;
        if (!compile(x, w, varied, c, rebuild)) continue;
        if (!preservesCommittedIdentity(base, varied) || !validCorrespondence(base, varied, c)) continue;
        operations = w.operations;
        return true;
    }
    return false;
}

bool applyVariationOperation(const Score& base, Score& varied, VariationOperation operation,
                             double v, Rng& rng, VariationCorrespondence& c, std::uint32_t& operations) {
    operations = 0;
    if (!base.written.count || !base.metric.count) return false;
    Context x(base, rng);
    x.v = unitValue(v);
    x.mode = varied.mode;
    prepare(base, x);
    Work w;
    for (int attempt = 0; attempt < 24; ++attempt) {
        extract(base, w);
        bool done = false;
        switch (operation) {
        case VariationOperation::Pitch:
        case VariationOperation::StructuralPitch: done = opMelodic(x, w, x.v); break;
        case VariationOperation::Inversion: done = opInversion(x, w); break;
        case VariationOperation::Transposition: done = opTransposition(x, w); break;
        case VariationOperation::Rotation: done = opRotate(x, w, false); break;
        case VariationOperation::Reversal: done = opRotate(x, w, true); break;
        case VariationOperation::Redistribution: done = opRedistribute(x, w); break;
        case VariationOperation::FamilyReplacement: done = opFamily(x, w); break;
        case VariationOperation::Augmentation:
        case VariationOperation::Diminution: done = opGestureExchange(x, w); break;
        case VariationOperation::RestDuration: done = opRestDuration(x, w); break;
        case VariationOperation::RestDisplacement: done = opRestDisplacement(x, w); break;
        case VariationOperation::RestFragmentation: done = opRestFragmentation(x, w); break;
        case VariationOperation::RestConsolidation: done = opRestConsolidation(x, w); break;
        case VariationOperation::RestIntroduction: done = opRestIntroduction(x, w); break;
        case VariationOperation::RestRemoval: done = opRestRemoval(x, w); break;
        case VariationOperation::Repetition:
        case VariationOperation::Passing:
        case VariationOperation::Neighbor:
        case VariationOperation::Anticipation: done = opElaborate(x, w); break;
        case VariationOperation::Reduction: done = opReduce(x, w); break;
        default: return false;
        }
        if (!done || !(w.operations >> int(operation) & 1u)) continue;
        if (!compile(x, w, varied, c, false)) continue;
        if (!preservesCommittedIdentity(base, varied) || !validCorrespondence(base, varied, c)) continue;
        operations = w.operations;
        return true;
    }
    return false;
}

void transformArticulation(Score& s, Rng& rng, double v) {
    auto& p = s.interpretation;
    if (p.count != s.count || s.count < 2) return;
    const int groups = s.plan.groups;
    auto finalize = [&](int i) {
        auto& e = p.events[i];
        if (i + 1 < s.count && s.events[i].degree == s.events[i + 1].degree &&
            e.articulation == Articulation::Legato)
            setArticulation(e, Articulation::Rearticulated, rng);
    };
    const double weights[] = {1., groups >= 1 ? .9 : 0., groups >= 2 ? .8 : 0., groups >= 2 ? .8 : 0.,
                              groups >= 2 ? .6 : 0., .8};
    switch (pickWeighted(rng, weights, 6)) {
    case 0: {
        // Gradual connection or detachment; the direction is balanced so Variation does not
        // systematically increase articulation separation.
        const int direction = rng.bounded(2) ? 1 : -1;
        const int reach = 1 + int(std::round(v));
        for (int i = 0; i < s.count; ++i) {
            const double t = double(i) / (s.count - 1);
            const int shift = int(std::round(direction * reach * (t - .5) * 2.));
            const int rank = std::max(0, std::min(3, articulationRank(p.events[i].articulation) + shift));
            if (rank != articulationRank(p.events[i].articulation))
                setArticulation(p.events[i], Articulation(rank), rng);
        }
        break;
    }
    case 1: {
        // Paired-slur figure in one gesture.
        const int g = int(rng.bounded(groups));
        const auto& gesture = s.plan.gestures[g];
        for (int j = 0; j < gesture.size; ++j)
            setArticulation(p.events[gesture.first + j], j % 2 ? Articulation::Rearticulated :
                            Articulation::Legato, rng);
        p.gestures[g] = Articulation::Legato;
        break;
    }
    case 2: {
        // Contrasting manner for a related or answering gesture.
        const int g = 1 + int(rng.bounded(groups - 1));
        const Articulation reference = p.gestures[s.plan.gestures[g].source >= 0 ? s.plan.gestures[g].source : g - 1];
        const Articulation contrast = reference == Articulation::Legato ?
            (rng.bounded(2) ? Articulation::Portato : Articulation::Rearticulated) : Articulation::Legato;
        const auto& gesture = s.plan.gestures[g];
        for (int j = 0; j < gesture.size; ++j)
            setArticulation(p.events[gesture.first + j], contrast, rng);
        p.gestures[g] = contrast;
        break;
    }
    case 3: {
        // Punctuation at gesture boundaries balanced by connection inside gestures.
        for (int g = 0; g < groups; ++g) {
            const auto& gesture = s.plan.gestures[g];
            for (int j = 0; j < gesture.size; ++j) {
                const int i = gesture.first + j;
                const bool last = j + 1 == gesture.size && i + 1 < s.count;
                if (last) setArticulation(p.events[i], Articulation::Portato, rng);
                else if (p.events[i].articulation != Articulation::Legato)
                    setArticulation(p.events[i], Articulation::Legato, rng);
            }
        }
        break;
    }
    case 4: {
        // Reversed articulation development across gestures.
        Articulation manners[kMaxEvents];
        for (int g = 0; g < groups; ++g) manners[g] = p.gestures[groups - 1 - g];
        for (int g = 0; g < groups; ++g) {
            p.gestures[g] = manners[g];
            const auto& gesture = s.plan.gestures[g];
            for (int j = 0; j < gesture.size; ++j)
                if (p.events[gesture.first + j].articulation != manners[g])
                    setArticulation(p.events[gesture.first + j], manners[g], rng);
        }
        break;
    }
    default: {
        // A connected gesture becomes measured portato, or a detached one becomes connected.
        const int g = int(rng.bounded(groups));
        const auto& gesture = s.plan.gestures[g];
        const bool connected = p.gestures[g] == Articulation::Legato;
        const Articulation manner = connected ? Articulation::Portato : Articulation::Legato;
        for (int j = 0; j < gesture.size; ++j)
            setArticulation(p.events[gesture.first + j], manner, rng);
        p.gestures[g] = manner;
        break;
    }
    }
    // Coordinate attack intensity with the new articulation: detached notes are lighter and
    // connected notes keep their emphasis.
    for (int i = 0; i < s.count; ++i) {
        finalize(i);
        if (s.expression.accentCount == s.count && p.events[i].articulation == Articulation::Staccato)
            s.expression.accents[i].amplitude *= .85f;
    }
    if (s.count == 1) setArticulation(p.events[0], Articulation::Legato, rng);
}

void balanceArticulation(Score& s, const Score& base, const VariationCorrespondence& c, Rng& rng, double v) {
    auto& p = s.interpretation;
    const auto& original = base.interpretation;
    if (s.count < 2 || p.count != s.count || original.count != base.count || base.count < 1 ||
        c.variedCount != s.count || c.baseCount != base.count)
        return;
    int histogram[int(Articulation::Count)] = {};
    for (int b = 0; b < base.count; ++b) ++histogram[int(original.events[b].articulation)];
    auto repeated = [&](int i) { return i + 1 < s.count && s.events[i].degree == s.events[i + 1].degree; };
    auto ending = [&](int i) { return i + 1 < s.count && s.events[i + 1].group != s.events[i].group; };
    std::array<int, kMaxEvents> counterpart;
    int legato = 0, connectable = 0;
    for (int i = 0; i < s.count; ++i) {
        const int b = c.variedSource[i];
        counterpart[i] = b >= 0 && b < base.count && c.baseTarget[b] == i ? int(original.events[b].articulation) : -1;
        legato += p.events[i].articulation == Articulation::Legato;
        connectable += !repeated(i);
    }
    // Symmetric spread that never reaches a bound, so clamping cannot bias the mean; only the
    // repeated-pitch rule (always rearticulated) can force a lower legato count.
    const double expected = double(histogram[int(Articulation::Legato)]) / base.count * s.count;
    const double spread = std::max(0., std::min(.25 * unitValue(v) * s.count,
                                                std::min(expected, connectable - expected)));
    const double target = expected + spread * (2. * rng.unit() - 1.);
    const int goal = std::max(0, std::min(connectable, int(std::floor(target + rng.unit()))));
    if (goal == legato) return;

    std::array<std::pair<double, int>, kMaxEvents> order;
    int candidates = 0;
    const bool detach = legato > goal;
    for (int i = 0; i < s.count; ++i) {
        const bool connected = p.events[i].articulation == Articulation::Legato;
        if (detach ? !connected : connected || repeated(i)) continue;
        // Prefer restoring the committed articulation, then punctuating gesture ends (detach) or
        // connecting gesture interiors (connect).
        double priority = rng.unit();
        if (detach) priority += 2. * (counterpart[i] > int(Articulation::Legato)) + ending(i);
        else priority += 2. * (counterpart[i] == int(Articulation::Legato)) + !ending(i);
        order[candidates++] = std::make_pair(-priority, i);
    }
    std::sort(order.begin(), order.begin() + candidates);
    const int changes = std::min(candidates, std::abs(legato - goal));
    const double separated[] = {0., double(histogram[1]), double(histogram[2]), double(histogram[3])};
    const bool anySeparated = histogram[1] + histogram[2] + histogram[3] > 0;
    for (int k = 0; k < changes; ++k) {
        const int i = order[k].second;
        if (!detach) {
            setArticulation(p.events[i], Articulation::Legato, rng);
            continue;
        }
        Articulation manner = Articulation::Rearticulated;
        if (counterpart[i] > int(Articulation::Legato)) manner = Articulation(counterpart[i]);
        else if (anySeparated) manner = Articulation(pickWeighted(rng, separated, 4));
        setArticulation(p.events[i], manner, rng);
    }
}

VariationStrategy realizedStrategy(const Score& base, const Score& varied, const VariationCorrespondence& c) {
    if (c.aligned) return VariationStrategy::Independent;
    bool pitch = false, rhythm = false, counts = base.count != varied.count;
    bool restChange = false, articulation = false;
    if (!counts) {
        for (int i = 0; i < base.count; ++i) {
            pitch |= base.events[i].degree != varied.events[i].degree;
            rhythm |= base.events[i].onset != varied.events[i].onset;
        }
    }
    if (!(base.written == varied.written)) {
        restChange = writtenSilence(base) != writtenSilence(varied);
        int baseRests = 0, variedRests = 0;
        for (int i = 0; i < base.written.count; ++i) baseRests += base.written.events[i].kind == WrittenEventKind::Rest;
        for (int i = 0; i < varied.written.count; ++i) variedRests += varied.written.events[i].kind == WrittenEventKind::Rest;
        restChange |= baseRests != variedRests;
        if (!counts && !restChange) {
            // A displaced rest follows a different attack; rhythmic operations keep each rest
            // after the same attack.
            int attackB = -1, attackV = -1;
            for (int i = 0, j = 0; i < base.written.count && j < varied.written.count && !restChange;) {
                const auto& eb = base.written.events[i];
                const auto& ev = varied.written.events[j];
                if (eb.kind == WrittenEventKind::Note) { attackB = eb.attack; ++i; continue; }
                if (ev.kind == WrittenEventKind::Note) { attackV = ev.attack; ++j; continue; }
                restChange = attackB != attackV;
                ++i;
                ++j;
            }
        }
        if (!counts && !rhythm) restChange = true;
        if (!counts && !restChange) rhythm = true;
    }
    if (counts) {
        int inserted = 0, removed = 0;
        for (int a = 0; a < varied.count; ++a) inserted += c.variedLink[a] != AttackLink::Retained &&
            c.variedLink[a] != AttackLink::Merged;
        for (int b = 0; b < base.count; ++b) removed += c.baseLink[b] == AttackLink::Removed ||
            c.baseLink[b] == AttackLink::Merged;
        if (inserted && removed) return VariationStrategy::Transformational;
        return inserted ? VariationStrategy::Elaborative : VariationStrategy::Reductive;
    }
    if (pitch && (rhythm || restChange)) return VariationStrategy::Transformational;
    if (pitch) return VariationStrategy::Melodic;
    if (restChange) return VariationStrategy::SilenceCentered;
    if (rhythm) return VariationStrategy::Rhythmic;
    if (base.interpretation.count == varied.interpretation.count)
        for (int i = 0; i < base.count; ++i)
            articulation |= base.interpretation.events[i].articulation != varied.interpretation.events[i].articulation;
    if (articulation) return VariationStrategy::Articulative;
    return base == varied ? VariationStrategy::Exact : VariationStrategy::Interpretive;
}

void measureVariationBaseline(const Score& score, VariationBaseline& baseline) {
    const auto m = r5b::measure(score, r5b::MeasureScope::Variation);
    prepare(score, baseline.material);
    baseline.mode = score.mode;
    baseline.quality = compositionQuality(score);
    baseline.complexity = m.overall;
    baseline.mathematical = m.mathematical;
    baseline.alignment = m.alignment;
    baseline.coherence = m.coherence;
    baseline.silence = m.silence;
}

double variationCost(const Score& varied, VariationStrategy strategy, double v,
                     const VariationDistance& d, const VariationBaseline& baseline) {
    // Progressive departure (section 60): every candidate is judged against the same overall
    // target, calibrated to the distances the strategies actually reach, so a strategy that
    // cannot depart far is not preferred merely because its own ceiling is low.
    const double overallTarget = .36 * std::pow(unitValue(v), 1.6);
    // Hierarchical permissions (section 8): gestural and structural change open progressively;
    // only change beyond the permitted level is penalized.
    const double gesturalAllowance = .5 * v * v;
    const double structuralAllowance = .55 * v * v * v;
    // The target dominates near maximum Variation so the approach to independent recomposition
    // at +10 V is continuous rather than a jump at the endpoint.
    const double targetWeight = 1.5 + 1.5 * std::pow(unitValue(v), 4.);
    double cost = targetWeight * std::abs(d.overall - overallTarget) +
                  .8 * std::max(0., d.gestural - gesturalAllowance) +
                  .9 * std::max(0., d.structural - structuralAllowance);
    if (strategy == VariationStrategy::Interpretive || strategy == VariationStrategy::Articulative) {
        if (varied.mode != baseline.mode)
            cost += .25 * std::max(0., baseline.quality - compositionQuality(varied));
        return cost;
    }
    const auto m = r5b::measure(varied, r5b::MeasureScope::Variation);
    const double quality = compositionQuality(varied);
    cost += .25 * std::max(0., baseline.quality - quality);
    cost += .8 * std::abs(m.overall - baseline.complexity);
    // The written-rhythm component is penalised on its own: the label-derived half of `overall`
    // never changes under Variation and would otherwise halve the guard.
    cost += 1.2 * std::abs(m.mathematical - baseline.mathematical);
    cost += .5 * std::abs(m.alignment - baseline.alignment) * unitValue(varied.settings.character.metricAttachment + .3);
    cost += .3 * std::max(0., baseline.coherence - m.coherence);
    const double silenceTolerance = tolerance(v) * std::max(baseline.silence, .125);
    cost += 1.2 * std::max(0., std::abs(m.silence - baseline.silence) - silenceTolerance);
    if (varied.settings.character.space <= 0. && m.silence > baseline.silence + 1e-9) cost += 2.;
    return cost;
}

bool preservesCommittedIdentity(const Score& base, const Score& varied) {
    if (varied.length != base.length || !(varied.written.length == base.written.length) ||
        !(varied.settings == base.settings) || !(varied.metric == base.metric) ||
        varied.plan.rhythm.hierarchy != base.plan.rhythm.hierarchy ||
        varied.plan.rhythm.metricSeed != base.plan.rhythm.metricSeed ||
        varied.budget.minimum != base.budget.minimum || varied.budget.maximum != base.budget.maximum ||
        varied.budget.target != base.budget.target || !validScore(varied) ||
        !varied.written.count || varied.written.events[0].kind != WrittenEventKind::Note ||
        varied.written.events[0].onset != RationalBeat())
        return false;
    if (base.budget.realized && (varied.count < base.budget.minimum || varied.count > base.budget.maximum))
        return false;
    if (base.settings.character.space <= 0. && writtenSilence(varied) > writtenSilence(base) + 1e-12)
        return false;
    return true;
}

}
