#pragma once
// One complete voice as the Rack module composes it (before Level and the output limiter), for the
// R8.2 tests and diagnostics, and the same wrapper around the frozen R8.1.1 engine.
#include "../src/strings_ranges.hpp"
#include "reference/strings_r811_dsp.hpp"

#include <cmath>
#include <memory>
#include <vector>
#if defined(__SSE__) || defined(_M_X64)
#include <xmmintrin.h>
#define STRINGS_FTZ() _mm_setcsr(_mm_getcsr() | 0x8040)
#else
#define STRINGS_FTZ() ((void)0)
#endif

struct Voice82 {
    std::unique_ptr<strings::Instrument> body{new strings::Instrument};
    strings::Instrument& ins;
    strings::Performer perf;
    strings::PerformerInput in;
    strings::Construction c;
    strings::Gesture last;
    double rate;
    explicit Voice82(double r = 48000., std::uint64_t seed = 1, int oversample = 0) : ins(*body), rate(r) {
        ins.setSampleRate(r, oversample);
        ins.seed(seed);
        perf.setSampleRate(r);
        perf.seed(seed);
        perf.reset();
    }
    float step() {
        in.feedback = &ins.observation();
        in.construction = &c;
        last = perf.process(in);
        return ins.process(perf.stops(), last, c);
    }
    std::vector<float> run(double seconds) {
        std::vector<float> out((size_t)(rate * seconds + .5));
        for (float& y : out) y = step();
        return out;
    }
    const strings::StringObservation& bowed() const { return ins.observation().string[ins.observation().bowed]; }
    int bowedIndex() const { return ins.observation().bowed; }
    std::uint64_t onsets(int s) const { return ins.observation().string[s].slipOnsets; }
    std::uint64_t lastSlip(int s) const { return ins.observation().string[s].lastSlip; }
};

// The same voice behind the module's panel: knobs, ranges and overrides are applied every 16 samples
// exactly as StringsRack.cpp does, and the module's output safety is included.
struct PanelVoice : Voice82 {
    double knob[strings::kRangedCount];
    double range = 0., master = 0.;                        // 0 CLASS, 1 CONT, 2 ELEC
    int performance = -1, instrument = -1;                 // group overrides, -1 inherits
    int override_[strings::kRangedCount];
    int countdown = 0;
    bool primed = false;
    double level;                                          // the LEVEL knob as a factor
    explicit PanelVoice(double r = 48000., std::uint64_t seed = 1, double level_ = 1.) : Voice82(r, seed), level(level_) {
        for (int p = 0; p < strings::kRangedCount; ++p) { knob[p] = strings::rangeSpec(p).neutral; override_[p] = -1; }
    }
    double effective(int p) const { return strings::effectiveRange(p, master, p < strings::kPerformanceCount ? performance : instrument, override_[p]); }
    void apply() {
        master += (primed ? 1. - std::exp(-strings::kControlStep / (.03 * rate)) : 1.) * (range - master);
        primed = true;
        double flat = 0.;
        for (int p = 0; p < strings::kRangedCount; ++p) strings::applyRanged(p, strings::rangedValue(p, knob[p], effective(p)), in, c, flat);
        ins.flatness = flat;
    }
    float step() {
        if (--countdown <= 0) { countdown = strings::kControlStep; apply(); }
        const float y = float(level * Voice82::step()), a = std::fabs(y);
        return a > 8.f ? std::copysign(8.f + 2.f * std::tanh((a - 8.f) / 2.f), y) : y;
    }
    std::vector<float> run(double seconds) {
        std::vector<float> out((size_t)(rate * seconds + .5));
        for (float& y : out) y = step();
        return out;
    }
};

struct Voice811 {
    std::unique_ptr<strings_r811::Instrument> body{new strings_r811::Instrument};
    strings_r811::Instrument& ins;
    strings_r811::Performer perf;
    strings_r811::PerformerInput in;
    strings_r811::Construction c;
    strings_r811::Gesture last;
    double rate;
    explicit Voice811(double r = 48000., std::uint64_t seed = 1, int oversample = 0) : ins(*body), rate(r) {
        ins.setSampleRate(r, oversample);
        ins.seed(seed);
        perf.setSampleRate(r);
        perf.seed(seed);
        perf.reset();
    }
    float step() {
        in.feedback = &ins.observation();
        in.construction = &c;
        in.fingerTechnique = c.finger;
        last = perf.process(in);
        ins.finger = perf.fingerControl();
        return ins.process(perf.executedPitch(), last, c);
    }
    // The slip clock of the single string, in the form Voice82 offers it.
    struct Slips { std::uint64_t slipOnsets, lastSlip; double loopSamples; };
    Slips bowed() const { const auto& o = ins.observation(); return {o.slipOnsets, o.internalTicks, o.loopSamples}; }
    int bowedIndex() const { return 0; }
    std::uint64_t onsets(int s) const { return s ? 0 : ins.observation().slipOnsets; }
    std::uint64_t lastSlip(int) const { return ins.observation().internalTicks; }
    std::vector<float> run(double seconds) {
        std::vector<float> out((size_t)(rate * seconds + .5));
        for (float& y : out) y = step();
        return out;
    }
};
