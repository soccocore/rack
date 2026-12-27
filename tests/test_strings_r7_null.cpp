// Null test: the R8.1.1 reference with every R8 feature disabled must reproduce the frozen R7
// reference (tests/reference/strings_r7_dsp.*) sample for sample.
#include "reference/strings_r811_dsp.hpp"
#include "reference/strings_r7_dsp.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>

#if defined(__SSE__) || defined(_M_X64)
#include <xmmintrin.h>
#define STRINGS_FTZ() _mm_setcsr(_mm_getcsr() | 0x8040)
#else
#define STRINGS_FTZ() ((void)0)
#endif

namespace strings = strings_r811;   // the frozen R8.1.1 engine, itself verified against its ancestors

struct Controls {
    bool gate; double hz; double fi, vi, pi; bool finite;
    bool forceReplace; double forceRep; bool velReplace; double velRep;
    double stiff, damp, size, res;
};

static double run(const char* name, double seconds, const std::function<Controls(double)>& script) {
    const double rate = 48000.;
    strings_r7::Instrument a; a.setSampleRate(rate);
    strings_r7::Performer pa; pa.setSampleRate(rate); pa.reset();
    strings::Instrument b; b.setSampleRate(rate); b.features = strings::InstrumentFeatures::r7();
    strings::Performer pb; pb.setSampleRate(rate); pb.tuning.model = 7; pb.reset();
    double maxDiff = 0., peak = 0.;
    long n = (long)(rate * seconds);
    for (long i = 0; i < n; ++i) {
        Controls c = script(i / rate);
        strings_r7::PerformerInput ia; strings::PerformerInput ib;
        ia.gate = ib.gate = c.gate; ia.pitchHz = ib.pitchHz = c.hz;
        ia.force.intervention = ib.force.intervention = c.fi;
        ia.velocity.intervention = ib.velocity.intervention = c.vi;
        ia.position.intervention = ib.position.intervention = c.pi;
        ia.finiteBow = ib.finiteBow = c.finite;
        ia.force.replace = ib.force.replace = c.forceReplace; ia.force.replacement = ib.force.replacement = c.forceRep;
        ia.velocity.replace = ib.velocity.replace = c.velReplace; ia.velocity.replacement = ib.velocity.replacement = c.velRep;
        strings_r7::Construction ca; strings::Construction cb;
        ca.stiffness = cb.stiffness = c.stiff; ca.damping = cb.damping = c.damp;
        ca.bodySize = cb.bodySize = c.size; ca.bodyResonance = cb.bodyResonance = c.res;
        float ya = a.process(c.hz, pa.process(ia), ca);
        float yb = b.process(c.hz, pb.process(ib), cb);
        maxDiff = std::max(maxDiff, (double)std::fabs(ya - yb));
        peak = std::max(peak, (double)std::fabs(ya));
    }
    std::printf("%-28s peak %.3f V  max |R7 - R8(r7 mode)| = %.3g V\n", name, peak, maxDiff);
    return maxDiff;
}

int main() {
    STRINGS_FTZ();
    double worst = 0.;
    worst = std::max(worst, run("default notes", 6., [](double t) {
        return Controls{std::fmod(t, 2.) < 1.6, t < 3 ? 110. : 220., 0, 0, 0, false, false, 0, false, 0, .5, .5, .5, .5}; }));
    worst = std::max(worst, run("glide + interventions", 6., [](double t) {
        return Controls{t < 5.5, 65.4 * std::pow(2., t / 2.), .5 * std::sin(t), .3 * std::sin(1.7 * t), .5 * std::sin(.7 * t),
                        false, false, 0, false, 0, .5, .5, .5, .5}; }));
    worst = std::max(worst, run("finite bow", 12., [](double t) {
        return Controls{t < 11, 98., 0, 0, 0, true, false, 0, false, 0, .5, .5, .5, .5}; }));
    worst = std::max(worst, run("construction modulation", 6., [](double t) {
        return Controls{true, 146.8, 0, 0, 0, false, false, 0, false, 0, .5 + .5 * std::sin(t), .5 + .4 * std::sin(1.3 * t),
                        .5 + .5 * std::sin(.9 * t), .5 + .5 * std::sin(.6 * t)}; }));
    worst = std::max(worst, run("replace, no gate", 4., [](double t) {
        return Controls{false, 220., 0, 0, 0, t > 2., true, 2., true, 1.5, .5, .5, .5, .5}; }));
    if (worst > 2e-6) { std::printf("R7 null test FAILED (max difference %.3g V)\n", worst); return 1; }
    std::printf("R7 null test passed: R8 engine in R7 mode reproduces the frozen R7 reference\n");
    return 0;
}
