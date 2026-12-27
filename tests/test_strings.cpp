// Native contract tests for Bowed Strings R8.2 (instrument, musician and ranges; no Rack).
// The first half carries over the contracts of R7 to R8.1.1; the second half is new in R8.2.
#include "../src/strings_ranges.hpp"
#include "strings_measure_r82.hpp"

#include <cstring>
#include <new>

using namespace strings;
using namespace r82;

static std::atomic<int> failures{0};
#define CHECK(cond, ...) do { if (!(cond)) { ++failures; std::printf("FAIL %s:%d: ", __FILE__, __LINE__); \
    std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

typedef Voice82 Voice;
static double centsOf(double a, double b) { return 1200. * std::log2(a / b); }
static double totalEnergy(Voice& v) {
    double e = v.ins.bridgeEnergy();
    for (int s = 0; s < kStrings; ++s) e += v.ins.stringEnergy(s);
    return e;
}

// ================================================================ R7 to R8.1.1 contracts
static void silenceWithoutGate() {
    Voice v;
    v.in.pitchHz = 110.;
    bool zero = true;
    for (float x : v.run(.5)) zero &= x == 0.f;
    CHECK(zero, "output must be exactly silent before any excitation");
}

static void defaultToneIsHelmholtzAndInTune() {
    const double hz[] = {65.406, 98., 130.81, 164.81, 220., 293.66, 440., 659.26, 880.};
    parallel(9, [&](int i) {
        Voice v;
        v.in.pitchHz = hz[i];
        v.in.gate = true;
        v.in.intonation = 0.;
        v.run(1.);
        MotionMeter meter(v, v.perf.hand.string);
        auto out = v.run(1.5);
        const Motion m = meter.read(v);
        const PitchMeasurement p = measurePitch(out.data(), out.size(), 48000., hz[i]);
        CHECK(std::fabs(m.slips - 1.) < .05, "%.0f Hz: expected one slip per period, got %.3f", hz[i], m.slips);
        CHECK(std::fabs(p.errorCents) < 4. && p.confidence > .9, "%.0f Hz: bowed pitch error %.2f cents (confidence %.2f)", hz[i], p.errorCents, p.confidence);
        CHECK(p.rmsV > .3 && p.rmsV < 8., "%.0f Hz: rms %.3f V outside the expected range", hz[i], p.rmsV);
    });
}

static void releaseRingsAndFreeTuning() {
    for (double coupling : {-14., 0.}) {
        Voice v;
        v.c.coupling = coupling;
        v.in.directPitch = true;
        v.in.pitchHz = 164.81;
        v.in.gate = true;
        v.run(1.);
        v.in.gate = false;
        auto out = v.run(1.5);
        const double early = rms(out.data() + 9600, 9600), late = rms(out.data() + out.size() - 9600, 9600);
        CHECK(early > .05, "string must keep ringing after release (rms %.4f)", early);
        CHECK(late < early * .5, "release must decay naturally (%.4f -> %.4f)", early, late);
        // Rigid bridge: tuned exactly. Compliant bridge: free partials are pulled by the body, here by the
        // main resonance at 174 Hz (the bowed pitch is compensated, the free decay shows the coupled system).
        const double f = refinePitch(out.data() + 7200, 48000, 48000., 164.81, 1), tol = coupling > -12. ? 15. : .7;
        CHECK(std::fabs(cents(f, 164.81)) < tol, "free-decay tuning error %.3f cents (coupling %.1f)", cents(f, 164.81), coupling);
    }
}

static void legatoDoesNotRetrigger() {
    Voice v;
    v.in.pitchHz = 164.81;
    v.in.gate = true;
    v.run(.6);
    const double dir = v.last.velocity;
    const int strokes = v.perf.strokes();
    v.in.pitchHz = 185.;
    auto out = v.run(.6);
    CHECK(v.perf.strokes() == strokes, "pitch change must not start a new stroke");
    CHECK(dir * v.last.velocity > 0., "bow direction must persist through a legato pitch change");
    const PitchMeasurement m = measurePitch(out.data() + 14400, 14400, 48000., 185.);
    CHECK(std::fabs(m.errorCents) < 9., "legato target pitch error %.2f cents", m.errorCents);
}

static void replaceAllowsManualExcitationWithoutGate() {
    Voice v;
    v.in.pitchHz = 220.;
    v.in.force.replace = v.in.velocity.replace = true;
    v.in.force.replacement = 2.;
    v.in.velocity.replacement = 1.5;
    auto out = v.run(1.);
    CHECK(rms(out.data() + 24000, 24000) > .3, "replaced force and velocity must excite the string without a gate");
    CHECK(v.last.force == 2. && std::fabs(v.last.velocity - .15) < 1e-12, "replacement values must pass through unscaled (F %.3f v %.3f)", v.last.force, v.last.velocity);
    v.in.force.replace = v.in.velocity.replace = false;   // cable unplugged
    v.step();
    CHECK(v.last.force == 0., "unplugging must restore the automatic (gate-off) gesture");
}

static void modulationMapping() {
    Voice a, b;
    a.in.pitchHz = b.in.pitchHz = 220.;
    a.in.gate = b.in.gate = true;
    a.in.adaptation = b.in.adaptation = 0.;   // the mapping contract concerns the planned gesture
    a.in.human = b.in.human = 0.;
    b.in.force.intervention = 1.;
    b.in.velocity.intervention = -1.;
    a.run(.6); b.run(.6);
    CHECK(std::fabs(b.last.force / a.last.force - 2. * std::exp2(-b.perf.tuning.speedForce)) < 1e-6, "force +1 must double the force the musician would use at that speed (x%.4f)", b.last.force / a.last.force);
    CHECK(std::fabs(b.last.velocity / a.last.velocity - .5) < 1e-6, "velocity -1 must halve the speed, keeping its sign");
    b.in.force.intervention = b.in.velocity.intervention = 0.;
    b.in.position.intervention = 1.;
    b.run(.6);
    CHECK(std::fabs(b.last.distance - b.perf.tuning.bridgeDistance) < 1e-6, "position +1 must place the bow %.1f mm from the bridge (%.2f)", 1000. * b.perf.tuning.bridgeDistance, 1000. * b.last.distance);
    b.in.position.intervention = -1.;
    b.run(.6);
    const double L = kOpenLength * b.c.openHz[b.perf.hand.string] / 220.;
    CHECK(std::fabs(b.last.distance / L - b.perf.tuning.tastoBeta) < 1e-4, "position -1 must bow at beta %.3f (%.4f)", b.perf.tuning.tastoBeta, b.last.distance / L);
}

static void forceFollowsAReplacedBow() {
    parallel(12, [&](int i) {   // the Maestro moves the bow, the musician still finds the right weight
        const double hz[] = {82.41, 123.47, 164.81, 277.18}, v_[] = {.6, 1.5, 4.};
        Voice v;
        v.in.pitchHz = hz[i % 4];
        v.in.gate = v.in.velocity.replace = true;
        v.in.velocity.replacement = v_[i / 4];
        v.run(1.2);
        MotionMeter m(v, v.perf.hand.string);
        v.run(1.);
        CHECK(std::fabs(v.last.velocity - .1 * v_[i / 4]) < 1e-12, "a replaced velocity must pass through");
        CHECK(std::fabs(m.read(v).slips - 1.) < .1, "%.0f Hz at %.2f m/s set by CV must stay a regular tone (%.2f slips per period)", hz[i % 4], .1 * v_[i / 4], m.read(v).slips);
    });
}

static void directPitchIsExact() {
    Voice v;
    v.in.directPitch = true;
    v.in.gate = true;
    double worst = 0.;
    const long jumps = 1;
    for (int i = 0; i < 48000 * 3; ++i) {
        const double t = i / 48000.;
        v.in.pitchHz = t < 1. ? 155.56 : t < 1.5 ? 196. : 98.5 * std::pow(2., t - 1.5);   // steps, then a glide
        v.step();
        worst = std::max(worst, std::fabs(v.perf.executedPitch() - v.in.pitchHz));
    }
    (void)jumps;
    // the step is recognised within half a millisecond; everything else passes through exactly
    Voice w;
    w.in.directPitch = w.in.gate = true;
    w.in.pitchHz = 155.56;
    w.run(.3);
    double off = 0.;
    for (int i = 0; i < 48000; ++i) { w.in.pitchHz = 155.56 * std::pow(2., i / 48000.); w.step(); off = std::max(off, std::fabs(w.perf.executedPitch() - w.in.pitchHz)); }
    CHECK(off == 0., "Direct mode with vibrato 0 must pass a glide through exactly (diff %.3g Hz)", off);
    CHECK(std::fabs(v.perf.executedPitch() - v.in.pitchHz) == 0. && worst < 200., "Direct mode must hold the requested pitch after steps");
    CHECK(v.perf.hand.tr.offsetCents == 0., "Direct mode must not add intonation");
}

static void preciseIntonationAtZero() {
    Voice v;
    v.in.intonation = 0.;
    v.in.adaptation = 0.;
    v.in.gate = true;
    const double seq[] = {146.8323839587038, 164.81, 196., 261.63, 220., 146.8323839587038, 110.};
    double worst = 0.;
    for (int i = 0; i < 48000 * 7; ++i) {
        const double t = i / 48000.;
        v.in.pitchHz = seq[std::min(6, (int)t)];
        v.step();
        if (std::fmod(t, 1.) > .1) worst = std::max(worst, std::fabs(centsOf(v.perf.executedPitch(), v.in.pitchHz)));
    }
    CHECK(worst < 1e-6, "Intonation humanization 0 must place every note exactly (%.3g cents)", worst);
}

static void continuousPitchCreatesNoEvents() {
    Voice v;
    v.in.gate = true;
    v.in.adaptation = v.in.intonation = 0.;
    v.in.pitchHz = 164.81;
    v.run(.5);
    const long e0 = v.perf.hand.tr.events;
    const int string = v.perf.hand.string;
    std::uint32_t seed = 9;
    auto noise = [&]() { seed = seed * 1664525u + 1013904223u; return (seed >> 8) / double(1u << 24) - .5; };
    double worst = 0.;
    for (int i = 0; i < 48000 * 8; ++i) {
        const double t = i / 48000.;
        const double c = t < 2. ? 1200. * t / 2.                          // slow glissando (1 octave in 2 s), across the open A
                       : t < 2.2 ? 1200. - 6000. * (t - 2.)               // fast sweep down (10 octaves per second)
                       : t < 4. ? 30. * std::sin(2. * kPi * 5. * t)       // external pitch LFO +-30 c
                       : t < 6. ? noise()                                 // CV noise +-0.5 cent
                       : 3000. * (t - 6.) - 1500. * std::max(0., t - 7.) * 4.;   // 2.5 octaves up and down
        v.in.pitchHz = 164.81 * std::pow(2., c / 1200.);
        v.step();
        if (std::fabs(t - 6.) > .01 && std::fabs(t - 4.) > .01 && std::fabs(t - 2.2) > .01)
            worst = std::max(worst, std::fabs(centsOf(v.perf.executedPitch(), v.in.pitchHz)) - (t > 4. && t < 6. ? 1. : 0.));   // sample noise is held
    }
    CHECK(v.perf.hand.tr.events == e0, "glides, sweeps, LFOs and CV noise must not create finger events (%ld)", v.perf.hand.tr.events - e0);
    CHECK(v.perf.hand.string == string, "a glissando must stay on its string");
    CHECK(worst < .01, "a glissando must be followed exactly (%.4f cents)", worst);
}

static void intonationDoesNotAccumulate() {
    Voice v;
    v.in.gate = true;
    v.in.human = 3.;
    v.in.intonation = 3.;
    double sum = 0., worst = 0.;
    for (int k = 0; k < 120; ++k) {
        v.in.pitchHz = 155.56 * std::pow(2., ((k * 7) % 12) / 12.);
        v.run(.5);
        const double c = v.perf.hand.tr.offsetCents;
        sum += c; worst = std::max(worst, std::fabs(c));
    }
    CHECK(std::fabs(sum / 120) < 3., "settled intonation must not drift or accumulate (mean %.2f cents)", sum / 120);
    CHECK(worst < 25., "settled intonation must stay bounded at exaggerated humanization (worst %.1f cents)", worst);
}

static void repeatedAttackKeepsPlacement() {
    Voice v;
    v.in.pitchHz = 196.;
    v.in.gate = true;
    v.run(.3);
    v.in.pitchHz = 233.08;
    v.run(.6);
    const long ev = v.perf.hand.tr.events;
    const double place = v.perf.hand.tr.placementCents;
    for (int k = 0; k < 4; ++k) {
        v.in.gate = false; v.run(.08);
        v.in.gate = true; v.run(.4);
    }
    CHECK(v.perf.hand.tr.events == ev && v.perf.hand.tr.placementCents == place, "re-bowing an unchanged pitch must keep the finger (events %ld -> %ld)", ev, v.perf.hand.tr.events);
}

static void vibratoIsCenteredAndAccurate() {
    Voice v;
    v.in.human = 0.;
    v.in.vibratoDepth = 12.5;
    v.in.vibratoRate = 5.2;
    v.in.vibratoVariability = 0.;
    v.in.vibratoContinuous = v.in.directPitch = v.in.gate = true;
    v.in.pitchHz = 196.;
    v.run(1.);
    double sum = 0., lo = 1e9, hi = -1e9, prev = 0.;
    int ups = 0;
    const int n = 480000;
    for (int i = 0; i < n; ++i) {
        v.step();
        const double c = centsOf(v.perf.executedPitch(), 196.);
        sum += c; lo = std::min(lo, c); hi = std::max(hi, c);
        if (prev < 0. && c >= 0.) ++ups;
        prev = c;
    }
    CHECK(std::fabs(sum / n) < .05, "vibrato must be centred on the intended pitch (mean %.3f cents)", sum / n);
    CHECK(std::fabs(hi - lo - 25.) < .5, "regular vibrato peak-to-peak must equal twice the one-sided depth (%.2f)", hi - lo);
    CHECK(std::fabs(ups / 10. - 5.2) < .15, "vibrato rate %.2f Hz must match 5.2 Hz", ups / 10.);
}

static void vibratoPhaseSurvivesLegato() {
    Voice v;
    v.in.human = 0.;
    v.in.vibratoDepth = 20.;
    v.in.vibratoVariability = 0.;
    v.in.vibratoContinuous = v.in.directPitch = v.in.gate = true;
    v.in.pitchHz = 155.56;
    v.run(1.);
    const double before = v.perf.hand.tr.vibratoCents;
    v.in.pitchHz = 164.81;
    v.step();
    const double after = v.perf.hand.tr.vibratoCents;
    CHECK(std::fabs(after - before) < .3, "a pitch change must not reset the vibrato phase (%.2f -> %.2f)", before, after);
}

static void fingerTransitionsAreDistinguished() {
    Voice v;
    v.in.human = 0.;
    v.in.gate = true;
    const double D = stringSpec(2).hz;
    auto play = [&](double hz) { v.in.pitchHz = hz; v.run(.4); return v.perf.hand; };
    v.in.pitchHz = D;
    v.run(.4);
    CHECK(v.perf.hand.open && v.perf.hand.string == 2, "the open D must be played open");
    long e = v.perf.hand.tr.events;
    play(164.81);
    CHECK(v.perf.hand.tr.events == e + 1 && !v.perf.hand.open && v.perf.hand.string == 2 && v.perf.hand.tr.finger > 0, "open to stopped must place a finger on the same string");
    const int low = v.perf.hand.tr.finger;
    play(174.61);
    CHECK(v.perf.hand.tr.finger > low && v.perf.hand.string == 2, "ascending within the hand must place a higher finger");
    play(164.81);
    CHECK(v.perf.hand.tr.finger == low, "descending to a finger already down must release to it");
    play(D);
    CHECK(v.perf.hand.open && v.perf.hand.tr.finger == 0, "descending to the open string must lift the finger");
    const long c = v.perf.hand.tr.crossings;
    play(293.66);
    CHECK(v.perf.hand.tr.crossings == c + 1 || v.perf.hand.tr.shifts > 0, "an octave leap must cross to another string or shift");
}

static void replaceBeatsAdaptation() {
    Voice v;
    v.in.adaptation = 1.;
    v.in.adaptInstrument = v.in.gate = v.in.force.replace = true;
    v.in.force.replacement = .3;   // far too little force: multiple slipping
    v.in.pitchHz = 98.;
    bool exact = true;
    for (int i = 0; i < 48000 * 3; ++i) { v.step(); exact &= v.last.force == .3; }
    CHECK(exact, "adaptation must never override a replaced force");
}

static void adaptationIsBoundedAndQuiet() {
    Voice v;
    v.in.adaptation = 1.;
    v.in.gate = true;
    v.in.pitchHz = 155.56;
    v.run(2.);
    double prev = v.perf.trace().adaptForce, worst = 0., lastSign = 0., cent = 0.;
    int flips = 0;
    for (int i = 0; i < 480000; ++i) {
        v.step();
        const double a = v.perf.trace().adaptForce;
        worst = std::max(worst, std::fabs(a));
        cent = std::max(cent, std::fabs(v.perf.hand.tr.adaptCents));
        if (a != prev) {
            const double s = a > prev ? 1. : -1.;
            if (lastSign != 0. && s != lastSign && std::fabs(a - prev) > .02) ++flips;
            lastSign = s;
        }
        prev = a;
    }
    CHECK(worst <= .8 + 1e-9, "adaptive force correction must stay within its authority (%.3f)", worst);
    CHECK(flips < 10, "adaptation must not hunt around a stable operating point (%d reversals)", flips);
    CHECK(cent < 12., "intonation by ear must stay small on an ordinary cello (%.1f cents)", cent);
}

static void humanizationZeroIsRepeatable() {
    Voice a, b;
    a.perf.seed(1); a.perf.reset();
    b.perf.seed(987654321); b.perf.reset();
    a.in.human = b.in.human = 0.;
    a.in.finiteBow = b.in.finiteBow = true;
    const double seq[] = {155.56, 196., 220., 98., 65.406, 293.66};
    double worst = 0.;
    for (int i = 0; i < 48000 * 12; ++i) {
        a.in.gate = b.in.gate = (i / 96000) % 3 != 2;
        a.in.pitchHz = b.in.pitchHz = seq[(i / 60000) % 6];
        const Gesture g = a.perf.process(a.in), h = b.perf.process(b.in);
        worst = std::max(worst, std::fabs(g.force - h.force) + std::fabs(g.velocity - h.velocity) + std::fabs(g.distance - h.distance) +
                                    std::fabs(g.inclination - h.inclination) + std::fabs(a.perf.executedPitch() - b.perf.executedPitch()));
    }
    CHECK(worst == 0., "Humanization 0 must give seed-independent, repeatable gestures (diff %.3g)", worst);
}

static void humanizationIsBoundedAndPitchStable() {
    Voice v(48000., 42);
    v.in.human = 3.;
    v.in.pitchHz = 155.56;
    v.in.gate = true;
    double lo = 1e9, hi = 0.;
    std::vector<float> out((size_t)(48000. * 40.));
    for (size_t i = 0; i < out.size(); ++i) {
        out[i] = v.step();
        if (i > 48000) { lo = std::min(lo, v.last.force); hi = std::max(hi, v.last.force); }
    }
    CHECK(hi / lo < 8., "exaggerated humanization must stay bounded (force range x%.2f)", hi / lo);
    CHECK(hi / lo > 1.1, "humanization must produce some force movement (x%.3f)", hi / lo);
    const PitchMeasurement early = measurePitch(out.data() + 96000, 192000, 48000., 155.56), late = measurePitch(out.data() + out.size() - 192000, 192000, 48000., 155.56);
    CHECK(std::fabs(late.errorCents - early.errorCents) < 8., "no pitch random walk (%.2f -> %.2f cents)", early.errorCents, late.errorCents);
}

static void replaceIgnoresHumanization() {
    Voice v;
    v.in.human = 3.;
    v.in.gate = true;
    GestureControl* g[] = {&v.in.force, &v.in.velocity, &v.in.position, &v.in.inclination};
    const double volts[] = {1.7, -1.2, 5., 1.5};
    for (int i = 0; i < 4; ++i) { g[i]->replace = true; g[i]->replacement = volts[i]; }
    v.in.pitchHz = 110.;
    v.in.intonation = 0.;
    bool exact = true;
    for (int i = 0; i < 48000 * 3; ++i) {
        v.step();
        const double L = kOpenLength * v.c.openHz[v.perf.hand.string] / v.perf.executedPitch();
        exact &= v.last.force == 1.7 && std::fabs(v.last.velocity + .12) < 1e-12 && std::fabs(v.last.distance / L - betaFromVolts(5.)) < 1e-12 && v.last.inclination == 1.5;
    }
    CHECK(exact, "replaced gestures must not receive hidden humanization deviations");
}

static void rosinDefaultIsR7Curve() {
    const FrictionCurve p = rosinFriction(0.), s = rosinFriction(-.5), g = rosinFriction(.5);
    CHECK(std::fabs(p.muStatic - .8) < 1e-12 && std::fabs(p.muDynamic - .3) < 1e-12 && std::fabs(p.v0 - .1) < 1e-12, "neutral Rosin must reproduce the R7 friction curve");
    CHECK(s.muStatic - s.muDynamic < p.muStatic - p.muDynamic && g.muStatic - g.muDynamic > p.muStatic - p.muDynamic && rosinGrain(-.5) == 0. && rosinGrain(.5) > rosinGrain(0.),
          "Rosin must move from smooth to sticky, granular friction");
}

static void coupledBodyDoesNotSelfExcite() {
    for (double coupling : {0., 4.})
        for (double q : {0., 4.}) {
            Voice v;
            v.c.coupling = coupling;
            v.c.bodyResonance = q;
            v.in.pitchHz = 174.;     // on the main body mode
            v.in.gate = true;
            v.run(1.5);
            v.in.gate = false;
            auto out = v.run(12.);
            const double early = rms(out.data() + 24000, 24000), late = rms(out.data() + out.size() - 24000, 24000);
            CHECK(late < .1 * early, "coupled body must decay after release (coupling %.0f, Q %.0f: %.4f -> %.4f)", coupling, q, early, late);
            CHECK(v.ins.observation().recoveries == 0, "no numerical recoveries with strong coupling");
        }
}

static void reversalsAreSmoothAndCreateNoFingerEvents() {
    Voice v;
    v.in.human = 0.;
    v.in.pitchHz = 110.;
    v.in.gate = v.in.finiteBow = true;
    std::vector<double> acc;
    bool before = false;
    double lo = 1e9, hi = -1e9;
    std::vector<float> out((size_t)(48000. * 20.));
    long events = 0;
    std::vector<double> first;
    for (size_t i = 0; i < out.size(); ++i) {
        out[i] = v.step();
        if (i == 24000) events = v.perf.hand.tr.events;
        lo = std::min(lo, v.perf.travel); hi = std::max(hi, v.perf.travel);
        if (v.perf.reversing && i % kControlStep == 0) { if (!before) acc.clear(); acc.push_back(std::fabs(v.perf.trace().acceleration)); }
        if (before && !v.perf.reversing && first.empty()) first = acc;
        before = v.perf.reversing;
    }
    CHECK(v.perf.reversals >= 3, "expected several reversals in 20 s, got %d", v.perf.reversals);
    CHECK(v.perf.hand.tr.events == events, "bow reversals must not create finger events");
    CHECK(lo >= 0. && hi <= v.perf.tuning.bowLength, "travel must stay on the hair");
    double peakA = 0.;
    for (double a : first) peakA = std::max(peakA, a);
    int peaks = 0;
    for (size_t i = 1; i + 1 < first.size(); ++i) if (first[i] > .5 * peakA && first[i] >= first[i - 1] && first[i] > first[i + 1]) ++peaks;
    CHECK(peaks == 1, "reversal acceleration must have one dominant peak (found %d, peak %.2f m/s^2)", peaks, peakA);
    double least = 1e9, most = 0.;
    for (size_t i = 48000; i + 2400 <= out.size(); i += 2400) { const double b = rms(out.data() + i, 2400); least = std::min(least, b); most = std::max(most, b); }
    CHECK(least > .1 * most, "reversals must not silence the string (min/max 50 ms rms %.3f)", least / most);
}

static void voltageConventions() {
    CHECK(std::fabs(betaFromVolts(betaToVolts(.1)) - .1) < 1e-12, "position volts round trip");
    CHECK(std::fabs(betaFromVolts(0.) - .5) < 1e-12 && std::fabs(betaFromVolts(2.) - .25) < 1e-12, "0 V = mid-string, +2 V halves the bridge distance");
    CHECK(forceFromVolts(2.) == 2. && std::fabs(velocityFromVolts(-1.) + .1) < 1e-15, "force (1 V = 1 N) and velocity (1 V = 0.1 m/s) scales");
}

// ---- R8.1.1: articulated notes are prepared (no slide from the previous note at the attack)
// Holds `fromHz` 0.4 s, gate low for `gap` samples, then the new pitch `offset` samples relative to the
// gate rise. Returns the worst |executed - intended| in cents from the moment the new pitch is
// available until 250 ms after the rise. Also watches every string for sweeps.
static double articulatedError(double fromHz, double toHz, long gap, long offset, double port = 0., long* added = nullptr) {
    Voice v;
    v.in.intonation = 0.;
    v.in.adaptation = 0.;
    v.in.portamento = port;
    v.in.gate = true;
    v.in.pitchHz = fromHz;
    v.run(.4);
    const int strokes = v.perf.strokes();
    const long rise = gap, change = rise + offset, end = rise + 12000;
    double worst = 0.;
    for (long i = std::min(0L, change); i < end; ++i) {
        v.in.gate = i < 0 || i >= rise;
        v.in.pitchHz = i >= change ? toHz : fromHz;
        v.step();
        if (i >= std::max(change, rise)) worst = std::max(worst, std::fabs(centsOf(v.perf.executedPitch(), toHz)));
    }
    if (added) *added = v.perf.strokes() - strokes;
    return worst;
}

static void articulatedNotesStartOnPitch() {
    // semitone to two octaves, plus otonal 7/4, 11/8, 13/8, 9/8 from six starting notes, both directions
    const double ratios[] = {std::pow(2., 1. / 12), std::pow(2., 2. / 12), std::pow(2., 3. / 12), std::pow(2., 4. / 12), std::pow(2., 5. / 12),
                             std::pow(2., 7. / 12), 2., 4., 7. / 4, 11. / 8, 13. / 8, 9. / 8};
    const double starts[] = {65.41, 98., 164.81, 220., 293.66, 440.};
    parallel(144, [&](int i) {
        const double s = starts[i / 24], r = ratios[i / 2 % 12], to = i % 2 ? s * r : s / r;
        if (to < 65.4 || to > 1050.) return;
        // Near an open string the open string itself is played: at most kOpenTolerance away.
        const double e = articulatedError(s, to, 24000, 0);
        CHECK(e < 1., "%.2f -> %.2f Hz after 500 ms silence: executed pitch off by %.2f cents", s, to, e);
    });
    for (double port : {0., .15, 1.}) {
        CHECK(articulatedError(164.81, 207.65, 24000, 0, port) < .01, "E3 -> G#3 must start on G#3 (portamento %.2f)", port);
        CHECK(articulatedError(164.81, 329.63, 24000, 0, port) < .01, "E3 -> E4 must start on E4 (portamento %.2f)", port);
    }
}

static void gateGapsAndPitchTiming() {
    const long gaps[] = {1, 48, 240, 480, 1200, 2400, 4800, 24000, 96000};   // 1 sample to 2 s
    for (long g : gaps)
        for (double to : {207.65, 329.63, 110.}) {
            long added = 0;
            const double e = articulatedError(164.81, to, g, 0, .15, &added);
            CHECK(e < .01, "gate low %ld samples, E3 -> %.2f Hz: off by %.2f cents", g, to, e);
            CHECK(added == 1, "gate low %ld samples must be one new stroke (%ld)", g, added);
        }
    for (long o : {-480L, -48L, -1L, 0L, 1L, 48L, 240L})   // pitch before, with and after the gate rise
        for (double to : {207.65, 329.63}) {
            const double e = articulatedError(164.81, to, 24000, o, .15);
            CHECK(e < .01, "pitch %+ld samples from the gate rise, E3 -> %.2f Hz: off by %.2f cents", o, to, e);
        }
    // a new stroke in the middle of a travelling legato shift starts at the destination
    Voice v;
    v.in.intonation = v.in.adaptation = 0.;
    v.in.portamento = 1.;
    v.in.forcedString = 2;
    v.in.gate = true;
    v.in.pitchHz = 164.81;
    v.run(.4);
    v.in.pitchHz = 329.63;
    v.run(.03);
    const double during = centsOf(v.perf.executedPitch(), 329.63);
    v.in.gate = false; v.step();
    v.in.gate = true;
    double worst = 0.;
    for (int i = 0; i < 4800; ++i) { v.step(); worst = std::max(worst, std::fabs(centsOf(v.perf.executedPitch(), 329.63))); }
    CHECK(during < -50., "the legato shift must still be travelling (%.1f cents)", during);
    CHECK(worst < .01, "a new gate must complete an unfinished legato shift (%.2f cents)", worst);
}

static void portamentoSemantics() {
    auto intermediates = [](double port) {   // legato E3 -> E4 on the D string
        Voice v;
        v.in.intonation = v.in.adaptation = 0.;
        v.in.portamento = port;
        v.in.forcedString = 2;
        v.in.gate = true;
        v.in.pitchHz = 164.81;
        v.run(.4);
        v.in.pitchHz = 329.63;
        int n = 0;
        for (int i = 0; i < 96000; ++i) {
            v.step();
            const double c = centsOf(v.perf.executedPitch(), 329.63);
            if (c < -20. && c > -1180.) ++n;
        }
        return n;
    };
    const int n0 = intermediates(0.), n15 = intermediates(.15), n1 = intermediates(1.), n2 = intermediates(2.);
    CHECK(n0 == 0, "Portamento 0 must not glide between legato pitches (%d intermediate samples)", n0);
    CHECK(n15 > 0 && n1 > n15 && n2 > n1, "travel must grow with Portamento (%d, %d, %d)", n15, n1, n2);
}

static void ordinaryPlacementIsBounded() {
    double worst = 0., sq = 0.;
    int n = 0;
    for (int seed = 1; seed <= 4; ++seed) {
        Voice v(48000., seed);
        v.in.gate = true;
        for (int k = 0; k < 40; ++k) {
            v.in.pitchHz = 98. * std::pow(2., ((k * 7 + seed * 5) % 29) / 12.);
            v.in.gate = false; v.run(.05);
            v.in.gate = true; v.run(.25);
            const double c = v.perf.hand.tr.placementCents;
            worst = std::max(worst, std::fabs(c));
            if (c != 0.) { sq += c * c; ++n; }
        }
    }
    CHECK(worst <= 10.5, "ordinary placement error must stay near 10 cents at most (%.2f)", worst);
    CHECK(std::sqrt(sq / n) > .5 && std::sqrt(sq / n) < 5., "ordinary placement error RMS %.2f cents outside 0.5-5", std::sqrt(sq / n));
}

// ================================================================ R8.2: four strings
static void stringPropertiesAreConsistent() {
    const double Z[] = {1.46, 1.00, .67, .56}, L = kOpenLength;
    for (int s = 0; s < kStrings; ++s) {
        const StringSpec& q = stringSpec(s);
        const StringPhysics p = stringPhysics(s, Construction());
        CHECK(std::fabs(p.tension / q.tension - 1.) < .01, "%s: tension from density, length and pitch %.1f N, published %.1f", q.name, p.tension, q.tension);
        CHECK(std::fabs(p.impedance - Z[s]) < .011, "%s: impedance %.3f kg/s, published %.2f", q.name, p.impedance, Z[s]);
        CHECK(std::fabs(p.speed / (2. * L) / q.hz - 1.) < 1e-12, "%s: wave speed must give the open frequency", q.name);
        Construction c;
        c.openHz[s] = q.hz * std::exp2(-2. / 12.);
        const StringPhysics r = stringPhysics(s, c);
        CHECK(std::fabs(r.tension / p.tension - std::exp2(-4. / 12.)) < 1e-9 && std::fabs(r.impedance / p.impedance - std::exp2(-2. / 12.)) < 1e-9,
              "%s: retuning must change tension (squared) and impedance together", q.name);
    }
}

static void samePitchOnDifferentStrings() {
    double force[3], centroid[3], length[3];
    for (int s = 0; s < 3; ++s) {
        Voice v;
        v.in.human = 0.;
        v.in.forcedString = s;
        v.in.pitchHz = stringSpec(2).hz;
        v.in.gate = true;
        v.run(1.);
        auto y = v.run(1.);
        CHECK(v.perf.hand.string == s && v.ins.observation().bowed == s, "sul %s must bow the %s string", stringName(s), stringName(s));
        CHECK(v.perf.hand.open == (s == 2), "D3 is open only on the D string");
        CHECK(std::fabs(centsOf(v.ins.observation().string[s].hz, stringSpec(2).hz)) < 25., "D3 on %s must keep the requested pitch", stringName(s));
        force[s] = v.last.force;
        centroid[s] = spectrumOf(y.data(), y.size(), 48000., v.in.pitchHz).centroid;
        length[s] = kOpenLength * stringSpec(s).hz / v.in.pitchHz;
    }
    CHECK(force[0] > 1.3 * force[1] && force[1] > 1.2 * force[2], "heavier strings must need more force (%.2f %.2f %.2f N)", force[0], force[1], force[2]);
    CHECK(length[0] < .5 * length[2], "the stopped C string must be much shorter");
    CHECK(std::fabs(centroid[0] / centroid[2] - 1.) > .05 || std::fabs(centroid[1] / centroid[2] - 1.) > .05, "the same pitch must sound different on different strings");
}

static void stringsKeepTheirOwnState() {
    // rigid bridge: a bowed string leaves the others untouched, and keeps ringing when the bow has gone
    Voice v;
    v.c.coupling = -14.;
    v.in.human = 0.;
    v.in.pitchHz = stringSpec(1).hz;
    v.in.gate = true;
    v.run(1.);
    CHECK(v.ins.stringEnergy(1) > 1e-5, "the bowed string must store energy");
    for (int s : {0, 2, 3}) CHECK(v.ins.stringEnergy(s) == 0., "with a rigid bridge the %s string must stay at rest", stringName(s));
    const double e = v.ins.stringEnergy(1);
    v.in.pitchHz = stringSpec(2).hz;
    v.run(.5);
    CHECK(v.perf.hand.string == 2 && v.ins.stringEnergy(1) > .02 * e, "the old string must still ring after a crossing (%.2e -> %.2e J)", e, v.ins.stringEnergy(1));
    // returning to it: the vibration is taken over, not reset
    const double ringing = v.ins.stringEnergy(1);
    v.in.pitchHz = stringSpec(1).hz;
    double least = 1e9;
    for (int i = 0; i < 2400; ++i) { v.step(); least = std::min(least, v.ins.stringEnergy(1)); }
    CHECK(least > .2 * ringing, "returning to a ringing string must not reset it (%.2e -> %.2e J)", ringing, least);
}

static void theHandReleasesTheOldNote() {
    // The finger left behind goes when something else needs it, and the string falls silent with it.
    // (Pairs without a common partial: otherwise the new note keeps the old string moving.)
    struct Case { const char* what; double from, to, gap; };
    const Case leaving[] = {{"a fifth (one finger for both)", 82.41, 123.47, 0.}, {"a shift", 164.81, 349.23, 0.},
                            {"separated notes", 110., 185., .1}, {"separated notes with a shift", 164.81, 349.23, .1}};
    auto play = [](Voice& v, const Case& c, double& energy, double& after) {
        v.in.pitchHz = c.from; v.in.gate = true;
        v.run(1.2);
        const int old = v.perf.hand.string;
        energy = v.ins.stringEnergy(old);
        if (c.gap > 0.) { v.in.gate = false; v.run(c.gap); v.in.gate = true; }
        v.in.pitchHz = c.to;
        // until the finger lifts (after that the open string answers the new note), 0.25 s at most
        after = energy;
        for (int i = 0; i < 12000 && (i < 480 || !v.perf.stops()[old].open || c.from == stringSpec(old).hz); ++i) { v.step(); after = v.ins.stringEnergy(old); }
        return old != v.perf.hand.string;
    };
    for (const Case& c : leaving) {
        Voice v;
        double e, after;
        CHECK(play(v, c, e, after), "%s must change strings here", c.what);
        CHECK(after < .01 * e, "%s: the old note must be gone within 0.25 s (%.1f dB)", c.what, 10. * std::log10(after / e));
    }
    // a free finger of the same hand position stays a little longer; an open string simply rings
    Voice legato, open;
    double e, after;
    CHECK(play(legato, {"", 110., 185., 0.}, e, after) && after > .003 * e, "a free finger must let the old note ring (%.1f dB)", 10. * std::log10(after / e));
    CHECK(play(open, {"", stringSpec(0).hz, 123.47, 0.}, e, after) && after > .1 * e, "an open string must ring on (%.1f dB)", 10. * std::log10(after / e));
    // back and forth between two strings, both notes are held
    Voice trill;
    trill.in.gate = true;
    double least = 1.;
    for (int i = 0; i < 24; ++i) {
        trill.in.pitchHz = i % 2 ? 246.94 : 164.81;
        for (int n = 0; n < 6000; ++n) {
            trill.step();
            if (i > 3) for (int s : {2, 3}) least = std::min(least, trill.perf.stops()[s].open ? 0. : trill.perf.stops()[s].pressure);
        }
    }
    CHECK(least == 1., "an alternation of two strings must keep both fingers down (pressure %.2f)", least);
}

static void bridgeIsPassiveAndReciprocal() {
    struct Case { double coupling, q, size, damping, stiffness; };
    const Case cases[] = {{0, 0, 0, 0, 0}, {4, 0, 0, 0, 0}, {0, 6, 0, 0, 0}, {4, 6, 0, 0, 0}, {4, 5, 3, -7, 0}, {4, 5, -3, -7, 0}, {-12, 0, 0, -7, 0}};
    parallel(7, [&](int k) {
        const Case& q = cases[k];
        Voice v;
        v.c.coupling = q.coupling; v.c.bodyResonance = q.q; v.c.bodySize = q.size; v.c.damping = q.damping; v.c.stiffness = q.stiffness;
        StopControl stops[kStrings];
        stops[1].open = stops[3].open = false; stops[1].hz = 130.8; stops[3].hz = 392.;
        Gesture g;
        for (int i = 0; i < 9600; ++i) v.ins.process(stops, g, v.c);
        for (int s = 0; s < kStrings; ++s) v.ins.pluck(s, .2 + .1 * s, 1.);
        double prev = 1e9, first = 0., rise = 0.;
        for (int w = 0; w < 120; ++w) {   // windows of two periods of the lowest string
            double e = 0.;
            for (int i = 0; i < 1468; ++i) { v.ins.process(stops, g, v.c); if (i % 7 == 0) e += totalEnergy(v); }
            if (w == 0) first = e;
            if (w > 0) rise = std::max(rise, e / prev - 1.);
            prev = e;
        }
        CHECK(rise < 2e-3, "case %d: stored energy must never grow without the bow (window rise %.4f)", k, rise);
        CHECK(prev < first, "case %d: energy must decay", k);
        CHECK(v.ins.observation().recoveries == 0, "case %d: no numerical recoveries", k);
    });
    // reciprocity: energy received by A from a pluck on D equals the reverse, for equal excitation
    auto received = [](int from, int to) {
        Voice v;
        StopControl stops[kStrings];
        for (int s : {from, to}) { stops[s].open = false; stops[s].hz = 330.; }
        Gesture g;
        for (int i = 0; i < 4800; ++i) v.ins.process(stops, g, v.c);
        v.ins.pluck(from, .3, 1. / std::sqrt(v.ins.physics(from).impedance));   // equal incident power
        const double e0 = v.ins.stringEnergy(from);
        double best = 0.;
        for (int i = 0; i < 4800; ++i) { v.ins.process(stops, g, v.c); best = std::max(best, v.ins.stringEnergy(to)); }
        return best / e0;
    };
    const double up = received(2, 3), down = received(3, 2);
    CHECK(up > 1e-5 && std::fabs(std::log(up / down)) < .35, "the bridge must transmit alike in both directions (%.2e, %.2e)", up, down);
}

static void sympatheticResonance() {
    auto play = [](double hz, double mute) {   // bowed on the C string, energy of the open G
        Voice v;
        v.in.human = 0.;
        v.in.adaptation = 0.;
        v.in.forcedString = 0;
        v.c.mute = mute;
        v.in.pitchHz = hz;
        v.in.gate = true;
        v.run(2.5);
        double e = 0.;
        for (int i = 0; i < 4800; ++i) { v.step(); if (i % 16 == 0) e += v.ins.stringEnergy(1) / 300.; }
        return e;
    };
    const double tuned = play(stringSpec(1).hz, 0.), detuned = play(stringSpec(1).hz * std::exp2(60. / 1200.), 0.), damped = play(stringSpec(1).hz, 1.);
    CHECK(tuned > 1e-5, "an open string in tune with the note must resonate (%.2e J)", tuned);
    CHECK(tuned > 10. * detuned, "resonance must depend on tuning, not on pitch class (%.2e tuned, %.2e a third of a tone away)", tuned, detuned);
    CHECK(tuned > 100. * damped, "damping the unplayed strings must suppress it (%.2e -> %.2e J)", tuned, damped);
}

static void openAndStoppedStringsDecayDifferently() {
    auto t60 = [](bool open, double ring) {
        Voice v;
        v.c.ring = ring;
        StopControl stops[kStrings];
        Gesture g;
        if (!open) { stops[2].open = false; stops[2].hz = 164.81; }
        for (int i = 0; i < 4800; ++i) v.ins.process(stops, g, v.c);
        v.ins.pluck(2, .3, 1.);
        for (int i = 0; i < 24000; ++i) v.ins.process(stops, g, v.c);
        const double a = v.ins.stringEnergy(2);
        for (int i = 0; i < 48000; ++i) v.ins.process(stops, g, v.c);
        return 60. / (10. * std::log10(a / v.ins.stringEnergy(2)));
    };
    const double open = t60(true, 0.), stopped = t60(false, 0.), longer = t60(true, -3.);
    CHECK(open > 1.5 * stopped, "an open string must ring longer than a stopped one (%.1f s, %.1f s)", open, stopped);
    CHECK(longer > 1.2 * open, "Sympathetic strings above the middle must lengthen the ring (%.1f s, %.1f s)", longer, open);
}

static void retuningWhilePlaying() {
    Voice v;
    v.in.human = 0.;
    v.in.pitchHz = stringSpec(2).hz;
    v.in.gate = true;
    auto steady = v.run(1.);
    double ref = 0.;
    for (size_t i = 24001; i < steady.size(); ++i) ref = std::max(ref, (double)std::fabs(steady[i] - steady[i - 1]));
    const double e0 = totalEnergy(v);
    double step = 0., least = 1e9, last = steady.back();
    for (int i = 0; i < 96000; ++i) {
        v.c.openHz[2] = stringSpec(2).hz * std::exp2(-2. * std::min(1., i / 48000.) / 12.);
        v.c.openHz[0] = stringSpec(0).hz * std::exp2(3. * std::min(1., i / 48000.) / 12.);
        const double y = v.step();
        step = std::max(step, std::fabs(y - last));
        last = y;
        least = std::min(least, totalEnergy(v));
    }
    CHECK(step < 2.5 * ref, "retuning must not click (largest step %.3f V, steady %.3f V)", step, ref);
    CHECK(least > .1 * e0, "retuning must not reset stored energy (%.2e -> %.2e J)", e0, least);
    CHECK(v.ins.observation().recoveries == 0, "retuning must not need recoveries");
    CHECK(!v.perf.hand.open && std::fabs(centsOf(v.perf.executedPitch(), stringSpec(2).hz)) < 12., "when the open string no longer has the pitch it must be fingered");
    CHECK(std::fabs(v.ins.physics(2).hz / v.c.openHz[2] - 1.) < 1e-6, "the string must reach its new tuning");
}

// ================================================================ R8.2: the musician on four strings
static void openStringsOnlyForTheirOwnPitch() {
    for (int s = 0; s < kStrings; ++s)
        for (double c : {0., -1.6, 1.6, -5., -13.7, 14.}) {
            Voice v;
            v.in.intonation = 0.;
            v.in.adaptation = 0.;
            v.in.gate = true;
            v.in.pitchHz = stringSpec(s).hz * std::exp2(c / 1200.);
            v.run(.3);
            CHECK(v.perf.hand.open == (c == 0.), "%s %+.1f cents: open string %s", stringName(s), c, v.perf.hand.open ? "used" : "not used");
            CHECK(std::fabs(centsOf(v.perf.executedPitch(), v.in.pitchHz)) < 1e-6, "%s %+.1f cents must be played exactly", stringName(s), c);
        }
    Voice v;                       // an open string cannot be vibrated
    v.in.vibratoDepth = 20.;
    v.in.gate = true;
    v.in.pitchHz = stringSpec(2).hz;
    v.run(.3);
    CHECK(!v.perf.hand.open && v.perf.hand.string == 1, "with vibrato, D3 must be fingered on the G string");
}

static void stringChoiceIsStable() {
    // repeated notes around every open string, ordinary vibrato, noise: no flicker between strings
    for (int s = 1; s < kStrings; ++s) {
        Voice v;
        v.in.gate = true;
        v.in.vibratoDepth = 15.;
        v.in.pitchHz = stringSpec(s).hz * std::exp2(-30. / 1200.);
        v.run(.4);
        const long c = v.perf.hand.tr.crossings;
        std::uint32_t seed = 5;
        for (int i = 0; i < 144000; ++i) {
            seed = seed * 1664525u + 1013904223u;
            v.in.pitchHz = stringSpec(s).hz * std::exp2((-30. + 25. * std::sin(i * .0004) + 2. * ((seed >> 8) / double(1u << 24) - .5)) / 1200.);
            v.step();
        }
        CHECK(v.perf.hand.tr.crossings == c, "pitch noise and vibrato near the open %s must not change strings (%ld)", stringName(s), v.perf.hand.tr.crossings - c);
    }
    // a scale in first position uses each string for a run of notes
    Voice v;
    v.in.gate = true;
    long shifts = v.perf.hand.tr.shifts;
    for (int st : {14, 16, 18, 19, 21, 23, 25, 26, 25, 23, 21, 19, 18, 16, 14}) { v.in.pitchHz = 65.40639132514966 * std::exp2(st / 12.); v.run(.25); }
    CHECK(v.perf.hand.tr.crossings <= 3 && v.perf.hand.tr.shifts - shifts <= 1, "a D major octave must be played in one position (%ld crossings, %ld shifts)", v.perf.hand.tr.crossings, v.perf.hand.tr.shifts);
}

static void forcedStrings() {
    for (int s = 0; s < kStrings; ++s)
        for (double hz : {49., 65.40639132514966, 110., 220., 392.}) {
            Voice v;
            v.in.intonation = v.in.adaptation = 0.;
            v.in.forcedString = s;
            v.in.pitchHz = hz;
            v.in.gate = true;
            v.run(.6);
            CHECK(v.perf.hand.string == s && v.ins.observation().bowed == s, "%.0f Hz sul %s must stay on that string", hz, stringName(s));
            CHECK(std::fabs(centsOf(v.perf.executedPitch(), hz)) < 1e-3, "%.0f Hz sul %s: the requested pitch must not be replaced (%.2f c)", hz, stringName(s), centsOf(v.perf.executedPitch(), hz));
        }
}

// The bow is always on the string the hand is on, however the new note arrives: a small step off an open
// string, a string retuned under the note, a pitch that comes a moment after its gate.
static void theBowFollowsTheFinger() {
    enum How { Legato, NewGate, LateBySample, Retuned };
    struct Case { int s; double cents; How how; };
    std::vector<Case> cases;
    for (int s = 1; s < 4; ++s)
        for (How how : {Legato, NewGate, LateBySample, Retuned})
            for (double c : {-10., -20., -31.}) cases.push_back({s, how == Retuned ? -c : c, how});
    parallel((int)cases.size(), [&](int i) {
        const Case& k = cases[i];
        Voice v;
        v.in.human = 0.;
        const double open = stringSpec(k.s).hz, wanted = k.how == Retuned ? open : open * std::exp2(k.cents / 1200.);
        v.in.pitchHz = open; v.in.gate = true;
        v.run(1.);
        CHECK(v.perf.hand.open && v.perf.hand.string == k.s, "%s: an open pitch must be played open", stringName(k.s));
        if (k.how == NewGate || k.how == LateBySample) { v.in.gate = false; v.run(.25); v.in.gate = true; }
        if (k.how == LateBySample) v.step();
        v.in.pitchHz = wanted;
        if (k.how == Retuned) v.c.openHz[k.s] = open * std::exp2(k.cents / 1200.);
        v.run(1.2);
        const int s = v.perf.hand.string;
        const Observation& o = v.ins.observation();
        std::uint64_t last = o.string[s].lastSlip;
        double sum = 0., count = 0.;           // the mean slip interval is the sounding period; an extra slip is not a higher pitch
        for (int n = 0; n < 24000; ++n) {
            v.step();
            const StringObservation& q = o.string[s];
            if (q.lastSlip == last) continue;
            const double interval = double(q.lastSlip - last);
            last = q.lastSlip;
            if (std::fabs(interval / q.loopSamples - 1.) < .04) { sum += interval; count += 1.; }
        }
        const double sounding = count > 20. ? count * o.internalRate / sum : 0.;
        CHECK(s == k.s - 1 && o.bowed == s, "%s %+.0f c, way %d: hand on %s, bow on %s", stringName(k.s), k.cents, k.how, stringName(s), stringName(o.bowed));
        CHECK(std::fabs(centsOf(sounding, wanted)) < 5., "%s %+.0f c, way %d: sounds %+.1f c off", stringName(k.s), k.cents, k.how, centsOf(sounding, wanted));
    });
}

static void aLatePitchIsPrepared() {
    struct Pair { double from, to; int a, b; };
    const Pair pairs[] = {{164.81, 246.94, 2, 3}, {110., 164.81, 1, 2}, {164.81, 73.42, 2, 0}, {246.94, 69.3, 3, 0}, {82.41, 293.66, 0, 3}};
    const int late[] = {0, 1, 48, 240, 440};          // samples after the gate
    parallel(25, [&](int i) {
        const Pair& p = pairs[i / 5];
        Voice v;
        v.in.human = 0.;
        v.in.pitchHz = p.from; v.in.gate = true; v.run(.8);
        CHECK(v.perf.hand.string == p.a, "%.0f Hz is expected on %s", p.from, stringName(p.a));
        v.in.gate = false; v.run(.3);
        const int strokes = v.perf.strokes();
        v.in.gate = true;
        for (int n = 0; n < late[i % 5]; ++n) v.step();
        v.in.pitchHz = p.to;
        double old = 0., total = 0.;
        for (int n = 0; n < 9600; ++n) {
            v.step();
            const Observation& o = v.ins.observation();
            if (n > 144 || late[i % 5] == 0) old = std::max(old, o.string[p.a].force);     // 3 ms to leave a string already touched
            total = std::max(total, o.string[p.b].force);
        }
        CHECK(v.perf.hand.string == p.b && v.perf.strokes() == strokes + 1, "%.0f to %.0f Hz: one stroke on the new string", p.from, p.to);
        CHECK(old < .01 && total > 1., "%.0f to %.0f Hz, pitch %d samples late: the bow must begin on %s (%.2f N on %s, %.2f N on %s)", p.from, p.to, late[i % 5], stringName(p.b), old, stringName(p.a), total, stringName(p.b));
    });
}

// Pitch modulation at audio rate never comes to rest. Direct must follow it, also from an open string, and
// in both modes a new stroke must take the pitch it finds.
static void modulationNeverFreezesThePitch() {
    parallel(2, [&](int direct) {
        Voice v;
        v.in.human = 0.; v.in.adaptation = 0.; v.in.directPitch = direct;
        const double notes[] = {146.8323839587038, 164.81, 185., 220.};
        double phase = 0., centre = notes[0];
        auto play = [&](double seconds) {
            double worst = 0.;
            for (long n = (long)(48000. * seconds); n > 0; --n) {
                phase += 2. * 3.14159265358979 * 220. / 48000.;
                v.in.pitchHz = centre * std::exp2(std::sin(phase) / 12.);
                v.step();
                worst = std::max(worst, std::fabs(centsOf(v.perf.executedPitch(), v.in.pitchHz)));
            }
            return worst;
        };
        v.in.pitchHz = centre; v.in.gate = true; v.run(.5);
        CHECK(v.perf.hand.open, "D3 is expected on the open string");
        const double off = play(.3);
        if (direct) CHECK(off < .01, "Direct must follow fast modulation from an open string (%.1f c off)", off);
        for (int i = 1; i < 4; ++i) {
            v.in.gate = false; play(.05);
            centre = notes[i];
            v.in.gate = true; play(.02);
            const double got = centsOf(v.perf.executedPitch(), centre);
            CHECK(std::fabs(got) < 105., "mode %d: a new stroke under modulation must take the new note (%+.0f c off)", direct, got);
        }
    });
}

// Inclination held between two strings: the finger of the previous note goes and the neighbour sounds
// open. A replaced inclination belongs to the Maestro, so the bow is not lifted on a leap.
static void heldContactOutlivesTheNote() {
    Voice v;
    v.in.human = 0.;
    v.in.inclination.intervention = .5;
    v.in.pitchHz = 164.81; v.in.gate = true; v.run(.8);
    v.in.pitchHz = 110.; v.run(1.);
    CHECK(v.perf.hand.string == 1 && v.perf.stops()[2].open, "the finger of the last note must leave the neighbour under the bow");
    CHECK(v.ins.observation().string[2].force > .3 && std::fabs(centsOf(v.ins.observation().string[2].hz, stringSpec(2).hz)) < 1., "the neighbour must sound open");
    Voice w;
    w.in.human = 0.;
    w.in.inclination.replace = true; w.in.inclination.replacement = 1.5;
    w.in.pitchHz = 110.; w.in.gate = true; w.run(1.);
    const double steady = w.last.force;
    w.in.pitchHz = 440.;
    double least = 1e9;
    for (int n = 0; n < 9600; ++n) { w.step(); least = std::min(least, w.last.force); }
    CHECK(least > .3 * steady, "a bow held by the Maestro must not be lifted (%.2f of %.2f N)", least, steady);
}

// A player is complete as built: nothing depends on what the memory held before.
static void aNewPlayerIsComplete() {
    double force[2];
    for (int k = 0; k < 2; ++k) {
        void* raw = ::operator new(sizeof(Performer));
        std::memset(raw, k ? 0x40 : 0, sizeof(Performer));
#if defined(__GNUC__)
        __asm__ volatile("" : : "r"(raw) : "memory");
#endif
        Performer* p = new (raw) Performer;
        std::unique_ptr<Instrument> ins(new Instrument);
        ins->setSampleRate(48000.); p->setSampleRate(48000.);
        p->seed(5); ins->seed(5);
        PerformerInput in; Construction c;
        in.construction = &c; in.pitchHz = 164.81; in.gate = true;
        force[k] = 0.;
        for (int n = 0; n < 52800; ++n) {
            if (n == 48000) in.pitchHz = 246.94;
            in.feedback = &ins->observation();
            const Gesture g = p->process(in);
            ins->process(p->stops(), g, c);
            if (n > 48000) force[k] += g.force;
        }
        p->~Performer();
        ::operator delete(raw);
    }
    CHECK(force[0] == force[1], "two new players must play alike (%.3f, %.3f)", force[0] / 4800., force[1] / 4800.);
}

static void crossingsTransferTheBow() {
    struct Pair { double from, to; int a, b; };
    const Pair pairs[] = {{185., 246.94, 2, 3}, {246.94, 185., 3, 2}, {110., 164.81, 1, 2}, {164.81, 110., 2, 1}, {73.42, 116.54, 0, 1}, {116.54, 73.42, 1, 0},
                          {110., 246.94, 1, 3}, {246.94, 110., 3, 1}, {73.42, 246.94, 0, 3}, {440., 146.83, 3, 2}, {196., 65.41, 1, 0}, {392., 65.41, 3, 0}};
    parallel(12, [&](int k) {
        const Pair& p = pairs[k];
        Voice v;
        v.in.human = 0.;
        v.in.adaptation = 0.;
        v.in.pitchHz = p.from;
        v.in.gate = true;
        v.in.forcedString = p.a;
        v.run(1.);
        const double nominal = v.last.force;
        const int strokes = v.perf.strokes();
        v.in.forcedString = p.b;
        v.in.pitchHz = p.to;
        const bool leap = std::abs(p.a - p.b) > 1;
        double both = 0., middle = 0., split = 0., sweep = 0., oldSweep = 0., ringing = v.ins.stringEnergy(p.a), lifted = 0., leaving = 0., landing = 0.;
        std::vector<double> recent(480, nominal);   // the instrument smooths the gesture over milliseconds
        for (int i = 0; i < 28800; ++i) {
            v.step();
            const Observation& o = v.ins.observation();
            double sum = 0.;
            for (int s = 0; s < kStrings; ++s) sum += o.string[s].force;
            recent[i % 480] = v.last.force;
            split = std::max(split, std::max(sum - *std::max_element(recent.begin(), recent.end()), *std::min_element(recent.begin(), recent.end()) - sum));
            if (o.string[p.a].force > .05 && o.string[p.b].force > .05) both += 1. / 48.;
            for (int s = std::min(p.a, p.b) + 1; s < std::max(p.a, p.b); ++s) middle = std::max(middle, o.string[s].force);
            leaving = std::max(leaving, o.string[p.a].force);
            if (landing == 0. && o.string[p.b].force > .5) landing = v.last.distance;
            if (i > 96) sweep = std::max(sweep, std::fabs(centsOf(o.string[p.b].hz, p.to)));
            if (!v.perf.stops()[p.a].open) {     // the finger is still down: same pitch, until the string is quiet
                oldSweep = std::max(oldSweep, std::fabs(centsOf(o.string[p.a].hz, p.from)));
                lifted = v.ins.stringEnergy(p.a);
            }
        }
        CHECK(v.ins.observation().bowed == p.b && v.perf.strokes() == strokes, "%s to %s: the bow must arrive without a new stroke", stringName(p.a), stringName(p.b));
        CHECK(split < 1e-3, "%s to %s: the strings must share the bow's force, not duplicate it (%.2f N)", stringName(p.a), stringName(p.b), split);
        CHECK(sweep < 1. && oldSweep < 1., "%s to %s: neither string may slide (new %.1f c, old %.1f c)", stringName(p.a), stringName(p.b), sweep, oldSweep);
        CHECK(lifted < .01 * ringing, "%s to %s: the old finger must lift from a quiet string (%.1f dB)", stringName(p.a), stringName(p.b), 10. * std::log10(lifted / ringing));
        CHECK(leaving < 1.15 * nominal, "%s to %s: the bow must not press the string it is leaving (x%.2f)", stringName(p.a), stringName(p.b), leaving / nominal);
        if (leap) CHECK(std::fabs(landing / v.last.distance - 1.) < .1, "%s to %s: the bow must land where the new string wants it (%.0f, then %.0f mm)", stringName(p.a), stringName(p.b), 1000. * landing, 1000. * v.last.distance);
        if (leap) CHECK(middle < .05 * nominal, "%s to %s: strings in between must not be bowed (%.2f N)", stringName(p.a), stringName(p.b), middle);
        else CHECK(both > 1. && both < 60., "%s to %s: both strings must be touched briefly (%.1f ms)", stringName(p.a), stringName(p.b), both);
    });
}

static void doubleStops() {
    struct Case { double hz; int string; double lean; int other; };
    const Case cases[] = {{stringSpec(0).hz, 0, .5, 1}, {stringSpec(1).hz, 1, .5, 2}, {stringSpec(2).hz, 2, .5, 3}, {164.81, 2, .5, 3}, {164.81, 2, -.5, 1}, {246.94, 3, -.5, 2}};
    parallel(6, [&](int k) {
        const Case& c = cases[k];
        Voice v;
        v.in.human = 0.;
        v.in.forcedString = c.string;
        v.in.pitchHz = c.hz;
        v.in.gate = true;
        v.in.inclination.intervention = c.lean;
        v.run(2.);
        MotionMeter a(v, c.string), b(v, c.other);
        v.run(1.);
        const Motion p = a.read(v), q = b.read(v);
        const Observation& o = v.ins.observation();
        CHECK(o.contacts == 2, "case %d: the bow must hold two strings (%d)", k, o.contacts);
        CHECK(std::fabs(p.slips - 1.) < .06 && std::fabs(q.slips - 1.) < .06, "case %d: both strings must sound regularly (%.2f, %.2f slips per period)", k, p.slips, q.slips);
        CHECK(p.force > .15 * v.last.force && q.force > .15 * v.last.force && std::fabs(p.force + q.force - v.last.force) < .02 * v.last.force,
              "case %d: one bow force is shared (%.2f + %.2f of %.2f N)", k, p.force, q.force, v.last.force);
    });
    // geometry: continuous in inclination, sums to the total, at most two strings on the real bridge at ordinary force
    const double height[kStrings] = {}, compliance[kStrings] = {3e-4, 3e-4, 3e-4, 3e-4};
    double prev[kStrings] = {}, out[kStrings], jump = 0., error = 0.;
    for (int i = 0; i <= 4000; ++i) {
        contactForces(3., 3. * i / 4000., height, compliance, 0., out);
        double sum = 0.;
        int touching = 0;
        for (int s = 0; s < kStrings; ++s) { sum += out[s]; touching += out[s] > 1e-9; if (i) jump = std::max(jump, std::fabs(out[s] - prev[s])); prev[s] = out[s]; }
        error = std::max(error, std::fabs(sum - 3.));
        CHECK(touching >= 1 && touching <= 2, "inclination %.3f touches %d strings", 3. * i / 4000., touching);
    }
    CHECK(error < 1e-9 && jump < .06, "the force split must be exact and continuous (error %.2g N, step %.3f N)", error, jump);
    contactForces(3., 1.5, height, compliance, 1., out);
    for (double f : out) CHECK(std::fabs(f - .75) < 1e-9, "a level bridge must carry the hair on all four strings");
}

static void inclinationControls() {
    Voice v;   // Replace: 1 V per string
    v.in.gate = true;
    v.in.pitchHz = 110.;
    v.in.inclination.replace = true;
    for (int s = 0; s < kStrings; ++s) {
        v.in.inclination.replacement = s;
        v.run(.4);
        CHECK(v.ins.observation().bowed == s && v.last.inclination == s, "%d V must bow the %s string", s, stringName(s));
    }
}

static void shortNotesAreSafe() {
    Voice v;
    std::uint32_t seed = 3;
    double peakV = 0.;
    bool ok = true;
    for (int k = 0; k < 400; ++k) {
        seed = seed * 1664525u + 1013904223u;
        v.in.pitchHz = 65.4 * std::exp2(((seed >> 8) % 48) / 12.);
        v.in.gate = true;
        for (int i = 0, n = 1 + (seed >> 20) % 2400; i < n; ++i) { const float y = v.step(); ok &= std::isfinite(y); peakV = std::max(peakV, (double)std::fabs(y)); }
        v.in.gate = false;
        for (int i = 0, n = 1 + (seed >> 12) % 1200; i < n; ++i) { const float y = v.step(); ok &= std::isfinite(y); peakV = std::max(peakV, (double)std::fabs(y)); }
    }
    CHECK(ok && peakV < 12., "very short notes must stay finite and bounded (peak %.2f V)", peakV);
    v.run(.2);
    CHECK(v.last.force == 0. && !v.perf.bowOnString(), "the bow must leave the string after the last note");
}

// ================================================================ R8.2: technique
static void ponticelloIsATechnique() {
    parallel(kStrings, [&](int s) {
        double share[2], slips[2], centroid[2];
        for (int k = 0; k < 2; ++k) {
            std::vector<double> a, b, c;        // five players
            for (int seed = 1; seed <= 5; ++seed) {
                Voice v(48000., seed);
                v.in.forcedString = s;
                v.in.pitchHz = semitone(openHz(s), 3.);
                v.in.gate = true;
                v.in.position.intervention = k;
                v.run(1.5);
                MotionMeter m(v, s);
                auto y = v.run(1.);
                const Spectrum q = spectrumOf(y.data(), y.size(), 48000., v.in.pitchHz);
                a.push_back(q.fundamental); b.push_back(q.centroid); c.push_back(m.read(v).slips);
            }
            share[k] = median(a); centroid[k] = median(b); slips[k] = median(c);
        }
        CHECK(std::fabs(slips[0] - 1.) < .1 && slips[1] > 3., "%s: ponticello must split the slips (%.2f -> %.2f per period)", stringName(s), slips[0], slips[1]);
        CHECK(share[1] < .1 && share[0] > 8. * share[1], "%s: the fundamental must recede (%.1f%% -> %.1f%%)", stringName(s), 100. * share[0], 100. * share[1]);
        CHECK(centroid[1] > 1.4 * centroid[0], "%s: energy must move to upper partials (%.0f -> %.0f Hz)", stringName(s), centroid[0], centroid[1]);
    });
    // the way back: ordinary tone returns
    Voice v;
    v.in.pitchHz = 164.81;
    v.in.gate = true;
    v.run(.5);
    v.in.position.intervention = 1.;
    v.run(1.5);
    v.in.position.intervention = 0.;
    v.run(1.5);
    MotionMeter m(v, v.perf.hand.string);
    v.run(1.);
    CHECK(std::fabs(m.read(v).slips - 1.) < .05, "ordinary motion must return after ponticello (%.2f slips per period)", m.read(v).slips);
}

static void overpressureIsRespected() {
    Voice v;
    v.in.adaptation = 1.;
    v.in.gate = v.in.force.replace = true;
    v.in.force.replacement = 10.;
    v.in.pitchHz = 164.81;
    v.run(1.);
    MotionMeter m(v, v.perf.hand.string);
    v.run(1.);
    const Motion q = m.read(v);
    CHECK(v.last.force == 10. && (q.slips < .97 || q.irregularity > .03), "10 N must stay a raucous sound (%.2f slips per period, irregularity %.3f)", q.slips, q.irregularity);
}

static void resolvedContactIsReported() {
    Voice v;
    v.in.gate = v.in.position.replace = true;
    v.in.intonation = v.in.adaptation = 0.;
    v.in.pitchHz = 233.08;
    v.in.forcedString = 3;
    for (double volts : {2., 5., 8., 10., 12., 16.}) {
        v.in.position.replacement = volts;
        v.run(.2);
        const StringObservation& o = v.ins.observation().string[3];
        const double asked = v.last.distance;
        if (asked > 1.2 * o.nearest) CHECK(std::fabs(o.distance / asked - 1.) < .06, "%.0f V: %.2f mm asked, %.2f mm resolved", volts, 1000. * asked, 1000. * o.distance);
        else CHECK(o.distance >= .99 * o.nearest && o.distance < 2.5 * o.nearest, "%.0f V: the reported distance must be the resolved one (%.2f mm, limit %.2f)", volts, 1000. * o.distance, 1000. * o.nearest);
    }
}

// ================================================================ R8.2: ranges
static void rangesAreNestedAndNeutral() {
    for (int p = 0; p < kRangedCount; ++p) {
        const RangeSpec& s = rangeSpec(p);
        for (double r : {0., .3, 1., 1.7, 2.}) CHECK(rangedValue(p, s.neutral, r) == s.value, "%s: the neutral knob must mean the same in every range", s.name);
        double lo = 1e9, hi = -1e9;
        for (int i = 0; i <= 20; ++i) {   // nested, continuous in range
            const double r = i / 10., a = rangeLow(p, r), b = rangeHigh(p, r);
            CHECK(a <= lo + 1e-12 && b >= hi - 1e-12, "%s: ranges must be nested (%.2f)", s.name, r);
            lo = a; hi = b;
        }
        CHECK(rangeHigh(p, 2.) > rangeHigh(p, 1.) && rangeHigh(p, 1.) > rangeHigh(p, 0.), "%s: each range must reach further", s.name);
        for (double r : {0., 1., 2.}) {
            double prev = -1e9, step = 0.;
            const double span = rangeHigh(p, r) - rangeLow(p, r);
            for (int i = 0; i <= 1000; ++i) {
                const double v = rangedValue(p, s.knobLo + (s.knobHi - s.knobLo) * i / 1000., r);
                CHECK(v >= prev, "%s: the knob must be monotonic", s.name);
                if (i) step = std::max(step, v - prev);
                prev = v;
            }
            CHECK(step < .012 * span, "%s: the knob must be continuous (step %.3g of %.3g)", s.name, step, span);
            // knob plus CV never leaves the range
            CHECK(rangedValue(p, s.knobHi + 5., r) == rangeHigh(p, r) && rangedValue(p, s.knobLo - 5., r) == rangeLow(p, r), "%s: modulation must end where the knob ends", s.name);
        }
        for (double r : {0., 1., 2.})
            for (double u : {.1, .37, .8, .95}) {
                const double k = s.knobLo + (s.knobHi - s.knobLo) * u;
                CHECK(std::fabs(knobFor(p, rangedValue(p, k, r), r) - k) < 1e-6 * (s.knobHi - s.knobLo) + 1e-9, "%s: the knob inverse must round trip", s.name);
            }
    }
    // the first tenth of the travel stays close to CLASS, whatever the range
    for (int p : {(int)kForce, (int)kVelocity, (int)kPosition, (int)kStiffness}) {
        const RangeSpec& s = rangeSpec(p);
        const double k = s.neutral + .1 * (s.knobHi - s.neutral), a = rangedValue(p, k, 0.) - s.value, b = rangedValue(p, k, 2.) - s.value;
        CHECK(b < 1.35 * a, "%s: resolution near neutral must survive in ELEC (%.3g, %.3g)", s.name, a, b);
    }
}

static void overridesTakePrecedence() {
    CHECK(effectiveRange(kForce, 1.3, -1, -1) == 1.3, "inherit must follow the master");
    CHECK(effectiveRange(kForce, 1.3, 0, -1) == 0., "a group override must beat the master");
    CHECK(effectiveRange(kForce, 1.3, 0, 2) == 2., "a parameter override must beat its group");
    CHECK(effectiveRange(kForce, 7., -1, -1) == 2. && effectiveRange(kForce, -3., -1, -1) == 0., "the master range must be clamped");
}

static void migrationKeepsPhysicalValues() {
    for (int p = 0; p < kRangedCount; ++p) {
        if (p == kInclination || p == kSympathetic || p == kBridgeCurve) continue;
        const RangeSpec& s = rangeSpec(p);
        for (int i = 0; i <= 40; ++i) {
            const double old = s.knobLo + (s.knobHi - s.knobLo) * i / 40., want = legacyValue(p, old);
            const Migrated m = migrateKnob(p, old);
            const double got = rangedValue(p, m.knob, m.range);
            CHECK(std::fabs(got - want) <= 1e-6 * std::max(1., std::fabs(want)), "%s: old knob %.3f was %.4g, migrated to %.4g", s.name, old, want, got);
            CHECK(m.range == 1 || m.range == 2, "%s: migration must choose CONT or ELEC", s.name);
        }
        CHECK(std::fabs(migrateKnob(p, s.neutral).knob - s.neutral) < 1e-3, "%s: the default must stay the default", s.name);
        if (p == kBowWidth || p == kIntonation || p == kPortamento || p == kCoupling) continue;   // no CV input
        // a patched input: the same sound without CV, and +-5 V covers the ground it used to cover
        const bool bipolar = s.knobLo < 0.;
        for (double amount : {-1., 0., .3, 1.}) {
            const double from = s.neutral > s.knobLo ? -5. : 0., want = legacyValue(p, s.neutral);
            const Migrated m = migrateKnob(p, s.neutral, amount, true);
            double lo = want, hi = want, sum = 0.;
            for (int i = 0; i <= 20; ++i) {
                const double volts = from + .5 * i, c = volts / (bipolar ? 5. : 10.);
                const double was = legacyValue(p, std::min(s.knobHi, std::max(s.knobLo, s.neutral + amount * c)));
                const double is = rangedValue(p, m.knob + m.amount * c, m.range);
                lo = std::min(lo, was); hi = std::max(hi, was);
                sum += (was - is) * (was - is);
            }
            CHECK(std::fabs(rangedValue(p, m.knob, m.range) - want) <= 1e-6 * std::max(1., std::fabs(want)), "%s: CV migration moved the knob's value", s.name);
            CHECK(m.amount * amount >= 0. && std::fabs(m.amount) <= 1. && (amount != 0. || m.amount == 0.), "%s: CV amount %.2f became %.2f", s.name, amount, m.amount);
            if (hi > lo) CHECK(std::sqrt(sum / 21.) < .2 * (hi - lo), "%s: CV at %.0f %% is off by %.0f %% of its old reach", s.name, 100. * amount, 100. * std::sqrt(sum / 21.) / (hi - lo));
        }
        CHECK(migrateKnob(p, s.neutral, .37).amount == .37, "%s: an unused attenuverter must stay as it is", s.name);
    }
}

static void rangeMotionIsSmooth() {
    // the master range sweeps 0..2 in 30 ms steps while every knob is off centre: no clicks, no resets
    Voice v;
    v.in.human = 0.;
    v.in.pitchHz = 164.81;
    v.in.gate = true;
    double flat = 0.;
    auto apply = [&](double range) {
        for (int p : {(int)kForce, (int)kVelocity, (int)kStiffness, (int)kDamping, (int)kSize, (int)kResonance, (int)kCoupling}) {
            const RangeSpec& s = rangeSpec(p);
            applyRanged(p, rangedValue(p, s.neutral + .35 * (s.knobHi - s.neutral), range), v.in, v.c, flat);
        }
    };
    apply(0.);
    auto steady = v.run(1.);
    double ref = 0., step = 0., last = steady.back();
    for (size_t i = 24001; i < steady.size(); ++i) ref = std::max(ref, (double)std::fabs(steady[i] - steady[i - 1]));
    const std::uint64_t cleared = v.ins.observation().quietClears;
    double master = 0.;
    for (int i = 0; i < 192000; ++i) {
        if (i % 16 == 0) { master += .011 * ((1. - std::cos(i * 2. * kPi / 48000.)) - master); apply(master); }
        const double y = v.step();
        step = std::max(step, std::fabs(y - last));
        last = y;
    }
    CHECK(step < 5. * ref, "sweeping the range must not click (largest step %.3f V, steady %.3f V)", step, ref);
    CHECK(v.ins.observation().recoveries == 0 && v.ins.observation().quietClears <= cleared + 3, "sweeping the range must not reset the instrument");
}

static void tuningPresetsAndEntry() {
    double hz[kStrings];
    const double cents_[kStrings] = {-200., 0., 13.5, 1200.};
    openStrings(kStandard, cents_, hz);
    for (int s = 0; s < kStrings; ++s) CHECK(hz[s] == stringSpec(s).hz, "standard tuning");
    openStrings(kPureFifths, cents_, hz);
    CHECK(hz[0] == stringSpec(0).hz && std::fabs(hz[1] / hz[0] - 1.5) < 1e-12 && std::fabs(hz[3] / hz[2] - 1.5) < 1e-12, "pure fifths from the low C");
    openStrings(kCustom, cents_, hz);
    CHECK(std::fabs(centsOf(hz[0], stringSpec(0).hz) + 200.) < 1e-9 && std::fabs(centsOf(hz[2], stringSpec(2).hz) - 13.5) < 1e-9, "custom tuning in cents");
    struct Entry { const char* text; int string; double cents; bool ok; };
    const Entry entries[] = {{"D3", 2, 0., true}, {"d3+14", 2, 14., true}, {"C#3 -7.5", 2, -107.5, true}, {"Bb1", 0, -200., true}, {"-14 c", 2, -14., true}, {"147.2 Hz", 2, 1200. * std::log2(147.2 / 146.8323839587038), true},
                             {"147.2", 2, 1200. * std::log2(147.2 / 146.8323839587038), true}, {"5", 2, 5., true}, {"H2", 2, 0., false}, {"", 2, 0., false}, {"D", 2, 0., false}};
    for (const Entry& e : entries) {
        double c = 0.;
        const bool ok = parsePitch(e.text, e.string, c);
        CHECK(ok == e.ok && (!ok || std::fabs(c - e.cents) < .01), "\"%s\" on %s: %s %.3f cents (expected %.3f)", e.text, stringName(e.string), ok ? "read" : "refused", c, e.cents);
    }
}

// ================================================================ R8.2: robustness
static void extremesStayFinite() {
    parallel(24, [&](int k) {
        const double rates[] = {44100., 48000., 96000.};
        Voice v(rates[k % 3], 77 + k);
        Random r;
        r.seed(1000 + k);
        double flat = 0., worst = 0.;
        bool ok = true;
        const int n = (int)(v.rate * 12.);
        double tune[kStrings] = {};
        for (int i = 0; i < n; ++i) {
            if (i % 4096 == 0) {   // jump to a random corner of ELEC
                for (int p = 0; p < kRangedCount; ++p) {
                    const RangeSpec& s = rangeSpec(p);
                    const double u = r.uniform() < .5 ? (r.uniform() < .5 ? s.knobLo : s.knobHi) : s.knobLo + (s.knobHi - s.knobLo) * r.uniform();
                    applyRanged(p, rangedValue(p, u, 2.), v.in, v.c, flat);
                }
                v.ins.flatness = flat;
                v.in.pitchHz = 4. * std::exp2(12. * r.uniform());
                v.in.gate = r.uniform() < .8;
                v.in.finiteBow = r.uniform() < .5;
                v.in.forcedString = (int)(5. * r.uniform()) - 1;
                v.in.directPitch = r.uniform() < .3;
                v.in.vibratoContinuous = r.uniform() < .5;
                for (double& t : tune) t = 2400. * r.uniform() - 1200.;
                openStrings((int)(3. * r.uniform()), tune, v.c.openHz);
                GestureControl* g[] = {&v.in.force, &v.in.velocity, &v.in.position, &v.in.inclination};
                for (GestureControl* q : g) { q->replace = r.uniform() < .2; q->replacement = 24. * r.uniform() - 12.; }
            }
            if (k >= 18) {   // garbage in single samples
                if (r.uniform() < 1e-3) v.in.pitchHz = r.uniform() < .5 ? std::nan("") : INFINITY;
                if (r.uniform() < 1e-3) v.in.force.intervention = r.uniform() < .5 ? std::nan("") : -INFINITY;
                if (r.uniform() < 1e-3) v.c.damping = std::nan("");
            }
            const float y = v.step();
            ok = ok && std::isfinite(y);
            worst = std::max(worst, (double)std::fabs(y));
        }
        CHECK(ok, "case %d: extremes must stay finite", k);
        CHECK(worst < 2000., "case %d: extremes must stay bounded (%.3g V)", k, worst);
        CHECK(v.ins.observation().recoveries == 0, "case %d: %llu numerical recoveries", k, (unsigned long long)v.ins.observation().recoveries);
        // and the instrument recovers its ordinary voice
        v.c = Construction();
        v.in = PerformerInput();
        v.ins.flatness = 0.;
        v.in.pitchHz = 164.81;
        v.in.gate = false;
        v.run(1.);
        v.in.gate = true;
        v.run(1.5);
        MotionMeter m(v, v.perf.hand.string);
        v.run(1.);
        CHECK(std::fabs(m.read(v).slips - 1.) < .1, "case %d: ordinary tone must return after extremes (%.2f slips per period)", k, m.read(v).slips);
    });
}

static void silenceReturnsToRest() {
    Voice v;
    v.in.gate = true;
    v.in.pitchHz = 164.81;
    v.run(1.);
    v.in.gate = false;
    v.run(60.);
    double e = totalEnergy(v);
    CHECK(e < 1e-15, "a minute after the bow has left the strings must be at rest (%.2e J)", e);
    v.in.gate = true;
    auto y = v.run(1.);
    CHECK(rms(y.data() + 24000, 24000) > .2, "the instrument must speak again after a long rest");
}

static void sampleRatesAgree() {
    const double rates[] = {44100., 48000., 88200., 96000., 192000.};
    parallel(5, [&](int k) {
        for (double hz : {98., 220., 659.26}) {
            Voice v(rates[k]);
            v.in.intonation = 0.;
            v.in.pitchHz = hz;
            v.in.gate = true;
            v.run(1.5);
            auto y = v.run(1.);
            const PitchMeasurement m = measurePitch(y.data(), y.size(), rates[k], hz);
            CHECK(std::fabs(m.errorCents) < 4. && m.confidence > .9, "%.0f Hz at %.0f Hz sampling: %.2f cents", hz, rates[k], m.errorCents);
        }
    });
}

int main() {
    STRINGS_FTZ();
    struct Test { const char* name; void (*run)(); };
    const Test tests[] = {
#define T(f) {#f, f}
        T(silenceWithoutGate), T(defaultToneIsHelmholtzAndInTune), T(releaseRingsAndFreeTuning), T(legatoDoesNotRetrigger), T(replaceAllowsManualExcitationWithoutGate),
        T(modulationMapping), T(forceFollowsAReplacedBow), T(directPitchIsExact), T(preciseIntonationAtZero), T(continuousPitchCreatesNoEvents), T(intonationDoesNotAccumulate), T(repeatedAttackKeepsPlacement),
        T(vibratoIsCenteredAndAccurate), T(vibratoPhaseSurvivesLegato), T(fingerTransitionsAreDistinguished), T(replaceBeatsAdaptation), T(adaptationIsBoundedAndQuiet),
        T(humanizationZeroIsRepeatable), T(humanizationIsBoundedAndPitchStable), T(replaceIgnoresHumanization), T(rosinDefaultIsR7Curve), T(coupledBodyDoesNotSelfExcite),
        T(reversalsAreSmoothAndCreateNoFingerEvents), T(voltageConventions), T(articulatedNotesStartOnPitch), T(gateGapsAndPitchTiming), T(portamentoSemantics), T(ordinaryPlacementIsBounded),
        T(stringPropertiesAreConsistent), T(samePitchOnDifferentStrings), T(stringsKeepTheirOwnState), T(theHandReleasesTheOldNote), T(bridgeIsPassiveAndReciprocal), T(sympatheticResonance),
        T(openAndStoppedStringsDecayDifferently), T(retuningWhilePlaying), T(openStringsOnlyForTheirOwnPitch), T(stringChoiceIsStable), T(forcedStrings), T(theBowFollowsTheFinger), T(aLatePitchIsPrepared),
        T(modulationNeverFreezesThePitch), T(heldContactOutlivesTheNote), T(aNewPlayerIsComplete), T(crossingsTransferTheBow),
        T(doubleStops), T(inclinationControls), T(shortNotesAreSafe), T(ponticelloIsATechnique), T(overpressureIsRespected), T(resolvedContactIsReported), T(rangesAreNestedAndNeutral),
        T(overridesTakePrecedence), T(migrationKeepsPhysicalValues), T(rangeMotionIsSmooth), T(tuningPresetsAndEntry), T(extremesStayFinite), T(silenceReturnsToRest), T(sampleRatesAgree)
#undef T
    };
    const int count = sizeof tests / sizeof *tests;
    parallel(count, [&](int i) { tests[i].run(); });
    if (failures) {
        std::printf("%d Strings check(s) failed\n", (int)failures);
        return 1;
    }
    std::printf("Strings tests passed (%d contracts)\n", count);
    return 0;
}
