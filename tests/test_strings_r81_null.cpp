// Null test: in Direct pitch interpretation the R8.1.1 reference must reproduce the frozen R8.1
// reference (tests/reference/strings_r81_dsp.*) sample for sample. R8.1.1 changes only the
// Automatic left hand (articulation preparation, Portamento semantics, bounded placement error).
#include "reference/strings_r811_dsp.hpp"
#include "reference/strings_r81_dsp.hpp"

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
    bool gate; double hz; double human, vibDepth; bool continuous; double adapt; bool adaptInstrument; double port;
};

static double run(const char* name, double seconds, const std::function<Controls(double)>& script) {
    const double rate = 48000.;
    strings_r81::Instrument a; a.setSampleRate(rate);
    strings_r81::Performer pa; pa.setSampleRate(rate); pa.reset();
    strings::Instrument b; b.setSampleRate(rate);
    strings::Performer pb; pb.setSampleRate(rate); pb.reset();
    strings_r81::Construction ca; strings::Construction cb;
    double maxDiff = 0., peak = 0.;
    long n = (long)(rate * seconds);
    for (long i = 0; i < n; ++i) {
        Controls c = script(i / rate);
        strings_r81::PerformerInput ia; strings::PerformerInput ib;
        ia.gate = ib.gate = c.gate; ia.pitchHz = ib.pitchHz = c.hz;
        ia.humanization = ib.humanization = c.human;
        ia.directPitch = ib.directPitch = true;
        ia.vibratoDepth = ib.vibratoDepth = c.vibDepth;
        ia.vibratoContinuous = ib.vibratoContinuous = c.continuous;
        ia.adaptation = ib.adaptation = c.adapt;
        ia.adaptInstrument = ib.adaptInstrument = c.adaptInstrument;
        ia.portamento = ib.portamento = c.port;
        ia.feedback = &a.observation(); ib.feedback = &b.observation();
        ia.construction = &ca; ib.construction = &cb;
        ia.fingerTechnique = ca.finger; ib.fingerTechnique = cb.finger;
        strings_r81::Gesture ga = pa.process(ia);
        a.finger = pa.fingerControl();
        float ya = a.process(pa.executedPitch(), ga, ca);
        strings::Gesture gb = pb.process(ib);
        b.finger = pb.fingerControl();
        float yb = b.process(pb.executedPitch(), gb, cb);
        maxDiff = std::max(maxDiff, (double)std::fabs(ya - yb));
        peak = std::max(peak, (double)std::fabs(ya));
    }
    std::printf("%-30s peak %.3f V  max |R8.1 - R8.1.1| = %.3g V\n", name, peak, maxDiff);
    return maxDiff;
}

int main() {
    STRINGS_FTZ();
    double worst = 0.;
    worst = std::max(worst, run("Direct, articulated notes", 8., [](double t) {
        const double seq[] = {98., 164.81, 329.63, 146.83, 207.65, 110., 196., 65.41};
        return Controls{std::fmod(t, 1.) < .8, seq[(int)t % 8], .5, 0., false, .35, false, .15}; }));
    worst = std::max(worst, run("Direct, legato + vibrato", 8., [](double t) {
        const double seq[] = {146.83, 164.81, 174.61, 196., 220., 261.63, 293.66, 329.63};
        return Controls{t < 7.5, seq[(int)(t / .5) % 8], .8, 15., false, .35, false, 0.}; }));
    worst = std::max(worst, run("Direct, glide, adaptive", 8., [](double t) {
        return Controls{t < 7.5, 65.4 * std::pow(2., t / 3.), .5, 12.5, true, 1., true, .5}; }));
    if (worst > 2e-6) { std::printf("R8.1 null test FAILED (max difference %.3g V)\n", worst); return 1; }
    std::printf("R8.1 null test passed: Direct mode reproduces the frozen R8.1 reference\n");
    return 0;
}
