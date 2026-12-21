// Motive R6 composer. See docs/Motive/R6-DESIGN.md.
//
// Order of decisions: metre -> form (gestures and their derivations) -> time allocation and
// silence -> rhythmic cells -> structural pitches (contour + harmonic path) -> gesture pitches
// (germ transformations and goal-directed motion) -> descriptive plan and hierarchies.
#include "motive_composer.hpp"
#include "motive_r5b.hpp"

#include <algorithm>
#include <cmath>
#include <new>
#include <stdexcept>

namespace motive {
namespace composer {
namespace {

double unit(double x) { return std::max(0., std::min(1., x)); }

template <typename T>
T clampTo(T value, T low, T high) { return std::max(low, std::min(high, value)); }

int pick(Rng& rng, const double* weights, int count) {
    double total = 0.;
    for (int i = 0; i < count; ++i) total += std::max(0., weights[i]);
    if (total <= 0.) return 0;
    double draw = rng.unit() * total;
    for (int i = 0; i < count; ++i) {
        draw -= std::max(0., weights[i]);
        if (draw < 0.) return i;
    }
    for (int i = count - 1; i >= 0; --i) if (weights[i] > 0.) return i;
    return 0;
}

// ---------------------------------------------------------------------------------------------
// Vocabulary

enum class CellFamily : std::uint8_t {
    Even, LongShort, ShortLong, Dotted, Additive, Accelerating, Decelerating, Palindrome, Irregular,
    Nested, Count
};

struct Vocabulary {
    double c = 0.;
    bool three = false, five = false, seven = false, nested = false, irrational = false;
};

Vocabulary vocabularyFor(double c, const MetricStructure& metric) {
    Vocabulary v;
    v.c = c;
    v.three = c >= kTripletComplexity;
    v.five = c >= kQuintupletComplexity;
    v.seven = c >= kSeptupletComplexity;
    v.nested = c >= kNestedTupletComplexity;
    // Divisions unrelated to their span (for example 10 in the time of 7) only at the extreme.
    v.irrational = c >= .9;
    // Subdivisions that belong to the committed metre are always idiomatic.
    for (int i = 0; i < metric.count; ++i) {
        std::int32_t d = metric.nodes[i].duration.denominator();
        while (d % 2 == 0) d /= 2;
        if (d % 3 == 0) v.three = true;
        if (d % 5 == 0) v.five = true;
    }
    return v;
}

int oddPart(std::int32_t d) {
    while (d > 0 && d % 2 == 0) d /= 2;
    return d;
}

bool unitAllowed(const Vocabulary& v, const RationalBeat& u) {
    if (u < RationalBeat(1, 16) || kRhythmGrid % u.denominator() != 0) return false;
    // A unit is a simple value (2^k) or a dotted one (3 * 2^k) of its subdivision.
    const int numerator = oddPart(u.numerator());
    if (numerator != 1 && numerator != 3 && !v.irrational) return false;
    // Below the triplet threshold the binary grid stops at 1/16 beat (as in Variation).
    if (v.c < kTripletComplexity && 16 % u.denominator() != 0) return false;
    const int odd = oddPart(u.denominator());
    int primes = 0;
    if (odd % 3 == 0) { if (!v.three) return false; ++primes; }
    if (odd % 5 == 0) { if (!v.five) return false; ++primes; }
    if (odd % 7 == 0) { if (!v.seven) return false; ++primes; }
    return primes <= 1 || v.nested;
}

double unitCost(const Vocabulary& v, const RationalBeat& u) {
    const double beats = u.beats();
    double cost = 0.;
    const double fineness = std::log2(1. / beats);
    if (fineness > 2.) cost += (fineness - 2.) * (.55 - .25 * v.c);
    if (beats > 1.) cost += .25 * std::log2(beats);
    if (oddPart(u.denominator()) > 1) cost += .45 - .35 * v.c;
    if (oddPart(u.numerator()) == 3) cost += .3;
    else if (oddPart(u.numerator()) > 3) cost += 2.;
    const double perBeat = 1. / beats;
    if (std::abs(perBeat - std::round(perBeat)) > 1e-9 && std::abs(beats - std::round(beats)) > 1e-9)
        cost += .3 * (1. - v.c);
    return cost;
}

// ---------------------------------------------------------------------------------------------
// Working state for one candidate (fixed capacity, no allocation)

struct Gesture {
    int first = 0, size = 0, source = -1;
    unsigned transforms = 0;
    CellFamily family = CellFamily::Even;
    int units = 0;           // D: the cell divides its sounding span into D equal units
    RationalBeat unit, start, sound, rest;
    double ideal = 0.;       // ideal sounding span before snapping
    double factor = 1.;      // augmentation / diminution of a derived gesture
    int startDegree = 0;
    bool rhythmAltered = false;
    int outer = 0, inner = 0;  // nested cells: outer tuplet of `outer` parts, some divided by `inner`
};

struct Work {
    int count = 0, groups = 0;
    double c = 0., attachment = 0., space = 0.;
    Vocabulary vocabulary;
    Gesture gestures[kMaxEvents];
    int parts[kMaxEvents];       // units per attack (inter-onset interval)
    int restUnits[kMaxEvents];   // units of the interval that are written silence
    double weight[kMaxEvents];   // structural weight: metre + agogic length
    bool fixed[kMaxEvents];
    int degree[kMaxEvents];
    int climax = -1, secondary = -1;
    RationalBeat positions[2 * kMaxMetricNodes + 72];
    bool beatPosition[2 * kMaxMetricNodes + 72];
    int positionCount = 0;
    RationalBeat restQuantum;
    int germ[8];
    int germCount = 0;
    int characteristic = 0;
};

// ---------------------------------------------------------------------------------------------
// Metre

MetricHierarchy chooseHierarchy(Rng& rng, double c) {
    // Compound (ternary) metre brings triplet subdivision, so it enters with Complexity.
    const double ternary = unit((c - kTripletComplexity) / .15);
    const double weights[] = {3.2 - 1.6 * c, 1.1 * ternary, (.25 + .8 * c) * ternary, .12 + .3 * c,
                              .12 + .3 * c, .12 + .3 * c, .1 + .25 * c, .1 + .25 * c};
    return MetricHierarchy(pick(rng, weights, 8));
}

bool additiveMeter(MetricHierarchy h) {
    return h == MetricHierarchy::Additive223 || h == MetricHierarchy::Additive232 ||
           h == MetricHierarchy::Additive322 || h == MetricHierarchy::Additive34 ||
           h == MetricHierarchy::Additive43;
}

void insertPosition(Work& w, const RationalBeat& p, bool beat, const RationalBeat& length) {
    if (p <= RationalBeat() || p >= length) return;
    for (int i = 0; i < w.positionCount; ++i)
        if (w.positions[i] == p) { w.beatPosition[i] = w.beatPosition[i] || beat; return; }
    if (w.positionCount >= int(sizeof(w.positions) / sizeof(w.positions[0]))) return;
    int i = w.positionCount++;
    while (i > 0 && w.positions[i - 1] > p) {
        w.positions[i] = w.positions[i - 1];
        w.beatPosition[i] = w.beatPosition[i - 1];
        --i;
    }
    w.positions[i] = p;
    w.beatPosition[i] = beat;
}

void collectPositions(Work& w, const Score& s) {
    w.positionCount = 0;
    const RationalBeat length = s.written.length;
    for (int i = 0; i < s.metric.count; ++i)
        insertPosition(w, s.metric.nodes[i].onset, s.metric.nodes[i].depth <= 2, length);
    const RationalBeat quarter(1, 4);
    for (RationalBeat p = quarter; p < length; p = p + quarter)
        insertPosition(w, p, false, length);
}

// ---------------------------------------------------------------------------------------------
// Form: gesture count, derivations and sizes

void chooseForm(Work& w, Rng& rng, Closure closure) {
    const int n = w.count;
    if (n <= 3) {
        w.groups = 1;
    }
    else {
        const double size = 3.3 + 2.2 * rng.unit();
        w.groups = clampTo(int(std::lround(n / size)), 2, std::max(2, n / 2));
    }
    const double c = w.c;
    int originals = 1;
    // Classical archetypes (literal AA, ABA, ABA'B') are most likely at lower Complexity.
    int archetype = -1;
    if (w.groups >= 2 && w.groups <= 4 && rng.unit() < .3 * (1. - c)) archetype = w.groups;
    for (int k = 0; k < w.groups; ++k) {
        Gesture& g = w.gestures[k];
        g = Gesture();
        if (!k) continue;
        const double contrast = originals * 2 > k + 1 ? .08 : .22 + .14 * c;
        const double weights[] = {.48, .22, contrast, k >= 2 ? .1 : 0.};
        int choice = pick(rng, weights, 4);
        if (k == w.groups - 1 && closure == Closure::Motivic) choice = 0;
        if (archetype == 2 || (archetype == 3 && k == 2) || (archetype == 4 && k == 2)) choice = 0;
        if ((archetype == 3 || archetype == 4) && k == 1) choice = 2;
        if (archetype == 4 && k == 3) choice = 3;
        if (k == 1 && w.groups == 2 && choice == 2 && rng.unit() < .55) choice = 0;
        switch (choice) {
        case 0: g.source = 0; break;
        case 1: g.source = k - 1; break;
        case 2: g.source = -1; ++originals; break;
        default: {
            if (archetype == 4 && k == 3) { g.source = 1; break; }
            int candidates[kMaxEvents], count = 0;
            for (int j = 0; j < k; ++j) if (w.gestures[j].source < 0) candidates[count++] = j;
            g.source = candidates[rng.bounded(count)];
            break;
        }
        }
        if (g.source < 0) continue;
        // One principal transformation, sometimes two; sophistication follows Complexity.
        const double tw[] = {
            .55 * (1. - c) + .05,           // literal repetition
            .95,                            // sequence
            .18 + .6 * c,                   // inversion
            .5 * c,                         // retrograde
            .12 + .3 * c,                   // interval expansion / contraction
            .12 + .35 * c,                  // augmentation / diminution
            .08 + .4 * c                    // rhythmic rotation
        };
        const int passes = archetype > 0 && archetype != 4 ? 0 : rng.unit() < .12 + .5 * c ? 2 : 1;
        for (int pass = 0; pass < passes; ++pass) {
            switch (pick(rng, tw, 7)) {
            case 0: break;
            case 1: g.transforms |= Transpose; break;
            case 2: g.transforms |= Invert; break;
            case 3: g.transforms |= Reverse; break;
            case 4: g.transforms |= rng.bounded(2) ? Widen : Narrow; break;
            case 5: {
                // 3:2 and 2:3 proportions only where triplet relationships are in the vocabulary.
                const bool ternary = w.vocabulary.three && rng.bounded(2);
                if (rng.bounded(2)) { g.transforms |= Augment; g.factor = ternary ? 1.5 : 2.; }
                else { g.transforms |= Diminish; g.factor = ternary ? 2. / 3. : .5; }
                break;
            }
            default: g.transforms |= Redistribute; break;
            }
        }
        if ((g.transforms & (Widen | Narrow)) == (Widen | Narrow)) g.transforms &= ~unsigned(Narrow);
        if ((g.transforms & (Augment | Diminish)) == (Augment | Diminish)) {
            g.transforms &= ~unsigned(Diminish);
            g.factor = 2.;
        }
        // A literal restatement is not immediately restated literally again.
        if (!g.transforms && k >= 2 && !w.gestures[k - 1].transforms && w.gestures[k - 1].source >= 0)
            g.transforms |= Transpose;
    }
    // Sizes: originals near the mean, derived gestures inherit their source's size.
    const double mean = double(n) / w.groups;
    int total = 0;
    for (int k = 0; k < w.groups; ++k) {
        Gesture& g = w.gestures[k];
        if (g.source >= 0) {
            g.size = w.gestures[g.source].size;
            const double r = rng.unit();
            if (r < .1 + .15 * c && g.size > 2) g.size -= 1 + int(rng.bounded(std::max(1, g.size / 3)));
            else if (r > .88 - .1 * c) g.size += 1 + int(rng.bounded(2));
        }
        else
            g.size = std::max(1, int(std::lround(mean + (rng.unit() - .5) * (.5 + c))));
        g.size = std::max(1, g.size);
        total += g.size;
    }
    // Reconcile with the attack count, preferring to adjust the last and original gestures.
    for (int guard = 0; total != n && guard < 4 * kMaxEvents; ++guard) {
        int k = w.groups - 1 - (guard % w.groups);
        Gesture& g = w.gestures[k];
        if (total > n && g.size > (g.source < 0 && guard < w.groups ? 2 : 1)) { --g.size; --total; }
        else if (total < n) { ++g.size; ++total; }
    }
    int first = 0;
    for (int k = 0; k < w.groups; ++k) {
        Gesture& g = w.gestures[k];
        g.first = first;
        first += g.size;
        if (g.source >= 0) {
            const int sourceSize = w.gestures[g.source].size;
            if (g.size < sourceSize) g.transforms |= Fragment;
            if (g.size > sourceSize) g.transforms |= Extend;
        }
    }
}

// ---------------------------------------------------------------------------------------------
// Time allocation: sounding spans and boundary silence

RationalBeat snapQuantum(const RationalBeat& value, const RationalBeat& quantum, bool down) {
    const double units = value.beats() / quantum.beats();
    const std::int64_t k = down ? std::int64_t(std::floor(units + 1e-9)) : std::llround(units);
    return quantum * RationalBeat(std::max<std::int64_t>(0, k));
}

RationalBeat minimumSpan(int notes) { return RationalBeat(notes, 8); }

// Boundaries are snapped to metric positions. Metric Attachment decides how strongly beats
// are preferred; spans shorter than the preferred unit per note are discouraged.
// `load` is the total proportion of this gesture's sounding span that later exact restatements
// will need; `reserve` is the minimum time for the other later gestures.
RationalBeat snapBoundary(const Work& w, double ideal, const RationalBeat& low,
                          const RationalBeat& high, bool beats, double softLow, double softHigh,
                          double start, double rest, double load, double reserve, double length) {
    RationalBeat best = high < low ? low : high;
    double bestCost = 1e9;
    for (int pass = 0; pass < 2 && bestCost >= 1e8; ++pass)
    for (int i = 0; i < w.positionCount; ++i) {
        const RationalBeat& p = w.positions[i];
        if (p < low || p > high) continue;
        const double x = p.beats();
        if (pass == 0 && x + load * (x - start - rest) + reserve > length + 1e-9) continue;
        double cost = std::abs(x - ideal) + 4. * std::max(0., softLow - x) + 4. * std::max(0., x - softHigh);
        if (beats && !w.beatPosition[i]) cost += .35 + 1.5 * w.attachment;
        if (w.beatPosition[i]) cost += 1.2 * std::max(0., .35 - w.attachment);
        if (cost < bestCost) { bestCost = cost; best = p; }
    }
    return best;
}

void allocateTime(Work& w, const Score& s, Rng& rng, double silenceFraction) {
    const RationalBeat length = s.written.length;
    const double L = length.beats();
    double silence = w.count > 1 && w.space > 0. ? silenceFraction * L : 0.;
    // Phrase tempo: how local density develops from gesture to gesture.
    const int development = w.groups >= 3 && rng.unit() < .25 + .4 * w.c ? 1 + int(rng.bounded(3)) : 0;
    double soundIdeal[kMaxEvents] = {};
    double total = 0.;
    for (int k = 0; k < w.groups; ++k) {
        Gesture& g = w.gestures[k];
        const double t = w.groups > 1 ? double(k) / (w.groups - 1) : 0.;
        double tempo = 1.;
        if (development == 1) tempo = 1.25 - .5 * t;
        else if (development == 2) tempo = .75 + .5 * t;
        else if (development == 3) tempo = k % 2 ? .8 : 1.2;
        if (g.source >= 0) {
            const Gesture& a = w.gestures[g.source];
            soundIdeal[k] = soundIdeal[g.source] * g.factor * double(g.size) / a.size;
        }
        else
            soundIdeal[k] = g.size * tempo;
        total += soundIdeal[k];
    }
    const double sound = L - silence;
    for (int k = 0; k < w.groups; ++k) w.gestures[k].ideal = soundIdeal[k] * sound / total;
    // Boundary silence: mostly between gestures, less after the last.
    double restIdeal[kMaxEvents], restWeights = 0.;
    for (int k = 0; k < w.groups; ++k) restWeights += w.gestures[k].ideal * (k + 1 == w.groups ? .3 : 1.);
    for (int k = 0; k < w.groups; ++k)
        restIdeal[k] = restWeights > 0. ? silence * w.gestures[k].ideal * (k + 1 == w.groups ? .3 : 1.) / restWeights : 0.;
    if (w.groups == 1) restIdeal[0] = .35 * silence;
    // Sixteenths are the preferred shortest value whenever the sounding time allows them.
    const double preferred = (L - silence) >= w.count * .25 ? .25 : .125;

    RationalBeat start;
    for (int k = 0; k < w.groups; ++k) {
        Gesture& g = w.gestures[k];
        g.start = start;
        RationalBeat reserve;
        for (int j = k + 1; j < w.groups; ++j) reserve = reserve + minimumSpan(w.gestures[j].size);
        const RationalBeat latest = length - reserve;
        RationalBeat rest = snapQuantum(RationalBeat(std::llround(restIdeal[k] * 6720.), 6720), w.restQuantum, false);
        if (w.space <= 0. || w.count == 1) rest = RationalBeat();
        bool exact = false;
        RationalBeat exactSound;
        if (g.source >= 0 && !(g.transforms & (Fragment | Extend))) {
            // Derived gestures keep their source's exact proportions where the time allows.
            const Gesture& a = w.gestures[g.source];
            exactSound = a.sound * RationalBeat(std::llround(g.factor * 6.), 6);
            double laterNotes = 0.;
            for (int j = k + 1; j < w.groups; ++j) laterNotes += w.gestures[j].size;
            exact = start + exactSound + rest <= latest && exactSound >= minimumSpan(g.size) &&
                    std::abs(exactSound.beats() - g.ideal) <= .6 * g.ideal + .25 &&
                    (start + exactSound).beats() <= L - laterNotes * preferred + 1e-9;
            // A final repetition must not leave a long unplanned terminal silence.
            if (k + 1 == w.groups)
                exact = exact && length - start >= exactSound &&
                        (length - start - exactSound) <= rest + rest + w.restQuantum &&
                        (w.space > 0. || length - start == exactSound);
        }
        RationalBeat end;
        if (k + 1 == w.groups) end = length;
        else if (exact && w.space <= 0.) end = start + exactSound;
        else {
            const double ideal = start.beats() + (exact ? exactSound.beats() : g.ideal) + rest.beats();
            const RationalBeat low = start + (exact ? exactSound : minimumSpan(g.size));
            const bool beats = rng.unit() < .15 + .85 * w.attachment;
            const double softLow = start.beats() + g.size * preferred + rest.beats();
            double laterNotes = 0.;
            for (int j = k + 1; j < w.groups; ++j) laterNotes += w.gestures[j].size;
            const double softHigh = L - laterNotes * preferred;
            double load = 0., reserveOther = 0.;
            for (int j = k + 1; j < w.groups; ++j) {
                const Gesture& later = w.gestures[j];
                if (later.source == k && !(later.transforms & (Fragment | Extend))) load += later.factor;
                else reserveOther += later.size * .125;
            }
            end = snapBoundary(w, ideal, low, latest, beats, softLow, softHigh,
                               start.beats(), rest.beats(), load, reserveOther, L);
        }
        // A restatement never leaves a sliver of silence: the next gesture follows directly.
        if (exact && k + 1 < w.groups && end > start + exactSound &&
            end - start - exactSound < RationalBeat(1, 8))
            end = start + exactSound;
        if (exact && k + 1 == w.groups && end - start > exactSound &&
            end - start - exactSound < RationalBeat(1, 8))
            exact = false;
        RationalBeat slot = end - start;
        if (exact && slot >= exactSound && (w.space > 0. || slot == exactSound)) {
            g.sound = exactSound;
            g.rest = slot - exactSound;
        }
        else {
            if (rest > slot - minimumSpan(g.size)) rest = snapQuantum(slot - minimumSpan(g.size), w.restQuantum, true);
            if (rest < RationalBeat()) rest = RationalBeat();
            g.rest = rest;
            g.sound = slot - rest;
        }
        start = end;
    }
}

// ---------------------------------------------------------------------------------------------
// Rhythmic cells

// A nested cell divides its span into `outer` parts and `divided` of them again into `inner`
// parts (for example 3 containing one 5): n = outer + divided * (inner - 1), D = outer * inner.
// Binary levels (2, 4) may combine with one odd level; two odd levels need the nested threshold.
bool nestedShape(const Vocabulary& v, int n, int D, int& outer, int& inner, int& divided) {
    const int divisions[] = {3, 5, 2, 7, 4};
    const bool allowed[] = {v.three, v.five, true, v.seven, true};
    for (int x = 0; x < 5; ++x)
        for (int y = 0; y < 5; ++y) {
            if (x == y || !allowed[x] || !allowed[y]) continue;
            const int a = divisions[x], b = divisions[y];
            const bool oddA = a % 2 == 1, oddB = b % 2 == 1;
            if (!oddA && !oddB) continue;
            if (oddA && oddB && !v.nested) continue;
            if (D && a * b != D) continue;
            if ((n - a) % (b - 1)) continue;
            const int k = (n - a) / (b - 1);
            if (k < 1 || k > a) continue;
            outer = a; inner = b; divided = k;
            return true;
        }
    return false;
}

void scaleParts(const double* weights, int n, int D, int* parts) {
    double total = 0.;
    for (int j = 0; j < n; ++j) total += weights[j];
    int assigned = 0;
    double remainders[kMaxEvents];
    for (int j = 0; j < n; ++j) {
        const double exact = 1. + (D - n) * weights[j] / total;
        parts[j] = int(std::floor(exact));
        remainders[j] = exact - parts[j];
        assigned += parts[j];
    }
    while (assigned < D) {
        int best = 0;
        for (int j = 1; j < n; ++j) if (remainders[j] > remainders[best]) best = j;
        ++parts[best];
        remainders[best] = -1.;
        ++assigned;
    }
}

void makeParts(CellFamily f, int n, int D, Rng& rng, int* parts, const Vocabulary& v, Gesture* g) {
    double weights[kMaxEvents];
    switch (f) {
    case CellFamily::Nested: {
        int a = 0, b = 0, k = 0;
        if (!nestedShape(v, n, D, a, b, k)) break;
        bool divided[8] = {};
        for (int chosen = 0; chosen < k;) {
            const int part = int(rng.bounded(a));
            if (!divided[part]) { divided[part] = true; ++chosen; }
        }
        int j = 0;
        for (int part = 0; part < a; ++part) {
            if (divided[part]) for (int x = 0; x < b; ++x) parts[j++] = 1;
            else parts[j++] = b;
        }
        if (g) { g->outer = a; g->inner = b; }
        return;
    }
    case CellFamily::LongShort:
    case CellFamily::ShortLong: {
        const int shortUnits = std::max(1, D / (n + 1));
        const int longUnits = D - (n - 1) * shortUnits;
        for (int j = 0; j < n; ++j) parts[j] = shortUnits;
        parts[f == CellFamily::LongShort ? 0 : n - 1] = longUnits;
        return;
    }
    case CellFamily::Dotted:
        if (D == 2 * n) {
            for (int j = 0; j < n; ++j) parts[j] = j % 2 ? 1 : 3;
            if (n % 2) parts[n - 1] = 2;
            return;
        }
        break;
    case CellFamily::Additive:
        if (D > 2 * n && D < 3 * n) {
            const int threes = D - 2 * n;
            for (int j = 0; j < n; ++j)
                parts[j] = 2 + ((j + 1) * threes / n - j * threes / n);
            return;
        }
        break;
    case CellFamily::Accelerating:
    case CellFamily::Decelerating:
        for (int j = 0; j < n; ++j)
            weights[j] = f == CellFamily::Accelerating ? n - j : j + 1;
        scaleParts(weights, n, D, parts);
        return;
    case CellFamily::Palindrome:
        for (int j = 0; j < (n + 1) / 2; ++j)
            weights[j] = weights[n - 1 - j] = 1. + rng.bounded(3);
        scaleParts(weights, n, D, parts);
        return;
    case CellFamily::Irregular:
        for (int j = 0; j < n; ++j) weights[j] = 1. + rng.bounded(4);
        scaleParts(weights, n, D, parts);
        return;
    default: break;
    }
    for (int j = 0; j < n; ++j) parts[j] = (j + 1) * D / n - j * D / n;
}

double familyFit(CellFamily f, int n, int D, double c, const Vocabulary& v) {
    int a = 0, b = 0, k = 0;
    switch (f) {
    case CellFamily::Nested: return nestedShape(v, n, D, a, b, k) ? 0. : 9.;
    case CellFamily::Even: return D == n ? 0. : D % n == 0 ? .35 : .8 * (1. - c) + .2;
    case CellFamily::LongShort: case CellFamily::ShortLong:
        return D > n && D <= 2 * n ? 0. : 1.5;
    case CellFamily::Dotted: return D == 2 * n ? 0. : 9.;
    case CellFamily::Additive: return D > 2 * n && D < 3 * n ? 0. : 9.;
    case CellFamily::Accelerating: case CellFamily::Decelerating:
        return .25 * std::abs(D - n * (n + 1) / 2.) / n + (D < n + 2 ? 2. : 0.);
    case CellFamily::Palindrome: return D > n && D <= 3 * n ? 0. : 1.;
    default: return D >= n + n / 2 && D <= 3 * n ? 0. : 1.;
    }
}

CellFamily chooseFamily(Rng& rng, double c, int n, const Vocabulary& v) {
    if (n == 1) return CellFamily::Even;
    int a = 0, b = 0, k = 0;
    const bool nested = nestedShape(v, n, 0, a, b, k);
    // Each family enters gradually so the response to Complexity is continuous.
    const double weights[] = {
        1.6 * (1. - c) + .25,
        .5 * unit(c / .12), .4 * unit(c / .12),
        n % 2 == 0 ? .5 * unit((c - .03) / .15) : 0.,
        n >= 3 ? (.45 + .3 * c) * unit((c - .1) / .2) : 0.,
        n >= 3 ? .35 * unit((c - .25) / .2) : 0., n >= 3 ? .35 * unit((c - .25) / .2) : 0.,
        n >= 4 ? .35 * unit((c - .35) / .2) : 0.,
        n >= 3 ? .45 * unit((c - .55) / .2) : 0.,
        nested ? .45 * unit((c - .45) / .2) : 0.
    };
    return CellFamily(pick(rng, weights, 10));
}

bool chooseUnits(const Work& w, Gesture& g, Rng& rng) {
    const int n = g.size;
    int bestD = 0;
    double bestCost = 1e9;
    const int maxD = std::max(n, std::min(64, int(std::floor(g.sound.beats() * 16. + 1e-9))));
    for (int D = n; D <= maxD; ++D) {
        const RationalBeat u = g.sound / RationalBeat(D);
        if (!unitAllowed(w.vocabulary, u)) continue;
        const double perBeat = 1. / u.beats();
        const bool tiles = std::abs(perBeat - std::round(perBeat)) < 1e-9 || std::abs(u.beats() - std::round(u.beats())) < 1e-9;
        const double cost = familyFit(g.family, n, D, w.c, w.vocabulary) + unitCost(w.vocabulary, u) + (tiles ? 0. : .6 * w.attachment) +
                            .4 * std::abs(double(D) / n - (1. + 1.6 * w.c)) + .3 * rng.unit();
        if (cost < bestCost) { bestCost = cost; bestD = D; }
    }
    if (!bestD) return false;
    if (familyFit(g.family, n, bestD, w.c, w.vocabulary) >= 9.) g.family = CellFamily::Even;
    g.units = bestD;
    g.unit = g.sound / RationalBeat(bestD);
    return true;
}

bool rotatable(CellFamily f) {
    return f == CellFamily::Even || f == CellFamily::Additive || f == CellFamily::Dotted ||
           f == CellFamily::Irregular || f == CellFamily::Palindrome;
}

// Rotations of a cell are weighed by how strongly their onsets coincide with the metre.
void alignToMetre(Work& w, const Score& s, Gesture& g, Rng& rng) {
    if (!rotatable(g.family) || g.size < 2) return;
    int* parts = w.parts + g.first;
    double score[kMaxEvents], best = -1e9;
    const int n = g.size;
    for (int r = 0; r < n; ++r) {
        double sum = 0.;
        int units = 0;
        for (int j = 0; j < n; ++j) {
            sum += metricImportanceAt(s, g.start + g.unit * RationalBeat(units));
            units += parts[(j + r) % n];
        }
        score[r] = sum / n;
        best = std::max(best, score[r]);
    }
    // Attached cells fit the metre; detached ones lean against it (syncopation, displacement).
    const double sharpness = 16. * w.attachment - 6.;
    // Retrograde rotations are also candidates when the family has no direction.
    double reversed[kMaxEvents];
    const bool symmetric = g.family != CellFamily::LongShort && g.family != CellFamily::ShortLong;
    for (int r = 0; r < n && symmetric; ++r) {
        double sum = 0.;
        int units = 0;
        for (int j = 0; j < n; ++j) {
            sum += metricImportanceAt(s, g.start + g.unit * RationalBeat(units));
            units += parts[(n - 1 - j + n - r) % n];
        }
        reversed[r] = sum / n;
        best = std::max(best, reversed[r]);
    }
    double weights[2 * kMaxEvents];
    for (int r = 0; r < n; ++r) weights[r] = std::exp(sharpness * (score[r] - best));
    for (int r = 0; r < n; ++r) weights[n + r] = symmetric ? std::exp(sharpness * (reversed[r] - best)) : 0.;
    const int choice = pick(rng, weights, 2 * n);
    if (!choice) return;
    int copy[kMaxEvents];
    for (int j = 0; j < n; ++j)
        copy[j] = choice < n ? parts[(j + choice) % n] : parts[(n - 1 - j + n - (choice - n)) % n];
    for (int j = 0; j < n; ++j) parts[j] = copy[j];
}

void composeCells(Work& w, const Score& s, Rng& rng) {
    for (int k = 0; k < w.groups; ++k) {
        Gesture& g = w.gestures[k];
        int* parts = w.parts + g.first;
        bool done = false;
        if (g.source >= 0) {
            const Gesture& a = w.gestures[g.source];
            const int* source = w.parts + a.first;
            for (int j = 0; j < g.size; ++j) parts[j] = source[j % a.size];
            if (g.transforms & Reverse) std::reverse(parts, parts + g.size);
            if ((g.transforms & Redistribute) && g.size > 1) std::rotate(parts, parts + 1, parts + g.size);
            // Rhythmic transformations that leave the cell unchanged are not reported.
            bool same = g.size == a.size;
            for (int j = 0; same && j < g.size; ++j) same = parts[j] == source[j];
            if (same) g.transforms &= ~unsigned(Reverse | Redistribute);
            int D = 0;
            for (int j = 0; j < g.size; ++j) D += parts[j];
            const RationalBeat u = g.sound / RationalBeat(D);
            if (unitAllowed(w.vocabulary, u)) {
                g.family = a.family;
                g.outer = a.outer;
                g.inner = a.inner;
                g.units = D;
                g.unit = u;
                done = true;
            }
            else {
                g.family = a.family;
                g.rhythmAltered = true;
            }
        }
        if (!done) {
            if (g.source < 0) g.family = chooseFamily(rng, w.c, g.size, w.vocabulary);
            if (!chooseUnits(w, g, rng)) {
                g.family = CellFamily::Even;
                if (!chooseUnits(w, g, rng))
                    throw std::logic_error("R6 composer found no representable cell");
            }
            makeParts(g.family, g.size, g.units, rng, parts, w.vocabulary, &g);
            alignToMetre(w, s, g, rng);
        }
        for (int j = 0; j < g.size; ++j) w.restUnits[g.first + j] = 0;
    }
}

// Minimum Complexity: attacks distributed as evenly as possible (Euclidean) on the coarsest
// straight grid that holds them; gestures group these attacks without changing their spacing.
void evenRhythm(Work& w, const Score& s) {
    const int total = int(std::llround(s.length * 16.));
    int grid = 64;
    while (grid > 1 && (total % grid || total / grid < w.count)) grid /= 2;
    const int slots = total / grid;
    const RationalBeat unit(grid, 16);
    int parts[kMaxEvents];
    for (int i = 0; i < w.count; ++i)
        parts[i] = int((std::int64_t(i + 1) * slots) / w.count - (std::int64_t(i) * slots) / w.count);
    // Onset slots blend evenness (Euclidean membership) with metric importance in proportion
    // to Metric Attachment: exactly Euclidean at 0, the most metrical placement at 1.
    if (w.attachment > 0. && w.count > 1 && w.count < slots) {
        bool euclidean[4 * kMaxEvents + 1] = {}, chosen[4 * kMaxEvents + 1] = {};
        for (int i = 0; i < w.count; ++i) euclidean[(std::int64_t(i) * slots) / w.count] = true;
        double score[4 * kMaxEvents + 1];
        for (int j = 0; j < slots; ++j)
            score[j] = w.attachment * metricImportanceAt(s, unit * RationalBeat(j)) +
                       (1. - w.attachment) * euclidean[j] - 1e-6 * j;
        chosen[0] = true;
        for (int picked = 1; picked < w.count; ++picked) {
            int best = -1;
            for (int j = 1; j < slots; ++j)
                if (!chosen[j] && (best < 0 || score[j] > score[best])) best = j;
            chosen[best] = true;
        }
        int previous = 0, index = 0;
        for (int j = 1; j <= slots; ++j)
            if (j == slots || chosen[j]) {
                parts[index++] = j - previous;
                previous = j;
            }
    }
    int onset = 0;
    for (int k = 0; k < w.groups; ++k) {
        Gesture& g = w.gestures[k];
        const int first = onset;
        for (int j = 0; j < g.size; ++j) onset += parts[g.first + j];
        const int end = onset;
        g.start = unit * RationalBeat(first);
        g.sound = unit * RationalBeat(end - first);
        g.rest = RationalBeat();
        g.unit = unit;
        g.units = end - first;
        g.family = CellFamily::Even;
        for (int j = 0; j < g.size; ++j) {
            const int i = g.first + j;
            w.parts[i] = parts[i];
            w.restUnits[i] = 0;
        }
    }
}

// Silence left after boundary rests is placed inside gestures (hesitations, interruptions).
void internalSilence(Work& w, double target) {
    double placed = 0.;
    for (int k = 0; k < w.groups; ++k) placed += w.gestures[k].rest.beats();
    double remaining = target - placed;
    for (int pass = 0; pass < 2 && remaining > 1e-9; ++pass) {
        for (int k = 0; k < w.groups && remaining > 1e-9; ++k) {
            Gesture& g = w.gestures[k];
            for (int j = 0; j < g.size && remaining > 1e-9; ++j) {
                const int i = g.first + j;
                const bool last = j + 1 == g.size;
                if (w.restUnits[i] || w.parts[i] < 2 || (last && g.rest > RationalBeat())) continue;
                if (!last && pass == 0 && w.c < .2 && w.groups > 1) continue;
                const double unitBeats = g.unit.beats();
                int units = std::min(w.parts[i] - 1, std::max(1, int(remaining / unitBeats + .5)));
                units = std::min(units, std::max(1, w.parts[i] / 2 + (w.c > .5)));
                if (units * unitBeats > remaining + .5 * unitBeats) continue;
                w.restUnits[i] = units;
                remaining -= units * unitBeats;
            }
        }
    }
}

void writeTimeline(Work& w, Score& s) {
    auto& t = s.written;
    t.count = 0;
    for (int k = 0; k < w.groups; ++k) {
        const Gesture& g = w.gestures[k];
        RationalBeat cursor = g.start;
        for (int j = 0; j < g.size; ++j) {
            const int i = g.first + j;
            const RationalBeat span = g.unit * RationalBeat(w.parts[i]);
            const RationalBeat silence = g.unit * RationalBeat(w.restUnits[i]);
            auto& note = t.events[t.count++];
            note = WrittenEvent();
            note.onset = cursor;
            note.duration = span - silence;
            note.kind = WrittenEventKind::Note;
            note.attack = std::int16_t(i);
            note.gesture = std::int16_t(k);
            RationalBeat restDuration = silence;
            if (j + 1 == g.size) restDuration = restDuration + g.rest;
            if (restDuration > RationalBeat()) {
                auto& rest = t.events[t.count++];
                rest = WrittenEvent();
                rest.onset = cursor + note.duration;
                rest.duration = restDuration;
                rest.kind = WrittenEventKind::Rest;
                rest.gesture = std::int16_t(k);
            }
            cursor = cursor + span;
            s.events[i] = Event();
            s.events[i].group = k;
        }
    }
    if (!compileWrittenTimeline(s))
        throw std::logic_error("R6 composer produced an invalid written timeline");
}

// ---------------------------------------------------------------------------------------------
// Pitch

double tension(const Score& s, int degree) {
    return tenneyHeight(s.mode, 0, degree) / 12.;
}

Curve makeCurve(Rng& rng, Trajectory family, double peak, double secondary, Climax climax) {
    Curve c;
    c.family = family;
    c.curvature = 1.2 * rng.unit() - .6;
    c.count = 0;
    auto point = [&](double t, double value) {
        if (c.count && t <= c.times[c.count - 1]) t = c.times[c.count - 1] + 1e-3;
        c.times[c.count] = std::min(1., t);
        c.values[c.count++] = unit(value);
    };
    const double a = .05 + .25 * rng.unit(), b = .05 + .25 * rng.unit();
    switch (family) {
    case Trajectory::Arch:
        point(0., a); point(peak, 1.); point(1., b); break;
    case Trajectory::Ascending: case Trajectory::Fragmenting:
        point(0., a); point(.5, .4 + .2 * rng.unit()); point(1., 1.); break;
    case Trajectory::Descending: case Trajectory::Converging:
        point(0., 1.); point(.5, .4 + .2 * rng.unit()); point(1., b); break;
    case Trajectory::Inverted:
        point(0., .75 + .25 * rng.unit()); point(peak, 0.); point(1., .7 + .3 * rng.unit()); break;
    case Trajectory::Double: case Trajectory::Interrupted:
        point(0., a);
        point(secondary, climax == Climax::Multiple ? 1. : .62 + .2 * rng.unit());
        point(.5 * (secondary + peak), .15 + .25 * rng.unit());
        point(peak, 1.);
        point(1., family == Trajectory::Interrupted ? .65 + .3 * rng.unit() : b);
        break;
    case Trajectory::Oscillating:
        point(0., a);
        for (int i = 1; i <= 5; ++i) point(i / 6., i % 2 ? .8 + .2 * rng.unit() : .1 + .25 * rng.unit());
        point(1., b);
        break;
    default:
        point(0., .5); point(.5, .45 + .1 * rng.unit()); point(1., .45 + .1 * rng.unit()); break;
    }
    if (c.times[c.count - 1] != 1.) c.times[c.count - 1] = 1.;
    return c;
}

Trajectory chooseTrajectory(Rng& rng, int n, double c) {
    if (n == 1) return Trajectory::Plateau;
    if (n == 2) return rng.bounded(2) ? Trajectory::Ascending : Trajectory::Descending;
    const double weights[] = {
        3.,                               // Arch
        1.2, 1.2,                         // Ascending, Descending
        .7,                               // Inverted
        n >= 6 ? .5 + .8 * c : 0.,        // Double
        n >= 6 ? .25 * c : 0.,            // Interrupted
        .25 + .3 * (1. - c),              // Plateau
        n >= 7 ? .1 + .5 * c : 0.,        // Oscillating
        n >= 5 ? .2 * c : 0.,             // Fragmenting
        n >= 5 ? .2 * c : 0.              // Converging
    };
    const Trajectory order[] = {Trajectory::Arch, Trajectory::Ascending, Trajectory::Descending,
        Trajectory::Inverted, Trajectory::Double, Trajectory::Interrupted, Trajectory::Plateau,
        Trajectory::Oscillating, Trajectory::Fragmenting, Trajectory::Converging};
    return order[pick(rng, weights, 10)];
}

Closure chooseClosure(Rng& rng, int n, double c, Trajectory family) {
    if (n == 1) return Closure::Open;
    if (n <= 3) return rng.unit() < .6 - .3 * c ? Closure::Complete : Closure::Open;
    double weights[] = {2.2 - 1.4 * c, 1.2, .7, .4 + .8 * c, .6 + .8 * c, .2 + .6 * c, n >= 6 ? .2 + .4 * c : 0.};
    if (family == Trajectory::Ascending) weights[0] *= .5;
    if (family == Trajectory::Descending || family == Trajectory::Converging) weights[0] *= 1.6;
    if (family == Trajectory::Fragmenting) weights[6] += 1.;
    return Closure(pick(rng, weights, 7));
}

// Desired harmonic distance (Tenney height / 12) of structural pitches over the motive.
double desiredTension(const MotivePlan& p, double t, double c, bool last) {
    const double ceiling = .12 + .42 * c;
    double shape = .3 + .7 * (1. - std::min(1., std::abs(t - p.peak) / .6));
    if (last) {
        switch (p.closure) {
        case Closure::Complete: return 0.;
        case Closure::Partial: case Closure::Liquidation: return .2;
        case Closure::Open: case Closure::Suspended: return .3 + .5 * ceiling;
        default: return ceiling;
        }
    }
    return ceiling * shape;
}

int chooseStructural(const Work& w, const Score& s, double target, double desired, int previous,
                     int low, int high, Rng& rng, double harmonicWeight) {
    int best = clampTo(int(std::lround(target)), low, high);
    double bestCost = 1e9;
    const int reach = high - low >= 6 ? 3 : 1;
    const int center = clampTo(int(std::lround(target)), low, high);
    for (int d = std::max(low, center - reach); d <= std::min(high, center + reach); ++d) {
        double cost = .55 * std::abs(d - target) + harmonicWeight * std::abs(tension(s, d) - desired);
        if (d == previous) cost += .9;
        cost += (.25 + .35 * w.c) * rng.unit();
        if (cost < bestCost) { bestCost = cost; best = d; }
    }
    return best;
}

int reflect(int d, int low, int high) {
    for (int guard = 0; guard < 8 && (d < low || d > high); ++guard) {
        if (d > high) d = 2 * high - d;
        if (d < low) d = 2 * low - d;
    }
    return clampTo(d, low, high);
}

int transformInterval(int interval, unsigned transforms) {
    if (transforms & Invert) interval = -interval;
    if (transforms & Widen) interval = interval > 0 ? (3 * interval + 1) / 2 : -((3 * -interval + 1) / 2);
    if (transforms & Narrow) interval = interval > 0 ? std::max(1, (2 * interval) / 3) : interval < 0 ? -std::max(1, (2 * -interval) / 3) : 0;
    return interval;
}

// Interval for a free note: moves toward the next fixed pitch, prefers the germ's motion,
// recovers leaps and keeps rapid notes stepwise at lower Complexity.
int chooseInterval(Work& w, const Score& s, int i, int previous, int goal, int remaining,
                   int priorInterval, int germInterval, bool hasGerm, double fulfillment,
                   int low, int high, Rng& rng) {
    const double c = w.c;
    const double mean = s.length / s.count;
    // The interval leaves note i - 1 and lands on note i: short notes are left by step, and
    // larger intervals land on heavy (metrically strong or long) notes.
    const bool rapid = s.events[i - 1].span < .75 * mean;
    const double landing = unit(w.weight[i] / .7);
    const int maxLeap = 2 + int(std::lround(2. + 6. * c));
    double weights[40];
    int candidates[40], count = 0;
    const double desired = remaining > 0 ? double(goal - previous) / remaining : 0.;
    for (int d = -maxLeap; d <= maxLeap && count < 40; ++d) {
        const int next = previous + d;
        if (next < low || next > high) continue;
        const int size = std::abs(d);
        // Goal direction plus a Complexity-dependent characteristic interval size.
        const double typical = 1. + 3.4 * c * (.35 + .65 * landing);
        double cost = .42 * std::abs(d - desired);
        if (d) cost += .3 * std::abs(size - typical) + .25 * std::max(0., size - typical - 3.);
        if (rapid) cost += (1.3 - .9 * c) * std::max(0, size - 2) + .2 * (1. - c) * (size == 2);
        if (size >= 3 && w.weight[i] < w.weight[i - 1]) cost += (.9 - .5 * c) * (size - 2) * .5;
        // Harmonic colour against the centre: heavy notes favour the otonal chord (8:10:12:14)
        // at low Complexity and the odd harmonics (9, 11, 13, 15) as Complexity rises.
        cost += (.15 + .75 * landing) * std::abs(tenneyHeight(s.mode, 0, next) / 12. - (.14 + .4 * c));
        // Avoid a-b-a-b oscillation: it erases contour without creating identity.
        if (i >= 3 && d && d == -priorInterval && std::abs(d) <= 2 &&
            w.degree[i - 2] - w.degree[i - 3] == d)
            cost += .9;
        if (!d) cost += priorInterval == 0 ? 2. : 1.05 + .3 * c;
        // Continuation: after a small interval, motion tends to continue in the same direction.
        if (priorInterval && std::abs(priorInterval) <= 2 && d) {
            if ((d > 0) == (priorInterval > 0)) cost -= .4 * (1. - .5 * c);
            else if (size <= 2) cost += .2 * (1. - .5 * c);
        }
        if (std::abs(priorInterval) >= 3) {
            // Gap-fill: after a leap, motion in the opposite direction is expected.
            if (d * priorInterval < 0 && size <= 2) cost -= (1.1 - .5 * c) * fulfillment;
            else cost += (.8 - .4 * c) * fulfillment;
        }
        if (hasGerm && d == germInterval) cost -= .45;
        if (w.weight[i] > .6 && size == std::abs(w.characteristic) && size >= 3) cost -= .3;
        cost += .35 * (1. - .6 * c) * tenneyHeight(s.mode, previous, next) / 12.;
        candidates[count] = d;
        weights[count++] = cost;
    }
    if (!count) return reflect(previous + (goal >= previous ? 1 : -1), low, high) - previous;
    const double temperature = .35 + .4 * c;
    double best = 1e9;
    for (int j = 0; j < count; ++j) best = std::min(best, weights[j]);
    for (int j = 0; j < count; ++j) weights[j] = std::exp(-(weights[j] - best) / temperature);
    return candidates[pick(rng, weights, count)];
}

void composePitches(Work& w, Score& s, Rng& rng) {
    auto& p = s.plan;
    const int n = s.count;
    const int low = -(s.settings.range / 2), high = low + s.settings.range;
    const double c = w.c;
    double meanSpan = s.length / n;
    for (int i = 0; i < n; ++i) {
        const RationalBeat onset = s.written.events[s.written.attackToWritten[i]].onset;
        w.weight[i] = .55 * metricImportanceAt(s, onset) + .45 * unit(s.events[i].span / (2. * meanSpan));
        w.fixed[i] = false;
        w.degree[i] = 0;
    }
    if (n == 1) {
        w.fixed[0] = true;
        return;
    }
    // Climax: the heaviest attack near the contour's peak, never inside a literal restatement.
    bool literalCopy[kMaxEvents] = {};
    bool anyLiteral = false;
    for (int k = 1; k < w.groups; ++k)
        if (w.gestures[k].source >= 0 && !w.gestures[k].transforms) {
            anyLiteral = true;
            for (int j = 0; j < w.gestures[k].size; ++j) literalCopy[w.gestures[k].first + j] = true;
        }
    w.climax = w.secondary = -1;
    const bool hasClimax = p.climax != Climax::Absent;
    auto heaviestNear = [&](double position, double window, int exclude) {
        int best = -1;
        double bestScore = -1e9;
        for (int i = 1; i < n; ++i) {
            if (i == exclude || literalCopy[i]) continue;
            const double t = s.events[i].onset / s.length;
            const double distance = std::abs(t - position);
            if (distance > window) continue;
            const double score = w.weight[i] - 1.2 * distance;
            if (score > bestScore) { bestScore = score; best = i; }
        }
        return best;
    };
    if (hasClimax) {
        w.climax = heaviestNear(p.peak, .2, -1);
        if (w.climax < 0) w.climax = heaviestNear(p.peak, 1., -1);
        if (p.climax == Climax::Secondary || p.climax == Climax::Multiple)
            w.secondary = heaviestNear(p.secondary, .15, w.climax);
        // The plan's curves describe the realized climaxes: warp curve time (order-preserving)
        // so the peak, and the secondary peak, fall on the chosen notes.
        double fromT[4] = {0., 0., 0., 1.}, toT[4] = {0., 0., 0., 1.};
        int anchors = 1;
        const double newPeak = w.climax >= 0 ? s.events[w.climax].onset / s.length : p.peak;
        const double newSecondary = w.secondary >= 0 ? s.events[w.secondary].onset / s.length : p.secondary;
        const bool useSecondary = w.secondary >= 0 && p.secondary < p.peak && newSecondary < newPeak &&
                                  p.secondary > 0. && newSecondary > 0.;
        if (useSecondary) { fromT[anchors] = p.secondary; toT[anchors++] = newSecondary; }
        if (p.peak > 0. && p.peak < 1. && newPeak > 0. && newPeak < 1.) { fromT[anchors] = p.peak; toT[anchors++] = newPeak; }
        fromT[anchors] = 1.; toT[anchors++] = 1.;
        auto warp = [&](double x) {
            for (int k = 1; k < anchors; ++k)
                if (x <= fromT[k])
                    return toT[k - 1] + (x - fromT[k - 1]) * (toT[k] - toT[k - 1]) / (fromT[k] - fromT[k - 1]);
            return 1.;
        };
        for (int k = 1; k + 1 < p.primary.count; ++k) p.primary.times[k] = warp(p.primary.times[k]);
        if (anchors > 2 || newPeak == p.peak) {
            p.peak = newPeak;
            if (useSecondary) p.secondary = newSecondary;
        }
    }
    // Register mapping of the contour onto the available range.
    const int span = high - low;
    const double reach = std::max(1., std::min(span * (.5 + .4 * c), 3. + n * (.6 + .9 * c)));
    const double v0 = p.primary.at(0.);
    auto contour = [&](double t) {
        return p.direction * (p.primary.at(t) - v0) * reach;
    };
    double minimum = 0., maximum = 0.;
    for (int k = 0; k <= 16; ++k) {
        const double value = contour(k / 16.);
        minimum = std::min(minimum, value);
        maximum = std::max(maximum, value);
    }
    double offset = 0.;
    if (maximum + offset > high) offset = high - maximum;
    if (minimum + offset < low) offset = low - minimum;
    const double scale = maximum - minimum > span ? span / (maximum - minimum) : 1.;
    auto registerAt = [&](double t) {
        return clampTo(scale * contour(t) + offset, double(low), double(high));
    };
    // Structural pitches: gesture beginnings, climax, secondary climax and ending.
    int previous = 1 << 20;
    const int last = n - 1;
    for (int k = 0; k < w.groups; ++k) {
        Gesture& g = w.gestures[k];
        const int i = g.first;
        const double t = s.events[i].onset / s.length;
        int d;
        if (g.source >= 0 && !(g.transforms & Transpose))
            d = w.gestures[g.source].startDegree;
        else if (g.source >= 0) {
            const int step = int(std::lround(registerAt(t) - w.gestures[g.source].startDegree));
            const int sequenceStep = step ? clampTo(step, -4, 4) : (p.direction > 0 ? 1 : -1);
            d = reflect(w.gestures[g.source].startDegree + sequenceStep, low, high);
        }
        else
            d = chooseStructural(w, s, registerAt(t), desiredTension(p, t, c, false), previous, low, high, rng,
                                 k ? 2.2 : 3.2);
        if (!k && std::abs(d) <= 2 && rng.unit() < .6) d = clampTo(0, low, high);
        g.startDegree = d;
        w.degree[i] = d;
        w.fixed[i] = true;
        previous = d;
    }
    auto fix = [&](int i, int d) {
        if (i < 0) return;
        w.degree[i] = clampTo(d, low, high);
        w.fixed[i] = true;
    };
    if (w.climax >= 0) {
        const double t = s.events[w.climax].onset / s.length;
        int extreme = int(std::lround(registerAt(t)));
        fix(w.climax, chooseStructural(w, s, extreme, desiredTension(p, t, c, false) + .1 * c, 1 << 20,
                                       low, high, rng, 1.2));
    }
    if (w.secondary >= 0) {
        const double t = s.events[w.secondary].onset / s.length;
        fix(w.secondary, chooseStructural(w, s, registerAt(t), desiredTension(p, t, c, false), 1 << 20,
                                          low, high, rng, 1.6));
    }
    {
        const double target = registerAt(1.);
        int d;
        switch (p.closure) {
        case Closure::Complete: {
            d = 0;
            for (int o = -32; o <= 32; o += 8)
                if (o >= low && o <= high && std::abs(o - target) < std::abs(d - target)) d = o;
            if (d < low || d > high) d = clampTo(0, low, high);
            break;
        }
        case Closure::Motivic: d = w.degree[0]; break;
        case Closure::Liquidation:
            d = w.gestures[w.groups - 1].startDegree;
            break;
        case Closure::Abrupt: {
            const int from = int(std::lround(registerAt(.9)));
            d = reflect(from + (p.direction > 0 ? -1 : 1) * (3 + int(rng.bounded(3))), low, high);
            break;
        }
        default:
            d = chooseStructural(w, s, target, desiredTension(p, 1., c, true), w.degree[w.gestures[w.groups - 1].first],
                                 low, high, rng, 2.6);
            if (d == 0 && high - low >= 2) d = chooseStructural(w, s, target + (target >= 0 ? 1 : -1), .45, 0, low, high, rng, 2.6);
            break;
        }
        // A final restatement that is not transposed keeps its source's ending.
        const Gesture& final = w.gestures[w.groups - 1];
        if (!(w.groups > 1 && final.source >= 0 && !(final.transforms & Transpose)))
            fix(last, d);
    }
    // Gesture realisation.
    const double fulfillment = p.fulfillment;
    auto fitDerived = [&](Gesture& g) {
        // Shift a restatement as a whole (octave first, then by step) so it stays in range.
        const Gesture& a = w.gestures[g.source];
        const int m = a.size - 1;
        int lowest = 0, highest = 0, position = 0;
        for (int j = 1; j < g.size && m > 0; ++j) {
            const int idx = (j - 1) % m;
            int interval = (g.transforms & Reverse) ?
                -(w.degree[a.first + m - idx] - w.degree[a.first + m - idx - 1]) :
                w.degree[a.first + idx + 1] - w.degree[a.first + idx];
            position += transformInterval(interval, g.transforms);
            lowest = std::min(lowest, position);
            highest = std::max(highest, position);
        }
        int start = w.degree[g.first];
        if (highest - lowest > high - low) return;
        for (int shift : {0, -8, 8, -16, 16})
            if (start + shift + lowest >= low && start + shift + highest <= high) {
                if (shift && w.fixed[g.first] && (g.transforms & Transpose) == 0) break;
                start += shift;
                w.degree[g.first] = start;
                return;
            }
        if (start + highest > high) start = high - highest;
        if (start + lowest < low) start = low - lowest;
        w.degree[g.first] = start;
    };
    w.germCount = 0;
    for (int k = 0; k < w.groups; ++k) {
        Gesture& g = w.gestures[k];
        if (g.source >= 0 && g.first != w.climax && g.first + 1 != n) {
            fitDerived(g);
            g.startDegree = w.degree[g.first];
        }
        int prior = 0;
        for (int j = 1; j < g.size; ++j) {
            const int i = g.first + j;
            if (w.fixed[i]) { prior = w.degree[i] - w.degree[i - 1]; continue; }
            int interval;
            if (g.source >= 0) {
                // Derived gestures restate the source's intervals, transformed.
                const Gesture& a = w.gestures[g.source];
                const int m = a.size - 1;
                if (m > 0) {
                    const int idx = (j - 1) % m;
                    if (g.transforms & Reverse)
                        interval = -(w.degree[a.first + m - idx] - w.degree[a.first + m - idx - 1]);
                    else
                        interval = w.degree[a.first + idx + 1] - w.degree[a.first + idx];
                    interval = transformInterval(interval, g.transforms);
                }
                else
                    interval = p.direction;
                const int next = reflect(w.degree[i - 1] + interval, low, high);
                interval = next - w.degree[i - 1];
            }
            else {
                int goalIndex = i;
                while (goalIndex < n && !w.fixed[goalIndex]) ++goalIndex;
                const int goal = goalIndex < n ? w.degree[goalIndex] : w.degree[i - 1];
                const int remaining = goalIndex < n ? goalIndex - i + 1 : 0;
                const bool hasGerm = k > 0 && w.germCount > 0;
                const int germInterval = hasGerm ? w.germ[(j - 1) % w.germCount] * (rng.unit() < .5 ? 1 : -1) : 0;
                if (!k && j == 1 && g.size >= 3) {
                    // The germ's characteristic interval: a leap onto the cell's heaviest note.
                    const int size = 2 + int(rng.bounded(1 + int(std::lround(1. + 4. * c))));
                    int heavy = g.first + 1;
                    for (int x = g.first + 1; x < g.first + g.size; ++x) if (w.weight[x] > w.weight[heavy]) heavy = x;
                    w.characteristic = (goal >= w.degree[i - 1] ? 1 : -1) * size;
                    if (heavy == i && rng.unit() < .7) {
                        interval = reflect(w.degree[i - 1] + w.characteristic, low, high) - w.degree[i - 1];
                        w.degree[i] = w.degree[i - 1] + interval;
                        prior = interval;
                        if (w.germCount < 8) w.germ[w.germCount++] = interval;
                        continue;
                    }
                }
                interval = chooseInterval(w, s, i, w.degree[i - 1], goal, remaining, prior, germInterval,
                                          hasGerm, fulfillment, low, high, rng);
            }
            w.degree[i] = clampTo(w.degree[i - 1] + interval, low, high);
            prior = w.degree[i] - w.degree[i - 1];
            if (!k && w.germCount < 8) w.germ[w.germCount++] = prior;
        }
    }
    // Leaps beyond the Complexity-dependent limit are folded by octaves (the same harmonic).
    const int maxLeap = 3 + int(std::lround(7. * c));
    for (int i = 1; i < n; ++i) {
        for (int guard = 0; guard < 4 && std::abs(w.degree[i] - w.degree[i - 1]) > maxLeap; ++guard) {
            const int shifted = w.degree[i] + (w.degree[i] > w.degree[i - 1] ? -8 : 8);
            if (shifted < low || shifted > high) break;
            w.degree[i] = shifted;
        }
    }
    // The climax is the unique registral extreme when the contour has one (a low point for an
    // inverted contour).
    if (w.climax >= 0 && !anyLiteral && p.primary.family != Trajectory::Plateau &&
        p.primary.family != Trajectory::Oscillating) {
        const int dir = p.primary.family == Trajectory::Inverted ? -p.direction : p.direction;
        for (int guard = 0; guard < 4; ++guard) {
            int extreme = w.degree[w.climax];
            bool conflict = false;
            for (int i = 0; i < n; ++i)
                if (i != w.climax && dir * (w.degree[i] - extreme) >= 0) conflict = true;
            if (!conflict) break;
            int highest = extreme;
            for (int i = 0; i < n; ++i)
                if (i != w.climax && dir * (w.degree[i] - highest) > 0) highest = w.degree[i];
            const int raised = highest + dir;
            if (raised >= low && raised <= high) w.degree[w.climax] = raised;
            else
                for (int i = 0; i < n; ++i)
                    if (i != w.climax && dir * (w.degree[i] - w.degree[w.climax]) >= 0)
                        w.degree[i] = reflect(w.degree[w.climax] - dir * (1 + int(rng.bounded(2))), low, high);
        }
    }
    // At most two consecutive repetitions, except in a liquidating ending.
    if (p.closure != Closure::Liquidation)
        for (int i = 2; i < n; ++i)
            if (w.degree[i] == w.degree[i - 1] && w.degree[i] == w.degree[i - 2]) {
                const int k = !w.fixed[i] && i != w.climax ? i : !w.fixed[i - 1] && i - 1 != w.climax ? i - 1 : -1;
                if (k < 0) continue;
                const int d = w.degree[k] + (k + 1 < n && w.degree[k + 1] < w.degree[k] ? -1 : 1);
                w.degree[k] = reflect(d, low, high);
            }
    for (int i = 0; i < n; ++i) s.events[i].degree = w.degree[i];
}

// ---------------------------------------------------------------------------------------------
// Descriptive plan and hierarchies

Form describeForm(const Work& w) {
    if (w.groups == 1) return Form::A;
    bool allFromFirst = true, sequence = true, anyNew = false;
    for (int k = 1; k < w.groups; ++k) {
        const Gesture& g = w.gestures[k];
        allFromFirst &= g.source == 0;
        sequence &= g.source == k - 1 && (g.transforms & Transpose);
        anyNew |= g.source < 0;
    }
    if (sequence && w.groups >= 3) return Form::Sequence;
    if (w.groups == 2)
        return w.gestures[1].source < 0 ? Form::AB : w.gestures[1].transforms ? Form::AAprime : Form::AA;
    if (w.groups == 3) {
        const int a = w.gestures[1].source, b = w.gestures[2].source;
        if (a < 0 && b == 0) return w.gestures[2].transforms ? Form::ABAprime : Form::ABA;
        if (a == 0 && b < 0) return Form::AAprimeB;
        if (a < 0 && b == 1) return Form::ABBprime;
        if (a < 0 && b < 0) return Form::ABC;
        if (allFromFirst) return Form::AAprimeAdouble;
    }
    if (w.groups == 4 && w.gestures[1].source < 0 && w.gestures[2].source == 0 && w.gestures[3].source == 1)
        return Form::ABAprimeBprime;
    bool growing = true;
    for (int k = 1; k < w.groups; ++k) growing &= w.gestures[k].size > w.gestures[k - 1].size;
    if (growing && !anyNew) return Form::Expand;
    if (!anyNew) return Form::Continuous;
    return w.gestures[w.groups - 1].size < w.gestures[0].size ? Form::Fragment : Form::Continuous;
}

Cell describeCell(CellFamily f, int direction) {
    switch (f) {
    case CellFamily::LongShort: return Cell::LongShort;
    case CellFamily::ShortLong: return Cell::ShortLong;
    case CellFamily::Dotted: return Cell::LongShort;
    case CellFamily::Additive: return Cell::Additive;
    case CellFamily::Accelerating: return Cell::Accelerate;
    case CellFamily::Decelerating: return Cell::Decelerate;
    case CellFamily::Palindrome: return Cell::Palindrome;
    case CellFamily::Irregular: return direction > 0 ? Cell::Arch : Cell::Inverted;
    case CellFamily::Nested: return Cell::Harmonic;
    default: return Cell::Regular;
    }
}

void describeRhythm(const Work& w, Score& s, int development) {
    auto& r = s.plan.rhythm;
    int counts[int(CellFamily::Count)] = {};
    bool odd = false, offBeat = false;
    for (int k = 0; k < w.groups; ++k) {
        ++counts[int(w.gestures[k].family)];
        odd |= oddPart(w.gestures[k].unit.denominator()) > 1;
        offBeat |= metricImportanceAt(s, w.gestures[k].start) < .3;
    }
    int dominant = 0, kinds = 0;
    for (int f = 0; f < int(CellFamily::Count); ++f) {
        if (counts[f]) ++kinds;
        if (counts[f] > counts[dominant]) dominant = f;
    }
    const CellFamily f = CellFamily(dominant);
    if (kinds >= 3) r.construction = TemporalConstruction::Mixed;
    else if (f == CellFamily::Additive) r.construction = TemporalConstruction::Additive;
    else if (f == CellFamily::Accelerating || f == CellFamily::Decelerating || f == CellFamily::Irregular || odd)
        r.construction = TemporalConstruction::Proportional;
    else if (f == CellFamily::Dotted || f == CellFamily::LongShort || f == CellFamily::ShortLong)
        r.construction = TemporalConstruction::WellFormed;
    else if (f == CellFamily::Palindrome) r.construction = TemporalConstruction::Balanced;
    else r.construction = TemporalConstruction::Divisive;
    const double a = w.attachment;
    r.relationship = a >= .75 ? MetricRelationship::Reinforcing :
        a >= .45 ? (offBeat ? MetricRelationship::Syncopating : MetricRelationship::Reinforcing) :
        a >= .2 ? MetricRelationship::CrossGrouping : MetricRelationship::Independent;
    if (additiveMeter(r.hierarchy)) r.character = RhythmCharacter::Additive;
    else if (r.relationship == MetricRelationship::Independent) r.character = RhythmCharacter::Nonmetrical;
    else switch (r.construction) {
        case TemporalConstruction::Additive: r.character = RhythmCharacter::WellFormed; break;
        case TemporalConstruction::Proportional: r.character = RhythmCharacter::Proportional; break;
        case TemporalConstruction::WellFormed: r.character = RhythmCharacter::WellFormed; break;
        case TemporalConstruction::Balanced: r.character = RhythmCharacter::BalancedIrregular; break;
        case TemporalConstruction::Mixed: r.character = RhythmCharacter::Gestural; break;
        default:
            r.character = r.relationship == MetricRelationship::Syncopating ?
                RhythmCharacter::SyncopatedMetric : RhythmCharacter::RegularMetric;
        }
    r.development = development == 1 ? RhythmicDevelopment::Accelerating :
        development == 2 ? RhythmicDevelopment::Decelerating :
        development == 3 ? RhythmicDevelopment::Alternating : RhythmicDevelopment::Stable;
    r.complexityTrajectory = ComplexityTrajectory::Stable;
    r.metricStrength = .2 + .8 * a;
    r.complexity = w.c;
    static const double targets[] = {0., .08, .16, .25, .34, .43, .52, .61, .70, .80, .90};
    static const double ceilings[] = {0., .16, .28, .40, .52, .64, .75, .85, .93, 1., 1.};
    const double position = w.c * 10.;
    const int index = std::min(9, int(position));
    const double fraction = position - index;
    r.targetComplexity = targets[index] + (targets[index + 1] - targets[index]) * fraction;
    r.localComplexityCeiling = ceilings[index] + (ceilings[index + 1] - ceilings[index]) * fraction;
}

void describePlan(Work& w, Score& s) {
    auto& p = s.plan;
    p.groups = w.groups;
    p.inferred = false;
    p.strength = .4 + .5 * (p.closure == Closure::Complete || p.closure == Closure::Motivic);
    for (int d = 0; d < Dimensions; ++d) {
        Curve& curve = p.dimensions[d];
        curve = p.primary;
        curve.relation = Relation::Reinforce;
        curve.offset = 0.;
        curve.intensity = d == Register || d == Accent ? 1. : d == Harmony ? .7 : .5;
    }
    // Transform flags describe the realized relationship: a restatement whose pitches or rhythm
    // were later adjusted is marked Substitute or Redistribute; a literal one keeps its accents.
    for (int k = 0; k < w.groups; ++k) {
        Gesture& g = w.gestures[k];
        if (g.source < 0) continue;
        const Gesture& a = w.gestures[g.source];
        bool pitchChanged = false, rhythmChanged = g.rhythmAltered;
        const int m = a.size - 1;
        int expected = s.events[g.first].degree;
        for (int j = 1; j < g.size && m > 0; ++j) {
            const int idx = (j - 1) % m;
            int interval = (g.transforms & Reverse) ?
                -(s.events[a.first + m - idx].degree - s.events[a.first + m - idx - 1].degree) :
                s.events[a.first + idx + 1].degree - s.events[a.first + idx].degree;
            expected += transformInterval(interval, g.transforms);
            pitchChanged |= expected != s.events[g.first + j].degree;
            expected = s.events[g.first + j].degree;
        }
        if (!(g.transforms & Transpose)) pitchChanged |= s.events[g.first].degree != s.events[a.first].degree;
        if (!(g.transforms & (Fragment | Extend | Augment | Diminish | Reverse | Redistribute)))
            for (int j = 0; j < g.size; ++j)
                rhythmChanged |= std::abs(s.events[g.first + j].span - s.events[a.first + j].span) > 1e-9 ||
                                 w.restUnits[g.first + j] * g.unit != w.restUnits[a.first + j] * a.unit;
        if (pitchChanged) g.transforms |= Substitute;
        if (rhythmChanged) g.transforms |= Redistribute;
    }
    p.form = describeForm(w);
    for (int k = 0; k < w.groups; ++k) {
        const Gesture& g = w.gestures[k];
        GesturePlan& plan = p.gestures[k];
        plan = GesturePlan();
        plan.first = std::uint16_t(g.first);
        plan.size = std::uint16_t(g.size);
        plan.source = std::int16_t(g.source);
        plan.transforms = std::uint16_t(g.source >= 0 ? (g.transforms & 4095u) : 0u);
        const int net = s.events[g.first + g.size - 1].degree - s.events[g.first].degree;
        plan.direction = std::int8_t(net > 0 ? 1 : net < 0 ? -1 : p.direction);
        plan.expansion = std::int8_t(g.source >= 0 && g.sound < w.gestures[g.source].sound ? -1 : 1);
        plan.target = std::int8_t(s.events[g.first].degree);
        plan.cell = describeCell(g.family, plan.direction);
    }
    for (int i = 0; i < s.count; ++i) {
        const bool skeletal = i == 0 || i == w.climax || i == w.secondary || i + 1 == s.count;
        s.events[i].accent = unit(.16 + .5 * w.weight[i] + .16 * skeletal + .12 * (i == w.climax));
    }
    for (int k = 0; k < w.groups; ++k) {
        const Gesture& g = w.gestures[k];
        if (g.source >= 0 && !g.transforms)
            for (int j = 0; j < g.size; ++j)
                s.events[g.first + j].accent = s.events[w.gestures[g.source].first + j].accent;
    }
}

// The gestural hierarchy uses the shared beat-segment structure; a nested cell is represented
// as an outer tuplet containing its inner subdivisions, and a whole equal cell completing a
// binary span records its tuplet relationship on the gesture node.
bool buildHierarchy(const Work& w, Score& s) {
    auto& tree = s.gestural;
    tree = GesturalStructure();
    tree.count = 1;
    tree.nodes[0].endWritten = std::int16_t(s.written.count);
    tree.nodes[0].attacks = std::int16_t(s.count);
    int written = 0, previousGroup = -1;
    for (int k = 0; k < w.groups; ++k) {
        const Gesture& g = w.gestures[k];
        int end = written;
        while (end < s.written.count && s.written.events[end].gesture == k) ++end;
        const int index = appendGestureGroup(s, k, written, end, previousGroup);
        if (index < 0) return false;
        bool nestedCell = g.family == CellFamily::Nested && g.outer && g.inner && g.units == g.outer * g.inner;
        for (int j = 0; nestedCell && j < g.size; ++j) nestedCell = !w.restUnits[g.first + j];
        if (nestedCell) {
            int units = 0, j = 0;
            for (int part = 0; nestedCell && part < g.outer; ++part) {
                if (j < g.size && w.parts[g.first + j] == g.inner) { ++j; units += g.inner; continue; }
                for (int x = 0; x < g.inner && nestedCell; ++x, ++j)
                    nestedCell = j < g.size && w.parts[g.first + j] == 1;
                units += g.inner;
            }
            nestedCell = nestedCell && j == g.size && units == g.units;
        }
        if (!nestedCell) {
            if (!appendGestureSegments(s, index, written, end, k)) return false;
            bool flat = true;
            for (int child = tree.nodes[index].firstChild; child >= 0; child = tree.nodes[child].nextSibling)
                flat &= tree.nodes[child].kind != GesturalNodeKind::Subdivision;
            const int odd = oddPart(g.unit.denominator());
            if (flat && end - written == g.size && g.units == g.size && g.size >= 3 && g.size <= 7 &&
                g.size != 4 && odd > 1 && oddPart(g.sound.denominator()) == 1 &&
                oddPart(g.sound.numerator()) == 1) {
                GesturalNode& node = tree.nodes[index];
                node.actual = std::uint8_t(g.size);
                node.normal = std::uint8_t(g.size == 3 ? 2 : 4);
                node.nominalUnit = g.sound / RationalBeat(node.normal);
            }
            written = end;
            continue;
        }
        if (tree.count + 2 * g.size + 4 > kMaxGesturalNodes) return false;
        auto subdivision = [&](int parent, int from, int to, int depth, int& sibling) {
            const int sub = tree.count++;
            GesturalNode& part = tree.nodes[sub];
            part = GesturalNode();
            part.parent = std::int16_t(parent);
            part.depth = std::uint8_t(depth);
            part.firstWritten = std::int16_t(from);
            part.endWritten = std::int16_t(to);
            part.gesture = std::int16_t(k);
            part.source = std::int16_t(g.source);
            part.kind = GesturalNodeKind::Subdivision;
            part.attacks = std::int16_t(to - from);
            if (sibling < 0) tree.nodes[parent].firstChild = std::int16_t(sub);
            else tree.nodes[sibling].nextSibling = std::int16_t(sub);
            sibling = sub;
            return sub;
        };
        auto leaf = [&](int parent, int e, int depth, int& sibling) {
            const int at = tree.count++;
            GesturalNode& l = tree.nodes[at];
            l = GesturalNode();
            l.parent = std::int16_t(parent);
            l.depth = std::uint8_t(depth);
            l.firstWritten = std::int16_t(e);
            l.endWritten = std::int16_t(e + 1);
            l.gesture = std::int16_t(k);
            l.source = std::int16_t(g.source);
            const bool note = s.written.events[e].kind == WrittenEventKind::Note;
            l.kind = note ? GesturalNodeKind::Note : GesturalNodeKind::Rest;
            l.attacks = note ? 1 : 0;
            if (sibling < 0) tree.nodes[parent].firstChild = std::int16_t(at);
            else tree.nodes[sibling].nextSibling = std::int16_t(at);
            sibling = at;
            s.written.events[e].hierarchy = std::int16_t(at);
        };
        int lastChild = -1, last = -1;
        const int outerNode = subdivision(index, written, written + g.size, 2, lastChild);
        const RationalBeat span = g.sound;
        if (g.outer % 2 && oddPart(span.denominator()) == 1 && oddPart(span.numerator()) == 1) {
            tree.nodes[outerNode].actual = std::uint8_t(g.outer);
            tree.nodes[outerNode].normal = std::uint8_t(g.outer == 3 ? 2 : 4);
            tree.nodes[outerNode].nominalUnit = span / RationalBeat(tree.nodes[outerNode].normal);
        }
        int e = written;
        for (int part = 0; part < g.outer; ++part) {
            if (w.parts[g.first + (e - written)] == g.inner) { leaf(outerNode, e, 3, last); ++e; continue; }
            const int innerNode = subdivision(outerNode, e, e + g.inner, 3, last);
            GesturalNode& in = tree.nodes[innerNode];
            if (g.inner % 2) {
                in.actual = std::uint8_t(g.inner);
                in.normal = std::uint8_t(g.inner == 3 ? 2 : 4);
                in.nominalUnit = (span / RationalBeat(g.outer)) / RationalBeat(in.normal);
            }
            int innerLast = -1;
            for (int x = 0; x < g.inner; ++x, ++e) leaf(innerNode, e, 4, innerLast);
        }
        for (; e < end; ++e) leaf(index, e, 2, lastChild);
        written = end;
    }
    return validGesturalStructure(s);
}

} // namespace

struct Workspace {
    Work work;
};

Workspace* createWorkspace() { return new Workspace(); }
void destroyWorkspace(Workspace* workspace) { delete workspace; }

void compose(Score& s, const Settings& settings, Rng& rng, const Score* reference, Workspace& workspace) {
    // Working state is owned by the engine, never placed on the audio-thread stack; arrays are
    // written before they are read.
    Work& w = workspace.work;
    w.count = w.groups = w.germCount = w.characteristic = w.positionCount = 0;
    w.climax = w.secondary = -1;
    s.~Score();
    new (&s) Score();
    s.settings = settings;
    s.length = settings.length;
    s.mode = settings.mode;
    s.budget = densityBudget(settings.density, settings.length);
    w.c = unit((settings.complexity + 10.) / 20.);
    w.attachment = unit(settings.character.metricAttachment);
    w.space = unit(settings.character.space);
    s.written.length = RationalBeat(std::int64_t(std::llround(settings.length * 2.)), 2);

    // Metre first.
    auto& rhythm = s.plan.rhythm;
    rhythm.complexity = w.c;
    if (reference) {
        rhythm.hierarchy = reference->plan.rhythm.hierarchy;
        rhythm.metricSeed = reference->plan.rhythm.metricSeed;
        s.metric = reference->metric;
    }
    else {
        rhythm.hierarchy = chooseHierarchy(rng, w.c);
        rhythm.metricSeed = rng.next();
        if (!rhythm.metricSeed) rhythm.metricSeed = 1;
        if (!buildMetricStructure(s, false))
            throw std::logic_error("R6 composer could not build the metrical hierarchy");
    }
    w.vocabulary = vocabularyFor(w.c, s.metric);
    collectPositions(w, s);
    const bool ternary = rhythm.hierarchy == MetricHierarchy::Ternary;
    w.restQuantum = rhythm.hierarchy == MetricHierarchy::Mixed ? RationalBeat(1, 6) :
                    ternary ? RationalBeat(1, 3) : RationalBeat(1, 4);

    // Attack count: Density alone decides it, within the committed budget.
    {
        const AttackBudget& b = s.budget;
        const int width = std::max(b.target - b.minimum, b.maximum - b.target);
        double weights[kMaxEvents];
        for (int count = b.minimum; count <= b.maximum; ++count)
            weights[count - b.minimum] = width + 1 - std::abs(count - b.target);
        s.count = b.minimum + pick(rng, weights, b.maximum - b.minimum + 1);
        s.budget.realized = s.count;
    }
    w.count = s.count;

    // Overall shape.
    auto& p = s.plan;
    const Trajectory family = chooseTrajectory(rng, s.count, w.c);
    p.direction = settings.range == 1 || rng.unit() < .62 ? 1 : -1;
    p.peak = .5 + .32 * rng.unit();
    p.secondary = .15 + .2 * rng.unit();
    switch (family) {
    case Trajectory::Plateau: p.climax = Climax::Absent; p.peak = .5; break;
    case Trajectory::Ascending: case Trajectory::Fragmenting: p.climax = Climax::Terminal; p.peak = .92; break;
    case Trajectory::Descending: case Trajectory::Converging: p.climax = Climax::Initial; p.peak = .08; break;
    case Trajectory::Inverted: p.climax = Climax::Unified; p.peak = .3 + .4 * rng.unit(); break;
    case Trajectory::Double: case Trajectory::Interrupted:
        p.climax = rng.bounded(2) ? Climax::Secondary : Climax::Multiple; break;
    case Trajectory::Oscillating: p.climax = Climax::Distributed; break;
    default: p.climax = Climax::Unified; break;
    }
    p.primary = makeCurve(rng, family, p.peak, p.secondary, p.climax);
    p.closure = chooseClosure(rng, s.count, w.c, family);
    p.expectation = w.c < .3 ? Expectation::Strong : rng.unit() < .4 + .4 * w.c ?
        Expectation(2 + rng.bounded(3)) : Expectation::Moderate;
    p.fulfillment = p.expectation == Expectation::Strong ? .9 :
                    p.expectation == Expectation::Moderate ? .65 : .35 + .2 * rng.unit();

    // Form, time, cells, silence.
    chooseForm(w, rng, p.closure);
    const double silenceFraction = s.count > 1 && settings.density > -10. ?
        r5b::targetSilenceFraction(w.space, .3 + .4 * rng.unit()) : 0.;
    if (s.count == 1) {
        w.groups = 1;
        w.gestures[0] = Gesture();
        w.gestures[0].size = 1;
        w.gestures[0].sound = s.written.length;
        w.gestures[0].units = 1;
        w.gestures[0].unit = s.written.length;
        w.parts[0] = 1;
        w.restUnits[0] = 0;
    }
    else if (w.c <= 0.) {
        evenRhythm(w, s);
        internalSilence(w, silenceFraction * s.length);
    }
    else {
        allocateTime(w, s, rng, silenceFraction);
        composeCells(w, s, rng);
        internalSilence(w, silenceFraction * s.length);
    }
    p.groups = w.groups;
    writeTimeline(w, s);

    // Pitch.
    composePitches(w, s, rng);
    describePlan(w, s);
    int development = 0;
    if (w.groups >= 3) {
        const double first = w.gestures[0].sound.beats() / w.gestures[0].size;
        const double lastSpan = w.gestures[w.groups - 1].sound.beats() / w.gestures[w.groups - 1].size;
        development = lastSpan < .8 * first ? 1 : lastSpan > 1.25 * first ? 2 : 0;
    }
    describeRhythm(w, s, development);
    if (!validPlan(s))
        throw std::logic_error("R6 composer produced an invalid plan");
    if (!buildHierarchy(w, s))
        throw std::logic_error("R6 composer produced an invalid gestural hierarchy");
    if (!buildMelodicSkeleton(s, false))
        throw std::logic_error("R6 composer could not build the melodic skeleton");
}

double melodicQuality(const Score& s) {
    if (s.count < 1 || s.plan.groups < 1) return -10.;
    const int n = s.count;
    if (n < 3) return 0.;
    const int range = std::max(1, s.settings.range);
    double q = 0.;
    int zeros = 0, run = 1, worstRun = 1, oscillation = 0, low = s.events[0].degree, high = low;
    int sizes[64] = {};
    for (int i = 1; i < n; ++i) {
        const int d = s.events[i].degree - s.events[i - 1].degree;
        low = std::min(low, s.events[i].degree);
        high = std::max(high, s.events[i].degree);
        if (!d) { ++zeros; worstRun = std::max(worstRun, ++run); }
        else run = 1;
        sizes[std::min(63, std::abs(d))] = 1;
        if (i >= 3) {
            const int a = s.events[i - 2].degree - s.events[i - 3].degree;
            const int b = s.events[i - 1].degree - s.events[i - 2].degree;
            if (d && a == d && b == -d && std::abs(d) <= 2) ++oscillation;
        }
        if (i >= 2) {
            const int before = s.events[i - 1].degree - s.events[i - 2].degree;
            if (std::abs(before) >= 4) {
                const double c = unit((s.settings.complexity + 10.) / 20.);
                q += (d * before < 0 && std::abs(d) < std::abs(before) ? .1 : -.1) * (1. - c);
            }
        }
    }
    int distinct = 0;
    for (int k = 1; k < 64; ++k) distinct += sizes[k];
    q += .3 * std::min(1., distinct / std::min(4., n - 1.));
    q -= 1.2 * std::max(0., double(zeros) / (n - 1) - .2);
    q -= .4 * std::max(0, worstRun - 2);
    q -= .35 * std::max(0, oscillation - 1);
    // Recurrence of the opening cell (exact, inverted or retrograde) elsewhere in the motive.
    const int cell = std::min(3, std::max(1, int(s.plan.gestures[0].size) - 1));
    if (n > 2 * cell + 1) {
        int matches = 0;
        for (int start = cell + 1; start + cell < n; ++start) {
            bool exact = true, inverted = true, retrograde = true;
            for (int j = 0; j < cell; ++j) {
                const int a = s.events[j + 1].degree - s.events[j].degree;
                const int b = s.events[start + j + 1].degree - s.events[start + j].degree;
                const int r = s.events[cell - j].degree - s.events[cell - j - 1].degree;
                exact &= a == b;
                inverted &= a == -b;
                retrograde &= -r == b;
            }
            matches += exact || inverted || retrograde;
        }
        q += .25 * std::min(3, matches);
    }
    if (s.plan.climax != Climax::Absent && s.plan.climax != Climax::Distributed) {
        const int dir = s.plan.primary.family == Trajectory::Inverted ? -s.plan.direction : s.plan.direction;
        const int extreme = dir > 0 ? high : low;
        int count = 0;
        for (int i = 0; i < n; ++i) count += s.events[i].degree == extreme;
        q += count == 1 ? .3 : -.1 * (count - 1);
    }
    if (range >= 4) {
        const double c = unit((s.settings.complexity + 10.) / 20.);
        q -= .6 * std::abs(double(high - low) / range - (.45 + .35 * c));
    }
    return q;
}

}
}
