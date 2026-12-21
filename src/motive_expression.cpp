#include "motive.hpp"
#include "motive_rhythm.hpp"

#include <algorithm>
#include <cmath>

namespace motive {
namespace {

double clampValue(double value, double low, double high) {
    return std::max(low, std::min(high, value));
}

double detail(double beats, double bpm) {
    double x = clampValue((beats * 60. / bpm - .040) / .210, 0., 1.);
    return x * x * (3. - 2. * x);
}

void slopes(ExpressionPoint* points, int count) {
    if (count < 2) return;
    double first = (points[1].value - points[0].value) / (points[1].beat - points[0].beat);
    points[0].slope = first;
    for (int i = 1; i + 1 < count; ++i) {
        double left = (points[i].value - points[i - 1].value) / (points[i].beat - points[i - 1].beat);
        double right = (points[i + 1].value - points[i].value) / (points[i + 1].beat - points[i].beat);
        points[i].slope = left * right <= 0. ? 0. : 2. * left * right / (left + right);
    }
    points[count - 1].slope = (points[count - 1].value - points[count - 2].value) /
                               (points[count - 1].beat - points[count - 2].beat);
}

double curve(const ExpressionPoint* points, int count, double beat, double bpm, bool tempoDetail) {
    if (count < 2) return 0.;
    int lo = 0, hi = count - 1;
    while (lo + 1 < hi) {
        int mid = (lo + hi) / 2;
        if (points[mid].beat <= beat) lo = mid;
        else hi = mid;
    }
    const auto& a = points[lo];
    const auto& b = points[lo + 1];
    double width = b.beat - a.beat;
    double t = clampValue((beat - a.beat) / width, 0., 1.);
    double aDetail = tempoDetail ? .35 + .65 * detail(a.detailBeats, bpm) : 1.;
    double bDetail = tempoDetail ? .35 + .65 * detail(b.detailBeats, bpm) : 1.;
    double t2 = t * t, t3 = t2 * t;
    double result = (2. * t3 - 3. * t2 + 1.) * a.value * aDetail +
                    (t3 - 2. * t2 + t) * width * a.slope * aDetail +
                    (-2. * t3 + 3. * t2) * b.value * bDetail +
                    (t3 - t2) * width * b.slope * bDetail;
    return clampValue(result, -1., 1.);
}

double importance(const Score& s, int i, const StructuralContext* context = nullptr) {
    const auto& e = s.events[i];
    const auto& prev = s.events[std::max(0, i - 1)];
    const auto& next = s.events[std::min(s.count - 1, i + 1)];
    double local = (prev.span + next.span) * .5;
    double duration = clampValue(e.span / (e.span + local), 0., 1.);
    double leap = clampValue(std::abs(modePitch(s.mode, e.degree) -
                                      modePitch(s.mode, prev.degree)) * 2., 0., 1.);
    double tension = realized(s, i, Harmony);
    double resolution = clampValue(realized(s, std::max(0, i - 1), Harmony) - tension, 0., 1.);
    double gesture = e.group >= 0 && e.group < s.plan.groups &&
                     s.plan.gestures[e.group].first == i ? 1. : .25;
    double musical = .25 * structural(s, i) + .15 * duration + .10 * leap + .10 * tension +
                     .10 * resolution + .15 * gesture + .10 * realized(s, i, Surprise) +
                     .05 * realized(s, i, Rhythm);
    if (context && s.plan.skeletonCount)
        musical = .55 * musical + .45 * context[i].importance;
    return s.interpretation.count == s.count ?
        .65 * musical + .35 * s.interpretation.events[i].importance : musical;
}

bool samePoint(const ExpressionPoint& a, const ExpressionPoint& b) {
    return a.beat == b.beat && a.value == b.value && a.slope == b.slope && a.detailBeats == b.detailBeats;
}

bool sameAccent(const ExpressiveAccent& a, const ExpressiveAccent& b) {
    return a.center == b.center && a.attack == b.attack && a.release == b.release &&
           a.amplitude == b.amplitude && a.importance == b.importance &&
           a.duration == b.duration && a.structural == b.structural &&
           a.emphasis == b.emphasis;
}

}

bool operator==(const ExpressionPlan& a, const ExpressionPlan& b) {
    if (a.motiveCount != b.motiveCount || a.gestureCount != b.gestureCount ||
        a.accentCount != b.accentCount || a.groups != b.groups || a.accentDepth != b.accentDepth)
        return false;
    for (int i = 0; i < a.motiveCount; ++i)
        if (!samePoint(a.motive[i], b.motive[i])) return false;
    for (int i = 0; i < a.gestureCount; ++i)
        if (!samePoint(a.gesture[i], b.gesture[i])) return false;
    for (int i = 0; i < a.accentCount; ++i)
        if (!sameAccent(a.accents[i], b.accents[i])) return false;
    for (int i = 0; i < a.groups; ++i) {
        const auto& x = a.gestures[i];
        const auto& y = b.gestures[i];
        if (x.shape != y.shape || x.destination != y.destination ||
            x.directionalChange != y.directionalChange || x.curvature != y.curvature ||
            x.source != y.source) return false;
    }
    return true;
}

bool validExpression(const Score& score) {
    const auto& p = score.expression;
    if (p.motiveCount < 2 || p.motiveCount > int(p.motive.size()) ||
        p.gestureCount < 2 || p.gestureCount > int(p.gesture.size()) ||
        p.accentCount != score.count || p.groups != score.plan.groups ||
        !std::isfinite(p.accentDepth) || p.accentDepth < 0.f ||
        p.accentDepth > kR3AccentDepth)
        return false;
    auto validPoints = [&](const ExpressionPoint* points, int count) {
        if (points[0].beat != 0. || points[count - 1].beat != score.length) return false;
        for (int i = 0; i < count; ++i) {
            const auto& x = points[i];
            if (!std::isfinite(x.beat) || !std::isfinite(x.value) || !std::isfinite(x.slope) ||
                !std::isfinite(x.detailBeats) || std::abs(x.value) > 1. || std::abs(x.slope) > 512. ||
                x.detailBeats < 0. || x.detailBeats > score.length ||
                (i && x.beat - points[i - 1].beat < 1e-6)) return false;
        }
        return true;
    };
    if (!validPoints(p.motive.data(), p.motiveCount) || !validPoints(p.gesture.data(), p.gestureCount))
        return false;
    for (int i = 0; i < p.accentCount; ++i) {
        const auto& a = p.accents[i];
        if (!std::isfinite(a.center) || !std::isfinite(a.attack) || !std::isfinite(a.release) ||
            !std::isfinite(a.amplitude) || !std::isfinite(a.importance) || !std::isfinite(a.duration) ||
            a.center < 0. || a.center > score.length || a.attack <= 0. || a.release <= 0. ||
            std::abs(a.amplitude) > 1. || a.importance < 0. || a.importance > 1. || a.duration <= 0. ||
            a.emphasis >= Emphasis::Count ||
            (i && a.center <= p.accents[i - 1].center) ||
            (i && a.center - a.attack < score.events[i - 1].onset - 1e-5) ||
            (i + 2 < score.count && a.center + a.release > score.events[i + 2].onset + 1e-5))
            return false;
    }
    for (int i = 0; i < p.groups; ++i) {
        const auto& g = p.gestures[i];
        if (int(g.shape) < 0 || g.shape >= ExpressionShape::Count ||
            !std::isfinite(g.destination) || g.destination < 0. || g.destination > score.length ||
            !std::isfinite(g.directionalChange) || std::abs(g.directionalChange) > 2. ||
            !std::isfinite(g.curvature) || std::abs(g.curvature) > 2. ||
            g.source < -1 || g.source >= i) return false;
    }
    return true;
}

Emphasis inferLegacyEmphasis(const ExpressiveAccent& accent, double depth) {
    if (accent.amplitude < 0.f) return Emphasis::Withdrawal;
    if (accent.amplitude == 0.f) return Emphasis::None;
    double peak = depth * accent.amplitude / (1. + accent.amplitude);
    if (peak > .165 && accent.importance > .45) return Emphasis::Marcato;
    if (peak > .075) return Emphasis::Accent;
    return Emphasis::Light;
}

void generateExpression(Score& score, Rng& rng) {
    auto& p = score.expression;
    p = ExpressionPlan{};
    p.accentDepth = kR3AccentDepth;
    p.motiveCount = 8;
    std::array<StructuralContext, kMaxEvents> context;
    std::array<double, kMaxEvents> importanceByAttack, destinationWeight;
    for (int i = 0; i < score.count; ++i) {
        context[i] = structuralContext(score, i);
        importanceByAttack[i] = importance(score, i, context.data());
        destinationWeight[i] = std::exp(4. * importanceByAttack[i]);
    }
    const auto& intention = score.plan.dimensions[Accent];
    for (int i = 0; i < p.motiveCount; ++i) {
        double t = double(i) / (p.motiveCount - 1);
        p.motive[i].beat = t * score.length;
        p.motive[i].value = clampValue((intention.at(t) - .5) * 1.2 *
                                      (.55 + .65 * score.interpretation.motivePhrasing), -.8, .8);
    }
    slopes(p.motive.data(), p.motiveCount);

    p.groups = score.plan.groups;
    p.gestureCount = 1;
    p.gesture[0].beat = 0.;
    p.gesture[0].value = (rng.unit() - .5) * .3;
    for (int k = 0; k < p.groups; ++k) {
        const auto& g = score.plan.gestures[k];
        double begin = score.events[g.first].onset;
        double end = k + 1 < p.groups ? score.events[score.plan.gestures[k + 1].first].onset : score.length;
        double duration = end - begin;
        auto& interpretation = p.gestures[k];
        interpretation.source = -1;
        double weights[int(ExpressionShape::Count)];
        for (double& value : weights) value = .55;
        const auto& first = score.events[g.first];
        const auto& last = score.events[g.first + g.size - 1];
        double direction = clampValue((last.degree - first.degree) / 4., -1., 1.);
        double tension = score.interpretation.events[g.first + g.size - 1].harmonicTension -
                         score.interpretation.events[g.first].harmonicTension;
        weights[int(ExpressionShape::Lean)] += .8 * std::max(0., direction) + .6 * std::max(0., tension);
        weights[int(ExpressionShape::Release)] += .8 * std::max(0., -direction) + .6 * std::max(0., -tension);
        weights[int(ExpressionShape::Anticipation)] += .5 * score.interpretation.expectation +
                                                      .5 * std::max(0., tension);
        weights[int(ExpressionShape::Delayed)] += .5 * score.interpretation.agogicEmphasis;
        weights[int(ExpressionShape::Sustained)] += .5 * score.interpretation.connectedness;
        if (k + 1 == p.groups && score.plan.closure == Closure::Complete)
            weights[int(ExpressionShape::Release)] += .7;
        if (k + 1 == p.groups && score.plan.closure == Closure::Suspended)
            weights[int(ExpressionShape::Sustained)] += .5;
        double total = 0.;
        for (double value : weights) total += value;
        double selected = rng.unit() * total;
        int shape = 0;
        while (shape + 1 < int(ExpressionShape::Count) && (selected -= weights[shape]) > 0.)
            ++shape;
        interpretation.shape = ExpressionShape(shape);
        double destination = .2 + .6 * rng.unit();
        double weight = 0.;
        for (int j = 0; j < g.size; ++j)
            weight += destinationWeight[g.first + j];
        double draw = rng.unit() * weight;
        for (int j = 0; j < g.size; ++j) {
            int i = g.first + j;
            draw -= destinationWeight[i];
            if (draw <= 0. || j + 1 == g.size) {
                destination = (score.events[i].onset + score.events[i].span * (.25 + .35 * rng.unit()) - begin) / duration;
                break;
            }
        }
        double strength = (.22 + .44 * rng.unit()) *
                          (.6 + .7 * score.interpretation.gesturePhrasing);
        double inheritedDirection = 0., inheritedCurvature = 0.;
        bool inherited = false;
        if (g.source >= 0 && rng.unit() < .75) {
            inherited = true;
            interpretation.source = g.source;
            const auto& source = p.gestures[g.source];
            const auto& sourcePlan = score.plan.gestures[g.source];
            double sourceBegin = score.events[sourcePlan.first].onset;
            double sourceEnd = g.source + 1 < p.groups ?
                score.events[score.plan.gestures[g.source + 1].first].onset : score.length;
            interpretation.shape = source.shape;
            destination = (source.destination - sourceBegin) / (sourceEnd - sourceBegin);
            if (g.transforms & Reverse) destination = 1. - destination;
            double scale = g.transforms & Widen ? 1.25 : g.transforms & Narrow ? .7 : 1.;
            double inversion = g.transforms & Invert ? -1. : 1.;
            inheritedDirection = clampValue(source.directionalChange * scale * inversion *
                                            (g.transforms & Reverse ? -1. : 1.), -.8, .8);
            inheritedCurvature = clampValue(source.curvature * scale * inversion, -.8, .8);
            if (bool(g.transforms & Invert) != bool(g.transforms & Reverse)) {
                if (interpretation.shape == ExpressionShape::Lean) interpretation.shape = ExpressionShape::Release;
                else if (interpretation.shape == ExpressionShape::Release) interpretation.shape = ExpressionShape::Lean;
            }
            if (g.transforms & Invert) {
                if (interpretation.shape == ExpressionShape::Inverted ||
                    interpretation.shape == ExpressionShape::Withdrawal)
                    interpretation.shape = ExpressionShape::Swell;
                else if (interpretation.shape == ExpressionShape::Swell)
                    interpretation.shape = ExpressionShape::Inverted;
            }
        }
        if (!inherited) {
            if (interpretation.shape == ExpressionShape::Anticipation) destination -= .12;
            if (interpretation.shape == ExpressionShape::Bloom || interpretation.shape == ExpressionShape::Delayed)
                destination += .16;
        }
        destination = clampValue(destination, .1, .9);
        interpretation.destination = begin + destination * duration;
        double previous = p.gesture[p.gestureCount - 1].value;
        double ending = previous + (rng.unit() - .5) * .35;
        if (k + 1 == p.groups && score.plan.closure == Closure::Complete)
            ending *= .5;
        double middle = (previous + ending) * .5;
        if (inherited) {
            ending = previous + inheritedDirection;
            middle = (previous + ending) * .5 + inheritedCurvature;
        }
        else {
            switch (interpretation.shape) {
            case ExpressionShape::Lean: ending = previous + strength; middle = (previous + ending) * .5; break;
            case ExpressionShape::Release: ending = previous - strength; middle = (previous + ending) * .5; break;
            case ExpressionShape::Withdrawal: case ExpressionShape::Inverted: middle -= strength; break;
            case ExpressionShape::Sustained: middle += (rng.unit() - .5) * .1; break;
            default: middle += strength; break;
            }
        }
        interpretation.directionalChange = ending - previous;
        interpretation.curvature = middle - .5 * (previous + ending);
        auto& middlePoint = p.gesture[p.gestureCount++];
        middlePoint.beat = interpretation.destination;
        middlePoint.value = middle;
        middlePoint.detailBeats = duration;
        auto& endPoint = p.gesture[p.gestureCount++];
        endPoint.beat = end;
        endPoint.value = ending;
        endPoint.detailBeats = duration;
        if (k == 0) p.gesture[0].detailBeats = duration;
        else p.gesture[p.gestureCount - 3].detailBeats =
                 .5 * (p.gesture[p.gestureCount - 3].detailBeats + duration);
    }
    double maximum = .85;
    for (int i = 0; i < p.gestureCount; ++i)
        maximum = std::max(maximum, std::abs(double(p.gesture[i].value)));
    double scale = .85 / maximum;
    if (scale < 1.) {
        for (int i = 0; i < p.gestureCount; ++i)
            p.gesture[i].value *= scale;
        for (int i = 0; i < p.groups; ++i) {
            p.gestures[i].directionalChange *= scale;
            p.gestures[i].curvature *= scale;
        }
    }
    bool literalPair = p.groups == 2 && score.plan.gestures[1].source == 0 &&
                       score.plan.gestures[1].transforms == 0 &&
                       p.gestures[0].shape != ExpressionShape::Lean &&
                       p.gestures[0].shape != ExpressionShape::Release &&
                       std::abs(p.gesture[2].beat * 2. - score.length) < 1e-5;
    if (literalPair) {
        double half = p.gesture[2].beat;
        double fraction = p.gesture[1].beat / half;
        p.gesture[2].value = p.gesture[4].value = p.gesture[0].value;
        p.gesture[3].value = p.gesture[1].value;
        p.gesture[3].beat = half + fraction * (score.length - half);
        p.gestures[0].directionalChange = 0.f;
        p.gestures[0].curvature = p.gesture[1].value - p.gesture[0].value;
        p.gestures[1] = p.gestures[0];
        p.gestures[1].source = 0;
        p.gestures[1].destination = p.gesture[3].beat;
    }
    slopes(p.gesture.data(), p.gestureCount);
    if (literalPair) {
        p.gesture[0].slope = p.gesture[2].slope = p.gesture[4].slope = 0.f;
        p.gesture[3].slope = p.gesture[1].slope;
    }

    p.accentCount = score.count;
    // Motive-level metric stance (R5c section 45): reinforce the meter, or understate strong
    // beats in favour of syncopation, rather than mechanically accenting every strong beat.
    const double stance = clampValue(2. * (score.interpretation.punctuation - score.interpretation.expectation),
                                     -1., 1.);
    for (int i = 0; i < score.count; ++i) {
        const auto& e = score.events[i];
        const auto& structure = context[i];
        auto& a = p.accents[i];
        double before = i ? score.events[i - 1].span : e.span;
        double after = i + 1 < score.count ? score.events[i + 1].span : e.span;
        double scale = std::min(before, e.span);
        a.attack = std::min(std::min(.08, .2 * e.span), .3 * scale);
        a.center = clampValue(e.onset + a.attack, 0., score.length);
        a.release = std::min(.22, .45 * std::min(e.span, after));
        a.duration = e.duration;
        a.structural = structural(score, i);
        a.importance = clampValue(.9 * importanceByAttack[i] + .1 * e.accent, 0., 1.);
        const auto& interpretation = score.interpretation.events[i];
        double priorTension = i ? score.interpretation.events[i - 1].harmonicTension : interpretation.harmonicTension;
        double rise = std::max(0., double(interpretation.harmonicTension) - priorTension);
        bool repeated = i && score.events[i - 1].degree == e.degree;
        const double metric = score.metric.count ?
            metricImportanceAt(score, score.written.events[
                score.written.attackToWritten[i]].onset) :
            rhythm::metricImportance(score.plan.rhythm.hierarchy,
                int(std::round(e.onset * notation::ticksPerBeat)));
        const double syncopation = rhythm::localSyncopation(score, i);
        double positive = .05 + .34 * a.importance + .13 * rise * score.interpretation.harmonicEmphasis +
                          .06 * syncopation * score.interpretation.expectation +
                          .03 * metric * score.interpretation.punctuation +
                          (repeated ? .08 * score.interpretation.repeatedNotes : 0.);
        double negative = .04 + .16 * (1. - a.importance) +
                          (i && e.group != score.events[i - 1].group ? .08 * score.interpretation.punctuation : 0.);
        double noAccent = .9 + .35 * (1. - a.importance);
        if (score.plan.skeletonCount) {
            positive += .08 * metric * std::max(0., stance) + .08 * syncopation * std::max(0., -stance);
            negative += .05 * metric * std::max(0., -stance);
            const auto function = StructuralFunction(structure.function);
            if (structure.function >= 0 && (function == StructuralFunction::PrincipalArrival ||
                function == StructuralFunction::LocalClimax || function == StructuralFunction::Destination))
                positive += .05;
            if (structure.accelerationDestination) positive += .05;
            if (structure.function >= 0 && function == StructuralFunction::Resolution) noAccent += .25;
            if (structure.ornamental) positive *= .5;
        }
        positive *= score.settings.character.accentFrequency;
        negative *= score.settings.character.accentFrequency;
        double draw = rng.unit() * (positive + negative + noAccent);
        if (draw < positive + negative) {
            double sign = draw < positive ? 1. : -1.;
            double emphasis = rng.unit();
            if (sign > 0.) {
                if (emphasis < .30) {
                    a.emphasis = Emphasis::Light;
                    a.amplitude = (.25 + .25 * rng.unit()) / kR3AccentDepth;
                }
                else if (emphasis < .70) {
                    a.emphasis = Emphasis::Accent;
                    a.amplitude = (1. + .6 * rng.unit()) / kR3AccentDepth;
                }
                else if (emphasis < .90) {
                    a.emphasis = Emphasis::Strong;
                    a.amplitude = (1.8 + .6 * rng.unit()) / kR3AccentDepth;
                }
                else {
                    a.emphasis = Emphasis::Marcato;
                    a.amplitude = (2.7 + 1.1 * rng.unit()) / kR3AccentDepth;
                }
            }
            else {
                a.emphasis = Emphasis::Withdrawal;
                a.amplitude = -(.4 + .6 * rng.unit()) / kR3AccentDepth;
            }
            // Subordinate subdivisions are played lightly.
            if (structure.ornamental && score.plan.skeletonCount && sign > 0. && a.emphasis != Emphasis::Light) {
                a.emphasis = Emphasis::Light;
                a.amplitude = std::min(double(a.amplitude), .5 / kR3AccentDepth);
            }
        }
        int group = e.group;
        if (group > 0 && group < p.groups && p.gestures[group].source >= 0 &&
            rng.unit() < score.settings.character.consistency) {
            int source = p.gestures[group].source;
            const auto& original = score.plan.gestures[source];
            const auto& current = score.plan.gestures[group];
            double begin = score.events[current.first].onset;
            double end = group + 1 < p.groups ?
                score.events[score.plan.gestures[group + 1].first].onset : score.length;
            double sourceBegin = score.events[original.first].onset;
            double sourceEnd = source + 1 < p.groups ?
                score.events[score.plan.gestures[source + 1].first].onset : score.length;
            double position = (e.onset - begin) / (end - begin);
            if (current.transforms & Reverse) position = 1. - position;
            int nearest = original.first;
            for (int j = original.first + 1; j < original.first + original.size; ++j)
                if (std::abs((score.events[j].onset - sourceBegin) / (sourceEnd - sourceBegin) - position) <
                    std::abs((score.events[nearest].onset - sourceBegin) / (sourceEnd - sourceBegin) - position))
                    nearest = j;
            double scale = current.transforms & Widen ? 1.25 : current.transforms & Narrow ? .7 : 1.;
            double sign = current.transforms & Invert ? -1. : 1.;
            a.amplitude = clampValue(p.accents[nearest].amplitude * scale * sign, -1., 1.);
            a.emphasis = sign < 0. ?
                (a.amplitude < 0. ? Emphasis::Withdrawal :
                 a.amplitude > 0. ? Emphasis::Accent : Emphasis::None) :
                p.accents[nearest].emphasis;
        }
    }
}

namespace {
// Piecewise-linear map from varied beats to base beats through primary correspondences,
// so curve inheritance follows corresponding material instead of absolute position.
struct TimeWarp {
    int count = 0;
    std::array<double, kMaxEvents + 2> from{}, to{};
    double operator()(double beat) const {
        if (count < 2) return beat;
        int k = 1;
        while (k + 1 < count && from[k] < beat) ++k;
        double width = from[k] - from[k - 1];
        double t = width > 1e-12 ? clampValue((beat - from[k - 1]) / width, 0., 1.) : 0.;
        return to[k - 1] + t * (to[k] - to[k - 1]);
    }
};

void buildWarp(const Score& score, const Score& base, const VariationCorrespondence* map, TimeWarp& warp) {
    warp.count = 0;
    warp.from[warp.count] = 0.;
    warp.to[warp.count++] = 0.;
    if (map && map->variedCount == score.count && map->baseCount == base.count)
        for (int i = 1; i < score.count; ++i) {
            int b = map->variedSource[i];
            if (b < 0 || b >= base.count || map->baseTarget[b] != i) continue;
            double x = score.events[i].onset, y = base.events[b].onset;
            if (x > warp.from[warp.count - 1] + 1e-9 && y > warp.to[warp.count - 1] + 1e-9) {
                warp.from[warp.count] = x;
                warp.to[warp.count++] = y;
            }
        }
    if (score.length > warp.from[warp.count - 1] + 1e-9 && base.length > warp.to[warp.count - 1] + 1e-9) {
        warp.from[warp.count] = score.length;
        warp.to[warp.count++] = base.length;
    }
}
} // namespace

void varyExpression(Score& score, const Score& base, Rng& rng, double amount,
                    const VariationCorrespondence* correspondence) {
    generateExpression(score, rng);
    if (!validExpression(base)) return;
    auto& p = score.expression;
    TimeWarp warp;
    buildWarp(score, base, correspondence, warp);
    for (int i = 0; i < p.motiveCount; ++i) {
        double old = curve(base.expression.motive.data(), base.expression.motiveCount,
                           warp(p.motive[i].beat), 120., false);
        p.motive[i].value = old + amount * (p.motive[i].value - old);
    }
    const auto& q = base.expression;
    const bool pairedGestures = p.groups == q.groups && p.gestureCount == q.gestureCount;
    for (int i = 0; i < p.gestureCount; ++i) {
        double old;
        if (pairedGestures) {
            // Gesture breakpoints correspond one to one (start, then destination and end per
            // group). Interpolate each destination's position within its group as well as its
            // value, so a small Variation keeps the committed peak in place instead of sampling
            // the committed curve at a fresh, displaced destination (which flattened peaks and
            // biased mean dynamics downward).
            if (i % 2) {
                const double begin = p.gesture[i - 1].beat, end = p.gesture[i + 1].beat;
                const double baseBegin = q.gesture[i - 1].beat, baseEnd = q.gesture[i + 1].beat;
                const double from = (q.gesture[i].beat - baseBegin) / (baseEnd - baseBegin);
                const double to = (p.gesture[i].beat - begin) / (end - begin);
                p.gesture[i].beat = float(begin + (from + amount * (to - from)) * (end - begin));
                p.gestures[i / 2].destination = p.gesture[i].beat;
                if (amount < .5) p.gestures[i / 2].shape = q.gestures[i / 2].shape;
            }
            old = q.gesture[i].value;
        }
        else
            old = curve(q.gesture.data(), q.gestureCount, warp(p.gesture[i].beat), 120., false);
        p.gesture[i].value = old + amount * (p.gesture[i].value - old);
    }
    const bool mapped = correspondence && correspondence->variedCount == score.count &&
                        correspondence->baseCount == base.count;
    std::array<int, kMaxEvents> strongest;
    if (mapped) {
        for (int i = 0; i < score.count; ++i) strongest[i] = correspondence->variedSource[i];
        for (int j = 0; j < base.count; ++j) {
            const int i = correspondence->baseTarget[j];
            if (i < 0 || i >= score.count || correspondence->baseLink[j] != AttackLink::Merged)
                continue;
            const int b = strongest[i];
            if (b >= 0 && b < base.count && std::abs(base.expression.accents[j].amplitude) >
                std::abs(base.expression.accents[b].amplitude)) strongest[i] = j;
        }
    }
    auto rescale = [&](double old) {
        if (base.expression.accentDepth <= kExpressiveAccentDepth) {
            double magnitude = base.expression.accentDepth / p.accentDepth *
                               std::abs(old) / (1. + std::abs(old));
            old = std::copysign(magnitude, old);
        }
        return old;
    };
    for (int i = 0; i < p.accentCount; ++i) {
        int closest = -1;
        double weight = 1.;
        if (mapped) {
            const int b = correspondence->variedSource[i];
            if (b >= 0 && b < base.expression.accentCount) {
                closest = b;
                if (correspondence->baseTarget[b] == i)
                    closest = strongest[i];
                else
                    weight = .3;
            }
        }
        else {
            closest = 0;
            for (int j = 1; j < base.expression.accentCount; ++j)
                if (std::abs(base.expression.accents[j].center - p.accents[i].center) <
                    std::abs(base.expression.accents[closest].center - p.accents[i].center))
                    closest = j;
        }
        if (closest < 0) {
            // Inserted material has no source: keep a light fresh accent.
            p.accents[i].amplitude *= float(.3 + .7 * amount);
            if (p.accents[i].emphasis != Emphasis::Withdrawal && rng.unit() >= amount)
                p.accents[i].emphasis = Emphasis::None;
            continue;
        }
        double old = weight * rescale(base.expression.accents[closest].amplitude);
        p.accents[i].amplitude = old + amount * (p.accents[i].amplitude - old);
        if (rng.unit() >= amount) {
            Emphasis inherited = base.expression.accents[closest].emphasis;
            if (weight < 1. && inherited != Emphasis::None && inherited != Emphasis::Withdrawal)
                inherited = Emphasis::Light;
            p.accents[i].emphasis = inherited;
        }
    }
    slopes(p.motive.data(), p.motiveCount);
    slopes(p.gesture.data(), p.gestureCount);
    for (int i = 0; i < p.groups; ++i) {
        double begin = p.gesture[2 * i].value;
        double middle = p.gesture[2 * i + 1].value;
        double end = p.gesture[2 * i + 2].value;
        p.gestures[i].directionalChange = end - begin;
        p.gestures[i].curvature = middle - .5 * (begin + end);
    }
}

namespace {
struct AccentTiming {
    double center, attack, release;
};

AccentTiming accentTiming(const ExpressionPlan& plan, int index, double bpm, double width) {
    const auto& a = plan.accents[index];
    if (plan.accentDepth <= kExpressiveAccentDepth)
        return {a.center, a.attack * std::min(1., width), a.release * width};
    double seconds = .075;
    if (a.emphasis == Emphasis::Light) seconds = .045;
    else if (a.emphasis == Emphasis::Marcato) seconds = .12;
    const double duration = std::min(seconds * width * bpm / 60., .8 * a.duration);
    const double attack = .25 * duration;
    return {a.center - a.attack + attack, attack, .75 * duration};
}
}

double accentPeakBeat(const ExpressionPlan& plan, int index, double bpm, double width) {
    return accentTiming(plan, index, bpm, width).center;
}

ExpressionValue evaluateExpression(const ExpressionPlan& p, double beat, double bpm,
                                   double width, double marcato) {
    ExpressionValue value;
    if (!std::isfinite(beat) || !std::isfinite(bpm) || bpm <= 0.) return value;
    value.motive = curve(p.motive.data(), p.motiveCount, beat, bpm, false);
    value.gesture = curve(p.gesture.data(), p.gestureCount, beat, bpm, true);
    int lo = 0, hi = p.accentCount;
    while (lo < hi) {
        int mid = (lo + hi) / 2;
        if (p.accents[mid].center < beat) lo = mid + 1;
        else hi = mid;
    }
    double sum = 0.;
    for (int i = std::max(0, lo - 2); i < std::min(p.accentCount, lo + 2); ++i) {
        const auto& a = p.accents[i];
        const auto timing = accentTiming(p, i, bpm, width);
        double x = (beat - timing.center) /
                   (beat < timing.center ? timing.attack : timing.release);
        if (std::abs(x) >= 1.) continue;
        double bump = 1. - x * x;
        double strength = detail(a.duration, bpm);
        if (p.accentDepth > kExpressiveAccentDepth)
            strength = .8 + .2 * strength;
        else if (p.accentDepth > kAccentDepth)
            strength = .50 + .50 * strength;
        else if (a.structural)
            strength = .35 + .65 * strength;
        sum += a.amplitude * bump * bump * strength *
               (a.emphasis == Emphasis::Marcato ? marcato : 1.);
    }
    value.accent = p.accentDepth > kExpressiveAccentDepth ? sum : sum / (1. + std::abs(sum));
    value.voltage = clampValue(kDynamicsCenter + kMotiveDepth * value.motive +
                               kGestureDepth * value.gesture + p.accentDepth * value.accent,
                               kDynamicsMinimum, p.accentDepth > kExpressiveAccentDepth ?
                               kR3DynamicsMaximum : kDynamicsMaximum);
    return value;
}

}
