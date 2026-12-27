// Null test: the R8.1.1 reference with the R8 performer (model 8) and no external finger control must
// reproduce the frozen R8 reference (tests/reference/strings_r8_dsp.*) sample for sample.
#include "reference/strings_r811_dsp.hpp"
#include "reference/strings_r8_dsp.hpp"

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
    bool gate; double hz; double fi, pi; bool finite; double human, rosin, width, finger, coupling;
};

static double run(const char* name, double seconds, const std::function<Controls(double)>& script) {
    const double rate = 48000.;
    strings_r8::Instrument a; a.setSampleRate(rate);
    strings_r8::Performer pa; pa.setSampleRate(rate); pa.reset();
    strings::Instrument b; b.setSampleRate(rate);
    strings::Performer pb; pb.setSampleRate(rate); pb.tuning.model = 8; pb.reset();
    double maxDiff = 0., peak = 0.;
    long n = (long)(rate * seconds);
    for (long i = 0; i < n; ++i) {
        Controls c = script(i / rate);
        strings_r8::PerformerInput ia; strings::PerformerInput ib;
        ia.gate = ib.gate = c.gate; ia.pitchHz = ib.pitchHz = c.hz;
        ia.force.intervention = ib.force.intervention = c.fi;
        ia.position.intervention = ib.position.intervention = c.pi;
        ia.finiteBow = ib.finiteBow = c.finite;
        ia.humanization = ib.humanization = c.human;
        ia.rosin = ib.rosin = c.rosin; ia.bowWidth = ib.bowWidth = c.width;
        strings_r8::Construction ca; strings::Construction cb;
        ca.rosin = cb.rosin = c.rosin; ca.bowWidth = cb.bowWidth = c.width;
        ca.finger = cb.finger = c.finger; ca.coupling = cb.coupling = c.coupling;
        float ya = a.process(c.hz, pa.process(ia), ca);
        strings::Gesture gb = pb.process(ib);
        float yb = b.process(pb.executedPitch(), gb, cb);
        maxDiff = std::max(maxDiff, (double)std::fabs(ya - yb));
        peak = std::max(peak, (double)std::fabs(ya));
    }
    std::printf("%-28s peak %.3f V  max |R8 - R8.1(r8 mode)| = %.3g V\n", name, peak, maxDiff);
    return maxDiff;
}

int main() {
    STRINGS_FTZ();
    double worst = 0.;
    worst = std::max(worst, run("legato and notes", 8., [](double t) {
        const double seq[] = {98., 110., 123.47, 146.83, 130.81, 110., 196., 98.};
        return Controls{std::fmod(t, 4.) < 3.7, seq[(int)(t / .5) % 8], 0, 0, false, .5, .5, .5, .5, .3}; }));
    worst = std::max(worst, run("finite bow, humanized", 12., [](double t) {
        return Controls{t < 11, 146.83, 0, 0, true, .8, .5, .5, .5, .3}; }));
    worst = std::max(worst, run("glide, rosin/width/coupling", 8., [](double t) {
        return Controls{t < 7.5, 65.4 * std::pow(2., t / 3.), .3 * std::sin(t), .3 * std::sin(.7 * t), false, .5,
                        .5 + .5 * std::sin(.4 * t), .5 + .5 * std::sin(.3 * t), .5 + .5 * std::sin(.5 * t),
                        .3 + .3 * std::sin(.6 * t)}; }));
    if (worst > 2e-6) { std::printf("R8 null test FAILED (max difference %.3g V)\n", worst); return 1; }
    std::printf("R8 null test passed: R8.1 engine in R8 mode reproduces the frozen R8 reference\n");
    return 0;
}
