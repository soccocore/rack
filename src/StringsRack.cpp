// Bowed Strings: a physically modelled four-string cello with its cellist. This file only adapts Rack
// parameters, CV and display to the instrument (strings_dsp), the musician (strings_performer) and the
// operating ranges (strings_ranges), which the offline tests and diagnostics run unchanged.
// Musical interpretation (score, phrasing) is reserved for R9.
#include "plugin.hpp"
#include "strings_ranges.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>

using namespace rack;

struct StringsSnapshot {
    static constexpr int kPoints = 48;
    std::array<std::array<float, kPoints>, 4> shape{};
    std::array<float, 4> force{}, hz{}, distance{};
    std::array<bool, 4> open{};
    float pitchHz = 0.f, intendedHz = 0.f, totalForce = 0.f, velocity = 0.f, beta = .1f, inclination = 0.f;
    float slipsPerPeriod = 0.f, slipsWanted = 1.f, technique = 0.f, travel = 0.f, bowLength = .62f, range = 0.f;
    int string = 0, bowed = 0, finger = 0;
    bool finiteBow = false, bowOnString = false, gate = false, pitchClamped = false, directPitch = false, distanceLimited = false;
    std::array<bool, 4> replaced{};
    bool valid = false;
};

// Lock-free triple buffer: the audio thread publishes, the UI thread reads the newest copy.
class StringsSnapshots {
    static constexpr unsigned kNew = 4;
    std::array<StringsSnapshot, 3> slots{};
    unsigned writeSlot = 0;
    std::atomic<unsigned> exchangeSlot{1};
    unsigned readSlot = 2;

public:
    StringsSnapshot& writable() { return slots[writeSlot]; }
    void publish() { writeSlot = exchangeSlot.exchange(writeSlot | kNew, std::memory_order_acq_rel) & ~kNew; }
    const StringsSnapshot& read() {
        if (exchangeSlot.load(std::memory_order_acquire) & kNew)
            readSlot = exchangeSlot.exchange(readSlot, std::memory_order_acq_rel) & ~kNew;
        return slots[readSlot];
    }
};

struct Strings : engine::Module {
    enum ParamId {
        FORCE_PARAM, VELOCITY_PARAM, POSITION_PARAM,
        STIFFNESS_PARAM, DAMPING_PARAM, SIZE_PARAM, RESONANCE_PARAM,
        FINE_PARAM, LEVEL_PARAM,
        BOW_MODE_PARAM, FORCE_MODE_PARAM, VELOCITY_MODE_PARAM, POSITION_MODE_PARAM,
        FORCE_ATTEN_PARAM, VELOCITY_ATTEN_PARAM, POSITION_ATTEN_PARAM,
        STIFFNESS_ATTEN_PARAM, DAMPING_ATTEN_PARAM, SIZE_ATTEN_PARAM, RESONANCE_ATTEN_PARAM,
        // R8 (appended; earlier IDs never change)
        HUMANIZE_PARAM, ROSIN_PARAM, HUMANIZE_ATTEN_PARAM, ROSIN_ATTEN_PARAM,
        BOW_WIDTH_PARAM, FINGER_PARAM, COUPLING_PARAM,
        // R8.1
        VIB_DEPTH_PARAM, VIB_RATE_PARAM, VIB_DEPTH_ATTEN_PARAM, VIB_RATE_ATTEN_PARAM,
        INTONATION_PARAM, ADAPT_PARAM, ADAPT_INSTRUMENT_PARAM, VIB_MODE_PARAM, VIB_DELAY_PARAM,
        VIB_DEVELOPMENT_PARAM, VIB_VARIABILITY_PARAM, PORTAMENTO_PARAM, PITCH_MODE_PARAM,
        // R8.2
        RANGE_PARAM, INCLINATION_PARAM, INCLINATION_MODE_PARAM, INCLINATION_ATTEN_PARAM, RANGE_ATTEN_PARAM,
        STRING_PARAM, TUNING_PARAM, ENUMS(TUNE_PARAM, 4), SYMPATHETIC_PARAM, BRIDGE_CURVE_PARAM,
        PERFORMANCE_RANGE_PARAM, INSTRUMENT_RANGE_PARAM, ENUMS(OVERRIDE_PARAM, strings::kRangedCount),
        PARAMS_LEN
    };
    enum InputId {
        VOCT_INPUT, GATE_INPUT, FORCE_INPUT, VELOCITY_INPUT, POSITION_INPUT,
        STIFFNESS_INPUT, DAMPING_INPUT, SIZE_INPUT, RESONANCE_INPUT,
        HUMANIZE_INPUT, ROSIN_INPUT,       // R8
        VIB_DEPTH_INPUT, VIB_RATE_INPUT,   // R8.1
        INCLINATION_INPUT, RANGE_INPUT,    // R8.2
        INPUTS_LEN
    };
    enum OutputId { AUDIO_OUTPUT, FORCE_OUTPUT, VELOCITY_OUTPUT, POSITION_OUTPUT, OUTPUTS_LEN };
    enum LightId { LIGHTS_LEN };

    // How each ranged quantity is wired. scale: volts that move the knob through its whole travel from
    // the middle (5 V, bipolar) or from one end to the other (10 V, unipolar).
    struct Wire { int knob, input, atten, mode; float volts; };
    static const Wire& wire(int p) {
        static const Wire wires[strings::kRangedCount] = {
            {FORCE_PARAM, FORCE_INPUT, FORCE_ATTEN_PARAM, FORCE_MODE_PARAM, 5.f},
            {VELOCITY_PARAM, VELOCITY_INPUT, VELOCITY_ATTEN_PARAM, VELOCITY_MODE_PARAM, 5.f},
            {POSITION_PARAM, POSITION_INPUT, POSITION_ATTEN_PARAM, POSITION_MODE_PARAM, 5.f},
            {INCLINATION_PARAM, INCLINATION_INPUT, INCLINATION_ATTEN_PARAM, INCLINATION_MODE_PARAM, 5.f},
            {HUMANIZE_PARAM, HUMANIZE_INPUT, HUMANIZE_ATTEN_PARAM, -1, 10.f},
            {VIB_DEPTH_PARAM, VIB_DEPTH_INPUT, VIB_DEPTH_ATTEN_PARAM, -1, 10.f},
            {VIB_RATE_PARAM, VIB_RATE_INPUT, VIB_RATE_ATTEN_PARAM, -1, 10.f},
            {BOW_WIDTH_PARAM, -1, -1, -1, 0.f}, {INTONATION_PARAM, -1, -1, -1, 0.f}, {PORTAMENTO_PARAM, -1, -1, -1, 0.f},
            {STIFFNESS_PARAM, STIFFNESS_INPUT, STIFFNESS_ATTEN_PARAM, -1, 10.f},
            {DAMPING_PARAM, DAMPING_INPUT, DAMPING_ATTEN_PARAM, -1, 10.f},
            {SIZE_PARAM, SIZE_INPUT, SIZE_ATTEN_PARAM, -1, 10.f},
            {RESONANCE_PARAM, RESONANCE_INPUT, RESONANCE_ATTEN_PARAM, -1, 10.f},
            {ROSIN_PARAM, ROSIN_INPUT, ROSIN_ATTEN_PARAM, -1, 10.f},
            {COUPLING_PARAM, -1, -1, -1, 0.f}, {SYMPATHETIC_PARAM, -1, -1, -1, 0.f}, {BRIDGE_CURVE_PARAM, -1, -1, -1, 0.f}};
        return wires[p];
    }

    static const char* rangeName(float r) { return r < .5f ? "CLASS" : r < 1.5f ? "CONT" : "ELEC"; }
    static std::string rangeText(float r) {
        const float near = std::round(r);
        if (std::fabs(r - near) < .01f) return rangeName(near);
        return string::f("%s-%s %.0f%%", rangeName(std::floor(r)), rangeName(std::floor(r) + 1.f), 100.f * (r - std::floor(r)));
    }

    // Tooltips show the physical value in the range that applies now, and how far that range reaches.
    struct RangedQuantity : engine::ParamQuantity {
        int ranged = 0;
        const char* about = "";
        std::string getDisplayValueString() override {
            auto* m = static_cast<Strings*>(module);
            const float r = m ? m->effectiveRange(ranged) : 0.f;
            return strings::describe(ranged, strings::rangedValue(ranged, getValue(), r));
        }
        void setDisplayValueString(std::string s) override {   // typed numbers are knob positions
            char* end = nullptr;
            const float v = std::strtof(s.c_str(), &end);
            if (end != s.c_str()) setValue(v);
        }
        std::string getDescription() override {
            auto* m = static_cast<Strings*>(module);
            const float r = m ? m->effectiveRange(ranged) : 0.f;
            return std::string(about) + "\n" + rangeText(r) + " reaches from " + strings::describe(ranged, strings::rangeLow(ranged, r)) + " to " +
                   strings::describe(ranged, strings::rangeHigh(ranged, r));
        }
    };
    struct VibratoTimeQuantity : engine::ParamQuantity {
        std::string getDisplayValueString() override {
            const double s = vibratoSeconds(getValue());
            return s < 1. ? string::f("%.0f ms", 1000. * s) : string::f("%.2f s", s);
        }
    };
    static double vibratoSeconds(double k) { return 5. * std::pow(clamp((float)k, 0.f, 1.f), 2.5); }
    // Custom tuning in cents from standard; accepts a note ("D3+14"), a frequency ("147.2") or cents ("-14 c").
    struct TuneQuantity : engine::ParamQuantity {
        int string = 0;
        std::string getDisplayValueString() override {
            return strings::pitchName(strings::stringSpec(string).hz * std::exp2(getValue() / 1200.));
        }
        std::string getDescription() override {
            return string::f("%+.2f cents from standard. Type a note (D3+14), a frequency (147.2) or cents (-14 c).", getValue());
        }
        void setDisplayValueString(std::string s) override {
            double c = 0.;
            if (strings::parsePitch(s, string, c)) setValue((float)c);
        }
    };

    strings::Instrument instrument;
    strings::Performer performer;
    strings::PerformerInput in;
    strings::Construction construction;
    StringsSnapshots snapshots;
    float master = 0.f;            // smoothed CLASS 0 .. CONT 1 .. ELEC 2
    std::atomic<float> shownMaster{0.f};
    bool gateHigh = false;
    int controlCountdown = 0, snapshotCountdown = 0;
    int awaitingCables = 0;                       // samples left in which a loading patch may still connect its cables
    float savedKnob[strings::kRangedCount] = {};  // knobs as an older version saved them
    std::uint64_t slipMark = 0, tickMark = 0;
    int slipString = 0;
    float slipRate = 0.f, lastVoct = 1e9f, rangeCoef = .01f;
    double lastHz = strings::kReferenceHz;

    Strings() {
        config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
        performer.seed(random::u64());   // every instance has its own player
        performer.reset();
        instrument.seed(random::u64());
        const char* names[strings::kRangedCount] = {
            "Bow force", "Bow velocity", "Bow position", "Bow inclination", "Humanization", "Vibrato depth", "Vibrato rate",
            "Bow hair width", "Intonation spread", "Portamento", "String stiffness", "String damping", "Body size", "Body resonance",
            "Rosin", "Body coupling", "Sympathetic strings", "Bridge curve"};
        for (int p = 0; p < strings::kRangedCount; ++p) {
            const strings::RangeSpec& s = strings::rangeSpec(p);
            auto* q = configParam<RangedQuantity>(wire(p).knob, s.knobLo, s.knobHi, s.neutral, names[p]);
            q->ranged = p;
            q->about = strings::about(p);
            configSwitch(OVERRIDE_PARAM + p, 0.f, 3.f, 0.f, std::string(s.name) + " range", {"Inherit", "CLASS", "CONT", "ELEC"})->randomizeEnabled = false;
        }
        configParam(FINE_PARAM, -100.f, 100.f, 0.f, "Fine tune", " cents");
        configParam(LEVEL_PARAM, 0.f, 2.f, 1.f, "Level", " dB", -10.f, 20.f);
        configSwitch(BOW_MODE_PARAM, 0.f, 1.f, 0.f, "Bow length", {"Infinite", "Finite"});
        const char* modes[] = {"Force CV", "Velocity CV", "Position CV"};
        for (int i = 0; i < 3; ++i) configSwitch(FORCE_MODE_PARAM + i, 0.f, 1.f, 0.f, modes[i], {"Modulate", "Replace"});
        configSwitch(INCLINATION_MODE_PARAM, 0.f, 1.f, 0.f, "Inclination CV", {"Modulate", "Replace"});
        for (int p = 0; p < strings::kRangedCount; ++p)
            if (wire(p).atten >= 0)
                configParam(wire(p).atten, -1.f, 1.f, 1.f, std::string(strings::rangeSpec(p).name) + " CV amount", "%", 0.f, 100.f);
        configParam(RANGE_ATTEN_PARAM, -1.f, 1.f, 1.f, "Range CV amount", "%", 0.f, 100.f);
        configParam(FINGER_PARAM, 0.f, 1.f, .5f, "Finger technique", "%", 0.f, 100.f)->description = "Prominence of the finger's physical contact: landing, damping, sliding noise";
        configParam(ADAPT_PARAM, 0.f, 1.f, .35f, "Adaptation", "%", 0.f, 100.f)->description = "How strongly the musician corrects its own bow force and intonation by ear";
        configSwitch(ADAPT_INSTRUMENT_PARAM, 0.f, 1.f, 0.f, "Adapt to instrument changes", {"Execution only", "Include instrument changes"});
        configSwitch(VIB_MODE_PARAM, 0.f, 1.f, 0.f, "Vibrato mode", {"Automatic", "Continuous"});
        configParam<VibratoTimeQuantity>(VIB_DELAY_PARAM, 0.f, 1.f, .3017f, "Vibrato delay");
        configParam<VibratoTimeQuantity>(VIB_DEVELOPMENT_PARAM, 0.f, 1.f, .345f, "Vibrato development");
        configParam(VIB_VARIABILITY_PARAM, 0.f, 1.f, .3f, "Vibrato variability", "%", 0.f, 100.f);
        configSwitch(PITCH_MODE_PARAM, 0.f, 1.f, 0.f, "Pitch interpretation", {"Automatic", "Direct"});
        // R8.2
        configSwitch(RANGE_PARAM, 0.f, 2.f, 0.f, "Operating range", {"CLASS (classical)", "CONT (contemporary)", "ELEC (electroacoustic)"});
        configSwitch(STRING_PARAM, 0.f, 4.f, 0.f, "String", {"Auto", "C (sul C)", "G (sul G)", "D (sul D)", "A (sul A)"});
        configSwitch(TUNING_PARAM, 0.f, 2.f, 0.f, "Tuning", {"Standard C G D A", "Pure fifths from C", "Custom"});
        for (int s = 0; s < 4; ++s) {
            auto* q = configParam<TuneQuantity>(TUNE_PARAM + s, -1200.f, 1200.f, 0.f, std::string(strings::stringSpec(s).name) + " string");
            q->string = s;
        }
        configSwitch(PERFORMANCE_RANGE_PARAM, 0.f, 3.f, 0.f, "Performance range", {"Inherit", "CLASS", "CONT", "ELEC"});
        configSwitch(INSTRUMENT_RANGE_PARAM, 0.f, 3.f, 0.f, "Instrument range", {"Inherit", "CLASS", "CONT", "ELEC"});
        for (int i : {(int)RANGE_PARAM, (int)STRING_PARAM, (int)TUNING_PARAM, (int)PERFORMANCE_RANGE_PARAM, (int)INSTRUMENT_RANGE_PARAM})
            getParamQuantity(i)->randomizeEnabled = false;

        configInput(VOCT_INPUT, "Pitch (1 V/oct, 0 V = C4, continuous)");
        configInput(GATE_INPUT, "Gate (bow on the string while high)");
        configInput(FORCE_INPUT, "Bow force (Modulate: +-5 V = the knob's full travel; Replace: 1 V = 1 N)");
        configInput(VELOCITY_INPUT, "Bow velocity (Modulate: +-5 V = the knob's full travel; Replace: 1 V = 0.1 m/s, signed)");
        configInput(POSITION_INPUT, "Bow position (Modulate: +-5 V = the knob's full travel; Replace: 0 V mid-string, +2 V per halving of the bridge distance)");
        configInput(INCLINATION_INPUT, "Bow inclination (Modulate: +-5 V = the knob's full travel; Replace: 0 V C, 1 V G, 2 V D, 3 V A string)");
        configInput(RANGE_INPUT, "Operating range (0 V CLASS, 5 V CONT, 10 V ELEC, continuous; replaces the switch)");
        configInput(STIFFNESS_INPUT, "Stiffness (10 V = the knob's full travel)");
        configInput(DAMPING_INPUT, "Damping (10 V = the knob's full travel)");
        configInput(SIZE_INPUT, "Body size (10 V = the knob's full travel)");
        configInput(RESONANCE_INPUT, "Body resonance (10 V = the knob's full travel)");
        configInput(HUMANIZE_INPUT, "Humanization (10 V = the knob's full travel)");
        configInput(ROSIN_INPUT, "Rosin (10 V = the knob's full travel)");
        configInput(VIB_DEPTH_INPUT, "Vibrato depth (10 V = the knob's full travel)");
        configInput(VIB_RATE_INPUT, "Vibrato rate (10 V = the knob's full travel)");
        configOutput(AUDIO_OUTPUT, "Audio");
        configOutput(FORCE_OUTPUT, "Total bow force (1 V = 1 N)");
        configOutput(VELOCITY_OUTPUT, "Signed bow velocity (1 V = 0.1 m/s; + down-bow)");
        configOutput(POSITION_OUTPUT, "Resolved contact point (0 V mid-string, +2 V per halving of the bridge distance)");
        onSampleRateChange();
    }

    void onSampleRateChange() override {
        const float rate = APP && APP->engine ? APP->engine->getSampleRate() : 48000.f;
        instrument.setSampleRate(rate);
        performer.setSampleRate(rate);
        rangeCoef = 1.f - std::exp(-strings::kControlStep / (.03f * rate));
        controlCountdown = 0;
        slipMark = tickMark = 0;
    }

    void onReset(const ResetEvent& e) override {
        Module::onReset(e);
        instrument.reset();
        performer.reset();
        gateHigh = false;
        controlCountdown = 0;
        master = params[RANGE_PARAM].getValue();
    }

    int overrideOf(int param) { return (int)std::lround(params[param].getValue()) - 1; }   // -1 inherits
    float effectiveRange(int p) {
        const int group = overrideOf(p < strings::kPerformanceCount ? PERFORMANCE_RANGE_PARAM : INSTRUMENT_RANGE_PARAM);
        return (float)strings::effectiveRange(p, shownMaster.load(std::memory_order_relaxed), group, overrideOf(OVERRIDE_PARAM + p));
    }

    // Everything that moves at the speed of a hand is read every 16 samples.
    void readControls() {
        const float want = inputs[RANGE_INPUT].isConnected()
                               ? clamp(inputs[RANGE_INPUT].getVoltage() / 5.f * params[RANGE_ATTEN_PARAM].getValue(), 0.f, 2.f)
                               : params[RANGE_PARAM].getValue();
        master += rangeCoef * (want - master);
        if (std::fabs(want - master) < 1e-4f) master = want;
        shownMaster.store(master, std::memory_order_relaxed);
        double flat = 0.;
        for (int p = 0; p < strings::kRangedCount; ++p) {
            const Wire& w = wire(p);
            float knob = params[w.knob].getValue();
            if (w.input >= 0 && !(w.mode >= 0 && params[w.mode].getValue() > .5f))
                knob += inputs[w.input].getVoltage() / w.volts * params[w.atten].getValue();
            strings::applyRanged(p, strings::rangedValue(p, std::isfinite(knob) ? knob : params[w.knob].getValue(), effectiveRange(p)), in, construction, flat);
        }
        instrument.flatness = flat;
        construction.finger = params[FINGER_PARAM].getValue();
        in.finiteBow = params[BOW_MODE_PARAM].getValue() > .5f;
        in.forcedString = (int)std::lround(params[STRING_PARAM].getValue()) - 1;
        in.directPitch = params[PITCH_MODE_PARAM].getValue() > .5f;
        in.vibratoContinuous = params[VIB_MODE_PARAM].getValue() > .5f;
        in.vibratoDelay = vibratoSeconds(params[VIB_DELAY_PARAM].getValue());
        in.vibratoDevelopment = vibratoSeconds(params[VIB_DEVELOPMENT_PARAM].getValue());
        in.vibratoVariability = params[VIB_VARIABILITY_PARAM].getValue();
        in.adaptation = params[ADAPT_PARAM].getValue();
        in.adaptInstrument = params[ADAPT_INSTRUMENT_PARAM].getValue() > .5f;
        double cents[4];
        for (int s = 0; s < 4; ++s) cents[s] = params[TUNE_PARAM + s].getValue();
        strings::openStrings((int)std::lround(params[TUNING_PARAM].getValue()), cents, construction.openHz);
    }

    void replaceFrom(strings::GestureControl& g, int p) {
        const Wire& w = wire(p);
        g.replace = inputs[w.input].isConnected() && params[w.mode].getValue() > .5f;
        if (g.replace) g.replacement = inputs[w.input].getVoltage() * params[w.atten].getValue();
    }

    void processBypass(const ProcessArgs& args) override {
        if (awaitingCables > 0) --awaitingCables;
        Module::processBypass(args);
    }

    void process(const ProcessArgs& args) override {
        const float gateV = inputs[GATE_INPUT].getVoltage();
        if (gateHigh ? gateV <= .1f : gateV >= 1.f) gateHigh = !gateHigh;
        in.gate = gateHigh;
        const float voct = clamp(inputs[VOCT_INPUT].getVoltage() + params[FINE_PARAM].getValue() / 1200.f, -12.f, 12.f);
        if (voct != lastVoct) {
            lastVoct = voct;
            lastHz = strings::kReferenceHz * std::pow(2.0, (double)voct);
        }
        in.pitchHz = lastHz;
        if (awaitingCables > 0) --awaitingCables;
        if (--controlCountdown <= 0) {
            controlCountdown = strings::kControlStep;
            readControls();
        }
        replaceFrom(in.force, strings::kForce);
        replaceFrom(in.velocity, strings::kVelocity);
        replaceFrom(in.position, strings::kPosition);
        replaceFrom(in.inclination, strings::kInclination);
        in.construction = &construction;
        in.feedback = &instrument.observation();

        const strings::Gesture g = performer.process(in);
        float audio = instrument.process(performer.stops(), g, construction) * params[LEVEL_PARAM].getValue();
        // Output safety only: transparent below 8 V, smooth approach to 10 V beyond.
        if (!std::isfinite(audio)) audio = 0.f;
        const float mag = std::fabs(audio);
        if (mag > 8.f) audio = std::copysign(8.f + 2.f * std::tanh((mag - 8.f) / 2.f), audio);
        const strings::Observation& o = instrument.observation();
        const strings::StringObservation& main = o.string[performer.hand.string];
        const double length = strings::kOpenLength * construction.openHz[performer.hand.string] / std::max(1., performer.executedPitch());
        outputs[AUDIO_OUTPUT].setVoltage(audio);
        outputs[FORCE_OUTPUT].setVoltage(clamp((float)g.force, 0.f, 12.f));
        outputs[VELOCITY_OUTPUT].setVoltage(clamp((float)(10. * g.velocity), -12.f, 12.f));
        outputs[POSITION_OUTPUT].setVoltage(clamp((float)strings::betaToVolts(main.distance / length), 0.f, 12.f));

        if (--snapshotCountdown <= 0) {
            snapshotCountdown = std::max(256, (int)(args.sampleRate / 48.f));
            const strings::StringObservation& b = o.string[o.bowed];
            if (slipString == o.bowed && o.internalTicks > tickMark && b.loopSamples > 0.)   // averaged over a quarter second
                slipRate += .15f * ((float)((b.slipOnsets - slipMark) / ((o.internalTicks - tickMark) / b.loopSamples)) - slipRate);
            slipString = o.bowed;
            slipMark = b.slipOnsets;
            tickMark = o.internalTicks;
            StringsSnapshot& s = snapshots.writable();
            for (int i = 0; i < 4; ++i) {
                instrument.shape(i, s.shape[i].data(), StringsSnapshot::kPoints);
                s.force[i] = (float)o.string[i].force;
                s.hz[i] = (float)o.string[i].hz;
                s.open[i] = performer.stops()[i].open;
                s.distance[i] = (float)o.string[i].distance;
            }
            s.pitchHz = (float)performer.executedPitch();
            s.intendedHz = (float)in.pitchHz;
            s.totalForce = (float)g.force;
            s.velocity = (float)g.velocity;
            s.beta = (float)(main.distance / length);
            s.distanceLimited = main.distance > 1.1 * g.distance + .0002;
            s.inclination = (float)g.inclination;
            s.slipsPerPeriod = g.force > 0. ? slipRate : 0.f;
            s.slipsWanted = (float)performer.trace().slipsWanted;
            s.technique = in.position.replace ? 0.f : (float)in.position.intervention;
            s.travel = (float)performer.travel;
            s.bowLength = (float)performer.tuning.bowLength;
            s.range = master;
            s.string = performer.hand.string;
            s.bowed = o.bowed;
            s.finger = performer.hand.tr.finger;
            s.finiteBow = in.finiteBow;
            s.bowOnString = g.force > 1e-4;
            s.gate = gateHigh;
            s.pitchClamped = o.pitchClamped;
            s.directPitch = in.directPitch;
            s.replaced = {{in.force.replace, in.velocity.replace, in.position.replace, in.inclination.replace}};
            s.valid = true;
            snapshots.publish();
        }
    }

    json_t* dataToJson() override {
        json_t* root = json_object();
        json_object_set_new(root, "stringsVersion", json_integer(4));
        return root;
    }

    // All state lives in parameters. Patches saved by R7-R8.1.1 (versions 1-3) contain knob positions of
    // the old fixed mappings: each is moved to the position that gives the same physical value, and the
    // range switch is set to CONT, whose territory covers what those knobs reached (a few extreme values
    // need ELEC, which is then set for that parameter alone and shown on the RANGE page). Rack connects
    // the cables after loading the module, so the CV amount of an input that turns out to be in use is
    // converted when its cable arrives. A cable plugged in later finds the attenuverter as it stands.
    void fromJson(json_t* root) override {
        Module::fromJson(root);
        if (!json_object_get(root, "data")) migrate();   // saved before the module wrote a version
    }
    void dataFromJson(json_t* root) override {
        json_t* v = json_object_get(root, "stringsVersion");
        if (!v || json_integer_value(v) < 4) migrate();
    }
    void migrate() {
        // A preset may be loaded into a module in use: what the old version did not know returns to neutral.
        for (int i = RANGE_PARAM; i < PARAMS_LEN; ++i) params[i].setValue(getParamQuantity(i)->getDefaultValue());
        for (int p = 0; p < strings::kRangedCount; ++p) {
            if (p == strings::kInclination || p == strings::kSympathetic || p == strings::kBridgeCurve) continue;
            savedKnob[p] = params[wire(p).knob].getValue();
            migrateControl(p, wire(p).input >= 0 && inputs[wire(p).input].isConnected());
        }
        params[RANGE_PARAM].setValue(1.f);
        master = 1.f;
        awaitingCables = (int)APP->engine->getSampleRate();
    }
    void migrateControl(int p, bool cable) {
        const Wire& w = wire(p);
        const bool driven = cable && !(w.mode >= 0 && params[w.mode].getValue() > .5f);   // Replace is absolute: unchanged
        const strings::Migrated m = strings::migrateKnob(p, savedKnob[p], w.atten >= 0 ? params[w.atten].getValue() : 0., driven);
        params[w.knob].setValue((float)m.knob);
        params[OVERRIDE_PARAM + p].setValue(m.range == 2 ? 3.f : 0.f);
        if (driven) params[w.atten].setValue((float)m.amount);
    }
    void onPortChange(const PortChangeEvent& e) override {
        if (awaitingCables <= 0 || !e.connecting || e.type != engine::Port::INPUT) return;
        for (int p = 0; p < strings::kRangedCount; ++p)
            if (p != strings::kInclination && wire(p).input == e.portId) migrateControl(p, true);
    }
};

#include "StringsDisplay.hpp"

// The master range: one switch with three positions, each labelled where it is clicked.
struct StringsRangeSwitch : app::Switch {
    StringsRangeSwitch() { box.size = mm2px(Vec(36.f, 5.6f)); }
    void onButton(const ButtonEvent& e) override {
        if (e.button == GLFW_MOUSE_BUTTON_LEFT && e.action == GLFW_PRESS && (e.mods & RACK_MOD_MASK) == 0) {
            if (auto* q = getParamQuantity()) {
                const float before = q->getValue(), after = clamp(std::floor(3.f * e.pos.x / box.size.x), 0.f, 2.f);
                if (after != before) {
                    q->setValue(after);
                    auto* h = new history::ParamChange;
                    h->name = "change operating range";
                    h->moduleId = module->id;
                    h->paramId = paramId;
                    h->oldValue = before;
                    h->newValue = after;
                    APP->history->push(h);
                }
            }
            e.consume(this);
            return;
        }
        ParamWidget::onButton(e);
    }
    void onDragStart(const DragStartEvent&) override {}
    void draw(const DrawArgs& args) override {
        auto* m = dynamic_cast<Strings*>(module);
        const float at = m ? m->shownMaster.load(std::memory_order_relaxed) : 0.f;
        NVGcontext* vg = args.vg;
        nvgFontFaceId(vg, APP->window->uiFont->handle);
        nvgFontSize(vg, 8.6f);
        nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
        static const char* names[] = {"CLASS", "CONT", "ELEC"};
        const float w = box.size.x / 3.f, h = box.size.y;
        for (int i = 0; i < 3; ++i) {
            const float lit = clamp(1.f - std::fabs(at - i), 0.f, 1.f);
            nvgBeginPath(vg);
            nvgRect(vg, i * w + .5f, .5f, w - 1.f, h - 1.f);
            nvgFillColor(vg, nvgLerpRGBA(nvgRGB(28, 32, 34), nvgRGB(222, 222, 211), lit));
            nvgFill(vg);
            nvgStrokeColor(vg, nvgRGB(200, 204, 204));
            nvgStrokeWidth(vg, .8f);
            nvgStroke(vg);
            nvgFillColor(vg, lit > .5f ? nvgRGB(15, 20, 22) : nvgRGB(225, 229, 230));
            nvgText(vg, (i + .5f) * w, h * .53f, names[i], nullptr);
        }
    }
};

struct StringsWidget : app::ModuleWidget {
    static float column(int i) { return 5.4f + 9.4f * i; }     // seven knob columns
    static float row(int i) { return 76.f + 12.f * i; }
    static constexpr float kOutX = 73.14f, kStripY = 122.2f;

    StringsWidget(Strings* module) {
        setModule(module);
        setPanel(createPanel(asset::plugin(pluginInstance, "res/Strings.svg")));
        addChild(createWidget<ScrewSilver>(Vec(RACK_GRID_WIDTH, 0)));
        addChild(createWidget<ScrewSilver>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
        addChild(createWidget<ScrewSilver>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
        auto* logo = new widget::SvgWidget;
        logo->setSvg(window::Svg::load(asset::plugin(pluginInstance, "res/soccocore_transparent.svg")));
        auto* transform = new widget::TransformWidget;
        transform->box.pos = mm2px(Vec(kOutX - 5.5f, 119.f));
        const float scale = mm2px(11.f) / logo->box.size.x;
        transform->box.size = logo->box.size.mult(scale);
        transform->scale(Vec(scale, scale));
        transform->addChild(logo);
        addChild(transform);

        auto* frame = createWidget<app::LedDisplay>(mm2px(Vec(1.5f, 15.5f)));
        frame->box.size = mm2px(Vec(78.28f, 51.f));
        addChild(frame);
        auto* display = new StringsDisplay;
        display->box.pos = mm2px(Vec(3.f, 17.5f));
        display->box.size = mm2px(Vec(75.28f, 47.f));
        display->configure(module);
        addChild(display);
        auto* edge = createWidget<app::LedDisplaySeparator>(mm2px(Vec(3.f, 65.5f)));
        edge->box.size.x = mm2px(75.28f);
        addChild(edge);

        // Top row: the bow (force, velocity, position, inclination) and the player. Bottom row: the
        // instrument, then pitch (FINE over V/OCT) and LEVEL over GATE. Every knob sits above its input.
        const int top[7][2] = {{Strings::FORCE_PARAM, Strings::FORCE_INPUT}, {Strings::VELOCITY_PARAM, Strings::VELOCITY_INPUT},
                               {Strings::POSITION_PARAM, Strings::POSITION_INPUT}, {Strings::INCLINATION_PARAM, Strings::INCLINATION_INPUT},
                               {Strings::HUMANIZE_PARAM, Strings::HUMANIZE_INPUT}, {Strings::VIB_DEPTH_PARAM, Strings::VIB_DEPTH_INPUT},
                               {Strings::VIB_RATE_PARAM, Strings::VIB_RATE_INPUT}};
        const int build[7][2] = {{Strings::STIFFNESS_PARAM, Strings::STIFFNESS_INPUT}, {Strings::DAMPING_PARAM, Strings::DAMPING_INPUT},
                                 {Strings::SIZE_PARAM, Strings::SIZE_INPUT}, {Strings::RESONANCE_PARAM, Strings::RESONANCE_INPUT},
                                 {Strings::ROSIN_PARAM, Strings::ROSIN_INPUT}, {Strings::FINE_PARAM, Strings::VOCT_INPUT},
                                 {Strings::LEVEL_PARAM, Strings::GATE_INPUT}};
        for (int i = 0; i < 7; ++i) {
            addParam(createParamCentered<RoundSmallBlackKnob>(mm2px(Vec(column(i), row(0))), module, top[i][0]));
            addInput(createInputCentered<PJ301MPort>(mm2px(Vec(column(i), row(1))), module, top[i][1]));
            addParam(createParamCentered<RoundSmallBlackKnob>(mm2px(Vec(column(i), row(2))), module, build[i][0]));
            addInput(createInputCentered<PJ301MPort>(mm2px(Vec(column(i), row(3))), module, build[i][1]));
        }
        auto* range = createParamCentered<StringsRangeSwitch>(mm2px(Vec(32.4f, kStripY)), module, Strings::RANGE_PARAM);
        addParam(range);
        addInput(createInputCentered<PJ301MPort>(mm2px(Vec(column(6), kStripY)), module, Strings::RANGE_INPUT));
        const int outs[] = {Strings::FORCE_OUTPUT, Strings::VELOCITY_OUTPUT, Strings::POSITION_OUTPUT, Strings::AUDIO_OUTPUT};
        for (int i = 0; i < 4; ++i) addOutput(createOutputCentered<PJ301MPort>(mm2px(Vec(kOutX, row(i))), module, outs[i]));
    }

    void draw(const DrawArgs& args) override {
        ModuleWidget::draw(args);
        nvgFontFaceId(args.vg, APP->window->uiFont->handle);
        nvgTextAlign(args.vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
        nvgFillColor(args.vg, nvgRGB(235, 239, 240));
        auto label = [&](float x, float y, float size, const char* text) {
            nvgFontSize(args.vg, size);
            Vec p = mm2px(Vec(x, y));
            nvgText(args.vg, p.x, p.y, text, nullptr);
        };
        nvgFontSize(args.vg, 10.f);
        const float titleWidth = std::max(nvgTextBounds(args.vg, 0, 0, "otonal", nullptr, nullptr),
                                          nvgTextBounds(args.vg, 0, 0, "cantus", nullptr, nullptr));
        const float titleSize = 10.f * mm2px(Vec(12.f, 0.f)).x / titleWidth;
        label(40.64f, 7.5f, titleSize, "bowed");
        label(40.64f, 12.f, titleSize, "strings");
        const char* top[] = {"FORCE", "VEL", "POS", "INCL", "HUMAN", "VIB", "V.RATE"};
        const char* build[] = {"STIFF", "DAMP", "SIZE", "RESON", "ROSIN", "FINE", "LEVEL"};
        for (int i = 0; i < 7; ++i) {
            label(column(i), row(0) - 6.9f, 6.8f, top[i]);
            label(column(i), row(2) - 6.9f, 6.8f, build[i]);
        }
        label(column(5), row(3) - 5.5f, 6.8f, "V/OCT");
        label(column(6), row(3) - 5.5f, 6.8f, "GATE");
        label(8.2f, kStripY, 7.6f, "RANGE");
        nvgFillColor(args.vg, nvgRGB(0, 0, 0));
        const char* outs[] = {"FORCE", "VEL", "POS", "AUDIO"};
        for (int i = 0; i < 4; ++i) label(kOutX, row(i) - 5.5f, 8.f, outs[i]);
    }
};

Model* modelStrings = createModel<Strings, StringsWidget>("Strings");
