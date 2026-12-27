// Strings offline diagnostics (R7 suite extended for R8). Uses the same DSP (src/strings_dsp.cpp) as
// the Rack module, plus the frozen R7 reference (tests/reference) for A/B comparisons.
// Usage: strings-diagnostics <output-dir> [pitch|schelleng|guettler|spectral|stability|
//        oversampling|friction|benchmark|tuning|sustain|gesture|rosin|coupling|transitions|features|wav|
//        intonation|vibrato|fingering|attacks|adaptive|analysis|benchmark81|listening81|all]...
#include "reference/strings_r811_dsp.hpp"
#include "reference/strings_r7_dsp.hpp"
#include "reference/strings_r8_dsp.hpp"
#include "reference/strings_r81_dsp.hpp"
#include "strings_analysis.hpp"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#if defined(__SSE__) || defined(_M_X64)
#include <xmmintrin.h>
#define STRINGS_FTZ() _mm_setcsr(_mm_getcsr() | 0x8040)
#else
#define STRINGS_FTZ() ((void)0)
#endif

namespace strings = strings_r811;   // these studies belong to R7-R8.1.1; R8.2 has strings_diagnostics_r82.cpp
using namespace strings;
using namespace strings_analysis;

namespace {

std::string outDir;
double kappaOverride = 0.;
const double kWavFullScale = 20.;

void enableFlushToZero() { STRINGS_FTZ(); }

void parallelFor(int count, const std::function<void(int)>& body) {
    std::atomic<int> next(0);
    unsigned threads = std::max(1u, std::thread::hardware_concurrency());
    std::vector<std::thread> pool;
    for (unsigned t = 0; t < threads; ++t)
        pool.emplace_back([&]() {
            enableFlushToZero();
            for (int i = next++; i < count; i = next++) body(i);
        });
    for (auto& t : pool) t.join();
}

FILE* openCsv(const std::string& name, const char* header) {
    std::string path = outDir + "/" + name;
    FILE* f = std::fopen(path.c_str(), "w");
    if (!f) { std::fprintf(stderr, "cannot write %s\n", path.c_str()); std::exit(2); }
    std::fprintf(f, "%s\n", header);
    return f;
}

double noteHz(int midi) { return 440. * std::pow(2., (midi - 69) / 12.); }
const char* noteName(int midi) {
    static const char* names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    static thread_local char buf[8];
    std::snprintf(buf, sizeof buf, "%s%d", names[midi % 12], midi / 12 - 1);
    return buf;
}

// R8 comparison configurations (README / R8 report, "controlled comparisons A-H").
enum Config {
    kR7 = 0,           // A: frozen R7 reference (tests/reference/strings_r7_dsp.*)
    kPerformance,      // B: R8 performer on the R7 instrument (no width, R7 friction, no coupling/finger)
    kFriction,         // C: R7 performer, rosin curve + rosin texture + finite bow width
    kBody,             // D: R7 performer, bidirectional bridge-body coupling
    kFingers,          // E: R7 performer, finger model
    kCombined,         // F: everything, Humanization 50 %
    kMechanical,       // G: everything, Humanization 0
    kExaggerated,      // H: everything, Humanization 100 %
    kConfigCount
};
const int kR8Ref = 100;   // frozen R8 engine (tests/reference/strings_r8_dsp.*), R8.1 comparisons
const char* configName(int c) {
    if (c == kR8Ref) return "R8_reference";
    static const char* n[] = {"A_R7_reference", "B_performance_only", "C_friction_only", "D_body_only",
                              "E_fingers_only", "F_combined", "G_mechanical", "H_exaggerated"};
    return n[c];
}

struct ReferenceVoice {
    strings_r7::Instrument instrument;
    strings_r7::Performer performer;
};
struct ReferenceVoice8 {
    strings_r8::Instrument instrument;
    strings_r8::Performer performer;
};

// One complete voice exactly as the Rack module composes it (minus Level and output limiter).
// Default configuration: all R8 features, Humanization 50 % (the module default), seeds 1.
struct Voice {
    Instrument instrument;
    Performer performer;
    PerformerInput input;
    Construction construction;
    int config = kCombined;
    std::unique_ptr<ReferenceVoice> ref;
    std::unique_ptr<ReferenceVoice8> ref8;
    explicit Voice(double rate, int os = 0, int cfg = kCombined) : config(cfg) {
        instrument.setSampleRate(rate, os);
        performer.setSampleRate(rate);
        performer.reset();
        if (kappaOverride > 0.) performer.tuning.schellengFraction = kappaOverride;
        InstrumentFeatures r7 = InstrumentFeatures::r7();
        switch (cfg) {
        case kR7:
            ref.reset(new ReferenceVoice);
            ref->instrument.setSampleRate(rate, os);
            ref->performer.setSampleRate(rate);
            ref->performer.reset();
            break;
        case kPerformance:
            instrument.features = r7;
            input.bowWidth = 0.;
            break;
        case kFriction:
            instrument.features = r7;
            instrument.features.finiteWidth = instrument.features.rosinTexture = instrument.features.rosinCurve = true;
            performer.tuning.model = 7;
            break;
        case kBody:
            instrument.features = r7;
            instrument.features.bodyCoupling = true;
            performer.tuning.model = 7;
            break;
        case kFingers:
            instrument.features = r7;
            instrument.features.fingerModel = true;
            performer.tuning.model = 7;
            break;
        case kR8Ref:
            ref8.reset(new ReferenceVoice8);
            ref8->instrument.setSampleRate(rate, os);
            ref8->performer.setSampleRate(rate);
            ref8->performer.reset();
            break;
        case kMechanical: input.humanization = 0.; break;
        case kExaggerated: input.humanization = 1.; break;
        default: break;
        }
    }
    float step() {
        if (ref) {
            strings_r7::PerformerInput in;
            in.gate = input.gate;
            in.pitchHz = input.pitchHz;
            in.finiteBow = input.finiteBow;
            auto copy = [](strings_r7::GestureControl& d, const GestureControl& s) {
                d.replace = s.replace; d.intervention = s.intervention; d.replacement = s.replacement;
            };
            copy(in.force, input.force);
            copy(in.velocity, input.velocity);
            copy(in.position, input.position);
            strings_r7::Construction c;
            c.stiffness = construction.stiffness;
            c.damping = construction.damping;
            c.bodySize = construction.bodySize;
            c.bodyResonance = construction.bodyResonance;
            strings_r7::Gesture g = ref->performer.process(in);
            last.force = g.force; last.velocity = g.velocity; last.beta = g.beta;
            return ref->instrument.process(input.pitchHz, g, c);
        }
        input.bowWidth = instrument.features.finiteWidth ? construction.bowWidth : 0.;
        input.rosin = instrument.features.rosinCurve ? construction.rosin : .5;
        if (ref8) {
            strings_r8::PerformerInput in;
            in.gate = input.gate; in.pitchHz = input.pitchHz; in.finiteBow = input.finiteBow;
            auto copy = [](strings_r8::GestureControl& d, const GestureControl& s) {
                d.replace = s.replace; d.intervention = s.intervention; d.replacement = s.replacement;
            };
            copy(in.force, input.force); copy(in.velocity, input.velocity); copy(in.position, input.position);
            in.humanization = input.humanization; in.intensity = input.intensity;
            in.bowWidth = input.bowWidth; in.rosin = input.rosin;
            strings_r8::Construction c;
            c.stiffness = construction.stiffness; c.damping = construction.damping; c.bodySize = construction.bodySize;
            c.bodyResonance = construction.bodyResonance; c.rosin = construction.rosin; c.bowWidth = construction.bowWidth;
            c.finger = construction.finger; c.coupling = construction.coupling;
            ref8->performer.tuning.attackCharacter = performer.tuning.attackCharacter;
            strings_r8::Gesture g = ref8->performer.process(in);
            last.force = g.force; last.velocity = g.velocity; last.beta = g.beta;
            executed = input.pitchHz;
            return ref8->instrument.process(input.pitchHz, g, c);
        }
        input.feedback = &instrument.observation();
        input.construction = &construction;
        input.fingerTechnique = construction.finger;
        Gesture g = performer.process(input);
        last = g;
        instrument.finger = performer.fingerControl();
        executed = performer.executedPitch();
        return instrument.process(executed, g, construction);
    }
    // Observation fields common to both engines.
#define VOICE_OBS(field) (ref ? (double)ref->instrument.observation().field : ref8 ? (double)ref8->instrument.observation().field : (double)instrument.observation().field)
    std::uint64_t slipOnsets() const { return (std::uint64_t)VOICE_OBS(slipOnsets); }
    std::uint64_t internalTicks() const { return (std::uint64_t)VOICE_OBS(internalTicks); }
    double loopSamples() const { return VOICE_OBS(loopSamples); }
    double internalRate() const { return VOICE_OBS(internalRate); }
    double bridgeForce() const { return VOICE_OBS(bridgeForce); }
    std::uint64_t recoveries() const { return (std::uint64_t)VOICE_OBS(recoveries); }
    std::uint64_t fingerEvents() const {
        return ref ? 0 : ref8 ? ref8->instrument.observation().fingerEvents : instrument.observation().fingerEvents;
    }
#undef VOICE_OBS
    int reversals() const { return ref ? ref->performer.reversals : ref8 ? ref8->performer.reversals : performer.reversals; }
    double travel() const { return ref ? ref->performer.travel : ref8 ? ref8->performer.travel : performer.travel; }
    Gesture last;
    double executed = 0.;
};

// Slips per period between two observation snapshots.
struct SlipWindow {
    std::uint64_t slips = 0, ticks = 0;
    void start(const Observation& o) { slips = o.slipOnsets; ticks = o.internalTicks; }
    double rate(const Observation& o) const {
        double periods = (o.internalTicks - ticks) / std::max(1., o.loopSamples);
        return periods > 0. ? (o.slipOnsets - slips) / periods : 0.;
    }
};

const char* regime(double slipsPerPeriod, double confidence, double rmsV, double drift) {
    if (rmsV < .01) return "silent";
    if (confidence < .85 || drift > 5.) return "aperiodic";
    double n = std::round(slipsPerPeriod);
    if (std::fabs(slipsPerPeriod - n) > .05) return "irregular";
    if (n == 0.) return "no-slip";
    if (n == 1.) return "helmholtz";
    return "multiple-slip";
}

// ------------------------------------------------------------------ A. pitch
struct PitchCase { double hz; std::string label; std::string group; };

void pitchDiagnostics() {
    std::vector<PitchCase> cases;
    for (int m = 36; m <= 84; ++m) cases.push_back({noteHz(m), noteName(m), "chromatic"});
    const double bases[] = {65.406, 130.813, 261.626, 523.251};
    for (double b : bases)
        for (int h = 8; h <= 15; ++h) {
            char l[32];
            std::snprintf(l, sizeof l, "%d/8 x %.2f", h, b);
            cases.push_back({b * h / 8., l, "otonal"});
        }
    const double beyond[] = {16.35, 24.5, 32.7, 41.2, 49.0, 1318.5, 1760., 2637., 3520., 4186.};
    for (double hz : beyond) {
        char l[32];
        std::snprintf(l, sizeof l, "%.1f Hz", hz);
        cases.push_back({hz, l, "beyond"});
    }
    const double rates[] = {44100., 48000., 96000.};
    struct Row { PitchMeasurement bowed, decay; double slips; bool clamped; };
    const int nc = (int)cases.size();
    std::vector<Row> rows(nc * 3);
    parallelFor(nc * 3, [&](int idx) {
        const PitchCase& pc = cases[idx % nc];
        double rate = rates[idx / nc];
        Voice v(rate);
        v.input.pitchHz = pc.hz;
        v.input.humanization = 0.;   // mechanical reference tuning (see the tuning section for h > 0)
        double low = std::max(1., 1.5 * 65.4 / pc.hz);   // allow longer settling for very low notes
        int on = (int)(rate * (1.6 + low)), total = on + (int)(rate * 1.2);
        std::vector<float> out(total);
        SlipWindow sw;
        double slips = 0.;
        for (int i = 0; i < total; ++i) {
            v.input.gate = i < on;
            out[i] = v.step();
            if (i == on - (int)(rate * 1.)) sw.start(v.instrument.observation());
            if (i == on - 1) slips = sw.rate(v.instrument.observation());
        }
        Row& r = rows[idx];
        r.bowed = measurePitch(out.data() + on - (int)(rate * 1.), (size_t)(rate * 1.), rate, pc.hz);
        // Free decay of the same string after the bow leaves: implementation tuning check.
        size_t ds = on + (int)(rate * .15);
        size_t dn = (size_t)(rate * std::min(1., std::max(.4, 40. / pc.hz)));
        r.decay = measurePitch(out.data() + ds, dn, rate, pc.hz);
        r.decay.measured = refinePitch(out.data() + ds, dn, rate, r.decay.measured > 0 ? r.decay.measured : pc.hz, 1);
        r.decay.errorCents = cents(r.decay.measured, pc.hz);
        r.slips = slips;
        r.clamped = v.instrument.observation().pitchClamped;
    });
    FILE* f = openCsv("pitch_accuracy.csv",
        "sample_rate,group,label,requested_hz,measured_hz,error_cents,confidence,drift_cents,rms_v,"
        "stable_fundamental,slips_per_period,regime,free_decay_hz,free_decay_error_cents,"
        "bowing_shift_cents,pitch_clamped");
    FILE* s = openCsv("pitch_summary.csv",
        "sample_rate,group,cases,stable,unstable,mean_error_cents,mean_abs_error_cents,max_abs_error_cents,"
        "mean_abs_free_decay_error_cents,max_abs_free_decay_error_cents,within_1_cent,within_3_cents");
    for (int ri = 0; ri < 3; ++ri) {
        const char* groups[] = {"chromatic", "otonal", "beyond", "nominal C2-C6 (chromatic+otonal)"};
        for (int gi = 0; gi < 4; ++gi) {
            int count = 0, stable = 0, w1 = 0, w3 = 0;
            double sum = 0., sumAbs = 0., maxAbs = 0., dSum = 0., dMax = 0.;
            for (int c = 0; c < nc; ++c) {
                const PitchCase& pc = cases[c];
                bool in = gi < 3 ? pc.group == groups[gi]
                                 : (pc.group != "beyond" && pc.hz >= 65. && pc.hz <= 1050.);
                if (!in) continue;
                const Row& r = rows[ri * nc + c];
                ++count;
                if (!r.bowed.stable) continue;   // unstable cases are counted, not averaged
                ++stable;
                double e = r.bowed.errorCents;
                sum += e; sumAbs += std::fabs(e); maxAbs = std::max(maxAbs, std::fabs(e));
                dSum += std::fabs(r.decay.errorCents);
                dMax = std::max(dMax, std::fabs(r.decay.errorCents));
                if (std::fabs(e) < 1.) ++w1;
                if (std::fabs(e) < 3.) ++w3;
            }
            double n = std::max(1, stable);
            std::fprintf(s, "%.0f,%s,%d,%d,%d,%.3f,%.3f,%.3f,%.3f,%.3f,%d,%d\n", rates[ri], groups[gi], count,
                         stable, count - stable, sum / n, sumAbs / n, maxAbs, dSum / n, dMax, w1, w3);
        }
        for (int c = 0; c < nc; ++c) {
            const Row& r = rows[ri * nc + c];
            const PitchCase& pc = cases[c];
            std::fprintf(f, "%.0f,%s,%s,%.4f,%.4f,%.3f,%.4f,%.3f,%.4f,%d,%.3f,%s,%.4f,%.3f,%.3f,%d\n", rates[ri],
                         pc.group.c_str(), pc.label.c_str(), pc.hz, r.bowed.measured, r.bowed.errorCents,
                         r.bowed.confidence, r.bowed.drift, r.bowed.rmsV, r.bowed.stable ? 1 : 0, r.slips,
                         regime(r.slips, r.bowed.confidence, r.bowed.rmsV, r.bowed.drift), r.decay.measured,
                         r.decay.errorCents, r.bowed.errorCents - r.decay.errorCents, r.clamped ? 1 : 0);
        }
    }
    std::fclose(f);
    std::fclose(s);
    std::printf("pitch: %d cases x 3 sample rates\n", nc);
}

// ------------------------------------------------------------------ steady-state run
struct SteadyResult {
    double rmsV, slips, confidence, errorCents, drift, centroidRatio, bridgeRms;
    std::vector<double> harmonicsDb;
};

// Protocol 0 ("from rest"): bow lands with a gentle velocity ramp, then holds a fixed gesture.
// Protocol 1 ("from Helmholtz"): Helmholtz motion is first established with the automatic
// performer's nominal force (0.6 of the Schelleng-formula maximum) for 0.6 s, then the force
// glides exponentially to the test value over 0.3 s and is held. Both analyse the last 0.5 s.
SteadyResult steady(double rate, double hz, double force, double speed, double beta, const Construction& c,
                    double seconds = 1.3, FrictionModel model = FrictionModel::Hyperbolic, int os = 0,
                    std::vector<float>* keep = nullptr, int harmonics = 16, int protocol = 0) {
    Instrument ins;
    ins.setSampleRate(rate, os);
    ins.setFrictionModel(model);
    if (protocol == 1) seconds = std::max(seconds, 1.5);
    int total = (int)(rate * seconds), win = (int)(rate * .5);
    std::vector<float> out(total), bridge(total);
    SlipWindow sw;
    double slips = 0.;
    const double nominal = .6 * schellengMaximumForce(stringImpedance(hz), speed, beta, FrictionCurve());
    for (int i = 0; i < total; ++i) {
        double t = i / rate;
        Gesture g;
        if (protocol == 1) {
            double u = std::max(0., std::min(1., (t - .6) / .3));
            g.force = nominal * std::pow(force / nominal, u) * std::min(1., t / .006);
            g.velocity = std::min(speed, 2.5 * t);
        }
        else {
            g.force = force * std::min(1., t / .006);
            g.velocity = speed * std::min(1., t / .05);
        }
        g.beta = beta;
        out[i] = ins.process(hz, g, c);
        bridge[i] = (float)ins.observation().bridgeForce;
        if (i == total - win) sw.start(ins.observation());
    }
    slips = sw.rate(ins.observation());
    SteadyResult r;
    const float* x = out.data() + total - win;
    PitchMeasurement m = measurePitch(x, win, rate, hz);
    r.rmsV = m.rmsV;
    r.slips = slips;
    r.confidence = m.confidence;
    r.errorCents = m.errorCents;
    r.drift = m.drift;
    r.bridgeRms = rms(bridge.data() + total - win, win);
    double f0 = m.measured > 0. && std::fabs(m.errorCents) < 100. ? m.measured : hz;
    std::vector<double> a = harmonicAmplitudes(x, win, rate, f0, harmonics);
    r.centroidRatio = spectralCentroid(a, f0) / f0;
    for (double v : a) r.harmonicsDb.push_back(20. * std::log10(std::max(v, 1e-9)));
    if (keep) *keep = out;
    return r;
}

// ------------------------------------------------------------------ B. Schelleng
void schellengDiagnostics() {
    const double pitches[] = {65.406, 98., 146.83, 220., 440.};
    const double speeds[] = {.05, .1, .2, .4};
    const int nb = 12, nf = 18, np = 5, ns = 4;
    std::vector<double> betas(nb), forces(nf);
    for (int i = 0; i < nb; ++i) betas[i] = .02 * std::pow(.3 / .02, i / double(nb - 1));
    for (int i = 0; i < nf; ++i) forces[i] = .01 * std::pow(2000., i / double(nf - 1));
    const int perProtocol = np * ns * nb * nf, total = 2 * perProtocol;
    std::vector<SteadyResult> res(total);
    Construction c;
    auto index = [&](int i, int& proto, int& pi, int& si, int& bi, int& fi) {
        fi = i % nf; bi = (i / nf) % nb; si = (i / nf / nb) % ns; pi = (i / nf / nb / ns) % np;
        proto = i / perProtocol;
    };
    parallelFor(total, [&](int i) {
        int proto, pi, si, bi, fi;
        index(i, proto, pi, si, bi, fi);
        res[i] = steady(48000., pitches[pi], forces[fi], speeds[si], betas[bi], c, 1.3,
                        FrictionModel::Hyperbolic, 0, nullptr, 16, proto);
    });
    FILE* f = openCsv("schelleng_map.csv",
        "protocol,pitch_hz,bow_speed_mps,beta,force_n,force_over_schelleng_max,rms_v,slips_per_period,periodicity,"
        "pitch_error_cents,pitch_drift_cents,centroid_over_f0,regime");
    FrictionCurve curve;
    const char* protoName[] = {"from_rest", "from_helmholtz"};
    for (int i = 0; i < total; ++i) {
        int proto, pi, si, bi, fi;
        index(i, proto, pi, si, bi, fi);
        const SteadyResult& r = res[i];
        double fmax = schellengMaximumForce(stringImpedance(pitches[pi]), speeds[si], betas[bi], curve);
        std::fprintf(f, "%s,%.3f,%.3f,%.5f,%.5f,%.5f,%.4f,%.4f,%.4f,%.3f,%.3f,%.3f,%s\n", protoName[proto], pitches[pi],
                     speeds[si], betas[bi], forces[fi], forces[fi] / fmax, r.rmsV, r.slips, r.confidence, r.errorCents,
                     r.drift, r.centroidRatio, regime(r.slips, r.confidence, r.rmsV, r.drift));
    }
    std::fclose(f);
    // Empirical Helmholtz force range per pitch / speed / beta (contiguous cells around the
    // largest Helmholtz run), compared with the Schelleng maximum-force formula.
    FILE* s = openCsv("schelleng_summary.csv",
        "protocol,pitch_hz,bow_speed_mps,beta,helmholtz_min_force_n,helmholtz_max_force_n,helmholtz_cells,"
        "schelleng_max_formula_n,min_over_formula_max,max_over_formula_max");
    for (int proto = 0; proto < 2; ++proto)
        for (int pi = 0; pi < np; ++pi)
            for (int si = 0; si < ns; ++si)
                for (int bi = 0; bi < nb; ++bi) {
                    double lo = 0., hi = 0.;
                    int cells = 0;
                    for (int fi = 0; fi < nf; ++fi) {
                        const SteadyResult& r = res[proto * perProtocol + ((pi * ns + si) * nb + bi) * nf + fi];
                        if (std::string(regime(r.slips, r.confidence, r.rmsV, r.drift)) == "helmholtz") {
                            if (!cells) lo = forces[fi];
                            hi = forces[fi];
                            ++cells;
                        }
                    }
                    double fmax = schellengMaximumForce(stringImpedance(pitches[pi]), speeds[si], betas[bi], curve);
                    std::fprintf(s, "%s,%.3f,%.3f,%.5f,%.5f,%.5f,%d,%.4f,%.4f,%.4f\n", protoName[proto], pitches[pi],
                                 speeds[si], betas[bi], lo, hi, cells, fmax, cells ? lo / fmax : 0., cells ? hi / fmax : 0.);
                }
    std::fclose(s);
    std::printf("schelleng: %d runs\n", total);
}

// ------------------------------------------------------------------ C. Guettler
void guettlerDiagnostics() {
    const double pitches[] = {146.83, 220.};
    const double betaList[] = {.06, .1};
    const int nf = 16, na = 14;
    std::vector<double> forces(nf), accels(na);
    for (int i = 0; i < nf; ++i) forces[i] = .03 * std::pow(10. / .03, i / double(nf - 1));
    for (int i = 0; i < na; ++i) accels[i] = .1 * std::pow(400., i / double(na - 1));
    const int total = 2 * 2 * nf * na;
    struct Row {
        double settleMs, periodsBefore, extraSlips, transientRatio, c1, c2, c3;
        bool perfect, failed;
    };
    std::vector<Row> rows(total);
    const double rate = 48000., target = .15;
    parallelFor(total, [&](int i) {
        int ai = i % na, fi = (i / na) % nf, bi = (i / na / nf) % 2, pi = i / na / nf / 2;
        double hz = pitches[pi], F = forces[fi], A = accels[ai], beta = betaList[bi];
        Instrument ins;
        ins.setSampleRate(rate);
        Construction c;
        int total = (int)(rate * .7);
        std::vector<float> out(total);
        std::vector<double> slipTimes;
        std::uint64_t prev = 0;
        for (int n = 0; n < total; ++n) {
            double t = n / rate;
            Gesture g;
            g.force = F;                      // bow placed on the string with its full force
            g.velocity = std::min(target, A * t);
            g.beta = beta;
            out[n] = ins.process(hz, g, c);
            std::uint64_t s = ins.observation().slipOnsets;
            for (std::uint64_t k = prev; k < s; ++k) slipTimes.push_back(t);
            prev = s;
        }
        const double period = 1. / hz;
        Row r{};
        r.failed = true;
        // Regular Helmholtz: from slip k on, 10 consecutive intervals within 3% of the period.
        for (size_t k = 0; k + 10 < slipTimes.size(); ++k) {
            bool ok = true;
            for (size_t j = k; j < k + 10 && ok; ++j)
                ok = std::fabs(slipTimes[j + 1] - slipTimes[j] - period) < .03 * period + 1. / rate;
            if (ok) {
                r.failed = false;
                r.settleMs = 1000. * slipTimes[k];
                double nominalPeriods = (slipTimes[k] - slipTimes[0]) / period;
                r.periodsBefore = std::round(nominalPeriods);
                r.extraSlips = k - r.periodsBefore;
                // Guettler "perfect": Helmholtz established within the first period after the first slip
                // (an immediate stick-slip chatter at the very first release is reported in extra_slips).
                r.perfect = r.periodsBefore == 0.;
                break;
            }
        }
        if (r.failed) { r.settleMs = -1.; r.periodsBefore = -1.; r.extraSlips = (double)slipTimes.size(); }
        double steadyRms = rms(out.data() + total - (int)(rate * .2), (size_t)(rate * .2));
        double transientPeak = peak(out.data(), (size_t)(rate * .15));
        r.transientRatio = steadyRms > 1e-6 ? transientPeak / (steadyRms * std::sqrt(2.)) : 0.;
        auto centroidAt = [&](double t0, double len) {
            size_t a = (size_t)(rate * t0), n = (size_t)(rate * len);
            std::vector<double> h = harmonicAmplitudes(out.data() + a, n, rate, hz, 12);
            return spectralCentroid(h, hz) / hz;
        };
        r.c1 = centroidAt(0., .04);
        r.c2 = centroidAt(.04, .06);
        r.c3 = centroidAt(.4, .2);
        rows[i] = r;
    });
    FILE* f = openCsv("guettler_attacks.csv",
        "pitch_hz,beta,force_n,acceleration_mps2,regular_after_ms,periods_before_regular,extra_slips,"
        "perfect_attack,failed,transient_peak_over_steady_peak,centroid_0_40ms,centroid_40_100ms,centroid_steady");
    for (int i = 0; i < total; ++i) {
        int ai = i % na, fi = (i / na) % nf, bi = (i / na / nf) % 2, pi = i / na / nf / 2;
        const Row& r = rows[i];
        std::fprintf(f, "%.2f,%.3f,%.4f,%.4f,%.2f,%.0f,%.0f,%d,%d,%.3f,%.3f,%.3f,%.3f\n", pitches[pi], betaList[bi],
                     forces[fi], accels[ai], r.settleMs, r.periodsBefore, r.extraSlips, r.perfect ? 1 : 0,
                     r.failed ? 1 : 0, r.transientRatio, r.c1, r.c2, r.c3);
    }
    std::fclose(f);
    std::printf("guettler: %d attacks\n", total);
}

// ------------------------------------------------------------------ D. spectral
void spectralDiagnostics() {
    const double rate = 48000.;
    struct Sweep { const char* name; int which; double lo, hi; };
    const Sweep sweeps[] = {
        {"bow_force_intervention", 0, -1., 1.}, {"bow_velocity_intervention", 1, -1., 1.},
        {"bow_position_intervention", 2, -1., 1.}, {"stiffness", 3, 0., 1.}, {"damping", 4, 0., 1.},
        {"body_size", 5, 0., 1.}, {"body_resonance", 6, 0., 1.}};
    const double pitches[] = {65.406, 220.};
    const int steps = 9;
    struct Row { SteadyResult r; double force, speed, beta; std::vector<double> bridgeDb; };
    const int total = 7 * 2 * steps;
    std::vector<Row> rows(total);
    parallelFor(total, [&](int i) {
        int k = i % steps, pi = (i / steps) % 2, si = i / steps / 2;
        const Sweep& sw = sweeps[si];
        double value = sw.lo + (sw.hi - sw.lo) * k / (steps - 1);
        Voice v(rate, 0, kMechanical);
        v.input.pitchHz = pitches[pi];
        v.input.gate = true;
        if (sw.which == 0) v.input.force.intervention = value;
        if (sw.which == 1) v.input.velocity.intervention = value;
        if (sw.which == 2) v.input.position.intervention = value;
        if (sw.which == 3) v.construction.stiffness = value;
        if (sw.which == 4) v.construction.damping = value;
        if (sw.which == 5) v.construction.bodySize = value;
        if (sw.which == 6) v.construction.bodyResonance = value;
        int total = (int)(rate * 2.), win = (int)(rate * .6);
        std::vector<float> out(total), bridge(total);
        SlipWindow slw;
        for (int n = 0; n < total; ++n) {
            out[n] = v.step();
            bridge[n] = (float)v.instrument.observation().bridgeForce;
            if (n == total - win) slw.start(v.instrument.observation());
        }
        Row& row = rows[i];
        const float* x = out.data() + total - win;
        PitchMeasurement m = measurePitch(x, win, rate, pitches[pi]);
        double f0 = m.measured > 0. && std::fabs(m.errorCents) < 100. ? m.measured : pitches[pi];
        row.r.rmsV = m.rmsV; row.r.confidence = m.confidence; row.r.errorCents = m.errorCents; row.r.drift = m.drift;
        row.r.slips = slw.rate(v.instrument.observation());
        std::vector<double> a = harmonicAmplitudes(x, win, rate, f0, 20);
        row.r.centroidRatio = spectralCentroid(a, f0) / f0;
        for (double h : a) row.r.harmonicsDb.push_back(20. * std::log10(std::max(h, 1e-9)));
        std::vector<double> b = harmonicAmplitudes(bridge.data() + total - win, win, rate, f0, 20);
        for (double h : b) row.bridgeDb.push_back(20. * std::log10(std::max(h, 1e-9)));
        row.force = v.last.force; row.speed = v.last.velocity; row.beta = v.last.beta;
    });
    std::string header = "parameter,value,pitch_hz,final_force_n,final_velocity_mps,final_beta,rms_v,slips_per_period,"
                         "periodicity,pitch_error_cents,regime,audio_centroid_over_f0";
    for (int h = 1; h <= 20; ++h) header += ",audio_h" + std::to_string(h) + "_db";
    for (int h = 1; h <= 20; ++h) header += ",string_h" + std::to_string(h) + "_db";
    FILE* f = openCsv("spectral_sweeps.csv", header.c_str());
    for (int i = 0; i < total; ++i) {
        int k = i % steps, pi = (i / steps) % 2, si = i / steps / 2;
        const Sweep& sw = sweeps[si];
        const Row& row = rows[i];
        std::fprintf(f, "%s,%.3f,%.3f,%.4f,%.4f,%.4f,%.4f,%.3f,%.4f,%.3f,%s,%.3f", sw.name,
                     sw.lo + (sw.hi - sw.lo) * k / (steps - 1), pitches[pi], row.force, row.speed, row.beta, row.r.rmsV,
                     row.r.slips, row.r.confidence, row.r.errorCents,
                     regime(row.r.slips, row.r.confidence, row.r.rmsV, row.r.drift), row.r.centroidRatio);
        for (double d : row.r.harmonicsDb) std::fprintf(f, ",%.2f", d);
        for (double d : row.bridgeDb) std::fprintf(f, ",%.2f", d);
        std::fprintf(f, "\n");
    }
    std::fclose(f);

    // Inharmonicity of the free string after the bow lifts, versus Stiffness.
    FILE* g = openCsv("stiffness_inharmonicity.csv",
        "stiffness,B,pitch_hz,partial,expected_hz_theory,measured_hz,deviation_from_harmonic_cents,"
        "theory_deviation_cents,amplitude_db,bowed_slips_per_period,bowed_pitch_error_cents");
    const int ns = 6;
    std::vector<std::string> lines(ns * 2);
    parallelFor(ns * 2, [&](int i) {
        double s = i % ns / double(ns - 1);
        double hz = i / ns ? 220. : 98.;
        Voice v(rate, 0, kMechanical);
        v.construction.stiffness = s;
        v.construction.damping = .3;
        v.input.pitchHz = hz;
        int on = (int)(rate * 1.2), total = on + (int)(rate * 1.5);
        std::vector<float> out(total);
        SlipWindow sw;
        double slips = 0.;
        for (int n = 0; n < total; ++n) {
            v.input.gate = n < on;
            out[n] = v.step();
            if (n == on - (int)(rate * .5)) sw.start(v.instrument.observation());
            if (n == on - 1) slips = sw.rate(v.instrument.observation());
        }
        PitchMeasurement bowed = measurePitch(out.data() + on - (int)(rate * .5), (size_t)(rate * .5), rate, hz);
        double B = constructionPhysics(v.construction).inharmonicity;
        size_t a = on + (size_t)(rate * .1), n = (size_t)(rate * 1.);
        double f1 = peakNear(out.data() + a, n, rate, hz, hz * .03, nullptr);
        std::string text;
        for (int k = 1; k <= 15; ++k) {
            double theory = k * hz * std::sqrt((1. + B * k * k) / (1. + B));
            if (theory > .4 * rate) break;
            double amp = 0.;
            double fk = peakNear(out.data() + a, n, rate, theory, std::max(3., theory * .01), &amp);
            char line[256];
            std::snprintf(line, sizeof line, "%.3f,%.3g,%.2f,%d,%.3f,%.3f,%.2f,%.2f,%.2f,%.3f,%.3f\n", s, B, hz, k,
                          theory, fk, cents(fk, k * f1), cents(theory, k * hz), 20. * std::log10(std::max(amp, 1e-9)),
                          slips, bowed.errorCents);
            text += line;
        }
        lines[i] = text;
    });
    for (auto& l : lines) std::fputs(l.c_str(), g);
    std::fclose(g);
    std::printf("spectral: %d sustained tones + stiffness decays\n", total);
}

// ------------------------------------------------------------------ E. stability
struct Health {
    std::uint64_t samples = 0, nonfinite = 0;
    double maxAbs = 0., maxStep = 0., maxBlockDc = 0., minBlockRms = 1e9, maxBlockRms = 0.;
    std::uint64_t recoveries = 0;
    double blockSum = 0., blockSq = 0.;
    int blockN = 0, blockLen = 48000;
    float prev = 0.f;
    std::vector<std::pair<double, double>> blocks;   // rms, dc per block
    void add(float x) {
        ++samples;
        if (!(x == x) || std::fabs(x) > 1e30f) { ++nonfinite; return; }
        maxAbs = std::max(maxAbs, (double)std::fabs(x));
        maxStep = std::max(maxStep, (double)std::fabs(x - prev));
        prev = x;
        blockSum += x; blockSq += double(x) * x;
        if (++blockN == blockLen) {
            double dc = blockSum / blockN, r = std::sqrt(blockSq / blockN);
            blocks.push_back({r, dc});
            maxBlockDc = std::max(maxBlockDc, std::fabs(dc));
            minBlockRms = std::min(minBlockRms, r);
            maxBlockRms = std::max(maxBlockRms, r);
            blockSum = blockSq = 0.; blockN = 0;
        }
    }
};

void stabilityDiagnostics() {
    const double rate = 48000.;
    FILE* f = openCsv("stability.csv",
        "test,simulated_seconds,samples,nonfinite,max_abs_v,max_sample_step_v,max_block_dc_v,min_block_rms_v,"
        "max_block_rms_v,recoveries,reversals,notes,result,notes_text");
    std::mutex lock;
    auto report = [&](const char* name, double secs, const Health& h, std::uint64_t rec, int reversals, int notes,
                      bool pass, const std::string& text) {
        std::lock_guard<std::mutex> g(lock);
        std::fprintf(f, "%s,%.1f,%llu,%llu,%.3f,%.3f,%.4f,%.4f,%.3f,%llu,%d,%d,%s,\"%s\"\n", name, secs,
                     (unsigned long long)h.samples, (unsigned long long)h.nonfinite, h.maxAbs, h.maxStep, h.maxBlockDc,
                     h.minBlockRms, h.maxBlockRms, (unsigned long long)rec, reversals, notes, pass ? "pass" : "FAIL",
                     text.c_str());
        std::fflush(f);
    };
    std::vector<std::function<void()>> tests;

    tests.push_back([&]() {   // 1. extended sustain: 30 simulated minutes, one bow stroke (infinite bow)
        Voice v(rate);
        v.input.pitchHz = 146.83;
        v.input.gate = true;
        Health h;
        double secs = 1800.;
        FILE* blocksCsv = std::fopen((outDir + "/long_sustain_blocks.csv").c_str(), "w");
        std::fprintf(blocksCsv, "second,rms_v,dc_v,slips_per_period\n");
        SlipWindow sw;
        sw.start(v.instrument.observation());
        for (long n = 0; n < (long)(rate * secs); ++n) {
            h.add(v.step());
            if ((n + 1) % (long)(rate * 10.) == 0) {
                const auto& b = h.blocks.back();
                std::fprintf(blocksCsv, "%.0f,%.5f,%.6f,%.4f\n", (n + 1) / rate, b.first, b.second,
                             sw.rate(v.instrument.observation()));
                sw.start(v.instrument.observation());
            }
        }
        std::fclose(blocksCsv);
        bool pass = !h.nonfinite && h.maxAbs < 30. && h.minBlockRms > .2 * h.maxBlockRms && h.maxBlockDc < .05;
        report("long_sustain_30min_D3", secs, h, v.instrument.observation().recoveries, 0, 1, pass,
               "rms of every 1 s block within 5x of the maximum; |dc| < 50 mV");
    });
    tests.push_back([&]() {   // 2. finite bow reversals
        Voice v(rate);
        v.input.pitchHz = 110.;
        v.input.gate = true;
        v.input.finiteBow = true;
        Health h;
        h.blockLen = 2400;    // 50 ms blocks to see dips at reversals
        double secs = 120.;
        for (long n = 0; n < (long)(rate * secs); ++n) h.add(v.step());
        std::vector<double> r;
        for (size_t i = 40; i < h.blocks.size(); ++i) r.push_back(h.blocks[i].first);
        std::sort(r.begin(), r.end());
        double median = r[r.size() / 2], low = r[r.size() / 100];
        char text[200];
        std::snprintf(text, sizeof text, "median 50ms rms %.3f V; 1st percentile %.3f V (ratio %.2f) across reversals",
                      median, low, low / median);
        bool pass = !h.nonfinite && v.performer.reversals > 20 && low > .2 * median;
        report("finite_bow_reversals_A2", secs, h, v.instrument.observation().recoveries, v.performer.reversals, 1,
               pass, text);
    });
    tests.push_back([&]() {   // 3. repeated attacks with random pitches, gaps and legato
        Voice v(rate);
        Health h;
        std::uint32_t seed = 12345;
        auto rnd = [&]() { seed = seed * 1664525u + 1013904223u; return (seed >> 8) / double(1u << 24); };
        int notes = 0;
        long n = 0;
        while (notes < 400) {
            double len = .05 + .4 * rnd(), gap = rnd() < .3 ? 0. : .005 + .2 * rnd();
            v.input.pitchHz = 65.4 * std::pow(2., 4. * rnd());
            for (long k = 0; k < (long)(rate * len); ++k, ++n) { v.input.gate = true; h.add(v.step()); }
            for (long k = 0; k < (long)(rate * gap); ++k, ++n) { v.input.gate = false; h.add(v.step()); }
            ++notes;
        }
        bool pass = !h.nonfinite && h.maxAbs < 40.;
        report("repeated_attacks_400", n / rate, h, v.instrument.observation().recoveries, 0, notes, pass,
               "random pitch C2-C6, 50-450 ms notes, 30% without gaps");
    });
    tests.push_back([&]() {   // 4. glissandi
        Voice v(rate);
        v.input.gate = true;
        Health h;
        double secs = 120.;
        double maxTrack = 0.;
        for (long n = 0; n < (long)(rate * secs); ++n) {
            double t = n / rate;
            double oct = 2. * (1. - std::cos(2. * kPi * t / 60.));   // C2 -> C6 -> C2 every 60 s
            v.input.pitchHz = 65.406 * std::pow(2., oct);
            h.add(v.step());
        }
        (void)maxTrack;
        bool pass = !h.nonfinite && h.maxAbs < 40. && h.minBlockRms > .01;
        report("glissando_C2_C6_120s", secs, h, v.instrument.observation().recoveries, 0, 1, pass,
               "continuous 4-octave sweeps with gate held; min 1 s block rms > 10 mV");
    });
    tests.push_back([&]() {   // 5. slow modulation of every control
        Voice v(rate);
        v.input.gate = true;
        v.input.pitchHz = 98.;
        Health h;
        double secs = 240.;
        for (long n = 0; n < (long)(rate * secs); ++n) {
            double t = n / rate;
            auto lfo = [&](double period, double phase) { return std::sin(2. * kPi * (t / period + phase)); };
            v.input.force.intervention = .8 * lfo(37., 0.);
            v.input.velocity.intervention = .8 * lfo(23., .2);
            v.input.position.intervention = .8 * lfo(29., .4);
            v.construction.stiffness = .5 + .5 * lfo(41., .1);
            v.construction.damping = .5 + .45 * lfo(31., .3);
            v.construction.bodySize = .5 + .5 * lfo(43., .5);
            v.construction.bodyResonance = .5 + .5 * lfo(47., .7);
            v.input.pitchHz = 98. * std::pow(2., lfo(53., 0.));
            h.add(v.step());
        }
        bool pass = !h.nonfinite && h.maxAbs < 60.;
        report("slow_modulation_all_controls", secs, h, v.instrument.observation().recoveries, 0, 1, pass,
               "all seven gesture/construction controls and pitch modulated with incommensurate LFOs");
    });
    tests.push_back([&]() {   // 6. abrupt random jumps including extremes and Replace values
        Voice v(rate);
        Health h;
        std::uint32_t seed = 777;
        auto rnd = [&]() { seed = seed * 1664525u + 1013904223u; return (seed >> 8) / double(1u << 24); };
        double secs = 120.;
        for (long n = 0; n < (long)(rate * secs); ++n) {
            if (n % 2400 == 0) {
                v.input.gate = rnd() < .8;
                v.input.pitchHz = 8. * std::pow(2., 10. * rnd());
                v.input.force.replace = rnd() < .2;
                v.input.force.replacement = 24. * rnd() - 2.;
                v.input.force.intervention = 6. * rnd() - 3.;
                v.input.velocity.replace = rnd() < .2;
                v.input.velocity.replacement = 24. * rnd() - 12.;
                v.input.velocity.intervention = 6. * rnd() - 3.;
                v.input.position.replace = rnd() < .2;
                v.input.position.replacement = 24. * rnd() - 12.;
                v.input.position.intervention = 6. * rnd() - 3.;
                v.input.finiteBow = rnd() < .5;
                v.construction.stiffness = rnd(); v.construction.damping = rnd();
                v.construction.bodySize = rnd(); v.construction.bodyResonance = rnd();
            }
            h.add(v.step());
        }
        bool pass = !h.nonfinite && v.instrument.observation().recoveries == 0 && h.maxAbs < 1000.;
        char text[160];
        std::snprintf(text, sizeof text, "every 50 ms: random gate, 8 Hz-8 kHz pitch, out-of-range CV, mode flips");
        report("abrupt_random_changes", secs, h, v.instrument.observation().recoveries, v.performer.reversals, 0, pass, text);
    });
    tests.push_back([&]() {   // 7. extreme corners of the control space
        Health hAll;
        std::uint64_t rec = 0;
        int combos = 0;
        for (int mask = 0; mask < 128; ++mask) {
            Voice v(rate);
            v.input.gate = true;
            v.input.pitchHz = mask & 64 ? 1500. : 30.;
            v.input.force.intervention = mask & 1 ? 2. : -2.;
            v.input.velocity.intervention = mask & 2 ? 2. : -2.;
            v.input.position.intervention = mask & 4 ? 2.5 : -2.5;
            v.construction.stiffness = mask & 8 ? 1. : 0.;
            v.construction.damping = mask & 16 ? 1. : 0.;
            v.construction.bodySize = mask & 32 ? 1. : 0.;
            v.construction.bodyResonance = mask & 32 ? 0. : 1.;
            for (long n = 0; n < (long)(rate * 2.); ++n) hAll.add(v.step());
            rec += v.instrument.observation().recoveries;
            ++combos;
        }
        report("extreme_corners_128", combos * 2., hAll, rec, 0, combos, !hAll.nonfinite && rec == 0 && hAll.maxAbs < 1000.,
               "every combination of extreme interventions/construction at 30 Hz and 1.5 kHz");
    });
    tests.push_back([&]() {   // 8. silence and release
        Voice v(rate);
        Health h;
        v.input.pitchHz = 98.;
        double peakOn = 0., tailRms = 1., dcTail = 0.;
        bool exactSilenceBefore = true;
        for (long n = 0; n < (long)(rate * 1.); ++n) { float x = v.step(); if (x != 0.f) exactSilenceBefore = false; h.add(x); }
        for (long n = 0; n < (long)(rate * 2.); ++n) { v.input.gate = true; float x = v.step(); peakOn = std::max(peakOn, (double)std::fabs(x)); h.add(x); }
        std::vector<float> tail;
        for (long n = 0; n < (long)(rate * 30.); ++n) { v.input.gate = false; float x = v.step(); tail.push_back(x); h.add(x); }
        size_t last = (size_t)rate;
        tailRms = rms(tail.data() + tail.size() - last, last);
        dcTail = mean(tail.data() + tail.size() - last, last);
        // time to fall 60 dB below the sustained peak (natural decay, not gated)
        double t60 = -1.;
        for (size_t i = 0; i + 4800 < tail.size(); i += 2400)
            if (rms(tail.data() + i, 4800) * std::sqrt(2.) < peakOn * 1e-3) { t60 = i / rate; break; }
        char text[200];
        std::snprintf(text, sizeof text,
                      "silent before gate: %s; decay to -60 dB re peak after %.2f s; final 1 s rms %.2e V dc %.2e V",
                      exactSilenceBefore ? "exact zero" : "non-zero", t60, tailRms, dcTail);
        bool pass = exactSilenceBefore && t60 > .2 && tailRms < 1e-3 && std::fabs(dcTail) < 1e-4;
        report("silence_and_release", 33., h, v.instrument.observation().recoveries, 0, 1, pass, text);
    });
    tests.push_back([&]() {   // 9. sample-rate changes and reset while sounding
        Voice v(rate);
        v.input.gate = true;
        v.input.pitchHz = 220.;
        Health h;
        const double rates[] = {48000., 44100., 96000., 22050., 192000., 48000.};
        double secs = 0.;
        for (double r : rates) {
            v.instrument.setSampleRate(r);
            v.performer.setSampleRate(r);
            for (long n = 0; n < (long)(r * 1.5); ++n) h.add(v.step());
            v.instrument.reset();
            for (long n = 0; n < (long)(r * .5); ++n) h.add(v.step());
            secs += 2.;
        }
        report("sample_rate_change_and_reset", secs, h, v.instrument.observation().recoveries, 0, 1,
               !h.nonfinite && v.instrument.observation().recoveries == 0,
               "rates 48k/44.1k/96k/22.05k/192k/48k with resets while the gate is high");
    });
    tests.push_back([&]() {   // 10. nonfinite and absurd inputs
        Voice v(rate);
        Health h;
        double nanv = std::nan("");
        for (long n = 0; n < (long)(rate * 4.); ++n) {
            v.input.gate = true;
            int phase = (int)(n / 24000);
            v.input.pitchHz = phase == 1 ? nanv : (phase == 3 ? 1e9 : 110.);
            v.input.force.intervention = phase == 2 ? nanv : 0.;
            v.input.velocity.replace = phase == 4;
            v.input.velocity.replacement = phase == 4 ? INFINITY : 0.;
            v.construction.damping = phase == 5 ? nanv : .5;
            h.add(v.step());
        }
        report("nonfinite_inputs", 4., h, v.instrument.observation().recoveries, 0, 1,
               !h.nonfinite && v.instrument.observation().recoveries == 0,
               "NaN/inf/1e9 Hz on pitch, intervention, replacement and construction inputs");
    });
    tests.push_back([&]() {   // 11. R8: slow modulation of Humanization, Rosin, width, finger and coupling
        Voice v(rate);
        v.input.gate = true;
        v.input.pitchHz = 146.83;
        v.input.finiteBow = true;
        Health h;
        double secs = 240.;
        for (long n = 0; n < (long)(rate * secs); ++n) {
            double t = n / rate;
            auto lfo = [&](double period, double phase) { return std::sin(2. * kPi * (t / period + phase)); };
            v.input.humanization = .5 + .5 * lfo(19., 0.);
            v.construction.rosin = .5 + .5 * lfo(27., .3);
            v.construction.bowWidth = .5 + .5 * lfo(33., .6);
            v.construction.finger = .5 + .5 * lfo(39., .1);
            v.construction.coupling = .5 + .5 * lfo(45., .8);
            v.construction.bodyResonance = .5 + .5 * lfo(51., .4);
            v.input.pitchHz = 146.83 * std::pow(2., .8 * lfo(57., 0.));
            h.add(v.step());
        }
        bool pass = !h.nonfinite && h.maxAbs < 60. && h.minBlockRms > .01 && v.recoveries() == 0;
        report("slow_modulation_r8_controls", secs, h, v.recoveries(), v.reversals(), 1, pass,
               "Humanization, Rosin, width, finger, coupling, resonance and pitch with incommensurate LFOs; finite bow");
    });
    tests.push_back([&]() {   // 12. R8: abrupt random jumps of the new controls (CV extremes, audio-rate steps)
        Voice v(rate);
        Health h;
        std::uint32_t seed = 4242;
        auto rnd = [&]() { seed = seed * 1664525u + 1013904223u; return (seed >> 8) / double(1u << 24); };
        double secs = 120.;
        for (long n = 0; n < (long)(rate * secs); ++n) {
            if (n % 1200 == 0) {
                v.input.gate = rnd() < .85;
                v.input.pitchHz = 30. * std::pow(2., 6. * rnd());
                v.input.humanization = 3. * rnd() - 1.;   // out of range on purpose (clamped)
                v.construction.rosin = 3. * rnd() - 1.;
                v.construction.bowWidth = 3. * rnd() - 1.;
                v.construction.finger = 3. * rnd() - 1.;
                v.construction.coupling = 3. * rnd() - 1.;
                v.construction.bodyResonance = rnd();
                v.construction.bodySize = rnd();
                v.input.finiteBow = rnd() < .5;
                v.input.force.intervention = 4. * rnd() - 2.;
            }
            h.add(v.step());
        }
        bool pass = !h.nonfinite && v.recoveries() == 0 && h.maxAbs < 1000.;
        report("abrupt_random_r8_controls", secs, h, v.recoveries(), v.reversals(), 0, pass,
               "every 25 ms: random Humanization/Rosin/width/finger/coupling incl. out-of-range values");
    });
    parallelFor((int)tests.size(), [&](int i) { tests[i](); });
    std::fclose(f);
    std::printf("stability: %d tests\n", (int)tests.size());
}

// ------------------------------------------------------------------ oversampling and friction
// Simulation-only cost in microseconds per second of audio (no analysis inside the timing).
double simulationCost(double rate, int os, double hz, FrictionModel model) {
    Voice v(rate, os);
    v.instrument.setFrictionModel(model);
    v.input.gate = true;
    v.input.pitchHz = hz;
    long total = (long)(rate * 2.);
    volatile float sink = 0.f;
    auto t0 = std::chrono::steady_clock::now();
    for (long n = 0; n < total; ++n) sink = sink + v.step();
    return std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count() / 2.;
}

void oversamplingDiagnostics() {
    // Aliasing indicator: energy more than 3 FFT bins from any harmonic, relative to the total
    // (Hann window, 0.5 s of sustained default bowing). Aliased friction products fall off the
    // harmonic grid; lower is better. About -32 dB is the measurement (window leakage) floor.
    FILE* f = openCsv("oversampling.csv",
        "sample_rate,oversample,internal_rate,pitch_hz,slips_per_period,pitch_error_cents,"
        "non_harmonic_energy_db,us_per_second_of_audio");
    const double pitches[] = {110., 440., 880., 1320., 1760.};
    struct Row { double slips, err, floorDb, us; };
    std::vector<Row> rows(2 * 3 * 5);
    const double rates[] = {44100., 48000.};
    const int factors[] = {1, 2, 4};
    parallelFor((int)rows.size(), [&](int i) {
        double rate = rates[i / 15];
        int os = factors[(i / 5) % 3];
        double hz = pitches[i % 5];
        Voice v(rate, os, kMechanical);
        v.input.gate = true;
        v.input.pitchHz = hz;
        size_t total = (size_t)(rate * 1.5), win = (size_t)(rate * .5);
        std::vector<float> out(total);
        SlipWindow sw;
        for (size_t n = 0; n < total; ++n) {
            out[n] = v.step();
            if (n == total - win) sw.start(v.instrument.observation());
        }
        const float* x = out.data() + total - win;
        PitchMeasurement m = measurePitch(x, win, rate, hz);
        double f0 = m.measured > 0. ? m.measured : hz;
        rows[i] = {sw.rate(v.instrument.observation()), m.errorCents, nonHarmonicEnergyDb(x, win, rate, f0), 0.};
    });
    for (size_t i = 0; i < rows.size(); ++i) {
        double rate = rates[i / 15];
        int os = factors[(i / 5) % 3];
        rows[i].us = simulationCost(rate, os, pitches[i % 5], FrictionModel::Hyperbolic);
        std::fprintf(f, "%.0f,%d,%.0f,%.1f,%.3f,%.3f,%.1f,%.0f\n", rate, os, rate * os, pitches[i % 5], rows[i].slips,
                     rows[i].err, rows[i].floorDb, rows[i].us);
    }
    std::fclose(f);

    FILE* g = openCsv("friction_models.csv",
        "model,pitch_hz,force_over_schelleng_max,beta,rms_v,slips_per_period,periodicity,pitch_error_cents,"
        "centroid_over_f0,regime");
    for (int model = 0; model < 2; ++model)
        for (double hz : {98., 220.})
            for (double rel : {.05, .15, .3, .6, 1.2})
                for (double beta : {.06, .12}) {
                    double F = rel * schellengMaximumForce(stringImpedance(hz), .15, beta, FrictionCurve());
                    SteadyResult r = steady(48000., hz, F, .15, beta, Construction(), 1.3, (FrictionModel)model);
                    std::fprintf(g, "%s,%.1f,%.2f,%.2f,%.4f,%.3f,%.4f,%.3f,%.3f,%s\n",
                                 model ? "smooth_memoryless" : "hyperbolic_hysteresis", hz, rel, beta, r.rmsV, r.slips,
                                 r.confidence, r.errorCents, r.centroidRatio,
                                 regime(r.slips, r.confidence, r.rmsV, r.drift));
                }
    std::fclose(g);
    std::printf("oversampling and friction comparisons written\n");
}

// ------------------------------------------------------------------ F. benchmark
void benchmark() {
    FILE* f = openCsv("benchmark.csv",
        "sample_rate,instances,scenario,audio_seconds,wall_seconds,realtime_factor,percent_of_one_core,"
        "us_per_sample_per_instance,worst_block_us_64,worst_block_percent_of_budget");
    for (double rate : {44100., 48000., 96000.})
        for (int count : {1, 4, 8, 16})
            for (int scenario = 0; scenario < 2; ++scenario) {
                std::vector<Voice*> voices;
                for (int i = 0; i < count; ++i) {
                    Voice* v = new Voice(rate);
                    v->input.gate = true;
                    v->input.pitchHz = 65.4 * std::pow(2., (i % 8) * .5);
                    voices.push_back(v);
                }
                double secs = 10.;
                long total = (long)(rate * secs);
                double worst = 0.;
                volatile float sink = 0.f;
                auto t0 = std::chrono::steady_clock::now();
                for (long n = 0; n < total; n += 64) {
                    auto b0 = std::chrono::steady_clock::now();
                    for (long k = n; k < n + 64 && k < total; ++k) {
                        double t = k / rate;
                        for (int i = 0; i < count; ++i) {
                            Voice* v = voices[i];
                            if (scenario == 1) {
                                double ph = t * (.3 + .05 * i);
                                v->input.pitchHz = 65.4 * std::pow(2., (i % 8) * .5 + std::sin(ph));
                                v->input.force.intervention = .5 * std::sin(1.3 * ph);
                                v->input.position.intervention = .5 * std::sin(.7 * ph);
                                v->construction.stiffness = .5 + .4 * std::sin(.9 * ph);
                                v->construction.bodySize = .5 + .4 * std::sin(1.1 * ph);
                                v->construction.bodyResonance = .5 + .4 * std::sin(.5 * ph);
                                v->input.gate = std::fmod(t + .37 * i, 2.) < 1.6;
                            }
                            sink = sink + v->step();
                        }
                    }
                    double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - b0).count();
                    if (n > (long)rate) worst = std::max(worst, us);
                }
                double wall = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
                double budget = 64. / rate * 1e6;
                std::fprintf(f, "%.0f,%d,%s,%.1f,%.4f,%.1f,%.2f,%.4f,%.1f,%.1f\n", rate, count,
                             scenario ? "modulated" : "static", secs, wall, secs / wall, 100. * wall / secs,
                             wall / (total * (double)count) * 1e6, worst, 100. * worst / budget);
                for (Voice* v : voices) delete v;
            }
    // Component costs at 48 kHz (one instance, static sustained tone).
    auto timeIt = [&](const char* label, std::function<void(Voice&)> setup, std::function<float(Voice&)> step) {
        Voice v(48000.);
        v.input.gate = true;
        v.input.pitchHz = 110.;
        setup(v);
        long total = 48000L * 10;
        volatile float sink = 0.f;
        auto t0 = std::chrono::steady_clock::now();
        for (long n = 0; n < total; ++n) sink = sink + step(v);
        double wall = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        std::fprintf(f, "48000,1,component:%s,10.0,%.4f,%.1f,%.2f,%.4f,,\n", label, wall, 10. / wall, 10. * wall,
                     wall / total * 1e6);
    };
    timeIt("full_voice", [](Voice&) {}, [](Voice& v) { return v.step(); });
    timeIt("performer_only", [](Voice&) {}, [](Voice& v) { return (float)v.performer.process(v.input).force; });
    timeIt("string_without_body", [](Voice& v) { v.instrument.bodyEnabled = false; }, [](Voice& v) { return v.step(); });
    timeIt("smooth_friction_model", [](Voice& v) { v.instrument.setFrictionModel(FrictionModel::Smooth); },
           [](Voice& v) { return v.step(); });
    timeIt("no_oversampling_os1", [](Voice& v) { v.instrument.setSampleRate(48000., 1); }, [](Voice& v) { return v.step(); });
    {
        // Cost of the benchmark's own modulation driver (sin/pow per control), to be subtracted
        // from the "modulated" rows when judging the DSP alone.
        Voice v(48000.);
        long total = 48000L * 10;
        volatile double sink = 0.;
        auto t0 = std::chrono::steady_clock::now();
        for (long n = 0; n < total; ++n) {
            double t = n / 48000., ph = t * .3;
            v.input.pitchHz = 65.4 * std::pow(2., std::sin(ph));
            v.input.force.intervention = .5 * std::sin(1.3 * ph);
            v.input.position.intervention = .5 * std::sin(.7 * ph);
            v.construction.stiffness = .5 + .4 * std::sin(.9 * ph);
            v.construction.bodySize = .5 + .4 * std::sin(1.1 * ph);
            v.construction.bodyResonance = .5 + .4 * std::sin(.5 * ph);
            v.input.gate = std::fmod(t, 2.) < 1.6;
            sink = sink + v.input.pitchHz + v.construction.bodySize;
        }
        double wall = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        std::fprintf(f, "48000,1,component:modulation_driver_only,10.0,%.4f,%.1f,%.2f,%.4f,,\n", wall, 10. / wall,
                     10. * wall, wall / total * 1e6);
    }
    {
        // Cost of modulating each input alone (DSP only; LFO values precomputed).
        const char* names[] = {"static", "pitch_glide", "stiffness", "damping", "body_size_and_resonance",
                               "force_and_position", "gate_toggles"};
        const long N = 480000;
        std::vector<double> lfo(N), hz(N);
        for (long n = 0; n < N; ++n) { lfo[n] = std::sin(n / 48000. * 2.); hz[n] = 110. * std::pow(2., lfo[n]); }
        for (int s = 0; s < 7; ++s) {
            Voice v(48000.);
            v.input.gate = true;
            v.input.pitchHz = 110.;
            volatile float sink = 0.f;
            auto t0 = std::chrono::steady_clock::now();
            for (long n = 0; n < N; ++n) {
                double l = lfo[n];
                if (s == 1) v.input.pitchHz = hz[n];
                if (s == 2) v.construction.stiffness = .5 + .4 * l;
                if (s == 3) v.construction.damping = .5 + .4 * l;
                if (s == 4) { v.construction.bodySize = .5 + .4 * l; v.construction.bodyResonance = .5 - .4 * l; }
                if (s == 5) { v.input.force.intervention = .5 * l; v.input.position.intervention = .5 * l; }
                if (s == 6) v.input.gate = (n / 30000) % 2 == 0;
                sink = sink + v.step();
            }
            double wall = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
            std::fprintf(f, "48000,1,modulating_only:%s,10.0,%.4f,%.1f,%.2f,%.4f,,\n", names[s], wall, 10. / wall,
                         10. * wall, wall / N * 1e6);
        }
    }
    std::fclose(f);
    std::printf("benchmark written\n");
}

// ------------------------------------------------------------------ WAV examples
struct Script {
    const char* file;
    const char* description;
    double seconds;
    std::function<void(double t, Voice& v)> control;
    bool finite;
    int config;
    Script(const char* f, const char* d, double s, std::function<void(double, Voice&)> c, bool fin, int cfg = kCombined)
        : file(f), description(d), seconds(s), control(c), finite(fin), config(cfg) {}
};

void wavExamples() {
    const double rate = 48000.;
    const double C2 = 65.406, G2 = 98., D3 = 146.83, A3 = 220., C3 = 130.813;
    auto notes = [](double t, const std::vector<std::pair<double, double>>& seq, double gap, double& hz) {
        // seq: (hz, duration); returns gate
        double s = 0.;
        for (auto& n : seq) {
            if (t < s + n.second) { hz = n.first; return t < s + n.second - gap; }
            s += n.second;
        }
        hz = seq.back().first;
        return false;
    };
    auto lin = [](double t, double t0, double t1, double a, double b) {
        double u = std::max(0., std::min(1., (t - t0) / (t1 - t0)));
        return a + (b - a) * u;
    };
    std::vector<Script> scripts;
    scripts.push_back({"01_default_cello.wav", "C3, G2, D3, A3, C2, 3.2 s each with 0.8 s release gaps; all controls default.",
        20., [=](double t, Voice& v) {
            double hz;
            v.input.gate = notes(t, {{C3, 4.}, {G2, 4.}, {D3, 4.}, {A3, 4.}, {C2, 4.}}, .8, hz);
            v.input.pitchHz = hz; }, false});
    scripts.push_back({"02_registers.wav", "C2, E2, A2 / D3, A3, D4 / A4, E5, A5, C6: 2.2 s notes, 0.5 s gaps, defaults.",
        27., [=](double t, Voice& v) {
            double hz;
            v.input.gate = notes(t, {{C2, 2.7}, {82.41, 2.7}, {110., 2.7}, {D3, 2.7}, {A3, 2.7}, {293.66, 2.7},
                                     {440., 2.7}, {659.26, 2.7}, {880., 2.7}, {1046.5, 2.7}}, .5, hz);
            v.input.pitchHz = hz; }, false});
    scripts.push_back({"03_otonal_scale.wav",
        "Harmonics 8-16 over C2 (ratios 8/8..16/8 x 130.81 Hz = C3..C4), ascending then descending, 1.1 s notes with 0.25 s gaps.",
        26., [=](double t, Voice& v) {
            std::vector<std::pair<double, double>> seq;
            for (int h = 8; h <= 16; ++h) seq.push_back({C3 * h / 8., 1.35});
            for (int h = 15; h >= 8; --h) seq.push_back({C3 * h / 8., 1.35});
            double hz;
            v.input.gate = notes(t, seq, .25, hz);
            v.input.pitchHz = hz; }, false});
    scripts.push_back({"04_glissando.wav",
        "One bow stroke: C2 held 2 s, exponential glide to C4 over 12 s, back to G2 over 8 s, hold 2 s, release.",
        27., [=](double t, Voice& v) {
            double oct = t < 2. ? 0. : t < 14. ? lin(t, 2., 14., 0., 2.) : t < 22. ? lin(t, 14., 22., 2., std::log2(G2 / C2)) : std::log2(G2 / C2);
            v.input.pitchHz = C2 * std::pow(2., oct);
            v.input.gate = t < 24.; }, false});
    scripts.push_back({"05_bow_force.wav",
        "A2 (110 Hz) held; Bow Force intervention ramps -1 (x0.25) to +1.25 (x5.7) over 18 s, release at 20 s.",
        23., [=](double t, Voice& v) {
            v.input.pitchHz = 110.;
            v.input.force.intervention = lin(t, 1., 19., -1., 1.25);
            v.input.gate = t < 20.; }, false});
    scripts.push_back({"06_bow_velocity.wav",
        "D3 held; Bow Velocity intervention ramps -1 (x0.25, 3.75 cm/s) to +1 (x4, 60 cm/s) over 18 s with automatic force unchanged.",
        23., [=](double t, Voice& v) {
            v.input.pitchHz = D3;
            v.input.velocity.intervention = lin(t, 1., 19., -1., 1.);
            v.input.gate = t < 20.; }, false});
    scripts.push_back({"07_bow_position.wav",
        "G2 held; Bow Position intervention 0 -> +1 (toward bridge, beta 0.095 -> 0.024) over 7 s, -> -1 (toward fingerboard, beta 0.38) over 10 s, -> 0 over 5 s.",
        26., [=](double t, Voice& v) {
            v.input.pitchHz = G2;
            v.input.position.intervention = t < 1. ? 0. : t < 8. ? lin(t, 1., 8., 0., 1.) : t < 18. ? lin(t, 8., 18., 1., -1.) : lin(t, 18., 23., -1., 0.);
            v.input.gate = t < 24.; }, false});
    scripts.push_back({"08_bow_changes.wav",
        "Finite bow (0.62 m hair, 15 cm/s), A2 held 26 s: automatic reversals roughly every 4 s; then D3 with Velocity x2 for 10 s.",
        40., [=](double t, Voice& v) {
            v.input.pitchHz = t < 27. ? 110. : D3;
            v.input.velocity.intervention = t < 27. ? 0. : .5;
            v.input.gate = t < 26. || (t > 27. && t < 38.); }, true});
    scripts.push_back({"09_attacks.wav",
        "D3 notes, 1.3 s each. R7 varied attack acceleration {0.5, 2.5, 12} m/s^2 x force factor {0.4, 1, 2.5}; the R8 "
        "performer derives both from one Attack character, so the nine notes step the character through "
        "0, 0.15, 0.3, 0.45, 0.6 (default), 0.7, 0.8, 0.9, 1.0 (acceleration 0.6*20^c m/s^2, force factor 0.5+2c).",
        16.5, [=](double t, Voice& v) {
            int i = std::min(8, (int)(t / 1.8));
            const double ch[] = {0., .15, .3, .45, .6, .7, .8, .9, 1.};
            v.performer.tuning.attackCharacter = ch[i];
            v.input.pitchHz = D3;
            v.input.gate = std::fmod(t, 1.8) < 1.3 && t < 16.2; }, false});
    scripts.push_back({"10_stiffness.wav",
        "C3 notes of 1.6 s with 0.9 s free decay; Stiffness steps 0, 0.2, 0.35, 0.5 (default), 0.65, 0.8, 0.9, 1.0 (B = 2.5e-7 ... 1e-2).",
        21., [=](double t, Voice& v) {
            int i = std::min(7, (int)(t / 2.5));
            const double s[] = {0., .2, .35, .5, .65, .8, .9, 1.};
            v.construction.stiffness = s[i];
            v.input.pitchHz = C3;
            v.input.gate = std::fmod(t, 2.5) < 1.6; }, false});
    scripts.push_back({"11_body_transformation.wav",
        "Repeated otonal phrase over G2; Body Size 0.5 -> 0 (small) -> 1 (large) -> 0.5 and Body Resonance 0.5 -> 1 -> 0 -> 0.5 over 30 s.",
        32., [=](double t, Voice& v) {
            const int h[] = {8, 10, 12, 9, 11, 14, 12, 10};
            int i = (int)(t / .5) % 8;
            v.input.pitchHz = G2 * h[i] / 8.;
            v.input.gate = std::fmod(t, 4.) < 3.7 && t < 30.;
            v.construction.bodySize = t < 8. ? lin(t, 0., 8., .5, 0.) : t < 22. ? lin(t, 8., 22., 0., 1.) : lin(t, 22., 30., 1., .5);
            v.construction.bodyResonance = t < 10. ? lin(t, 0., 10., .5, 1.) : t < 22. ? lin(t, 10., 22., 1., 0.) : lin(t, 22., 30., 0., .5); }, false});
    scripts.push_back({"12_instability.wav",
        "A2: (a) force x8 near bridge, (b) force x0.12 (surface/multiple slip), (c) speed x0.25 with force x4 (crunch), (d) bow at beta 0.012, (e) heavy stiffness+low damping with force x3; 4 s each with re-attacks.",
        22., [=](double t, Voice& v) {
            int i = std::min(4, (int)(t / 4.4));
            v.input.pitchHz = 110.;
            v.input.force.intervention = 0.; v.input.velocity.intervention = 0.; v.input.position.intervention = 0.;
            v.construction = Construction();
            if (i == 0) { v.input.force.intervention = 1.5; v.input.position.intervention = .8; }
            if (i == 1) v.input.force.intervention = -1.5;
            if (i == 2) { v.input.velocity.intervention = -1.; v.input.force.intervention = 1.; }
            if (i == 3) v.input.position.intervention = 2.;
            if (i == 4) { v.construction.stiffness = .95; v.construction.damping = .1; v.input.force.intervention = .8; }
            v.input.gate = std::fmod(t, 4.4) < 4.; }, false});
    scripts.push_back({"13_long_sustain.wav", "D3 held for 60 s, infinite bow, defaults, then natural release.",
        64., [=](double t, Voice& v) { v.input.pitchHz = D3; v.input.gate = t < 60.; }, false});
    scripts.push_back({"14_legato.wav",
        "Two otonal phrases over C2 with gate held through each phrase (pitch steps only, no retrigger); 0.55 s per note.",
        14., [=](double t, Voice& v) {
            const int h[] = {8, 9, 10, 12, 11, 10, 9, 12, 14, 15, 16, 12};
            int i = std::min(11, (int)(std::fmod(t, 7.) / .55));
            v.input.pitchHz = C3 * h[i] / 8. / (t < 7. ? 1. : 2.);
            v.input.gate = std::fmod(t, 7.) < 6.7; }, false});
    scripts.push_back({"15_transformation.wav",
        "Phrase loop over G2. 0-10 s ordinary; 10-30 s gradual move to stiffness 0.97, damping 0.12, body size 0.12, resonance 0.95, force x2.8, position +0.7; held 30-38 s; 38-55 s back to ordinary; 55-60 s ordinary.",
        60., [=](double t, Voice& v) {
            const int h[] = {8, 10, 12, 15, 12, 10, 9, 8};
            int i = (int)(t / .7) % 8;
            v.input.pitchHz = G2 * h[i] / 8.;
            v.input.gate = std::fmod(t, 5.6) < 5.3 && t < 58.;
            double u = t < 10. ? 0. : t < 30. ? lin(t, 10., 30., 0., 1.) : t < 38. ? 1. : t < 55. ? lin(t, 38., 55., 1., 0.) : 0.;
            u = u * u * (3. - 2. * u);
            v.construction.stiffness = .5 + u * .47;
            v.construction.damping = .5 - u * .38;
            v.construction.bodySize = .5 - u * .38;
            v.construction.bodyResonance = .5 + u * .45;
            v.input.force.intervention = u * .75;
            v.input.position.intervention = u * .7; }, false});

    // ---- Controlled comparisons A-H: one common passage (long note with bow changes, short
    // legato sequence, register change, release), identical pitch/gate timing, finite bow.
    auto passage = [=](double t, Voice& v) {
        double hz = D3;
        bool gate = false;
        if (t >= .3 && t < 8.5) { hz = D3; gate = true; }
        else if (t >= 8.5 && t < 9.) { hz = C3; gate = false; }
        else if (t >= 9. && t < 12.) {
            const int h[] = {8, 9, 10, 12, 10, 9};
            hz = C3 * h[std::min(5, (int)((t - 9.) / .5))] / 8.;
            gate = true;
        }
        else if (t >= 12. && t < 12.3) { hz = 440.; gate = false; }
        else if (t >= 12.3 && t < 15.3) { hz = 440.; gate = true; }
        else if (t >= 15.3 && t < 15.6) { hz = C2; gate = false; }
        else if (t >= 15.6 && t < 19.6) { hz = C2; gate = true; }
        else hz = C2;
        v.input.pitchHz = hz;
        v.input.gate = gate;
    };
    const char* passageText =
        "Common passage, finite bow: D3 0.3-8.5 s (bow changes near 2 s and 6 s); legato C3 x 8/8, 9/8, 10/8, 12/8, 10/8, "
        "9/8 (0.5 s each, gate held) 9-12 s; A4 12.3-15.3 s; C2 15.6-19.6 s; release tail to 23 s.";
    scripts.push_back({"A_R7_reference.wav", passageText, 23., passage, true, kR7});
    scripts.push_back({"B_performance_only.wav", passageText, 23., passage, true, kPerformance});
    scripts.push_back({"C_friction_only.wav", passageText, 23., passage, true, kFriction});
    scripts.push_back({"D_body_only.wav", passageText, 23., passage, true, kBody});
    scripts.push_back({"E_fingers_only.wav", passageText, 23., passage, true, kFingers});
    scripts.push_back({"F_combined.wav", passageText, 23., passage, true, kCombined});
    scripts.push_back({"G_mechanical.wav", passageText, 23., passage, true, kMechanical});
    scripts.push_back({"H_exaggerated.wav", passageText, 23., passage, true, kExaggerated});

    // ---- R8 additional examples
    scripts.push_back({"16_humanization.wav",
        "D3, finite bow, 5 s notes with 1 s gaps at Humanization 0, 25, 50, 75, 100 %.",
        31., [=](double t, Voice& v) {
            int i = std::min(4, (int)(t / 6.));
            v.input.humanization = i * .25;
            v.input.pitchHz = D3;
            v.input.gate = std::fmod(t, 6.) < 5. && t < 30.; }, true});
    scripts.push_back({"17_rosin.wav",
        "G2 held with the finite bow; Rosin 50 % -> 0 % (0-6 s) -> 100 % (6-18 s) -> 50 % (18-24 s); release at 24.5 s.",
        27., [=](double t, Voice& v) {
            v.input.pitchHz = G2;
            v.construction.rosin = t < 6. ? lin(t, 0., 6., .5, 0.) : t < 18. ? lin(t, 6., 18., 0., 1.) : lin(t, 18., 24., 1., .5);
            v.input.gate = t < 24.5; }, true});
    scripts.push_back({"18_bow_width.wav",
        "Infinite bow. D3 then A2: 3.5 s notes with 0.7 s gaps at effective bow width 0 (point, R7), 4, 8 (default), 12, 16 mm.",
        43., [=](double t, Voice& v) {
            int i = std::min(9, (int)(t / 4.2));
            v.construction.bowWidth = (i % 5) * .25;
            v.input.pitchHz = i < 5 ? D3 : 110.;
            v.input.gate = std::fmod(t, 4.2) < 3.5 && t < 42.; }, false});
    scripts.push_back({"19_reversals.wav",
        "Finite bow (0.62 m), Humanization 50 %: A2 held 22 s (about five reversals at 15 cm/s); then D3 with Bow Velocity "
        "+0.5 (x2 speed, shorter strokes) for 12 s.",
        37., [=](double t, Voice& v) {
            v.input.pitchHz = t < 23. ? 110. : D3;
            v.input.velocity.intervention = t < 23. ? 0. : .5;
            v.input.gate = t < 22. || (t > 23. && t < 35.); }, true});
    scripts.push_back({"20_soft_attacks.wav",
        "Gentle entrances: Attack character 0.1, Bow Force -0.15 (x0.81); C2, G2, D3, A3, D4, A4, 3 s notes with 1 s gaps.",
        25., [=](double t, Voice& v) {
            const double hz[] = {C2, G2, D3, A3, 293.66, 440.};
            int i = std::min(5, (int)(t / 4.));
            v.performer.tuning.attackCharacter = .1;
            v.input.force.intervention = -.15;
            v.input.pitchHz = hz[i];
            v.input.gate = std::fmod(t, 4.) < 3. && t < 24.; }, false});
    scripts.push_back({"21_rosin_attacks.wav",
        "D3 notes 1.3 s, every 1.8 s: Rosin {30, 50, 80 %} (major) x Attack character {0.48, 0.75, 1.0} (minor). Character 0.48 "
        "gives the 2.5 m/s^2 of R7 attacks 4-6 and 1.0 the 12 m/s^2 of attacks 7-9.",
        16.5, [=](double t, Voice& v) {
            int i = std::min(8, (int)(t / 1.8));
            const double ro[] = {.3, .5, .8}, ch[] = {.48, .75, 1.};
            v.construction.rosin = ro[i / 3];
            v.performer.tuning.attackCharacter = ch[i % 3];
            v.input.pitchHz = D3;
            v.input.gate = std::fmod(t, 1.8) < 1.3 && t < 16.2; }, false});
    scripts.push_back({"22_finger_transitions.wav",
        "Infinite bow, gate held through each phrase: otonal 8/8..16/8 x C3 ascending and descending (0.45 s per note); "
        "then G2, D3, A3, E4, A3, D3, G2 (0.6 s per note).",
        16., [=](double t, Voice& v) {
            if (t < 7.65) {
                int i = (int)(t / .45);
                int h = i <= 8 ? 8 + i : 16 - (i - 8);
                v.input.pitchHz = C3 * h / 8.;
                v.input.gate = true;
            }
            else if (t < 8.3) v.input.gate = false;
            else {
                const double seq[] = {G2, D3, A3, 329.63, A3, D3, G2};
                int i = std::min(6, (int)((t - 8.3) / .6));
                v.input.pitchHz = seq[i];
                v.input.gate = t < 8.3 + 4.2;
            } }, false});
    scripts.push_back({"23_sustained_expression.wav",
        "Finite bow, Humanization 50 %, no external modulation and no vibrato: D3 held 40 s, 1 s rest, A2 held 20 s.",
        65., [=](double t, Voice& v) {
            v.input.pitchHz = t < 40.5 ? D3 : 110.;
            v.input.gate = t < 40. || (t > 41. && t < 61.); }, true});
    scripts.push_back({"24_body_interaction.wav",
        "Coupling 60 %, Body Resonance 80 %, infinite bow, gate held: exponential glide 150 -> 240 Hz over 20 s and back over "
        "20 s (through the 174 and 219 Hz body modes); then F3 (174.6 Hz) and A3 (220 Hz), 4 s each.",
        52., [=](double t, Voice& v) {
            v.construction.coupling = .6;
            v.construction.bodyResonance = .8;
            if (t < 20.) v.input.pitchHz = 150. * std::pow(1.6, t / 20.);
            else if (t < 40.) v.input.pitchHz = 240. * std::pow(1.6, -(t - 20.) / 20.);
            else v.input.pitchHz = t < 44.75 ? 174.61 : 220.;
            v.input.gate = t < 40. || (t > 40.5 && t < 44.5) || (t > 45. && t < 49.); }, false});
    scripts.push_back({"25_acoustic_to_electronic.wav",
        "Phrase loop over G2 (as 15). 0-10 s ordinary; 10-35 s gradual move to stiffness 0.97, damping 0.12, body size 0.12, "
        "resonance 0.95, force x2.8, position +0.7, Rosin 100 %, width 16 mm, coupling 100 %, Humanization 100 %; held 35-43 s; "
        "43-60 s back; 60-65 s ordinary.",
        67., [=](double t, Voice& v) {
            const int h[] = {8, 10, 12, 15, 12, 10, 9, 8};
            int i = (int)(t / .7) % 8;
            v.input.pitchHz = G2 * h[i] / 8.;
            v.input.gate = std::fmod(t, 5.6) < 5.3 && t < 65.;
            double u = t < 10. ? 0. : t < 35. ? lin(t, 10., 35., 0., 1.) : t < 43. ? 1. : t < 60. ? lin(t, 43., 60., 1., 0.) : 0.;
            u = u * u * (3. - 2. * u);
            v.construction.stiffness = .5 + u * .47;
            v.construction.damping = .5 - u * .38;
            v.construction.bodySize = .5 - u * .38;
            v.construction.bodyResonance = .5 + u * .45;
            v.construction.rosin = .5 + u * .5;
            v.construction.bowWidth = .5 + u * .5;
            v.construction.coupling = .3 + u * .7;
            v.input.humanization = .5 + u * .5;
            v.input.force.intervention = u * .75;
            v.input.position.intervention = u * .7; }, false});
    scripts.push_back({"26_human_to_mechanical.wav",
        "D3, finite bow, construction unchanged: Humanization 100 % for 5 s, linear to 0 % over 5-40 s, held at 0 until "
        "release at 45 s.",
        48., [=](double t, Voice& v) {
            v.input.pitchHz = D3;
            v.input.humanization = t < 5. ? 1. : t < 40. ? lin(t, 5., 40., 1., 0.) : 0.;
            v.input.gate = t < 45.; }, true});

    FILE* f = openCsv("wav_examples.csv", "file,config,seconds,peak_v,rms_v,clipped_samples_at_full_scale,description");
    FILE* md = std::fopen((outDir + "/listening/TRAJECTORIES.md").c_str(), "w");
    std::fprintf(md, "# Strings R8 listening examples\n\nMono, 48 kHz, 24-bit PCM. Full scale = 20 V for every file "
                     "(Level = 0 dB, no normalisation, no effects, no reverberation). Rendered offline with the same DSP "
                     "as the Rack module (A_R7_reference uses the frozen R7 engine in tests/reference).\n\n"
                     "Unless stated otherwise: all R8 features on, construction defaults (Stiffness, Damping, Body Size, "
                     "Body Resonance 50 %%, Rosin 50 %%, bow width 8 mm, finger 50 %%, coupling 30 %%), Humanization 50 %%, "
                     "Attack character 0.6. The performer and instrument random generators start from their fixed default seed, so "
                     "every file is reproducible bit for bit with `make strings-audit STRINGS_SECTIONS=wav`.\n\n"
                     "Configurations of the controlled comparisons:\n\n"
                     "| Config | Engine |\n|---|---|\n"
                     "| A | Frozen R7 (instrument and performer) |\n"
                     "| B | R8 performer (Humanization 50 %%, motor/slow processes, attack, reversal, bow mechanics) on the R7 instrument |\n"
                     "| C | R7 performer; Rosin friction curve + rosin texture + finite bow width (8 mm) |\n"
                     "| D | R7 performer; bidirectional bridge-body coupling (30 %%) |\n"
                     "| E | R7 performer; finger model (stopping loss, finger events, length-dependent stiffness) |\n"
                     "| F | All R8 additions, Humanization 50 %% |\n"
                     "| G | All R8 additions, Humanization 0 %% |\n"
                     "| H | All R8 additions, Humanization 100 %% |\n\n"
                     "| File | Config | Peak V | RMS V | Parameter trajectory |\n|---|---|---|---|---|\n");
    std::vector<std::vector<float>> audio(scripts.size());
    parallelFor((int)scripts.size(), [&](int i) {
        Voice v(rate, 0, scripts[i].config);
        v.input.finiteBow = scripts[i].finite;
        long total = (long)(rate * scripts[i].seconds);
        audio[i].resize(total);
        for (long n = 0; n < total; ++n) {
            scripts[i].control(n / rate, v);
            audio[i][n] = v.step();
        }
        writeWav(outDir + "/listening/" + scripts[i].file, audio[i], rate, kWavFullScale);
    });
    for (size_t i = 0; i < scripts.size(); ++i) {
        int clipped = 0;
        for (float x : audio[i]) if (std::fabs(x) >= kWavFullScale) ++clipped;
        double p = peak(audio[i].data(), audio[i].size()), r = rms(audio[i].data(), audio[i].size());
        std::fprintf(f, "%s,%s,%.1f,%.3f,%.3f,%d,\"%s\"\n", scripts[i].file, configName(scripts[i].config),
                     scripts[i].seconds, p, r, clipped, scripts[i].description);
        std::fprintf(md, "| `%s` | %s | %.2f | %.2f | %s |\n", scripts[i].file, configName(scripts[i].config), p, r,
                     scripts[i].description);
    }
    std::fclose(f);
    std::fclose(md);
    std::printf("wav: %d examples\n", (int)scripts.size());
}

#include "strings_diagnostics_r8.inc"
#include "strings_diagnostics_r81.inc"
#include "strings_listening_r81.inc"
#include "strings_diagnostics_r811.inc"

} // namespace

int main(int argc, char** argv) {
    enableFlushToZero();
    if (argc < 2) {
        std::fprintf(stderr, "usage: strings-diagnostics <output-dir> [sections...]\n");
        return 1;
    }
    outDir = argv[1];
    if (std::getenv("STRINGS_MIN_INTERNAL")) kMinimumInternalRate = std::atof(std::getenv("STRINGS_MIN_INTERNAL"));
    if (std::getenv("STRINGS_KAPPA")) kappaOverride = std::atof(std::getenv("STRINGS_KAPPA"));
    if (std::getenv("STRINGS_TORSION")) kTorsionRatio = std::atof(std::getenv("STRINGS_TORSION"));
    if (std::getenv("STRINGS_TORSION_CORNER")) kTorsionCornerRatio = std::atof(std::getenv("STRINGS_TORSION_CORNER"));
    std::vector<std::string> sections;
    for (int i = 2; i < argc; ++i) sections.push_back(argv[i]);
    if (sections.empty()) sections.push_back("all");
    auto want = [&](const char* s) {
        for (auto& x : sections) if (x == s || x == "all") return true;
        return false;
    };
    auto t0 = std::chrono::steady_clock::now();
    if (want("pitch")) pitchDiagnostics();
    if (want("schelleng")) schellengDiagnostics();
    if (want("guettler")) guettlerDiagnostics();
    if (want("spectral")) spectralDiagnostics();
    if (want("stability")) stabilityDiagnostics();
    if (want("oversampling") || want("friction")) oversamplingDiagnostics();
    if (want("benchmark")) benchmark();
    if (want("tuning")) tuningDiagnostics();
    if (want("sustain")) sustainDiagnostics();
    if (want("gesture")) gestureDiagnostics();
    if (want("rosin")) rosinDiagnostics();
    if (want("coupling")) couplingDiagnostics();
    if (want("transitions")) transitionDiagnostics();
    if (want("benchmark") || want("features")) featureBenchmark();
    if (want("intonation")) intonationDiagnostics();
    if (want("vibrato")) vibratoDiagnostics();
    if (want("fingering")) fingeringDiagnostics();
    if (want("attacks")) attackDiagnosticsR81();
    if (want("adaptive")) adaptiveDiagnostics();
    if (want("analysis")) analysisQualityDiagnostics();
    if (want("benchmark") || want("benchmark81")) benchmarkR81();
    if (want("listening81")) listeningR81();
    if (want("onset811")) { onsetMatrixR811(); placementDiagnosticsR811(); legatoDiagnosticsR811(); preservationDiagnosticsR811(); }
    if (want("onset811") || want("cost811")) costR811();
    if (want("listening811")) listeningR811();
    if (want("wav")) wavExamples();
    std::printf("done in %.1f s\n", std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
    return 0;
}
