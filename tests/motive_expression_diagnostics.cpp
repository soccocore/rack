#include "../src/motive.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

using namespace motive;

namespace {

const char* articulationName(Articulation articulation) {
    switch (articulation) {
    case Articulation::Legato: return "legato";
    case Articulation::Rearticulated: return "rearticulated";
    case Articulation::Portato: return "portato";
    case Articulation::Staccato: return "staccato";
    default: return "invalid";
    }
}

double gateGap(const Score& score, int index, double bpm) {
    const auto& event = score.interpretation.events[index];
    double span = performedSpan(score, index);
    double maximum = event.gapFraction * span;
    double gap = event.articulation == Articulation::Staccato ?
        maximum : std::min(maximum, event.gapSeconds * bpm / 60.);
    bool repeated = index + 1 < score.count &&
                    score.events[index].degree == score.events[index + 1].degree;
    if (index + 1 < score.count && (gap > 0. || repeated))
        gap = std::max(gap, .01 * bpm / 60.);
    return std::min(gap, .8 * span);
}

bool exportCsv(const std::string& path, const Score& score, unsigned seed, double variation, double bpm) {
    std::ofstream out(path);
    if (!out) {
        std::cerr << "Cannot write " << path << "\n";
        return false;
    }
    out << "seed,time_seconds,time_beats,score_beats,written_onset,written_duration,"
           "performed_onset,performed_duration,note_index,gesture_index,modal_degree,harmonic_identity,"
           "pitch_voltage,note_onset,structural,expressive_significance,harmonic_tension,articulation,"
           "gate_state,trigger_state,motive_contribution,gesture_contribution,"
           "accent_contribution,dyn_voltage,bpm,density,complexity,variation\n";
    out << std::setprecision(10);
    double seconds = 0., duration = score.length * 60. / bpm;
    int note = 0, next = 0;
    while (seconds <= duration + 1e-10) {
        double beat = std::min(score.length, seconds * bpm / 60.);
        bool onset = false;
        while (next < score.count && score.interpretation.events[next].onset <= beat + 1e-9) {
            note = next++;
            onset = true;
        }
        const auto& event = score.events[note];
        const auto& played = score.interpretation.events[note];
        double span = performedSpan(score, note);
        double scoreBeat = performanceScoreTime(score, note, beat);
        auto value = evaluateExpression(score.expression, scoreBeat, bpm);
        int harmonic = 8 + ((score.mode + event.degree) % 8 + 8) % 8;
        bool gate = beat < score.length && beat < played.onset + span - gateGap(score, note, bpm);
        bool trigger = beat < score.length && (beat - played.onset) * 60. / bpm < .001;
        out << seed << ',' << seconds << ',' << beat << ',' << scoreBeat << ','
            << event.onset << ',' << event.span << ',' << played.onset << ',' << span << ','
            << note << ',' << event.group << ','
            << event.degree << ',' << harmonic << ',' << modePitch(score.mode, event.degree) << ','
            << onset << ',' << structural(score, note) << ',' << played.importance << ','
            << played.harmonicTension << ',' << articulationName(played.articulation) << ','
            << gate << ',' << trigger << ',' << kMotiveDepth * value.motive << ','
            << kGestureDepth * value.gesture << ',' << score.expression.accentDepth * value.accent << ','
            << value.voltage << ',' << bpm << ',' << score.settings.density << ','
            << score.settings.complexity << ',' << variation << '\n';
        double grid = (std::floor(seconds * 200. + 1e-7) + 1.) / 200.;
        double nextOnset = next < score.count ?
            score.interpretation.events[next].onset * 60. / bpm : duration + 1.;
        double following = std::min(grid, nextOnset);
        if (following > duration && seconds < duration - 1e-10) following = duration;
        if (following <= seconds + 1e-10) break;
        seconds = following;
    }
    if (!out) {
        std::cerr << "Error writing " << path << "\n";
        return false;
    }
    return true;
}

bool examples(const std::string& directory) {
    struct Example { const char* name; double length, density, complexity, bpm; unsigned seed; };
    const Example choices[] = {
        {"sustained", 8., -10., 0., 60., 17},
        {"slow_melody", 8., -6., 0., 55., 29},
        {"moderate", 4., 0., 0., 120., 43},
        {"fast_flourish", 4., 7., 8., 360., 71},
        {"maximum_density", 16., 10., 8., 480., 91}
    };
    for (const auto& example : choices) {
        Settings settings;
        settings.length = example.length;
        settings.density = example.density;
        settings.complexity = example.complexity;
        Engine engine(example.seed * 2654435761u);
        engine.reset(settings);
        engine.start(0.);
        if (!exportCsv(directory + "\\" + example.name + ".csv", engine.performance,
                       example.seed, -10., example.bpm)) return false;
    }
    const char* names[] = {"rapid_connected", "repeated_pitch", "portato", "staccato",
                           "punctuation", "anticipation"};
    for (int kind = 0; kind < 6; ++kind) {
        Settings settings;
        settings.length = 8.;
        settings.density = 2.;
        settings.complexity = 6.;
        Engine engine(1);
        unsigned seed = 1;
        for (; seed <= 10000; ++seed) {
            engine.rng.state = seed * 2654435761u;
            engine.reset(settings);
            const auto& score = engine.base;
            bool match = false;
            for (int i = 0; i < score.count; ++i) {
                const auto type = score.interpretation.events[i].articulation;
                bool boundary = i + 1 < score.count &&
                                score.events[i].group != score.events[i + 1].group;
                if (kind == 0) match |= i + 1 < score.count && score.events[i].span <= .25 &&
                    std::abs(score.events[i + 1].degree - score.events[i].degree) == 1 &&
                    type == Articulation::Legato;
                if (kind == 1) match |= i + 1 < score.count &&
                    score.events[i].degree == score.events[i + 1].degree &&
                    type == Articulation::Rearticulated;
                if (kind == 2) match |= type == Articulation::Portato;
                if (kind == 3) match |= type == Articulation::Staccato;
                if (kind == 4) match |= boundary && type != Articulation::Legato;
            }
            if (kind == 5)
                for (int g = 0; g < score.expression.groups; ++g)
                    match |= score.expression.gestures[g].shape == ExpressionShape::Anticipation;
            if (match) break;
        }
        if (seed > 10000) {
            std::cerr << "Could not find diagnostic example " << names[kind] << "\n";
            return false;
        }
        engine.start(0.);
        if (!exportCsv(directory + "\\" + names[kind] + ".csv", engine.performance,
                       seed, -10., kind == 0 ? 360. : 120.)) return false;
    }
    for (int kind = 0; kind < 3; ++kind) {
        Settings settings;
        settings.length = 8.;
        settings.density = 0.;
        unsigned seed = 1;
        Engine engine(1);
        for (; seed <= 10000; ++seed) {
            engine.rng.state = seed * 2654435761u;
            engine.reset(settings);
            bool match = kind == 1 ? engine.base.plan.closure == Closure::Open :
                         kind == 2 ? engine.base.plan.closure == Closure::Complete : false;
            if (kind == 0)
                for (int i = 1; i < engine.base.plan.groups; ++i)
                    match |= engine.base.plan.gestures[i].source >= 0 &&
                             engine.base.plan.gestures[i].transforms != 0;
            if (match) break;
        }
        if (seed > 10000) {
            std::cerr << "Could not find diagnostic example " << kind << "\n";
            return false;
        }
        engine.start(0.);
        const char* names[] = {"transformed_return", "open_ending", "complete_resolution"};
        if (!exportCsv(directory + "\\" + names[kind] + ".csv", engine.performance,
                       seed, -10., 120.)) return false;
    }
    Settings settings;
    settings.length = 8.;
    Engine engine(123456);
    engine.reset(settings);
    for (int i = 0; i <= 4; ++i) {
        double variation = i * .25;
        engine.start(variation);
        if (!exportCsv(directory + "\\variation_" + std::to_string(i) + ".csv",
                       engine.performance, 123456, -10. + i * 5., 120.)) return false;
    }
    bool foundExpressionOnly = false;
    for (int attempt = 0; attempt < 1000; ++attempt) {
        engine.start(.25);
        if (engine.performance.events == engine.base.events &&
            !(engine.performance.interpretation == engine.base.interpretation)) {
            foundExpressionOnly = true;
            break;
        }
    }
    if (!foundExpressionOnly) {
        std::cerr << "Could not find expressive-only variation\n";
        return false;
    }
    if (!exportCsv(directory + "\\expression_only.csv", engine.performance, 123456, -5., 120.))
        return false;
    settings.length = 16.;
    settings.density = -6.;
    engine.reset(settings);
    engine.start(0.);
    if (!exportCsv(directory + "\\maximum_length.csv", engine.performance, 123456, -10., 120.))
        return false;
    return true;
}

bool sampleAccurateExamples(const std::string& directory) {
    std::ofstream out(directory + "\\engine-sample-events.csv");
    if (!out) {
        std::cerr << "Cannot write sample-accurate event measurements\n";
        return false;
    }
    out << "seed,bpm,sample_rate,attack_ms,release_ms,event,onset_sample,pitch_degree,articulation,"
           "emphasis,velocity_voltage,converted_velocity,gate_low_samples,dyn_min,dyn_max,local_peak_up,local_peak_down,"
           "envelope_peak,linear_vca_peak,exponential_vca_peak\n";
    out << std::setprecision(10);
    constexpr double rate = 48000.;
    std::vector<unsigned> seeds{17u, 43u, 91u};
    for (Emphasis wanted : {Emphasis::Light, Emphasis::Strong, Emphasis::Marcato}) {
        bool found = false;
        for (unsigned seed = 1; seed <= 10000 && !found; ++seed) {
            Settings settings;
            settings.length = 4.;
            settings.density = seed == 91 ? 10. : 3.;
            settings.complexity = seed == 17 ? 0. : 8.;
            Engine candidate(seed * 2654435761u);
            candidate.reset(settings);
            for (int i = 0; i < candidate.base.count; ++i)
                found |= candidate.base.expression.accents[i].emphasis == wanted;
            if (found && std::find(seeds.begin(), seeds.end(), seed) == seeds.end())
                seeds.push_back(seed);
        }
        if (!found) {
            std::cerr << "Could not find sample-accurate emphasis example\n";
            return false;
        }
    }
    const double profiles[][2] = {{.002, .020}, {.005, .030}, {.010, .060}, {.030, .120}, {.060, .250}};
    for (const auto& profile : profiles) {
    const double attack = 1. - std::exp(-1. / (profile[0] * rate));
    const double release = 1. - std::exp(-1. / (profile[1] * rate));
    for (double bpm : {30., 60., 120., 240., 480.}) {
        for (unsigned seed : seeds) {
            Settings settings;
            settings.length = 4.;
            settings.density = seed == 91 ? 10. : 3.;
            settings.complexity = seed == 17 ? 0. : 8.;
            Engine engine(seed * 2654435761u);
            engine.reset(settings);
            engine.start(0., bpm);
            int current = -1, lowSamples = 0;
            long long sample = 0, onsetSample = 0;
            double envelope = 0., envelopePeak = 0., linearPeak = 0., exponentialPeak = 0.;
            double low = 10., high = 0., localUp = 0., localDown = 0.;
            double velocity = 0.;
            auto writeEvent = [&]() {
                if (current < 0) return;
                const auto& score = engine.performance;
                out << seed << ',' << bpm << ',' << rate << ',' << profile[0] * 1000. << ','
                    << profile[1] * 1000. << ',' << current << ',' << onsetSample << ','
                    << score.events[current].degree << ','
                    << articulationName(score.interpretation.events[current].articulation) << ','
                    << int(score.expression.accents[current].emphasis) << ',' << velocity << ','
                    << std::lround(velocity * 12.7) << ','
                    << lowSamples << ',' << low << ',' << high << ',' << localUp << ',' << localDown << ','
                    << envelopePeak << ',' << linearPeak << ',' << exponentialPeak << '\n';
            };
            while (engine.playing) {
                if (engine.noteOn) {
                    writeEvent();
                    ++current;
                    onsetSample = sample;
                    lowSamples = 0;
                    low = 10.; high = localUp = localDown = 0.;
                    velocity = engine.velocity;
                    envelopePeak = linearPeak = exponentialPeak = 0.;
                }
                if (current >= engine.performance.count) {
                    std::cerr << "Unexpected additional onset\n";
                    return false;
                }
                lowSamples += !engine.gate;
                envelope += ((engine.gate ? 1. : 0.) - envelope) * (engine.gate ? attack : release);
                double voltage = engine.dynamics;
                auto value = evaluateExpression(engine.performance.expression, engine.scorePosition(), bpm);
                double broad = std::max(kDynamicsMinimum, std::min(kR3DynamicsMaximum,
                    kDynamicsCenter + kMotiveDepth * value.motive + kGestureDepth * value.gesture));
                low = std::min(low, voltage); high = std::max(high, voltage);
                localUp = std::max(localUp, voltage - broad);
                localDown = std::max(localDown, broad - voltage);
                envelopePeak = std::max(envelopePeak, envelope);
                linearPeak = std::max(linearPeak, envelope * (voltage - 2.) / 8.);
                exponentialPeak = std::max(exponentialPeak, envelope * std::pow(10., (voltage - 5.) / 20.));
                engine.advance(bpm, rate);
                ++sample;
            }
            writeEvent();
            if (current + 1 != engine.performance.count) {
                std::cerr << "Missing onset in sample-accurate measurement\n";
                return false;
            }
        }
        }
    }
    if (!out) {
        std::cerr << "Error writing sample-accurate event measurements\n";
        return false;
    }
    return true;
}

}

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "Provide an existing output directory for CSV examples.\n";
        return 2;
    }
    std::ofstream events(std::string(argv[1]) + "\\corpus-events.csv");
    if (!events) {
        std::cerr << "Cannot write corpus event measurements\n";
        return 1;
    }
    events << "seed,bpm,length,density,complexity,event,written_onset,written_span,"
              "performed_onset,performed_span,pitch_degree,articulation,emphasis,"
              "emphasis_amplitude,nominal_contribution,evaluated_local_peak,voltage_at_center,"
              "peak_delay_ms,nominal_duration_ms,gate_duration_ms,velocity_voltage,midi_velocity,clipped\n";
    events << std::setprecision(10);
    constexpr int trials = 10000, samples = 32;
    double minimum = 10., maximum = 0., sum = 0., square = 0.;
    double noteJump = 0., gestureJump = 0., maxJump = 0., sampleJump = 0., generationTime = 0.;
    double densityChanges[3] = {}, tempoChanges[5] = {}, variationDistance[5] = {};
    int densityCounts[3] = {}, tempoCounts[5] = {}, bins[8] = {};
    double excursions = 0., contributions[3] = {}, timingAbs = 0., timingMax = 0.;
    double contrast = 0., durationDeviation = 0., maxDurationDeviation = 0., eligibleDeviation = 0.;
    double boundaryDisplacement = 0., durationError = 0., gapSeconds = 0.;
    double timingByImportance[2] = {}, speedSum = 0., dynamicsSum = 0.;
    double tensionDynamics[2] = {}, tensionAccents[2] = {}, structuralPeak = 0., structuralOnset = 0.;
    double speedSquare = 0., dynamicsSquare = 0., speedDynamics = 0.;
    double variationTiming[5] = {}, variationArticulation[5] = {}, triggerMicros = 0., worstTrigger = 0.;
    int articulation[4] = {}, nearLimits = 0, timedEvents = 0, timingCounts[2] = {};
    int tensionCounts[2] = {}, structuralPeaks = 0, interruptions = 0, eligibleEvents = 0;
    int repeated = 0, repeatedDetached = 0, boundaries = 0, boundaryDetached = 0;
    int adjacent = 0, consistent = 0, related = 0, relatedSame = 0, expressionOnly = 0;
    int positive = 0, negative = 0, structuralCount = 0, otherCount = 0;
    double structuralWeight = 0., otherWeight = 0., recurrenceDistance = 0.;
    int noteBoundaries = 0, gestureBoundaries = 0, recurrences = 0, samePeak = 0;
    int categoryCounts[int(Emphasis::Count)] = {};
    double categoryPeaks[int(Emphasis::Count)] = {};
    const double tempos[] = {30., 60., 120., 240., 480.};
    auto generationStart = std::chrono::steady_clock::now();
    for (int seed = 1; seed <= trials; ++seed) {
        Rng parameters;
        parameters.state = unsigned(seed) * 2654435761u;
        Settings settings;
        settings.length = 1. + .5 * parameters.bounded(31);
        settings.density = -10. + parameters.bounded(21);
        settings.complexity = -10. + parameters.bounded(21);
        settings.mode = parameters.bounded(8);
        settings.range = 1 + parameters.bounded(32);
        Engine engine(unsigned(seed) * 2654435761u);
        auto composeStart = std::chrono::steady_clock::now();
        engine.reset(settings);
        generationTime += std::chrono::duration<double, std::micro>(
            std::chrono::steady_clock::now() - composeStart).count();
        const Score base = engine.base;
        if (!validExpression(base) || !validPerformance(base)) {
            std::cerr << "Invalid performance at seed " << seed << "\n";
            return 1;
        }
        int tempo = parameters.bounded(5);
        double bpm = tempos[tempo];
        int density = settings.density < -3. ? 0 : settings.density < 4. ? 1 : 2;
        double last = evaluateExpression(base.expression, 0., bpm).voltage;
        double tempoLast[5], localMin = 10., localMax = 0.;
        for (int t = 0; t < 5; ++t)
            tempoLast[t] = evaluateExpression(base.expression, 0., tempos[t]).voltage;
        int pitchPeak = 0, dynamicPeak = 0;
        double peakVoltage = -1.;
        for (int i = 0; i < samples; ++i) {
            double beat = base.length * i / (samples - 1.);
            auto value = evaluateExpression(base.expression, beat, bpm);
            auto nextValue = evaluateExpression(base.expression,
                std::min(base.length, beat + bpm / (60. * 48000.)), bpm);
            sampleJump = std::max(sampleJump, std::abs(nextValue.voltage - value.voltage));
            if (!std::isfinite(value.voltage) || value.voltage < 2. || value.voltage > 10.) {
                std::cerr << "DYN out of range at seed " << seed << "\n";
                return 1;
            }
            minimum = std::min(minimum, value.voltage);
            maximum = std::max(maximum, value.voltage);
            localMin = std::min(localMin, value.voltage);
            localMax = std::max(localMax, value.voltage);
            sum += value.voltage;
            square += value.voltage * value.voltage;
            contributions[0] += std::abs(kMotiveDepth * value.motive);
            contributions[1] += std::abs(kGestureDepth * value.gesture);
            contributions[2] += std::abs(base.expression.accentDepth * value.accent);
            nearLimits += value.voltage <= 2.1 || value.voltage >= 9.9;
            ++bins[std::min(7, std::max(0, int(value.voltage - 2.)))];
            densityChanges[density] += std::abs(value.voltage - last);
            for (int t = 0; t < 5; ++t) {
                double current = evaluateExpression(base.expression, beat, tempos[t]).voltage;
                tempoChanges[t] += std::abs(current - tempoLast[t]);
                tempoLast[t] = current;
            }
            last = value.voltage;
        }
        excursions += localMax - localMin;
        ++densityCounts[density];
        for (int t = 0; t < 5; ++t) ++tempoCounts[t];
        contrast += .95 + .15 * base.interpretation.durationContrast;
        durationError = std::max(durationError, std::abs(base.interpretation.events[base.count - 1].onset +
                                  performedSpan(base, base.count - 1) - base.length));
        for (int i = 0; i < base.count; ++i) {
            const auto& a = base.expression.accents[i];
            const auto& played = base.interpretation.events[i];
            const double peakBeat = accentPeakBeat(base.expression, i, bpm);
            const auto peak = evaluateExpression(base.expression, peakBeat, bpm);
            const double broad = std::max(kDynamicsMinimum, std::min(kR3DynamicsMaximum,
                kDynamicsCenter + kMotiveDepth * peak.motive + kGestureDepth * peak.gesture));
            const double raw = kDynamicsCenter + kMotiveDepth * peak.motive +
                               kGestureDepth * peak.gesture + base.expression.accentDepth * peak.accent;
            const double delay = (peakBeat - base.events[i].onset) *
                performedSpan(base, i) / base.events[i].span * 60000. / bpm;
            const double velocity = velocityForNote(base, i, bpm, RenderingSettings{});
            const int category = int(a.emphasis);
            ++categoryCounts[category];
            categoryPeaks[category] += peak.voltage - broad;
            events << seed << ',' << bpm << ',' << settings.length << ',' << settings.density << ','
                   << settings.complexity << ',' << i << ',' << base.events[i].onset << ','
                   << base.events[i].span << ',' << played.onset << ',' << performedSpan(base, i) << ','
                   << base.events[i].degree << ',' << articulationName(played.articulation) << ','
                   << category << ',' << a.amplitude << ',' << base.expression.accentDepth * a.amplitude
                   << ',' << peak.voltage - broad << ',' << peak.voltage << ',' << delay << ','
                   << 4. * delay << ',' << (performedSpan(base, i) - gateGap(base, i, bpm)) * 60000. / bpm
                   << ',' << velocity << ',' << std::lround(velocity * 12.7) << ','
                   << (raw > kR3DynamicsMaximum || raw < kDynamicsMinimum) << '\n';
            ++articulation[int(played.articulation)];
            gapSeconds += gateGap(base, i, bpm) * 60. / bpm;
            interruptions += played.articulation != Articulation::Legato;
            double timing = std::abs(played.onset - base.events[i].onset);
            timingAbs += timing;
            timingMax = std::max(timingMax, timing);
            int importanceBin = played.importance >= .4f ? 1 : 0;
            timingByImportance[importanceBin] += timing;
            ++timingCounts[importanceBin];
            double speed = base.events[i].span / performedSpan(base, i);
            double deviation = std::abs(performedSpan(base, i) - base.events[i].span) / base.events[i].span;
            durationDeviation += deviation;
            maxDurationDeviation = std::max(maxDurationDeviation, deviation);
            if (base.events[i].span >= .5 && base.plan.gestures[base.events[i].group].size > 1) {
                eligibleDeviation += deviation;
                ++eligibleEvents;
            }
            double dyn = evaluateExpression(base.expression, base.events[i].onset, bpm).voltage;
            int tensionBin = played.harmonicTension >= .45f ? 1 : 0;
            tensionDynamics[tensionBin] += dyn;
            tensionAccents[tensionBin] += std::abs(a.amplitude);
            ++tensionCounts[tensionBin];
            if (a.structural) {
                double peak = dyn;
                for (int j = -4; j <= 4; ++j) {
                    double beat = std::max(0., std::min(base.length,
                        base.events[i].onset + j * base.events[i].span / 16.));
                    peak = std::max(peak, evaluateExpression(base.expression, beat, bpm).voltage);
                }
                structuralPeak += peak;
                structuralOnset += dyn;
                ++structuralPeaks;
            }
            speedSum += speed;
            dynamicsSum += dyn;
            speedSquare += speed * speed;
            dynamicsSquare += dyn * dyn;
            speedDynamics += speed * dyn;
            ++timedEvents;
            positive += a.amplitude > 0.;
            negative += a.amplitude < 0.;
            if (a.structural) { structuralWeight += std::abs(a.amplitude); ++structuralCount; }
            else { otherWeight += std::abs(a.amplitude); ++otherCount; }
            if (base.events[i].degree > base.events[pitchPeak].degree) pitchPeak = i;
            double voltage = evaluateExpression(base.expression, base.events[i].onset, bpm).voltage;
            if (voltage > peakVoltage) { peakVoltage = voltage; dynamicPeak = i; }
            if (i + 1 < base.count) {
                bool detached = played.articulation != Articulation::Legato;
                if (base.events[i].degree == base.events[i + 1].degree) {
                    ++repeated;
                    repeatedDetached += detached;
                }
                if (base.events[i].group != base.events[i + 1].group) {
                    ++boundaries;
                    boundaryDetached += detached;
                    boundaryDisplacement += std::abs(base.interpretation.events[i + 1].onset -
                                                     base.events[i + 1].onset);
                }
                else {
                    ++adjacent;
                    consistent += played.articulation == base.interpretation.events[i + 1].articulation;
                }
            }
            if (!i) continue;
            double delta = bpm / (60. * 48000.);
            double before = evaluateExpression(base.expression, base.events[i].onset - delta, bpm).voltage;
            double after = evaluateExpression(base.expression, base.events[i].onset + delta, bpm).voltage;
            double change = std::abs(after - before);
            noteJump += change;
            maxJump = std::max(maxJump, change);
            ++noteBoundaries;
            if (base.events[i].group != base.events[i - 1].group) {
                gestureJump += change;
                ++gestureBoundaries;
            }
        }
        samePeak += pitchPeak == dynamicPeak;
        for (int g = 1; g < base.plan.groups; ++g) {
            int source = base.plan.gestures[g].source;
            if (source < 0) continue;
            ++related;
            relatedSame += base.interpretation.gestures[g] == base.interpretation.gestures[source];
            auto interval = [&](int index, double t) {
                const auto& gesture = base.plan.gestures[index];
                double start = base.events[gesture.first].onset;
                double end = index + 1 < base.plan.groups ?
                    base.events[base.plan.gestures[index + 1].first].onset : base.length;
                return start + t * (end - start);
            };
            for (int j = 0; j < 5; ++j) {
                double t = (j + .5) / 5.;
                recurrenceDistance += std::abs(
                    evaluateExpression(base.expression, interval(g, t), bpm).gesture -
                    evaluateExpression(base.expression, interval(source, t), bpm).gesture) / 5.;
            }
            ++recurrences;
        }
        for (int level = 0; level <= 4; ++level) {
            auto start = std::chrono::steady_clock::now();
            engine.start(level * .25);
            double elapsed = std::chrono::duration<double, std::micro>(
                std::chrono::steady_clock::now() - start).count();
            triggerMicros += elapsed;
            worstTrigger = std::max(worstTrigger, elapsed);
            if (level && engine.performance.events == base.events &&
                (!(engine.performance.interpretation == base.interpretation) ||
                 !(engine.performance.expression == base.expression))) ++expressionOnly;
            int reference = 0;
            for (int i = 0; i < engine.performance.count; ++i) {
                while (reference + 1 < base.count &&
                       base.events[reference + 1].onset <= engine.performance.events[i].onset)
                    ++reference;
                variationTiming[level] += std::abs(
                    (engine.performance.interpretation.events[i].onset - engine.performance.events[i].onset) -
                    (base.interpretation.events[reference].onset - base.events[reference].onset)) /
                    engine.performance.count;
                variationArticulation[level] +=
                    double(engine.performance.interpretation.events[i].articulation !=
                           base.interpretation.events[reference].articulation) / engine.performance.count;
            }
            for (int j = 0; j < 8; ++j) {
                double beat = base.length * (j + .5) / 8.;
                variationDistance[level] += std::abs(
                    evaluateExpression(engine.performance.expression, beat, bpm).voltage -
                    evaluateExpression(base.expression, beat, bpm).voltage) / 8.;
            }
        }
    }
    double generationSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - generationStart).count();
    double mean = sum / (trials * samples);
    double covariance = speedDynamics - speedSum * dynamicsSum / timedEvents;
    double speedVariance = speedSquare - speedSum * speedSum / timedEvents;
    double dynamicsVariance = dynamicsSquare - dynamicsSum * dynamicsSum / timedEvents;
    std::cout << std::fixed << std::setprecision(6)
              << "Motives: " << trials << "; DYN min/max/mean/std: " << minimum << " " << maximum
              << " " << mean << " " << std::sqrt(std::max(0., square / (trials * samples) - mean * mean)) << "\n"
              << "Voltage bins (2.0-10.0 V, 1 V each):";
    for (int bin : bins) std::cout << " " << bin;
    std::cout << "\nMean two-sample change at note/gesture boundaries: "
              << noteJump / std::max(1, noteBoundaries) << " " << gestureJump / std::max(1, gestureBoundaries)
              << "; maximum boundary change: " << maxJump
              << "; maximum sampled adjacent change: " << sampleJump << "\n"
              << "Positive/negative accents among " << structuralCount + otherCount << " notes: " << positive << " " << negative
              << "; mean structural/other emphasis: " << structuralWeight / std::max(1, structuralCount)
              << " " << otherWeight / std::max(1, otherCount) << "\n"
              << "Onset-sampled pitch and dynamic maxima coincide: " << samePeak << "/" << trials
              << "; mean related-gesture difference: " << recurrenceDistance / std::max(1, recurrences) << "\n"
              << "Mean variation distance:";
    for (double value : variationDistance) std::cout << " " << value / trials;
    std::cout << "\nMean accumulated change by density low/mid/high:";
    for (int i = 0; i < 3; ++i) std::cout << " " << densityChanges[i] / std::max(1, densityCounts[i]);
    std::cout << "\nMean accumulated change at 30/60/120/240/480 BPM:";
    for (int i = 0; i < 5; ++i) std::cout << " " << tempoChanges[i] / std::max(1, tempoCounts[i]);
    std::cout << "\nMean sampled peak-to-peak excursion: " << excursions / trials
              << "; mean absolute motive/gesture/accent contributions:";
    for (double value : contributions) std::cout << " " << value / (trials * samples);
    std::cout << "; samples within 0.1 V of limits: " << nearLimits << "/" << trials * samples
              << "\nMean/max onset displacement in beats: " << timingAbs / timedEvents << " " << timingMax
              << "; mean duration-contrast exponent: " << contrast / trials
              << "; mean/max relative duration deviation: " << durationDeviation / timedEvents
              << " " << maxDurationDeviation << "; mean for nonrapid multi-note gestures: "
              << eligibleDeviation / std::max(1, eligibleEvents)
              << "; mean gesture-boundary displacement: " << boundaryDisplacement / std::max(1, boundaries)
              << "; max total duration error: " << durationError
              << "\nMean onset displacement for lower/higher importance: "
              << timingByImportance[0] / std::max(1, timingCounts[0]) << " "
              << timingByImportance[1] / std::max(1, timingCounts[1])
              << "; relative speed/dynamics correlation: "
              << covariance / std::sqrt(std::max(1e-20, speedVariance * dynamicsVariance))
              << "\nLegato/rearticulated/portato/staccato counts:";
    for (int count : articulation) std::cout << " " << count;
    std::cout << "; mean interruption seconds: " << gapSeconds / std::max(1, interruptions)
              << "; repeated-note interruptions: " << repeatedDetached << "/" << repeated
              << "; boundary interruptions: " << boundaryDetached << "/" << boundaries
              << "; within-gesture consistency: " << consistent << "/" << adjacent
              << "; inherited gesture manner matches: " << relatedSame << "/" << related
              << "\nMean dynamics at lower/higher harmonic tension: "
              << tensionDynamics[0] / std::max(1, tensionCounts[0]) << " "
              << tensionDynamics[1] / std::max(1, tensionCounts[1])
              << "; mean accent strength: " << tensionAccents[0] / std::max(1, tensionCounts[0]) << " "
              << tensionAccents[1] / std::max(1, tensionCounts[1])
              << "; mean structural onset/local peak: " << structuralOnset / std::max(1, structuralPeaks)
              << " " << structuralPeak / std::max(1, structuralPeaks)
              << "\nMean variation timing displacement:";
    for (double value : variationTiming) std::cout << " " << value / trials;
    std::cout << "\nMean variation articulation difference:";
    for (double value : variationArticulation) std::cout << " " << value / trials;
    std::cout << "; expressive-only performances: " << expressionOnly << "/" << trials * 4
              << "\nMean/worst PLAY preparation: " << triggerMicros / (trials * 5) << " " << worstTrigger << " microseconds";
    std::cout << "\nEmphasis category counts and mean evaluated local contribution:";
    for (int i = 0; i < int(Emphasis::Count); ++i)
        std::cout << " " << i << ":" << categoryCounts[i] << ":"
                  << categoryPeaks[i] / std::max(1, categoryCounts[i]);
    std::cout << "\nMean composition including expression: " << generationTime / trials << " microseconds"
              << "; corpus with variation and diagnostics: " << generationSeconds << " s\n";

    Settings settings;
    settings.length = 16.;
    settings.density = 10.;
    Engine engine(999);
    engine.reset(settings);
    volatile double sink = 0.;
    auto renderStart = std::chrono::steady_clock::now();
    for (int i = 0; i < 1000000; ++i)
        sink += evaluateExpression(engine.base.expression, (i % 16000) / 1000., 120.).voltage;
    double renderNs = std::chrono::duration<double, std::nano>(
        std::chrono::steady_clock::now() - renderStart).count() / 1000000.;
    std::cout << "Continuous evaluation: " << renderNs << " ns/sample (checksum " << sink << ")\n";
    engine.start(0.);
    auto playbackStart = std::chrono::steady_clock::now();
    for (int i = 0; i < 1000000; ++i)
        engine.advance(15., 48000.);
    double playbackNs = std::chrono::duration<double, std::nano>(
        std::chrono::steady_clock::now() - playbackStart).count() / 1000000.;
    std::cout << "Maximum-density Engine::advance: " << playbackNs << " ns/sample\n";
    if (!events) {
        std::cerr << "Error writing corpus event measurements\n";
        return 1;
    }
    return examples(argv[1]) && sampleAccurateExamples(argv[1]) ? 0 : 1;
}
