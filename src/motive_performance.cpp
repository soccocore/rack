#include "motive.hpp"
#include "motive_rhythm.hpp"

#include <algorithm>
#include <cmath>

namespace motive {
namespace {

constexpr double kMinimumSpan = 1. / 16.;
constexpr double kMaximumTimingDeviation = .15;
constexpr double kRearticulationMinSeconds = .015;
constexpr double kRearticulationMaxSeconds = .045;
constexpr double kPortatoMinSeconds = .040;
constexpr double kPortatoMaxSeconds = .120;
constexpr double kRearticulationMinFraction = .08;
constexpr double kRearticulationMaxFraction = .20;
constexpr double kPortatoMinFraction = .20;
constexpr double kPortatoMaxFraction = .40;
constexpr double kStaccatoMinFraction = .45;
constexpr double kStaccatoMaxFraction = .70;
constexpr double kGestureTimingWeight = .24;
constexpr double kMotiveTimingWeight = .20;
constexpr double kDynamicTimingWeight = .70;
constexpr double kAgogicTimingWeight = .24;

double clampValue(double x, double low, double high) {
    return std::max(low, std::min(high, x));
}

float character(double value) {
    return float(clampValue(value, 0., 1.));
}

// The sum of clamped spans is monotone and piecewise linear. Solve on the
// current linear segment, retaining a bracket for flat or crossed segments.
double fitScale(int first, int end, const double* proposed, const double* minimum,
                const double* maximum, double length) {
    double low = 0., high = 4., factor = 1.;
    for (int pass = 0; pass < 52; ++pass) {
        double total = 0., slope = 0.;
        for (int i = first; i < end; ++i) {
            const double span = proposed[i] * factor;
            total += clampValue(span, minimum[i], maximum[i]);
            if (span > minimum[i] && span < maximum[i]) slope += proposed[i];
        }
        const double error = length - total;
        if (std::abs(error) < 1e-13) return factor;
        if (error > 0.) low = factor;
        else high = factor;
        const double next = pass < 4 && slope > 0. ? factor + error / slope : 0.;
        factor = next > low && next < high ? next : .5 * (low + high);
    }
    return factor;
}

bool sameEvent(const PerformanceEvent& a, const PerformanceEvent& b) {
    return a.onset == b.onset && a.importance == b.importance &&
           a.harmonicTension == b.harmonicTension && a.modalHeight == b.modalHeight &&
           a.structuralHeight == b.structuralHeight && a.localHeight == b.localHeight &&
           a.gapSeconds == b.gapSeconds &&
           a.gapFraction == b.gapFraction && a.articulation == b.articulation;
}

}

bool operator==(const PerformancePlan& a, const PerformancePlan& b) {
    if (a.count != b.count || a.groups != b.groups ||
        a.motivePhrasing != b.motivePhrasing || a.gesturePhrasing != b.gesturePhrasing ||
        a.durationContrast != b.durationContrast || a.harmonicEmphasis != b.harmonicEmphasis ||
        a.agogicEmphasis != b.agogicEmphasis || a.punctuation != b.punctuation ||
        a.repeatedNotes != b.repeatedNotes || a.timingStrength != b.timingStrength ||
        a.connectedness != b.connectedness || a.dynamicTiming != b.dynamicTiming ||
        a.expectation != b.expectation || a.accentStrength != b.accentStrength ||
        a.timingRelation != b.timingRelation) return false;
    for (int i = 0; i < a.groups; ++i)
        if (a.gestures[i] != b.gestures[i]) return false;
    for (int i = 0; i < a.count; ++i)
        if (!sameEvent(a.events[i], b.events[i])) return false;
    return true;
}

double performedSpan(const Score& score, int index) {
    return (index + 1 < score.count ? score.interpretation.events[index + 1].onset : score.length) -
           score.interpretation.events[index].onset;
}

double performedNoteEnd(const Score& score, int index) {
    if (score.written.count) {
        const int nextWritten = score.written.attackToWritten[index] + 1;
        if (nextWritten < score.written.count &&
            score.written.events[nextWritten].kind == WrittenEventKind::Rest)
            return score.written.events[nextWritten].onset.beats();
    }
    return index + 1 < score.count ? score.interpretation.events[index + 1].onset : score.length;
}

double performanceScoreTime(const Score& score, int index, double performedBeat) {
    if (index < 0 || index >= score.count) return clampValue(performedBeat, 0., score.length);
    const auto& written = score.events[index];
    double fraction = (performedBeat - score.interpretation.events[index].onset) /
                      performedSpan(score, index);
    return written.onset + clampValue(fraction, 0., 1.) * written.span;
}

bool validPerformance(const Score& score) {
    const auto& p = score.interpretation;
    if (p.count != score.count || p.groups != score.plan.groups || p.count < 1 ||
        p.count > kMaxEvents || p.groups < 1 || p.groups > p.count || p.timingRelation > 4)
        return false;
    const float values[] = {p.motivePhrasing, p.gesturePhrasing, p.durationContrast,
        p.harmonicEmphasis, p.agogicEmphasis, p.punctuation, p.repeatedNotes,
        p.timingStrength, p.connectedness, p.dynamicTiming, p.expectation, p.accentStrength};
    for (float value : values)
        if (!std::isfinite(value) || value < 0.f || value > 1.f) return false;
    if (p.events[0].onset != 0.) return false;
    for (int i = 0; i < p.groups; ++i)
        if (p.gestures[i] >= Articulation::Count) return false;
    for (int i = 0; i < p.count; ++i) {
        const auto& e = p.events[i];
        double span = performedSpan(score, i);
        if (!std::isfinite(e.onset) || !std::isfinite(span) ||
            span < kMinimumSpan - 1e-8 || e.onset < 0. || e.onset >= score.length ||
            !std::isfinite(e.importance) || e.importance < 0.f || e.importance > 1.f ||
            !std::isfinite(e.harmonicTension) || e.harmonicTension < 0.f || e.harmonicTension > 1.f ||
            !std::isfinite(e.modalHeight) || e.modalHeight < 0.f || e.modalHeight > 64.f ||
            !std::isfinite(e.structuralHeight) || e.structuralHeight < 0.f || e.structuralHeight > 64.f ||
            !std::isfinite(e.localHeight) || e.localHeight < 0.f || e.localHeight > 64.f ||
            !std::isfinite(e.gapSeconds) || e.gapSeconds < 0.f || e.gapSeconds > .120001f ||
            !std::isfinite(e.gapFraction) || e.gapFraction < 0.f || e.gapFraction > .700001f ||
            e.articulation >= Articulation::Count) return false;
        if (e.articulation == Articulation::Legato && (e.gapSeconds != 0.f || e.gapFraction != 0.f))
            return false;
        if (e.articulation == Articulation::Rearticulated &&
            (e.gapSeconds <= 0.f || e.gapFraction <= 0.f || e.gapFraction > .200001f)) return false;
        if (e.articulation == Articulation::Portato &&
            (e.gapSeconds <= 0.f || e.gapFraction <= 0.f || e.gapFraction > .400001f)) return false;
        if (e.articulation == Articulation::Staccato &&
            (e.gapSeconds != 0.f || e.gapFraction < .399999f)) return false;
    }
    return score.count != 1 || p.events[0].articulation == Articulation::Legato;
}

bool constrainPerformanceToWrittenPassages(Score& score) {
    if (!score.written.count)
        return true;
    bool hasRest = false;
    for (int i = 0; i < score.written.count; ++i)
        hasRest |= score.written.events[i].kind == WrittenEventKind::Rest;
    if (!hasRest)
        return true;
    if (!validWrittenTimeline(score) || score.interpretation.count != score.count ||
        !validPerformance(score))
        return false;

    std::array<double, kMaxEvents> proposed{};
    for (int i = 0; i < score.count; ++i)
        proposed[i] = score.interpretation.events[i].onset;

    for (int first = 0; first < score.count;) {
        int last = first;
        while (last + 1 < score.count) {
            const int written = score.written.attackToWritten[last];
            const int nextWritten = written + 1;
            if (nextWritten < score.written.count &&
                score.written.events[nextWritten].kind == WrittenEventKind::Rest)
                break;
            ++last;
        }

        const int written = score.written.attackToWritten[last];
        const int nextWritten = written + 1;
        const double begin = score.events[first].onset;
        const double end = nextWritten < score.written.count &&
                           score.written.events[nextWritten].kind == WrittenEventKind::Rest
            ? score.written.events[nextWritten].onset.beats()
            : last + 1 < score.count ? score.events[last + 1].onset : score.length;
        const double passage = end - begin;
        if (!std::isfinite(passage) || passage <= 0.)
            return false;

        std::array<double, kMaxEvents> minimum{}, maximum{};
        double lowTotal = 0., highTotal = 0.;
        for (int i = first; i <= last; ++i) {
            const double writtenDuration = score.events[i].duration;
            if (!std::isfinite(writtenDuration) || writtenDuration <= 0.)
                return false;
            minimum[i] = std::max(kMinimumSpan, writtenDuration * (1. - kMaximumTimingDeviation));
            maximum[i] = writtenDuration * (1. + kMaximumTimingDeviation);
            if (minimum[i] > maximum[i])
                return false;
            lowTotal += minimum[i];
            highTotal += maximum[i];
            if (i < last && (!std::isfinite(proposed[i + 1] - proposed[i]) ||
                             proposed[i + 1] <= proposed[i]))
                return false;
        }
        if (passage < lowTotal - 1e-8 || passage > highTotal + 1e-8)
            return false;

        bool alreadyFitted = std::abs(proposed[first] - begin) <= 1e-12;
        for (int i = first; alreadyFitted && i <= last; ++i) {
            const double duration = i < last ? proposed[i + 1] - proposed[i] :
                                               end - proposed[i];
            alreadyFitted = std::isfinite(duration) &&
                            duration >= minimum[i] - 1e-12 &&
                            duration <= maximum[i] + 1e-12;
        }
        if (alreadyFitted) {
            first = last + 1;
            continue;
        }

        for (int i = first; i < last; ++i) proposed[i] = proposed[i + 1] - proposed[i];
        proposed[last] = score.events[last].duration;
        const double factor = fitScale(first, last + 1, proposed.data(), minimum.data(),
                                       maximum.data(), passage);
        double cursor = begin;
        for (int i = first; i <= last; ++i) {
            score.interpretation.events[i].onset = cursor;
            cursor += clampValue(proposed[i] * factor, minimum[i], maximum[i]);
        }
        first = last + 1;
    }
    return validPerformance(score);
}

void generatePerformance(Score& score, Rng& rng) {
    auto& p = score.interpretation;
    p = PerformancePlan{};
    p.count = score.count;
    p.groups = score.plan.groups;
    double lyric = rng.unit(), energy = rng.unit(), drama = rng.unit();
    double coherence = .15 * rng.unit();
    p.motivePhrasing = character(.2 + .45 * lyric + .2 * drama + coherence);
    p.gesturePhrasing = character(.25 + .3 * lyric + .25 * energy + .2 * drama);
    p.durationContrast = character(.15 + .55 * energy + .2 * drama);
    p.harmonicEmphasis = character((.2 + .35 * lyric + .35 * drama) *
                                    score.settings.character.harmonicSensitivity);
    p.agogicEmphasis = character(.12 + .4 * lyric + .3 * drama);
    p.punctuation = character((.15 + .3 * energy + .35 * drama) *
                              score.settings.character.punctuation);
    p.repeatedNotes = character(.2 + .5 * energy + .15 * drama);
    p.timingStrength = character(.1 + .35 * lyric + .3 * drama);
    p.connectedness = character(.85 - .3 * energy + .15 * lyric - .12 * drama +
                                .8 * (score.settings.character.connectedness - .6));
    p.dynamicTiming = character(.15 + .4 * lyric + .35 * drama);
    p.expectation = character(.2 + .35 * energy + .35 * drama);
    p.accentStrength = character(.2 + .4 * energy + .3 * drama);
    p.timingRelation = std::uint8_t(rng.bounded(5));

    int anchor = score.events[0].degree;
    for (int i = 0; i < score.count; ++i) {
        const auto& e = score.events[i];
        const auto& previous = score.events[std::max(0, i - 1)];
        auto& event = p.events[i];
        event.modalHeight = tenneyHeight(score.mode, 0, e.degree);
        event.structuralHeight = tenneyHeight(score.mode, anchor, e.degree);
        event.localHeight = tenneyHeight(score.mode, previous.degree, e.degree);
        double modal = event.modalHeight / 12.;
        double structuralHeight = event.structuralHeight / 12.;
        double local = event.localHeight / 12.;
        event.harmonicTension = character(.4 * modal + .35 * structuralHeight + .25 * local);
        double leap = clampValue(std::abs(e.degree - previous.degree) / 5., 0., 1.);
        double relativeDuration = e.span / (e.span + previous.span);
        const auto context = structuralContext(score, i);
        event.importance = character(.24 * structural(score, i) + .15 * relativeDuration +
            .15 * leap + .13 * event.harmonicTension + .15 * realized(score, i, Surprise) +
            .10 * realized(score, i, Rhythm) + .05 * context.metric + .03 * context.syncopation);
        // Agogic emphasis follows the shared structural context when the skeleton is known.
        if (score.plan.skeletonCount)
            event.importance = character(.6 * event.importance + .4 * context.importance);
        if (structural(score, i)) anchor = e.degree;
    }

    std::array<double, kMaxEvents> proposed, minimum, maximum;
    for (int group = 0; group < p.groups; ++group) {
        const auto& gesture = score.plan.gestures[group];
        int first = gesture.first, end = first + gesture.size;
        double beginBeat = score.events[first].onset;
        double endBeat = end < score.count ? score.events[end].onset : score.length;
        double mean = (endBeat - beginBeat) / gesture.size;
        for (int i = first; i < end; ++i) {
            double span = score.events[i].span;
            minimum[i] = std::max(kMinimumSpan, span * (1. - kMaximumTimingDeviation));
            maximum[i] = span * (1. + kMaximumTimingDeviation);
            double local = (score.events[i].onset - beginBeat + .5 * span) / (endBeat - beginBeat);
            double phrase = (score.events[i].onset + .5 * span) / score.length;
            auto movement = [&](double t) {
                return score.plan.dimensions[Accent].at(clampValue(t + .04, 0., 1.)) -
                       score.plan.dimensions[Accent].at(clampValue(t - .04, 0., 1.));
            };
            double speed = movement(phrase);
            switch (p.timingRelation) {
            case 1: speed = -speed; break;
            case 2: speed = score.plan.dimensions[Rhythm].at(phrase) - .5; break;
            case 3: speed = movement(phrase - .18); break;
            case 4: speed *= 1. - 2. * phrase; break;
            default: break;
            }
            double fast = clampValue(span / .5, .15, 1.);
            double influence = (p.durationContrast * .15 - .05) * std::log(span / mean) +
                p.timingStrength * (kGestureTimingWeight * (2. * local - 1.) * p.gesturePhrasing -
                                    kMotiveTimingWeight * (2. * phrase - 1.) * p.motivePhrasing -
                                    kDynamicTimingWeight * speed * p.dynamicTiming +
                                    kAgogicTimingWeight * (p.events[i].importance - .35) * p.agogicEmphasis);
            proposed[i] = span * std::exp(clampValue(influence * fast,
                                      -kMaximumTimingDeviation, kMaximumTimingDeviation));
        }
        const double factor = fitScale(first, end, proposed.data(), minimum.data(),
                                       maximum.data(), endBeat - beginBeat);
        double cursor = beginBeat;
        for (int i = first; i < end; ++i) {
            p.events[i].onset = cursor;
            cursor += clampValue(proposed[i] * factor, minimum[i], maximum[i]);
        }

        double leap = 0., tension = 0.;
        for (int i = first; i < end; ++i) {
            if (i > first)
                leap += std::min(1., std::abs(score.events[i].degree - score.events[i - 1].degree) / 5.);
            tension += p.events[i].harmonicTension;
        }
        leap /= std::max(1, gesture.size - 1);
        tension /= gesture.size;
        const double fragmented = score.plan.form == Form::Fragment ||
                                  score.plan.closure == Closure::Liquidation ? 1. : 0.;
        const double detachment = clampValue(.30 + .35 * (1. - p.connectedness) +
            .12 * p.punctuation + .10 * leap + .06 * tension + .10 * fragmented -
            .08 * (group == 0) - .08 * (mean < .125), 0., 1.);
        const bool inherit = gesture.source >= 0 && rng.unit() < score.settings.character.consistency;
        Articulation manner = Articulation::Legato;
        if (inherit)
            manner = p.gestures[gesture.source];
        else {
            const double choice = rng.unit();
            const double connectedLimit = .86 - .18 * detachment;
            if (choice >= connectedLimit)
                manner = choice < .82 ? Articulation::Rearticulated :
                         choice < .95 ? Articulation::Portato : Articulation::Staccato;
            if (group > 0 && rng.unit() > .5 * score.settings.character.articulationContrast)
                manner = p.gestures[group - 1];
        }
        p.gestures[group] = manner;
        const double phrase = rng.unit();
        for (int i = first; i < end; ++i) {
            auto& e = p.events[i];
            bool repeated = i + 1 < score.count && score.events[i].degree == score.events[i + 1].degree;
            bool boundary = i + 1 < score.count && score.events[i + 1].group != group;
            Articulation articulation = manner;
            const int local = i - first;
            if (inherit) {
                const auto& source = score.plan.gestures[gesture.source];
                int sourceOffset = std::min(int(source.size) - 1,
                    local * int(source.size) / int(gesture.size));
                if (gesture.transforms & Reverse)
                    sourceOffset = int(source.size) - 1 - sourceOffset;
                articulation = p.events[source.first + sourceOffset].articulation;
            }
            else if (gesture.size >= 3 && manner == Articulation::Legato && phrase < .28) {
                int grouping = phrase < .15 ? 2 : 3;
                if ((local + 1) % grouping == 0 && i + 1 < score.count)
                    articulation = Articulation::Rearticulated;
            }
            else if (gesture.size >= 4 && phrase < .18) {
                if (local >= int(gesture.size) / 2)
                    articulation = Articulation::Legato;
            }
            else if (gesture.size >= 4 && phrase > .86 && structural(score, i))
                articulation = Articulation::Legato;
            if (boundary && !inherit && p.punctuation > .65 && phrase > .8)
                articulation = score.plan.closure == Closure::Abrupt ?
                    Articulation::Staccato : Articulation::Rearticulated;
            if (repeated && articulation == Articulation::Legato)
                articulation = Articulation::Rearticulated;
            if (score.count == 1) articulation = Articulation::Legato;
            e.articulation = articulation;
            if (articulation == Articulation::Rearticulated) {
                e.gapSeconds = kRearticulationMinSeconds +
                    (kRearticulationMaxSeconds - kRearticulationMinSeconds) * rng.unit();
                e.gapFraction = kRearticulationMinFraction +
                    (kRearticulationMaxFraction - kRearticulationMinFraction) * rng.unit();
            }
            else if (articulation == Articulation::Portato) {
                e.gapSeconds = kPortatoMinSeconds + (kPortatoMaxSeconds - kPortatoMinSeconds) * rng.unit();
                e.gapFraction = kPortatoMinFraction +
                    (kPortatoMaxFraction - kPortatoMinFraction) * rng.unit();
            }
            else if (articulation == Articulation::Staccato)
                e.gapFraction = kStaccatoMinFraction + (kStaccatoMaxFraction - kStaccatoMinFraction) * rng.unit();
        }
    }
}

void varyPerformance(Score& score, const Score& base, Rng& rng, double amount,
                     const VariationCorrespondence* correspondence, bool preserveCategories) {
    generatePerformance(score, rng);
    if (!validPerformance(base)) return;
    VariationCorrespondence identity;
    const VariationCorrespondence* map = correspondence;
    if (!map) {
        if (score.count != base.count) return;
        for (int i = 0; i < score.count; ++i)
            if (score.events[i].onset != base.events[i].onset || score.events[i].span != base.events[i].span)
                return;
        identityCorrespondence(score.count, identity);
        map = &identity;
    }
    if (map->variedCount != score.count || map->baseCount != base.count) return;
    auto& p = score.interpretation;
    auto blend = [&](float& value, float original) {
        value = original + amount * (value - original);
    };
    const auto& original = base.interpretation;
    blend(p.motivePhrasing, original.motivePhrasing);
    blend(p.gesturePhrasing, original.gesturePhrasing);
    blend(p.durationContrast, original.durationContrast);
    blend(p.harmonicEmphasis, original.harmonicEmphasis);
    blend(p.agogicEmphasis, original.agogicEmphasis);
    blend(p.punctuation, original.punctuation);
    blend(p.repeatedNotes, original.repeatedNotes);
    blend(p.timingStrength, original.timingStrength);
    blend(p.connectedness, original.connectedness);
    blend(p.dynamicTiming, original.dynamicTiming);
    blend(p.expectation, original.expectation);
    blend(p.accentStrength, original.accentStrength);
    if (rng.unit() >= amount) p.timingRelation = original.timingRelation;
    for (int g = 0; g < p.groups; ++g) {
        const int source = map->variedSource[score.plan.gestures[g].first];
        const int baseGroup = source >= 0 ? base.events[source].group : -1;
        if (baseGroup >= 0 && baseGroup < original.groups &&
            (preserveCategories || rng.unit() >= amount))
            p.gestures[g] = original.gestures[baseGroup];
    }
    std::array<double, kMaxEvents> fresh{}, inherited{};
    for (int i = 0; i < score.count; ++i) {
        fresh[i] = p.events[i].onset - score.events[i].onset;
        const int b = map->variedSource[i];
        const bool primary = b >= 0 && b < base.count && map->baseTarget[b] == i;
        inherited[i] = primary && i > 0 ?
            (original.events[b].onset - base.events[b].onset) * score.events[i].span / base.events[b].span : 0.;
    }
    // Every performed span must stay within the timing contract. The contract is linear in the
    // onset deviations and holds for both the fresh fit and zero deviation, so shrinking the
    // inherited deviations until they comply keeps every blend between them valid.
    auto complies = [&](double scale) {
        for (int i = 0; i < score.count; ++i) {
            const double written = score.events[i].span;
            const double next = i + 1 < score.count ? scale * inherited[i + 1] : 0.;
            const double span = written + next - scale * inherited[i];
            if (!std::isfinite(span) || span < std::max(kMinimumSpan, written * (1. - kMaximumTimingDeviation)) - 1e-9 ||
                span > written * (1. + kMaximumTimingDeviation) + 1e-9)
                return false;
        }
        return true;
    };
    double scale = 1.;
    while (scale > 0. && !complies(scale)) scale = scale > .0625 ? scale * .5 : 0.;
    for (int i = 0; i < score.count; ++i) {
        const int b = map->variedSource[i];
        const double inheritedDeviation = scale * inherited[i];
        p.events[i].onset = score.events[i].onset + inheritedDeviation + amount * (fresh[i] - inheritedDeviation);
        if (b >= 0 && b < base.count) {
            const auto& source = original.events[b];
            auto& event = p.events[i];
            if (preserveCategories) {
                if (event.articulation == source.articulation) {
                    event.gapSeconds = source.gapSeconds + float(amount) * (event.gapSeconds - source.gapSeconds);
                    event.gapFraction = source.gapFraction + float(amount) * (event.gapFraction - source.gapFraction);
                }
                else {
                    event.articulation = source.articulation;
                    event.gapSeconds = source.gapSeconds;
                    event.gapFraction = source.gapFraction;
                }
            }
            else if (rng.unit() >= amount) {
                event.articulation = source.articulation;
                event.gapSeconds = source.gapSeconds;
                event.gapFraction = source.gapFraction;
            }
        }
        if (amount > 0. && i + 1 < score.count &&
            score.events[i].degree == score.events[i + 1].degree &&
            p.events[i].articulation == Articulation::Legato) {
            p.events[i].articulation = Articulation::Rearticulated;
            p.events[i].gapSeconds = kRearticulationMinSeconds;
            p.events[i].gapFraction = kRearticulationMinFraction;
        }
    }
    if (score.count == 1) {
        p.events[0].articulation = Articulation::Legato;
        p.events[0].gapSeconds = p.events[0].gapFraction = 0.f;
    }
    // Inherited deviations are bounded, but fall back to the freshly fitted timing if a
    // scaled inheritance ever compresses an inter-onset interval below the minimum.
    bool valid = p.events[0].onset == 0.;
    for (int i = 0; valid && i < score.count; ++i) {
        const double next = i + 1 < score.count ? p.events[i + 1].onset : score.length;
        valid = std::isfinite(p.events[i].onset) && next - p.events[i].onset >= kMinimumSpan - 1e-9;
    }
    if (!valid)
        for (int i = 0; i < score.count; ++i) p.events[i].onset = score.events[i].onset + fresh[i];
}

}
