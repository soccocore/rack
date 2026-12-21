#include "motive.hpp"
#include "motive_notation.hpp"
#include "motive_plan.hpp"
#include "motive_rhythm.hpp"
#include "motive_r5b.hpp"
#include "motive_composer.hpp"

#include <algorithm>
#include <cmath>
#include <new>
#include <stdexcept>

namespace motive {
namespace {

template <typename T>
T clamp(T value, T low, T high) {
    return std::max(low, std::min(high, value));
}

int floorDiv8(int value) {
    return value >= 0 ? value / 8 : -((-value + 7) / 8);
}

struct PitchTable {
    std::array<std::array<double, 65>, 8> pitch{};
    std::array<std::array<std::array<double, 65>, 65>, 8> height{};
    PitchTable() {
        for (int mode = 0; mode < 8; ++mode) {
            for (int degree = -32; degree <= 32; ++degree)
                pitch[mode][degree + 32] = harmonicVoltage(mode + degree);
            for (int from = -32; from <= 32; ++from) {
                for (int to = -32; to <= 32; ++to) {
                    int a = mode + from, b = mode + to;
                    int ao = floorDiv8(a), bo = floorDiv8(b);
                    int p = 8 + a - ao * 8, q = 8 + b - bo * 8;
                    if (ao > bo) p <<= ao - bo;
                    else q <<= bo - ao;
                    int x = p, y = q;
                    while (y) {
                        int remainder = x % y;
                        x = y;
                        y = remainder;
                    }
                    height[mode][from + 32][to + 32] = std::log2(double(p / x) * double(q / x));
                }
            }
        }
    }
};

const PitchTable& pitchTable() {
    static const PitchTable table;
    return table;
}

}

int rhythm::selectAttackCount(const AttackBudget& budget, double length, const MotivePlan& plan, Rng& rng) {
    if (budget.minimum == budget.maximum)
        return budget.minimum;
    const auto hierarchy = plan.rhythm.hierarchy;
    const double groupLength = hierarchy == MetricHierarchy::Ternary ||
                               hierarchy == MetricHierarchy::Mixed ? 3. :
        hierarchy == MetricHierarchy::Additive223 ||
        hierarchy == MetricHierarchy::Additive232 ||
        hierarchy == MetricHierarchy::Additive322 ? 7. / 3. :
        hierarchy == MetricHierarchy::Additive34 ||
        hierarchy == MetricHierarchy::Additive43 ? 3.5 : 4.;
    const int groups = std::max(1, int(std::ceil(length / groupLength)));
    double weights[kMaxEvents] = {}, total = 0.;
    const int width = std::max(budget.target - budget.minimum, budget.maximum - budget.target);
    for (int count = budget.minimum; count <= budget.maximum; ++count) {
        const int effectiveGroups = std::min(groups, count);
        const double perGroup = double(count) / effectiveGroups;
        const double preferred = 3. + plan.strength;
        const double organization = 1. - std::min(1., std::abs(perGroup - preferred) / preferred);
        const double weight = (width + 1 - std::abs(count - budget.target)) *
                              (.96 + .08 * organization);
        weights[count - budget.minimum] = weight;
        total += weight;
    }
    double choice = rng.unit() * total;
    for (int count = budget.minimum; count <= budget.maximum; ++count) {
        choice -= weights[count - budget.minimum];
        if (choice < 0.)
            return count;
    }
    return budget.maximum;
}

namespace {

void updateSpans(Score& score) {
    for (int i = 0; i < score.count; ++i) {
        double end = i + 1 < score.count ? score.events[i + 1].onset : score.length;
        score.events[i].span = end - score.events[i].onset;
        score.events[i].available = score.events[i].span;
        score.events[i].duration = score.events[i].span;
    }
}

using TickBoundaries = std::array<int, kMaxEvents + 1>;

double harmonic(int mode, int from, int to) {
    return pitchTable().height[mode][from + 32][to + 32] / 12.;
}

struct Spelling {
    notation::Rhythm first;
    int parts = 0;
    int tuplets = 0;
    int capacity = 0;
};

// Any spelling with N symbols can sustain 1..N attacks by tying adjacent symbols.
struct RhythmTable {
    std::array<Spelling, notation::maxTicks + 1> entries{};

    RhythmTable() {
        for (int ticks = notation::minTicks; ticks <= notation::maxTicks; ++ticks) {
            auto& entry = entries[ticks];
            for (int power = 0; power <= 6; ++power) {
                int straight = 4 * notation::ticksPerBeat >> power;
                for (int value : {straight * 3 / 2, straight, straight * 2 / 3}) {
                    if (value < notation::minTicks || value > ticks) continue;
                    const auto& rest = entries[ticks - value];
                    if (ticks != value && !rest.parts) continue;
                    entry.capacity = std::max(entry.capacity, 1 + rest.capacity);
                    int parts = 1 + rest.parts;
                    int tuplets = (value < straight) + rest.tuplets;
                    if (entry.parts && (entry.parts < parts ||
                        (entry.parts == parts && entry.tuplets <= tuplets))) continue;
                    entry.parts = parts;
                    entry.tuplets = tuplets;
                    entry.first.ticks = value;
                    entry.first.flags = std::max(0, power - 2);
                    entry.first.dots = value > straight;
                    entry.first.tuplet = value < straight ? 3 : 0;
                    entry.first.hollow = power <= 1;
                    entry.first.whole = power == 0;
                }
            }
        }
    }
};

const RhythmTable rhythms;

void quantizedTicks(const Score& s, TickBoundaries& boundaries) {
    using namespace notation;
    const int total = int(std::round(s.length * ticksPerBeat));
    int cursor = 0;
    for (int i = 0; i < s.count; ++i) {
        const int left = s.count - i - 1;
        const int available = total - cursor;
        boundaries[i] = cursor;
        if (!left) break;
        const int limit = available - left * minTicks;
        const double target = s.events[i + 1].onset * ticksPerBeat - cursor;
        const int center = clamp(int(std::round(target)), minTicks, limit);
        double best = 1e9;
        int chosen = 0;
        for (int offset = 0; offset <= limit && offset - .5 <= best; ++offset) {
            for (int ticks : {center + offset, center - offset}) {
                if (ticks < minTicks || ticks > limit) continue;
                const auto& spelling = rhythms.entries[ticks];
                if (!spelling.parts || rhythms.entries[available - ticks].capacity < left) continue;
                double error = std::abs(ticks - target);
                if (error > 1e-7)
                    error += (spelling.parts - 1) * std::max(2., .12 * target);
                if (error < best) { best = error; chosen = ticks; }
            }
        }
        cursor += chosen;
    }
    boundaries[s.count] = total;
}

}

AttackBudget densityBudget(double density, double length) {
    if (!std::isfinite(density) || !std::isfinite(length) || length < 1. || length > 16. ||
        std::abs(length * 2. - std::round(length * 2.)) > 1e-8)
        throw std::invalid_argument("Invalid Motive density or length");
    density = clamp(density, -10., 10.);
    const double positions[] = {-10., -8., -5., 0., 5., 8., 10.};
    const double flexibility[] = {0., 1., 1., 2., 2., 1., 0.};
    int segment = 0;
    while (segment < 5 && density > positions[segment + 1])
        ++segment;
    const double fraction = (density - positions[segment]) /
                            (positions[segment + 1] - positions[segment]);
    const double profile = flexibility[segment] +
                           fraction * (flexibility[segment + 1] - flexibility[segment]);
    const int maxAttacks = int(std::round(4. * length));
    AttackBudget budget;
    budget.target = int(std::round(1. + (maxAttacks - 1.) * (density + 10.) / 20.));
    const int width = int(std::round(profile * std::sqrt(length / 4.)));
    budget.minimum = std::max(1, budget.target - width);
    budget.maximum = std::min(maxAttacks, budget.target + width);
    return budget;
}

const notation::Rhythm& notation::firstSymbol(int ticks) {
    return rhythms.entries[ticks].first;
}

const notation::Rhythm& notation::firstStraightSymbol(int ticks) {
    if (ticks < minTicks || ticks % minTicks)
        return firstSymbol(ticks);
    int value = 4 * ticksPerBeat;
    while (value > ticks)
        value /= 2;
    return rhythms.entries[value].first;
}

void quantizeRhythm(Score& s) {
    TickBoundaries boundaries{};
    quantizedTicks(s, boundaries);
    for (int i = 0; i < s.count; ++i)
        s.events[i].onset = double(boundaries[i]) / notation::ticksPerBeat;
    updateSpans(s);
}

bool operator==(const Score& a, const Score& b) {
    return a.length == b.length && a.mode == b.mode && a.count == b.count &&
           a.settings == b.settings && a.events == b.events && a.plan == b.plan &&
           a.expression == b.expression && a.interpretation == b.interpretation &&
           a.written == b.written && a.budget == b.budget &&
           a.metric == b.metric && a.gestural == b.gestural;
}

bool validWrittenTimeline(const Score& s) {
    const auto& timeline = s.written;
    if (!std::isfinite(s.length) || s.length < 1. || s.length > 16. ||
        std::abs(s.length * 2. - std::round(s.length * 2.)) > 1e-8 ||
        s.count < 1 || s.count > kMaxEvents ||
        timeline.count < 1 || timeline.count > kMaxWrittenEvents ||
        timeline.length != RationalBeat(std::int64_t(std::llround(s.length * 2.)), 2))
        return false;
    int attack = 0;
    RationalBeat cursor;
    try {
        for (int i = 0; i < timeline.count; ++i) {
            const auto& event = timeline.events[i];
            if (event.onset != cursor || event.duration <= RationalBeat() ||
                (event.kind != WrittenEventKind::Note && event.kind != WrittenEventKind::Rest) ||
                (i == 0 && event.kind != WrittenEventKind::Note) ||
                event.gesture < -1 || event.gesture >= s.plan.groups || event.hierarchy < -1)
                return false;
            if (event.kind == WrittenEventKind::Note) {
                if (attack >= s.count || event.attack != attack ||
                    (event.gesture >= 0 && event.gesture != s.events[attack].group))
                    return false;
                ++attack;
            }
            else if (event.attack != -1)
                return false;
            cursor = cursor + event.duration;
        }
    }
    catch (const std::overflow_error&) {
        return false;
    }
    return attack == s.count && cursor == timeline.length;
}

bool compileWrittenTimeline(Score& s) {
    if (!validWrittenTimeline(s))
        return false;
    auto& timeline = s.written;
    for (int i = 0; i < timeline.count; ++i) {
        const auto& written = timeline.events[i];
        if (written.kind == WrittenEventKind::Note)
            timeline.attackToWritten[written.attack] = std::uint16_t(i);
    }
    for (int i = 0; i < s.count; ++i) {
        const auto& written = timeline.events[timeline.attackToWritten[i]];
        Event& event = s.events[i];
        event.onset = written.onset.beats();
        event.span = (i + 1 < s.count ?
            timeline.events[timeline.attackToWritten[i + 1]].onset.beats() :
            timeline.length.beats()) - event.onset;
        const int nextWritten = timeline.attackToWritten[i] + 1;
        const bool beforeRest = nextWritten < timeline.count &&
            timeline.events[nextWritten].kind == WrittenEventKind::Rest;
        event.available = event.duration = beforeRest ? written.duration.beats() : event.span;
    }
    return true;
}

bool writtenFromLegacy(Score& s) {
    if (!std::isfinite(s.length) || s.length < 1. || s.length > 16. ||
        s.count < 1 || s.count > kMaxEvents)
        return false;
    WrittenTimeline timeline;
    timeline.length = RationalBeat(std::int64_t(std::llround(s.length * 2.)), 2);
    timeline.count = s.count;
    for (int i = 0; i < s.count; ++i) {
        double onset = s.events[i].onset * notation::ticksPerBeat;
        double end = (i + 1 < s.count ? s.events[i + 1].onset : s.length) *
                     notation::ticksPerBeat;
        if (!std::isfinite(onset) || !std::isfinite(end) || onset < 0. ||
            end > 16. * notation::ticksPerBeat || end <= onset ||
            std::abs(onset - std::round(onset)) > 1e-7 ||
            std::abs(end - std::round(end)) > 1e-7)
            return false;
        auto& event = timeline.events[i];
        event.onset = RationalBeat::fromLegacyTicks(std::llround(onset));
        event.duration = RationalBeat::fromLegacyTicks(std::llround(end) - std::llround(onset));
        event.kind = WrittenEventKind::Note;
        event.attack = std::int16_t(i);
        event.gesture = s.plan.groups > 0 ? std::int16_t(s.events[i].group) : -1;
    }
    s.written = timeline;
    return compileWrittenTimeline(s);
}

bool operator==(const MotivePlan& a, const MotivePlan& b) {
    return a.primary == b.primary && a.form == b.form && a.climax == b.climax &&
           a.closure == b.closure && a.expectation == b.expectation && a.strength == b.strength &&
           a.peak == b.peak && a.secondary == b.secondary && a.fulfillment == b.fulfillment &&
           a.direction == b.direction && a.inferred == b.inferred && a.groups == b.groups &&
           a.rhythm.character == b.rhythm.character && a.rhythm.hierarchy == b.rhythm.hierarchy &&
           a.rhythm.metricStrength == b.rhythm.metricStrength &&
           a.rhythm.complexity == b.rhythm.complexity &&
           a.skeletonCount == b.skeletonCount &&
           a.skeletonInferred == b.skeletonInferred &&
           std::equal(a.skeleton.begin(), a.skeleton.begin() + a.skeletonCount,
                      b.skeleton.begin()) &&
           a.dimensions == b.dimensions &&
           std::equal(a.gestures.begin(), a.gestures.begin() + a.groups, b.gestures.begin());
}

bool operator==(const Settings& a, const Settings& b) {
    return a.length == b.length && a.density == b.density &&
           a.complexity == b.complexity && a.range == b.range && a.mode == b.mode &&
           a.character.connectedness == b.character.connectedness &&
           a.character.accentFrequency == b.character.accentFrequency &&
           a.character.punctuation == b.character.punctuation &&
           a.character.articulationContrast == b.character.articulationContrast &&
           a.character.consistency == b.character.consistency &&
           a.character.harmonicSensitivity == b.character.harmonicSensitivity &&
           a.character.metricAttachment == b.character.metricAttachment &&
           a.character.space == b.character.space;
}

std::uint32_t Rng::next() {
    if (!state) state = 1;
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

double Rng::unit() {
    return double(next() >> 8) / double(1u << 24);
}

std::uint32_t Rng::bounded(std::uint32_t bound) {
    return bound ? std::uint32_t(unit() * bound) : 0;
}

double harmonicVoltage(int degree) {
    int octave = floorDiv8(degree);
    int remainder = degree - octave * 8;
    return octave + std::log2(double(8 + remainder) / 8.);
}

double modePitch(int mode, int degree) {
    mode = clamp(mode, 0, 7);
    if (degree >= -32 && degree <= 32) return pitchTable().pitch[mode][degree + 32];
    return harmonicVoltage(mode + degree);
}

double tenneyHeight(int mode, int from, int to) {
    return pitchTable().height[clamp(mode, 0, 7)][clamp(from, -32, 32) + 32][clamp(to, -32, 32) + 32];
}

bool validScore(const Score& s) {
    if (!std::isfinite(s.length) || s.length < 1. || s.length > 16. ||
        std::abs(s.length * 2. - std::round(s.length * 2.)) > 1e-8 ||
        s.mode < 0 || s.mode >= kModeCount || s.count < 1 || s.count > kMaxEvents ||
        s.count > std::round(s.length * 16.) ||
        s.settings.length != s.length || s.settings.mode < 0 || s.settings.mode > 7 ||
        !std::isfinite(s.settings.density) || s.settings.density < -10. || s.settings.density > 10. ||
        !std::isfinite(s.settings.complexity) || s.settings.complexity < -10. ||
        s.settings.complexity > 10. || s.settings.range < 1 || s.settings.range > 32)
        return false;
    if (s.budget.realized && (s.budget.minimum < 1 || s.budget.minimum > s.budget.target ||
        s.budget.target > s.budget.maximum || s.budget.maximum > kMaxEvents ||
        s.budget.realized != s.count || s.count < s.budget.minimum || s.count > s.budget.maximum))
        return false;
    if (s.written.count && !validWrittenTimeline(s))
        return false;
    if ((s.metric.count && !validMetricStructure(s)) ||
        (s.gestural.count && !validGesturalStructure(s)))
        return false;
    const auto& c = s.settings.character;
    if (!std::isfinite(c.connectedness) || c.connectedness < 0. || c.connectedness > 1. ||
        !std::isfinite(c.consistency) || c.consistency < 0. || c.consistency > 1. ||
        !std::isfinite(c.accentFrequency) || c.accentFrequency < 0. || c.accentFrequency > 2. ||
        !std::isfinite(c.punctuation) || c.punctuation < 0. || c.punctuation > 2. ||
        !std::isfinite(c.articulationContrast) || c.articulationContrast < 0. || c.articulationContrast > 2. ||
        !std::isfinite(c.harmonicSensitivity) || c.harmonicSensitivity < 0. || c.harmonicSensitivity > 2. ||
        !std::isfinite(c.metricAttachment) || c.metricAttachment < 0. || c.metricAttachment > 1. ||
        !std::isfinite(c.space) || c.space < 0. || c.space > 1.)
        return false;
    for (int i = 0; i < s.count; ++i) {
        const Event& e = s.events[i];
        double boundary = i + 1 < s.count ? s.events[i + 1].onset : s.length;
        if (!std::isfinite(e.onset) || !std::isfinite(e.span) ||
            !std::isfinite(e.available) || !std::isfinite(e.duration) || !std::isfinite(e.accent) ||
            e.onset < 0. || e.onset >= s.length || e.span <= 0. ||
            e.available <= 0. || e.available > e.span + 1e-9 ||
            e.duration <= 0. || e.duration > e.available + 1e-9 ||
            std::abs(e.span - (boundary - e.onset)) > 1e-8 ||
            e.degree < -(s.settings.range / 2) ||
            e.degree > -(s.settings.range / 2) + s.settings.range ||
            e.accent < 0. || e.accent > 1. ||
            e.group < 0 || e.group >= kMaxEvents)
            return false;
    }
    return true;
}

bool validPlan(const Score& s) {
    const auto& p = s.plan;
    if (!known(p.form) || !known(p.climax) || !known(p.closure) || !known(p.expectation) ||
        !validCurve(p.primary) || p.groups < 1 || p.groups > s.count || s.count > kMaxEvents ||
        p.skeletonCount < 0 || p.skeletonCount > s.count ||
        (p.skeletonCount && !validMelodicSkeleton(s)) ||
        (p.direction != 1 && p.direction != -1) ||
        !known(p.rhythm.character) || !known(p.rhythm.hierarchy) ||
        !(p.rhythm.metricStrength >= 0. && p.rhythm.metricStrength <= 1.) ||
        !(p.rhythm.complexity >= 0. && p.rhythm.complexity <= 1.))
        return false;
    for (double value : {p.peak, p.secondary, p.strength, p.fulfillment})
        if (!(value >= 0. && value <= 1.)) return false;
    for (const auto& curve : p.dimensions)
        if (!validCurve(curve)) return false;
    int first = 0;
    for (int k = 0; k < p.groups; ++k) {
        const auto& g = p.gestures[k];
        if (g.first != first || !g.size || first + g.size > s.count || !known(g.cell) ||
            g.source < -1 || g.source >= k || g.transforms >= 4096 ||
            std::abs(g.direction) != 1 || std::abs(g.expansion) != 1 ||
            g.target != s.events[first].degree)
            return false;
        if (first && s.events[first].group == s.events[first - 1].group) return false;
        for (int i = first; i < first + g.size; ++i)
            if (s.events[i].group != s.events[first].group) return false;
        first += g.size;
    }
    return first == s.count;
}

void inferRhythmPlan(Score& s) {
    auto& p = s.plan.rhythm;
    p = RhythmPlan{};
    p.complexity = unit((s.settings.complexity + 10.) / 20.);
    bool unequal = false;
    for (int i = 1; i < s.count; ++i)
        unequal |= std::abs(s.events[i].span - s.events[0].span) > 1e-8;
    if (unequal) {
        p.character = RhythmCharacter::Proportional;
        p.metricStrength = .7;
    }
}

void inferPlan(Score& s) {
    auto& p = s.plan;
    p = MotivePlan{};
    p.inferred = true;
    p.rhythm.complexity = unit((s.settings.complexity + 10.) / 20.);
    if (s.count < 1 || s.count > kMaxEvents) return;
    int peak = 0;
    for (int i = 0; i < s.count; ++i) {
        if (!i || s.events[i].group != s.events[i - 1].group) {
            GesturePlan& g = p.gestures[p.groups++];
            g.first = i;
            g.target = s.events[i].degree;
        }
        GesturePlan& g = p.gestures[p.groups - 1];
        ++g.size;
        g.direction = s.events[i].degree < g.target ? -1 : 1;
        if (std::abs(s.events[i].degree) > std::abs(s.events[peak].degree))
            peak = i;
    }
    p.form = p.groups == 1 ? Form::A : p.groups == 2 ? Form::AB : Form::Continuous;
    p.peak = s.events[peak].onset / s.length;
    p.direction = s.events[peak].degree < 0 ? -1 : 1;
    p.strength = .5;
    p.closure = s.events[s.count - 1].degree == 0 ? Closure::Complete : Closure::Open;
    if (s.count > 1 && s.events[peak].degree) {
        p.climax = !peak ? Climax::Initial : peak == s.count - 1 ? Climax::Terminal : Climax::Distributed;
        p.primary.family = !peak ? Trajectory::Descending :
            peak == s.count - 1 ? Trajectory::Ascending : Trajectory::Arch;
        p.primary.values[0] = realized(s, 0, Register);
        if (peak && peak < s.count - 1) {
            p.primary.count = 3;
            p.primary.times[1] = p.peak;
            p.primary.times[2] = 1.;
            p.primary.values[1] = realized(s, peak, Register);
        }
        p.primary.values[p.primary.count - 1] = realized(s, s.count - 1, Register);
        p.dimensions[Register] = p.primary;
    }
    inferRhythmPlan(s);
}

bool structural(const Score& s, int i) {
    if (!i || i == s.count - 1 || s.events[i].group != s.events[i - 1].group)
        return true;
    const auto& p = s.plan;
    if (p.climax == Climax::Absent) return false;
    auto nearest = [&](double t) {
        double beat = t * s.length;
        return beat >= .5 * (s.events[i - 1].onset + s.events[i].onset) &&
               beat < .5 * (s.events[i].onset + s.events[i + 1].onset);
    };
    return nearest(p.peak) || ((p.climax == Climax::Secondary || p.climax == Climax::Multiple) &&
                               nearest(p.secondary));
}

bool validMelodicSkeleton(const Score& score) {
    const auto& plan = score.plan;
    if (plan.skeletonCount < 1 || plan.skeletonCount > score.count)
        return false;
    int previous = -1;
    for (int i = 0; i < plan.skeletonCount; ++i) {
        const auto& note = plan.skeleton[i];
        if (note.attack >= score.count || note.attack <= previous ||
            note.gesture < 0 || note.gesture >= kMaxEvents ||
            note.function >= StructuralFunction::Count ||
            !std::isfinite(note.position) || note.position < 0.f || note.position > 1.f ||
            !std::isfinite(note.importance) || note.importance <= 0.f ||
            note.importance > 1.f)
            return false;
        previous = note.attack;
    }
    return plan.skeleton[0].attack == 0;
}

bool buildMelodicSkeleton(Score& score, bool inferred) {
    if (score.count < 1 || score.count > kMaxEvents ||
        score.plan.groups < 1 || score.plan.groups > score.count)
        return false;
    std::array<StructuralFunction, kMaxEvents> functions{};
    std::array<float, kMaxEvents> importance{};
    std::array<bool, kMaxEvents> included{};
    functions.fill(StructuralFunction::GestureLandmark);
    auto mark = [&](int attack, StructuralFunction function, float weight) {
        if (attack < 0 || attack >= score.count) return;
        if (!included[attack] || weight > importance[attack]) {
            included[attack] = true;
            functions[attack] = function;
            importance[attack] = weight;
        }
    };

    mark(0, StructuralFunction::Anchor, 1.f);
    for (int group = 0; group < score.plan.groups; ++group) {
        const auto& gesture = score.plan.gestures[group];
        mark(gesture.first, group == 0 ? StructuralFunction::Anchor :
             StructuralFunction::GestureBeginning, .82f);
        mark(gesture.first + gesture.size - 1, StructuralFunction::Destination, .68f);
    }
    for (int attack = 1; attack < score.count; ++attack)
        if (std::abs(score.events[attack].degree - score.events[attack - 1].degree) >= 4)
            mark(attack, StructuralFunction::CharacteristicInterval, .62f);

    auto nearestAttack = [&](double position) {
        const double beat = position * score.length;
        int nearest = 0;
        double error = std::abs(score.events[0].onset - beat);
        for (int i = 1; i < score.count; ++i) {
            const double candidate = std::abs(score.events[i].onset - beat);
            if (candidate < error) {
                nearest = i;
                error = candidate;
            }
        }
        return nearest;
    };
    if (score.count > 1)
        mark(nearestAttack(score.plan.peak), StructuralFunction::PrincipalArrival, .94f);
    if (score.plan.climax == Climax::Secondary || score.plan.climax == Climax::Multiple)
        mark(nearestAttack(score.plan.secondary), StructuralFunction::LocalClimax, .76f);
    const int last = score.count - 1;
    mark(last, score.plan.closure == Closure::Complete ||
         score.plan.closure == Closure::Motivic ? StructuralFunction::Resolution :
         StructuralFunction::Destination, .88f);

    auto& plan = score.plan;
    plan.skeletonCount = 0;
    plan.skeletonInferred = inferred;
    for (int attack = 0; attack < score.count; ++attack) {
        if (!included[attack]) continue;
        if (plan.skeletonCount >= kMaxEvents) return false;
        auto& note = plan.skeleton[plan.skeletonCount++];
        note.attack = std::uint16_t(attack);
        note.gesture = std::int16_t(score.events[attack].group);
        note.degree = std::int8_t(score.events[attack].degree);
        note.function = functions[attack];
        note.position = float(score.events[attack].onset / score.length);
        note.importance = importance[attack];
    }
    return validMelodicSkeleton(score);
}

double realized(const Score& s, int i, Dimension dimension) {
    const Event& e = s.events[i];
    const Event& prev = s.events[std::max(0, i - 1)];
    const int step = e.degree - prev.degree;
    const int before = i >= 2 ? prev.degree - s.events[i - 2].degree : 0;
    switch (dimension) {
    case Register: return unit(std::abs(e.degree) / double((s.settings.range + 1) / 2));
    case Harmony: return unit(.7 * harmonic(s.mode, 0, e.degree) + .3 * harmonic(s.mode, prev.degree, e.degree));
    case Interval: return unit(std::abs(step) / 4.);
    case Density: return unit(s.length / (2. * s.count * e.span));
    case Rhythm: return 1. - std::min(prev.span, e.span) / std::max(prev.span, e.span);
    case Accent: return e.accent;
    case Surprise:
        if (std::abs(before) >= 3) return step * before < 0 && std::abs(step) <= 2 ? 0. : 1.;
        return unit((step * before < 0 ? .4 : 0.) + std::abs(step - before) / 6.);
    case Instability:
        if (i < 2) return 0.;
        return unit(.5 * std::abs(step - before) / 4. + .5 * realized(s, i, Rhythm));
    default: return 0.;
    }
}

Engine::Engine(std::uint32_t seed)
    : scratch(new Score), trial(new Score),
      workspace(composer::createWorkspace(), composer::destroyWorkspace) {
    rng.state = seed ? seed : 1;
    (void)pitchTable();
}

namespace {

} // namespace

double compositionQuality(const Score& s) {
    return composer::melodicQuality(s);
}

Distance perceptualDistance(const Score& s, const Score& base) {
    Distance distance;
    int anchor = 0, referenceAnchor = 0, j = 0;
    const auto& pitch = pitchTable().pitch;
    for (int i = 0; i < s.count; ++i) {
        const Event& e = s.events[i];
        while (j + 1 < base.count && e.onset >= .5 * (base.events[j].onset + base.events[j + 1].onset))
            ++j;
        const Event& ref = base.events[j];
        const double delta = pitch[s.mode][e.degree + 32] - pitch[base.mode][ref.degree + 32];
        distance.note += unit(2. * std::abs(delta));
        distance.note += .45 * std::abs(e.span - ref.span) / std::max(e.span, ref.span);
        distance.note += .35 * unit(std::abs(e.onset - ref.onset) / ref.span);
        distance.note += .25 * std::abs(e.accent - ref.accent);
        if (i && e.group != s.events[i - 1].group)
            anchor = i;
        while (referenceAnchor < j && base.events[referenceAnchor].group != ref.group)
            ++referenceAnchor;
        if (i && j) {
            int step = e.degree - s.events[i - 1].degree;
            int original = ref.degree - base.events[j - 1].degree;
            distance.note += .35 * unit(std::abs(step - original) / 3.) + .2 * (step * original < 0);
            distance.gesture += .35 * unit(std::abs(std::abs(step) - std::abs(original)) / 3.);
            distance.gesture += .25 * std::abs(realized(s, i, Rhythm) - realized(base, j, Rhythm));
            if (i >= 2 && j >= 2) {
                int before = s.events[i - 1].degree - s.events[i - 2].degree;
                int other = base.events[j - 1].degree - base.events[j - 2].degree;
                distance.gesture += .2 * ((step * before < 0) != (original * other < 0));
                distance.gesture += .15 * ((std::abs(step) > std::abs(before)) !=
                                           (std::abs(original) > std::abs(other)));
            }
        }
        distance.gesture += .2 * std::abs(harmonic(s.mode, s.events[anchor].degree, e.degree)
                             - harmonic(base.mode, base.events[referenceAnchor].degree, ref.degree));
        distance.gesture += .3 * ((i == anchor) != (j == referenceAnchor));
        distance.gesture += .25 * unit(std::abs((e.degree - s.events[anchor].degree)
                               - (ref.degree - base.events[referenceAnchor].degree)) / 4.);
    }
    distance.note = unit(distance.note / (1.65 * s.count) + std::abs(s.count - base.count) / double(s.count + base.count));
    distance.gesture = unit(distance.gesture / s.count);
    const auto& a = s.plan;
    const auto& b = base.plan;
    double intent = 0., sound = 0.;
    int u = 0, v = 0;
    for (int sample = 0; sample < 16; ++sample) {
        const double t = (sample + .5) / 16.;
        while (u + 1 < s.count && s.events[u + 1].onset <= t * s.length) ++u;
        while (v + 1 < base.count && base.events[v + 1].onset <= t * base.length) ++v;
        intent += std::abs(a.primary.at(t) - b.primary.at(t));
        for (int d = 0; d < Dimensions; ++d) {
            intent += std::abs(a.dimensions[d].at(t) - b.dimensions[d].at(t)) / Dimensions;
            sound += std::abs(realized(s, u, Dimension(d)) - realized(base, v, Dimension(d))) / Dimensions;
        }
    }
    intent = intent / 32. + .12 * (a.form != b.form) + .1 * (a.closure != b.closure)
        + .08 * std::abs(a.strength - b.strength) + .1 * (a.climax != b.climax) + .1 * std::abs(a.peak - b.peak);
    double audible = unit(sound / 8. + .18 * (s.mode != base.mode));
    distance.motive = unit(.48 * audible + .52 * intent * unit(4. * audible + distance.gesture));
    const auto rhythmic = rhythm::measure(s, false);
    const auto referenceRhythmic = rhythm::measure(base, false);
    const double rhythmDifference = (
        unit(std::abs(rhythmic.proportional - referenceRhythmic.proportional) / 5.) +
        std::abs(rhythmic.syncopation - referenceRhythmic.syncopation) +
        std::abs(rhythmic.transformedRecurrence - referenceRhythmic.transformedRecurrence) +
        std::abs(rhythmic.pulseClarity - referenceRhythmic.pulseClarity)) / 4.;
    distance.gesture = unit(distance.gesture + .06 * rhythmDifference);
    distance.motive = unit(distance.motive + .04 * rhythmDifference);
    if (validExpression(s) && validExpression(base)) {
        double expression = 0.;
        for (int i = 0; i < 16; ++i) {
            double beat = (i + .5) * s.length / 16.;
            auto aValue = evaluateExpression(s.expression, beat, 120.);
            auto bValue = evaluateExpression(base.expression, beat, 120.);
            expression += std::abs(aValue.voltage - bValue.voltage);
        }
        distance.gesture = unit(distance.gesture + .08 * expression / 48.);
    }
    if (validPerformance(s) && validPerformance(base)) {
        double interpretation = 0.;
        int reference = 0;
        for (int i = 0; i < s.count; ++i) {
            while (reference + 1 < base.count &&
                   base.events[reference + 1].onset <= s.events[i].onset)
                ++reference;
            interpretation += .5 * std::min(1., std::abs(
                (s.interpretation.events[i].onset - s.events[i].onset) -
                (base.interpretation.events[reference].onset - base.events[reference].onset)) /
                std::max(.0625, s.events[i].span));
            interpretation += .5 * (s.interpretation.events[i].articulation !=
                                      base.interpretation.events[reference].articulation);
        }
        distance.gesture = unit(distance.gesture + .05 * interpretation / s.count);
    }
    return distance;
}

void Engine::compose(Score& score, const Settings& settings,
                     const Score* metricReference, int attempts) {
    // R6: each attempt is a complete composition; the most melodically coherent one is kept.
    // A single proposal inside the PLAY search is scored by the outer selector instead.
    Score& candidate = *scratch;
    double best = -1e9;
    bool found = false;
    for (int attempt = 0; attempt < std::max(1, attempts) + 2 && !(found && attempt >= attempts); ++attempt) {
        Settings attempted = settings;
        if (attempt >= std::max(1, attempts)) {
            // Last resort after failed candidates: the simplest metrically placed realization.
            attempted.character.space = 0.;
            attempted.character.metricAttachment = 1.;
        }
        try {
            composer::compose(candidate, attempted, rng, metricReference, *workspace);
        }
        catch (const std::exception&) {
            continue;
        }
        candidate.settings = settings;
        const double quality = attempts == 1 ? 0. :
            composer::melodicQuality(candidate) + .05 * rng.unit();
        if (!found || quality > best) {
            best = quality;
            score = candidate;
            found = true;
        }
    }
    if (!found)
        throw std::logic_error("Motive could not compose a valid motive");
    generatePerformance(score, rng);
    generateExpression(score, rng);
    if (!constrainPerformanceToWrittenPassages(score))
        throw std::logic_error("Motive could not fit expressive timing around written rests");
}

void Engine::reset(const Settings& settings) {
    stop();
    baselineReady = false;
    compose(base, settings);
}

void Engine::commit(const Score& score) {
    stop();
    baselineReady = false;
    base = score;
    if (base.budget.realized == 0) {
        base.budget = densityBudget(base.settings.density, base.length);
        base.budget.minimum = std::min(base.budget.minimum, base.count);
        base.budget.maximum = std::max(base.budget.maximum, base.count);
        base.budget.realized = base.count;
    }
    if (!validPlan(base)) inferPlan(base);
    if (!validMelodicSkeleton(base) && !buildMelodicSkeleton(base, true))
        throw std::invalid_argument("Motive cannot construct its melodic skeleton");
    if (!(base.written.count ? compileWrittenTimeline(base) : writtenFromLegacy(base)))
        throw std::invalid_argument("Motive cannot commit an invalid written timeline");
    if (!(base.metric.count ? validMetricStructure(base) : buildMetricStructure(base, true)) ||
        !(base.gestural.count ? validGesturalStructure(base) : buildGesturalStructure(base, true)))
        throw std::invalid_argument("Motive cannot commit invalid rhythmic hierarchies");
    if (!validPerformance(base)) {
        Rng reconstruction;
        generatePerformance(base, reconstruction);
    }
    if (!constrainPerformanceToWrittenPassages(base))
        throw std::invalid_argument("Motive cannot fit performance timing around written rests");
    if (!validExpression(base)) {
        Rng reconstruction;
        generateExpression(base, reconstruction);
    }
    performance = base;
}

void Engine::start(double variation, double bpm) {
    variation = std::isfinite(variation) ? clamp(variation, 0., 1.) : 0.;
    if (variation == 0.) performance = base;
    int mode = base.mode;
    // Bound work by musical size, never elapsed wall time or trigger history.
    const bool dense = base.budget.maximum > 16 || base.count > 16;
    variationReport = VariationReport();
    if (variation == 0.) identityCorrespondence(base.count, variationReport.correspondence);

    if (variation > .5) {
        double amount = (variation - .5) * 2.;
        if (rng.unit() < amount) {
            int reach = amount >= .8 ? 7 : std::max(1, int(std::ceil(amount * 7.)));
            int delta = 1 + int(rng.bounded(reach));
            int direction = rng.bounded(2) ? 1 : -1;
            mode = (base.mode + direction * delta + 16) % 8;
        }
    }
    if (variation == 1.) {
        Settings settings = base.settings;
        settings.mode = mode;
        compose(performance, settings, &base, dense ? 2 : 3);
        performance.settings = base.settings;
        alignAttacks(base, performance, variationReport.correspondence);
        variationReport.selected = variationReport.realized = VariationStrategy::Independent;
        variationReport.operations = 1u << int(VariationOperation::Independent);
        variationReport.candidates = 1;
        variationReport.distance = variationDistance(base, performance, variationReport.correspondence);
    }
    else if (variation > 0.) {
        if (!baselineReady) {
            measureVariationBaseline(base, baseline);
            baselineReady = true;
        }
        const int candidates = dense ? 2 : 4;
        double bestCost = 1e9;
        std::uint32_t excluded = 0;
        VariationCorrespondence correspondence;
        Score& candidate = *trial;
        for (int attempt = 0; attempt < candidates; ++attempt) {
            VariationStrategy strategy = chooseVariationStrategy(base, variation, rng, excluded, &baseline.material);
            // Diversify the candidate pool: a strategy is tried at most once per start.
            if (strategy != VariationStrategy::Interpretive)
                excluded |= 1u << int(strategy);
            std::uint32_t operations = 0;
            bool fallback = false;
            VariationStrategy applied = strategy;
            if (strategy == VariationStrategy::Independent) {
                // Independent recomposition is weighted in smoothly toward +10 V; it keeps the
                // committed metric tree and Settings but builds new material.
                Settings settings = base.settings;
                settings.mode = mode;
                compose(candidate, settings, &base, dense ? 1 : 3);
                candidate.settings = base.settings;
                alignAttacks(base, candidate, correspondence);
                operations = 1u << int(VariationOperation::Independent);
            }
            else {
                candidate = base;
                candidate.mode = mode;
                if (!transformComposition(base, candidate, strategy, variation, rng, correspondence,
                                          operations, &baseline.material)) {
                    candidate = base;
                    candidate.mode = mode;
                    identityCorrespondence(base.count, correspondence);
                    operations = 0;
                    fallback = true;
                }
                if (fallback) applied = VariationStrategy::Interpretive;
                varyPerformance(candidate, base, rng, variation, &correspondence,
                                applied == VariationStrategy::Interpretive);
                varyExpression(candidate, base, rng, variation, &correspondence);
                operations |= 1u << int(VariationOperation::Interpretation);
                if (applied == VariationStrategy::Articulative) {
                    transformArticulation(candidate, rng, variation);
                    operations |= 1u << int(VariationOperation::Articulation);
                }
                if (applied != VariationStrategy::Interpretive)
                    balanceArticulation(candidate, base, correspondence, rng, variation);
            }
            if (candidate.written.count > candidate.count && applied != VariationStrategy::Independent &&
                !constrainPerformanceToWrittenPassages(candidate))
                continue;
            if (!validPerformance(candidate) || !validExpression(candidate))
                continue;
            const VariationDistance distance = variationDistance(base, candidate, correspondence);
            const double cost = variationCost(candidate, applied, variation, distance, baseline) +
                                .02 * rng.unit();
            ++variationReport.candidates;
            if (cost < bestCost || (cost < bestCost + .04 && rng.unit() < .3)) {
                bestCost = std::min(bestCost, cost);
                performance = candidate;
                variationReport.selected = strategy;
                variationReport.fallback = fallback;
                variationReport.operations = operations;
                variationReport.cost = cost;
                variationReport.distance = distance;
                variationReport.correspondence = correspondence;
            }
        }
        if (!variationReport.candidates) {
            // Every candidate failed its constraints: perform the committed composition with a
            // fresh, lightly varied interpretation rather than stopping playback.
            performance = base;
            performance.mode = mode;
            identityCorrespondence(base.count, correspondence);
            varyPerformance(performance, base, rng, variation, &correspondence, true);
            varyExpression(performance, base, rng, variation, &correspondence);
            variationReport.selected = VariationStrategy::Interpretive;
            variationReport.fallback = true;
            variationReport.correspondence = correspondence;
            variationReport.operations = 1u << int(VariationOperation::Interpretation);
            variationReport.distance = variationDistance(base, performance, correspondence);
        }
        variationReport.realized = realizedStrategy(base, performance, variationReport.correspondence);
    }
    const bool hasRest = performance.written.count > performance.count;
    double rubato = clamp(rendering.rubato, 0., 2.);
    if (rubato != 1.) {
        for (int i = 0; i < performance.count; ++i) {
            double change = performedSpan(performance, i) - performance.events[i].span;
            if (change < 0.)
                rubato = std::min(rubato, std::max(0.,
                    (performance.events[i].span - 1. / 16.) / -change));
        }
        for (int i = 0; i < performance.count; ++i) {
            double written = performance.events[i].onset;
            auto& onset = performance.interpretation.events[i].onset;
            onset = written + rubato * (onset - written);
        }
    }
    if (hasRest && !constrainPerformanceToWrittenPassages(performance))
        throw std::logic_error("Motive rubato could not preserve written rests");
    for (int i = 0; i < performance.count; ++i) {
        const int writtenIndex = performance.written.attackToWritten[i];
        const int nextWritten = writtenIndex + 1;
        followedByRest[i] = nextWritten < performance.written.count &&
            performance.written.events[nextWritten].kind == WrittenEventKind::Rest;
        noteEnd[i] = performedNoteEnd(performance, i);
    }
    playing = true;
    gate = false;
    noteOn = false;
    end = false;
    resting = false;
    position = 0.;
    positionError = 0.;
    nextEvent = 0;
    gateEnd = 0.;
    dynamicsFrom = dynamics;
    transitionElapsed = 0.;
    transitioning = true;
    resetDetail = true;
    render(std::isfinite(bpm) && bpm > 0. ? bpm : 120.);
}

double velocityForNote(const Score& score, int index, double bpm, const RenderingSettings& rendering) {
    const auto& event = score.events[index];
    const auto expression = evaluateExpression(score.expression, event.onset, bpm);
    const auto& played = score.interpretation.events[index];
    double emphasis = 0.;
    switch (score.expression.accents[index].emphasis) {
    case Emphasis::Light: emphasis = 5.; break;
    case Emphasis::Accent: emphasis = 17.; break;
    case Emphasis::Strong: emphasis = 27.; break;
    case Emphasis::Marcato: emphasis = 38.; break;
    case Emphasis::Withdrawal: emphasis = -16.; break;
    default: break;
    }
    double deviation = 5. * (kMotiveDepth * expression.motive +
                             kGestureDepth * expression.gesture) +
                       4. * (played.importance - .4) + emphasis;
    return 10. * clamp(rendering.velocityCenter + rendering.velocityDepth * deviation, 1., 127.) / 127.;
}

void Engine::render(double bpm) {
    noteOn = false;
    if (position + 1e-10 >= performance.length) {
        playing = false;
        gate = false;
        end = true;
        resting = false;
        return;
    }
    while (nextEvent < performance.count &&
           performance.interpretation.events[nextEvent].onset <= position + 1e-10) {
        const int index = nextEvent++;
        const Event& event = performance.events[index];
        pitch = pitchTable().pitch[performance.mode][event.degree + 32];
        accent = event.accent;
        velocity = velocityForNote(performance, index, bpm, rendering);
        gateSeparation = clamp(rendering.gateSeparation, 0., 2.);
        minimumGapSeconds = clamp(rendering.minimumGapSeconds, .001, .1);
        forceRetrigger = rendering.forceRetrigger;
        gateEnd = noteEnd[index];
        gate = true;
        noteOn = true;
    }
    if (gate && nextEvent > 0) {
        const auto& event = performance.interpretation.events[nextEvent - 1];
        const int index = nextEvent - 1;
        double span = gateEnd - event.onset;
        double gap = event.articulation == Articulation::Staccato ?
            event.gapFraction * span :
            std::min(event.gapFraction * span,
                     event.gapSeconds * bpm / 60.);
        gap *= gateSeparation;
        bool repeated = nextEvent < performance.count &&
                        performance.events[index].degree == performance.events[nextEvent].degree;
        if (!followedByRest[index] && nextEvent < performance.count &&
            (gap > 0. || repeated || forceRetrigger))
            gap = std::max(gap, minimumGapSeconds * bpm / 60.);
        gap = std::min(gap, .8 * span);
        if (position + 1e-10 >= gateEnd - gap)
            gate = false;
    }
    resting = nextEvent > 0 && followedByRest[nextEvent - 1] &&
              position + 1e-10 >= gateEnd;
}

double Engine::scorePosition() const {
    if (nextEvent <= 0 || performance.count <= 0) return 0.;
    if (position >= performance.length) return performance.length;
    const int index = nextEvent - 1;
    if (followedByRest[index]) {
        if (position >= noteEnd[index])
            return position;
        const double onset = performance.interpretation.events[index].onset;
        const auto& written = performance.events[index];
        return written.onset + written.duration *
            clamp((position - onset) / (noteEnd[index] - onset), 0., 1.);
    }
    return performanceScoreTime(performance, index, position);
}

void Engine::advance(double bpm, double sampleRate) {
    noteOn = false;
    end = false;
    if (!std::isfinite(bpm) || !std::isfinite(sampleRate) || bpm <= 0. || sampleRate <= 0.)
        return;
    const bool wasPlaying = playing;
    if (playing) {
        double increment = bpm / (60. * sampleRate) - positionError;
        double next = position + increment;
        positionError = (next - position) - increment;
        position = next;
        render(bpm);
    }
    if (wasPlaying || transitioning) {
        if (resetDetail) {
            detailBpm = bpm;
            resetDetail = false;
        }
        else
            detailBpm += (bpm - detailBpm) * std::min(1., 1. / (.01 * sampleRate));
        const double alpha = std::min(1., 1. / (.01 * sampleRate));
        auto smooth = [alpha](double& current, double target) {
            current += alpha * (target - current);
        };
        smooth(smoothedRendering.dynamicsDepth, rendering.dynamicsDepth);
        smooth(smoothedRendering.accentStrength, rendering.accentStrength);
        smooth(smoothedRendering.accentWidth, rendering.accentWidth);
        smooth(smoothedRendering.marcatoStrength, rendering.marcatoStrength);
        smooth(smoothedRendering.motiveDepth, rendering.motiveDepth);
        smooth(smoothedRendering.gestureDepth, rendering.gestureDepth);
        const auto value = evaluateExpression(performance.expression, scorePosition(), detailBpm,
                                              smoothedRendering.accentWidth,
                                              smoothedRendering.marcatoStrength);
        double target = kDynamicsCenter + smoothedRendering.dynamicsDepth *
            (kMotiveDepth * smoothedRendering.motiveDepth * value.motive +
             kGestureDepth * smoothedRendering.gestureDepth * value.gesture +
             performance.expression.accentDepth * smoothedRendering.accentStrength * value.accent);
        target = clamp(target, kDynamicsMinimum,
            performance.expression.accentDepth > kExpressiveAccentDepth ?
            kR3DynamicsMaximum : kDynamicsMaximum);
        double nextDynamics = target;
        if (transitioning) {
            transitionElapsed = std::min(kDynamicsTransitionSeconds, transitionElapsed + 1. / sampleRate);
            double x = transitionElapsed / kDynamicsTransitionSeconds;
            double blend = x * x * (3. - 2. * x);
            nextDynamics = dynamicsFrom + blend * (target - dynamicsFrom);
            transitioning = transitionElapsed < kDynamicsTransitionSeconds;
        }
        if (performance.expression.accentDepth > kExpressiveAccentDepth) {
            const double maxChange = 400. / sampleRate;
            dynamics += clamp(nextDynamics - dynamics, -maxChange, maxChange);
        }
        else
            dynamics = nextDynamics;
    }
}

void Engine::stop() {
    playing = false;
    gate = false;
    noteOn = false;
    end = false;
    resting = false;
    position = 0.;
    positionError = 0.;
    transitioning = false;
    resetDetail = false;
}

}
