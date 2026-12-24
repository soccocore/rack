#include "plugin.hpp"
#include "motive.hpp"
#include "MotivePlanJson.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <mutex>
#include <stdexcept>

using namespace rack;

enum class MotiveScreen { Compose, Play, Base, Advanced };

struct MotiveSnapshot {
    std::array<bool, 7> overridden{};
    motive::Score base;
    motive::Score performance;
    motive::Score preview;
    std::uint32_t rngState = 0;
    bool initialized = false;
    bool playing = false;
    double position = 0.;
    double scorePosition = 0.;
    int activeEvent = -1;
    bool gate = false;
    MotiveScreen suggestedScreen = MotiveScreen::Compose;
    std::uint64_t screenRevision = 0;
};

class MotiveSnapshots {
    static constexpr unsigned kNew = 4;
    std::array<MotiveSnapshot, 3> slots{};
    unsigned writeSlot = 0;
    std::atomic<unsigned> exchangeSlot{1};
    unsigned readSlot = 2;
    std::mutex readers;

public:
    MotiveSnapshot& writable() { return slots[writeSlot]; }

    void publish() {
        writeSlot = exchangeSlot.exchange(writeSlot | kNew, std::memory_order_acq_rel) & ~kNew;
    }

    MotiveSnapshot read() {
        std::lock_guard<std::mutex> lock(readers);
        if (exchangeSlot.load(std::memory_order_acquire) & kNew)
            readSlot = exchangeSlot.exchange(readSlot, std::memory_order_acq_rel) & ~kNew;
        return slots[readSlot];
    }
};

struct Motive : engine::Module {
    enum ParamId {
        MODE_PARAM, VARIATION_PARAM, RESET_PARAM, BPM_PARAM, LENGTH_PARAM,
        DENSITY_PARAM, COMPLEXITY_PARAM, RANGE_PARAM, UNUSED_BPM_INTEGER_PARAM, PLAY_PARAM,
        GATE_SEPARATION_PARAM, MINIMUM_GAP_PARAM, FORCE_RETRIGGER_PARAM, VELOCITY_CENTER_PARAM,
        VELOCITY_DEPTH_PARAM, DYNAMICS_DEPTH_PARAM, ACCENT_STRENGTH_PARAM, ACCENT_WIDTH_PARAM,
        MARCATO_STRENGTH_PARAM, MOTIVE_DEPTH_PARAM, GESTURE_DEPTH_PARAM, RUBATO_PARAM,
        CONNECTEDNESS_PARAM, ACCENT_FREQUENCY_PARAM, PUNCTUATION_PARAM, ARTICULATION_CONTRAST_PARAM,
        CONSISTENCY_PARAM, HARMONIC_SENSITIVITY_PARAM,
        METRIC_ATTACHMENT_PARAM, SPACE_PARAM,
        PARAMS_LEN
    };
    enum InputId {
        MODE_CV_INPUT, VARIATION_CV_INPUT, RESET_INPUT, UNUSED_CLOCK_INPUT,
        START_INPUT, BPM_CV_INPUT, LENGTH_CV_INPUT, DENSITY_CV_INPUT,
        COMPLEXITY_CV_INPUT, RANGE_CV_INPUT, INPUTS_LEN
    };
    enum OutputId { PITCH_OUTPUT, TRIG_OUTPUT, UNUSED_EOC_OUTPUT, GATE_OUTPUT, ACCENT_OUTPUT,
                    VELOCITY_OUTPUT, OUTPUTS_LEN };
    enum LightId { LIGHTS_LEN };

    static InputId knobInput(unsigned index) {
        static const InputId ids[] = {BPM_CV_INPUT, LENGTH_CV_INPUT, DENSITY_CV_INPUT,
                                      COMPLEXITY_CV_INPUT, RANGE_CV_INPUT, MODE_CV_INPUT,
                                      VARIATION_CV_INPUT};
        return ids[index];
    }

    struct BpmQuantity : engine::ParamQuantity {
        float getDisplayValue() override {
            return std::round(ParamQuantity::getDisplayValue());
        }

        std::string getDisplayValueString() override {
            return string::f("%.0f", getDisplayValue());
        }

    };

    static constexpr float kMinimumBpm = 1.f;
    static constexpr float kMaximumBpm = 480.f;

    motive::Engine engine{random::u32()};
    motive::Engine previewEngine{random::u32()};
    motive::Settings previewControls;
    bool previewReady = false;
    bool nextPending = false;
    int displayCountdown = 0;
    MotiveSnapshots snapshots;
    dsp::SchmittTrigger resetTrigger;
    dsp::SchmittTrigger startTrigger;
    dsp::SchmittTrigger buttonTrigger;
    dsp::SchmittTrigger playButtonTrigger;
    dsp::PulseGenerator trigPulse;
    bool initialized = false;
    std::array<float, 7> lastKnobs{};
    bool knobsReady = false;
    MotiveScreen suggestedScreen = MotiveScreen::Compose;
    std::uint64_t screenRevision = 0;

    Motive() {
        config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
        configSwitch(MODE_PARAM, 0.f, 8.f, 0.f, "Mode", {"8", "9", "10", "11", "12", "13", "14", "15", "Random"});
        configParam(VARIATION_PARAM, -10.f, 10.f, -10.f, "Variation", " V");
        configButton(RESET_PARAM, "Commit NEXT as CURRENT and compose a new NEXT (stops playback)");
        configButton(PLAY_PARAM, "Play one performance");
        configParam<BpmQuantity>(BPM_PARAM, kMinimumBpm, kMaximumBpm, 120.f, "Tempo", " BPM")->snapEnabled = true;
        configParam(LENGTH_PARAM, 2.f, 32.f, 8.f, "Length", " beats", 0.f, .5f);
        getParamQuantity(LENGTH_PARAM)->snapEnabled = true;
        configParam(DENSITY_PARAM, -10.f, 10.f, 0.f, "Density", " V");
        configParam(COMPLEXITY_PARAM, -10.f, 10.f, 0.f, "Complexity", " V");
        configParam(RANGE_PARAM, 1.f, 32.f, 8.f, "Pitch range", " scale degrees");
        getParamQuantity(RANGE_PARAM)->snapEnabled = true;
        configParam(GATE_SEPARATION_PARAM, 0.f, 2.f, 1.f, "Gate separation", "%", 0.f, 100.f);
        configParam(MINIMUM_GAP_PARAM, 1.f, 100.f, 10.f, "Minimum gap", " ms");
        configSwitch(FORCE_RETRIGGER_PARAM, 0.f, 1.f, 0.f, "Force retrigger", {"Off", "On"});
        configParam(VELOCITY_CENTER_PARAM, 1.f, 127.f, 70.f, "Velocity center")->snapEnabled = true;
        configParam(VELOCITY_DEPTH_PARAM, 0.f, 2.f, 1.f, "Velocity depth", "%", 0.f, 100.f);
        configParam(DYNAMICS_DEPTH_PARAM, 0.f, 2.f, 1.f, "Dynamics depth", "%", 0.f, 100.f);
        configParam(ACCENT_STRENGTH_PARAM, 0.f, 2.f, 1.f, "Accent strength", "%", 0.f, 100.f);
        configParam(ACCENT_WIDTH_PARAM, .25f, 2.5f, 1.f, "Accent width", "%", 0.f, 100.f);
        configParam(MARCATO_STRENGTH_PARAM, 0.f, 2.f, 1.f, "Marcato strength", "%", 0.f, 100.f);
        configParam(MOTIVE_DEPTH_PARAM, 0.f, 2.f, 1.f, "Motive depth", "%", 0.f, 100.f);
        configParam(GESTURE_DEPTH_PARAM, 0.f, 2.f, 1.f, "Gesture depth", "%", 0.f, 100.f);
        configParam(RUBATO_PARAM, 0.f, 2.f, 1.f, "Rubato", "%", 0.f, 100.f);
        configParam(CONNECTEDNESS_PARAM, 0.f, 1.f, .6f, "Connectedness", "%", 0.f, 100.f);
        configParam(ACCENT_FREQUENCY_PARAM, 0.f, 2.f, 1.f, "Accent frequency", "%", 0.f, 100.f);
        configParam(PUNCTUATION_PARAM, 0.f, 2.f, 1.f, "Punctuation", "%", 0.f, 100.f);
        configParam(ARTICULATION_CONTRAST_PARAM, 0.f, 2.f, 1.f, "Articulation contrast", "%", 0.f, 100.f);
        configParam(CONSISTENCY_PARAM, 0.f, 1.f, .75f, "Interpretive consistency", "%", 0.f, 100.f);
        configParam(HARMONIC_SENSITIVITY_PARAM, 0.f, 2.f, 1.f, "Harmonic sensitivity", "%", 0.f, 100.f);
        configParam(METRIC_ATTACHMENT_PARAM, 0.f, 1.f, .6f, "Metric Attachment", "%", 0.f, 100.f);
        configParam(SPACE_PARAM, 0.f, 1.f, .3f, "Space", "%", 0.f, 100.f);
        for (int id = GATE_SEPARATION_PARAM; id < PARAMS_LEN; ++id)
            getParamQuantity(id)->randomizeEnabled = false;
        configInput(MODE_CV_INPUT, "NEXT mode (0-10 V overrides knob)");
        configInput(VARIATION_CV_INPUT, "Variation (-10 to +10 V; sampled on start)");
        configInput(RESET_INPUT, "Commit NEXT as CURRENT and compose a new NEXT (stops playback)");
        configInput(START_INPUT, "Play one performance");
        configInput(BPM_CV_INPUT, "Tempo (-0.3 to 10 V overrides knob; 0 V = 15 BPM, 46.5 BPM/V)");
        configInput(LENGTH_CV_INPUT, "NEXT length (0-10 V overrides knob)");
        configInput(DENSITY_CV_INPUT, "NEXT density (-10 to +10 V)");
        configInput(COMPLEXITY_CV_INPUT, "NEXT complexity (-10 to +10 V)");
        configInput(RANGE_CV_INPUT, "NEXT range (0-10 V)");
        configOutput(PITCH_OUTPUT, "Pitch (1 V/oct)");
        configOutput(TRIG_OUTPUT, "Note trigger");
        configOutput(UNUSED_EOC_OUTPUT, "Unused (formerly end of cycle)");
        configOutput(GATE_OUTPUT, "Note gate");
        configOutput(ACCENT_OUTPUT, "Dynamics");
        configOutput(VELOCITY_OUTPUT, "Attack velocity (0-10 V)");
    }

    static float bounded(float value, float low, float high, float fallback) {
        return std::isfinite(value) ? std::max(low, std::min(high, value)) : fallback;
    }

    float cvOrKnob(int input, int param, float low, float high) {
        return bounded(inputs[input].isConnected() ? inputs[input].getVoltage() : params[param].getValue(),
                       low, high, low);
    }

    motive::Settings sampledSettings() {
        motive::Settings s;
        float mode = inputs[MODE_CV_INPUT].isConnected()
            ? std::floor(bounded(inputs[MODE_CV_INPUT].getVoltage(), 0.f, 10.f, 0.f) * .9f)
            : std::round(params[MODE_PARAM].getValue());
        int selection = std::max(0, std::min(8, int(mode)));
        s.mode = selection;
        float length = inputs[LENGTH_CV_INPUT].isConnected()
            ? 2.f + bounded(inputs[LENGTH_CV_INPUT].getVoltage(), 0.f, 10.f, 0.f) * 3.f
            : params[LENGTH_PARAM].getValue();
        s.length = std::round(bounded(length, 2.f, 32.f, 8.f)) * .5;
        s.density = cvOrKnob(DENSITY_CV_INPUT, DENSITY_PARAM, -10.f, 10.f);
        s.complexity = cvOrKnob(COMPLEXITY_CV_INPUT, COMPLEXITY_PARAM, -10.f, 10.f);
        float range = inputs[RANGE_CV_INPUT].isConnected()
            ? 1.f + bounded(inputs[RANGE_CV_INPUT].getVoltage(), 0.f, 10.f, 0.f) * 3.1f
            : params[RANGE_PARAM].getValue();
        s.range = int(std::round(bounded(range, 1.f, 32.f, 8.f)));
        s.character.connectedness = bounded(params[CONNECTEDNESS_PARAM].getValue(), 0.f, 1.f, .6f);
        s.character.accentFrequency = bounded(params[ACCENT_FREQUENCY_PARAM].getValue(), 0.f, 2.f, 1.f);
        s.character.punctuation = bounded(params[PUNCTUATION_PARAM].getValue(), 0.f, 2.f, 1.f);
        s.character.articulationContrast = bounded(params[ARTICULATION_CONTRAST_PARAM].getValue(), 0.f, 2.f, 1.f);
        s.character.consistency = bounded(params[CONSISTENCY_PARAM].getValue(), 0.f, 1.f, .75f);
        s.character.harmonicSensitivity = bounded(params[HARMONIC_SENSITIVITY_PARAM].getValue(), 0.f, 2.f, 1.f);
        s.character.metricAttachment = bounded(params[METRIC_ATTACHMENT_PARAM].getValue(), 0.f, 1.f, .6f);
        s.character.space = bounded(params[SPACE_PARAM].getValue(), 0.f, 1.f, .3f);
        return s;
    }

    void composeNext() {
        previewReady = false;
        nextPending = false;
        updatePreview();
    }

    bool updatePreview() {
        motive::Settings controls = sampledSettings();
        if (previewReady && controls == previewControls)
            return false;
        previewControls = controls;
        if (controls.mode == 8)
            controls.mode = int(previewEngine.rng.bounded(8));
        previewEngine.reset(controls);
        previewReady = true;
        return true;
    }

    float sampledVariation() {
        return (cvOrKnob(VARIATION_CV_INPUT, VARIATION_PARAM, -10.f, 10.f) + 10.f) / 20.f;
    }

    // R6.1 keeps the R6 CV mapping (0 V = 15 BPM, 46.5 BPM/V) so existing patches play at the same
    // tempo, and extends it below 0 V to reach 1 BPM.
    static float tempoFromVoltage(float voltage) {
        return std::round(bounded(15.f + bounded(voltage, -1.f, 10.f, 0.f) * 46.5f,
                                  kMinimumBpm, kMaximumBpm, 120.f));
    }

    float tempo() {
        return inputs[BPM_CV_INPUT].isConnected()
            ? tempoFromVoltage(inputs[BPM_CV_INPUT].getVoltage())
            : std::round(bounded(params[BPM_PARAM].getValue(), kMinimumBpm, kMaximumBpm, 120.f));
    }

    void suggestScreen(MotiveScreen screen) {
        suggestedScreen = screen;
        ++screenRevision;
    }

    void trackKnobs() {
        const int knobIds[] = {BPM_PARAM, LENGTH_PARAM, DENSITY_PARAM, COMPLEXITY_PARAM,
                               RANGE_PARAM, MODE_PARAM, VARIATION_PARAM};
        bool changed = false;
        for (unsigned i = 0; i < lastKnobs.size(); ++i) {
            float value = params[knobIds[i]].getValue();
            changed |= knobsReady && value != lastKnobs[i];
            lastKnobs[i] = value;
        }
        knobsReady = true;
        if (changed)
            suggestScreen(MotiveScreen::Compose);
    }

    void publishSnapshot() {
        auto& snapshot = snapshots.writable();
        for (unsigned i = 0; i < snapshot.overridden.size(); ++i)
            snapshot.overridden[i] = inputs[knobInput(i)].isConnected();
        snapshot.initialized = initialized;
        snapshot.suggestedScreen = suggestedScreen;
        snapshot.screenRevision = screenRevision;
        if (initialized) {
            snapshot.base = engine.base;
            snapshot.performance = engine.performance;
            snapshot.preview = previewEngine.base;
            snapshot.rngState = engine.rng.state;
            snapshot.playing = engine.playing;
            snapshot.position = engine.position;
            snapshot.scorePosition = engine.scorePosition();
            snapshot.activeEvent = engine.currentEvent();
            snapshot.gate = engine.gate;
        }
        snapshots.publish();
    }

    void process(const ProcessArgs& args) override {
        auto& rendering = engine.rendering;
        rendering.gateSeparation = bounded(params[GATE_SEPARATION_PARAM].getValue(), 0.f, 2.f, 1.f);
        rendering.minimumGapSeconds = .001 * bounded(params[MINIMUM_GAP_PARAM].getValue(), 1.f, 100.f, 10.f);
        rendering.forceRetrigger = params[FORCE_RETRIGGER_PARAM].getValue() >= .5f;
        rendering.velocityCenter = bounded(params[VELOCITY_CENTER_PARAM].getValue(), 1.f, 127.f, 70.f);
        rendering.velocityDepth = bounded(params[VELOCITY_DEPTH_PARAM].getValue(), 0.f, 2.f, 1.f);
        rendering.dynamicsDepth = bounded(params[DYNAMICS_DEPTH_PARAM].getValue(), 0.f, 2.f, 1.f);
        rendering.accentStrength = bounded(params[ACCENT_STRENGTH_PARAM].getValue(), 0.f, 2.f, 1.f);
        rendering.accentWidth = bounded(params[ACCENT_WIDTH_PARAM].getValue(), .25f, 2.5f, 1.f);
        rendering.marcatoStrength = bounded(params[MARCATO_STRENGTH_PARAM].getValue(), 0.f, 2.f, 1.f);
        rendering.motiveDepth = bounded(params[MOTIVE_DEPTH_PARAM].getValue(), 0.f, 2.f, 1.f);
        rendering.gestureDepth = bounded(params[GESTURE_DEPTH_PARAM].getValue(), 0.f, 2.f, 1.f);
        rendering.rubato = bounded(params[RUBATO_PARAM].getValue(), 0.f, 2.f, 1.f);
        bool reset = resetTrigger.process(inputs[RESET_INPUT].getVoltage(), .1f, 1.f);
        bool button = buttonTrigger.process(params[RESET_PARAM].getValue(), .1f, 1.f);
        bool start = startTrigger.process(inputs[START_INPUT].getVoltage(), .1f, 1.f);
        bool playButton = playButtonTrigger.process(params[PLAY_PARAM].getValue(), .1f, 1.f);
        trackKnobs();
        bool changed = false;
        const bool commit = !initialized || reset || button;
        bool displayTick = --displayCountdown <= 0;
        if (displayTick)
            displayCountdown = std::max(1, int(args.sampleRate / 60.f));
        if (commit) {
            // CURRENT becomes the displayed NEXT. Controls changed since the last display refresh
            // recompose it first (sample-and-hold). The following NEXT is composed on the next
            // sample, so a simultaneous PLAY does not also wait for a second composition.
            if (!previewReady || nextPending)
                composeNext();
            else
                updatePreview();
            engine.commit(previewEngine.base);
            initialized = true;
            nextPending = true;
            trigPulse.reset();
            changed = true;
        }
        else if (nextPending) {
            composeNext();
            changed = true;
        }
        else if (displayTick)
            changed = updatePreview();
        if (reset || button)
            suggestScreen(MotiveScreen::Play);
        if (start || playButton) {
            engine.start(sampledVariation(), tempo());
            trigPulse.reset();
            changed = true;
        }
        else if (!reset && !button) {
            engine.advance(tempo(), args.sampleRate);
        }
        if (engine.noteOn)
            trigPulse.trigger(.001f);
        if (engine.resting)
            trigPulse.reset();
        if (changed || displayTick || engine.end)
            publishSnapshot();

        outputs[PITCH_OUTPUT].setVoltage(float(engine.pitch));
        outputs[GATE_OUTPUT].setVoltage(engine.gate ? 10.f : 0.f);
        outputs[ACCENT_OUTPUT].setVoltage(float(engine.dynamics));
        outputs[VELOCITY_OUTPUT].setVoltage(float(engine.velocity));
        outputs[TRIG_OUTPUT].setVoltage(trigPulse.process(args.sampleTime) ? 10.f : 0.f);
        outputs[UNUSED_EOC_OUTPUT].setVoltage(0.f);
    }

    json_t* dataToJson() override {
        MotiveSnapshot snapshot = snapshots.read();
        json_t* root = json_object();
        if (!snapshot.initialized)
            return root;
        const auto& base = snapshot.base;
        json_object_set_new(root, "version", json_integer(7));
        json_object_set_new(root, "plan", motive::planJson::write(base.plan));
        json_object_set_new(root, "written", motive::planJson::writeWritten(base.written));
        json_object_set_new(root, "metricHierarchy", motive::planJson::writeMetric(base.metric));
        json_object_set_new(root, "gesturalHierarchy", motive::planJson::writeGestural(base.gestural));
        json_object_set_new(root, "expression", motive::planJson::writeExpression(base.expression));
        json_object_set_new(root, "performance", motive::planJson::writePerformance(base.interpretation));
        json_t* budget = json_array();
        for (int value : {base.budget.minimum, base.budget.target, base.budget.maximum, base.budget.realized})
            json_array_append_new(budget, json_integer(value));
        json_object_set_new(root, "attackBudget", budget);
        json_object_set_new(root, "rngState", json_integer(snapshot.rngState));
        json_object_set_new(root, "length", json_real(base.length));
        json_object_set_new(root, "mode", json_integer(base.mode));
        json_object_set_new(root, "density", json_real(base.settings.density));
        json_object_set_new(root, "complexity", json_real(base.settings.complexity));
        json_object_set_new(root, "range", json_integer(base.settings.range));
        const auto& character = base.settings.character;
        json_t* characterJson = json_object();
        const char* characterNames[] = {"connectedness", "accentFrequency", "punctuation",
            "articulationContrast", "consistency", "harmonicSensitivity", "metricAttachment", "space"};
        const double characterValues[] = {character.connectedness, character.accentFrequency, character.punctuation,
            character.articulationContrast, character.consistency, character.harmonicSensitivity,
            character.metricAttachment, character.space};
        for (int i = 0; i < 8; ++i)
            json_object_set_new(characterJson, characterNames[i], json_real(characterValues[i]));
        json_object_set_new(root, "character", characterJson);
        json_t* events = json_array();
        for (int i = 0; i < base.count; ++i) {
            const auto& e = base.events[i];
            json_t* event = json_object();
            json_object_set_new(event, "onset", json_real(e.onset));
            json_object_set_new(event, "span", json_real(e.span));
            json_object_set_new(event, "available", json_real(e.available));
            json_object_set_new(event, "duration", json_real(e.duration));
            json_object_set_new(event, "degree", json_integer(e.degree));
            json_object_set_new(event, "accent", json_real(e.accent));
            json_object_set_new(event, "group", json_integer(e.group));
            json_array_append_new(events, event);
        }
        json_object_set_new(root, "events", events);
        return root;
    }

    static bool integerInRange(json_t* value, json_int_t low, json_int_t high) {
        return json_is_integer(value) && json_integer_value(value) >= low &&
               json_integer_value(value) <= high;
    }

    static bool number(json_t* value) {
        return json_is_number(value) && std::isfinite(json_number_value(value));
    }

    void rejectSavedState() {
        initialized = false;
        WARN("Otonal Motive: incompatible or invalid saved state; generating a new motive");
    }

    void dataFromJson(json_t* root) override {
        if (json_is_object(root) && json_object_size(root) == 0) {
            initialized = false;
            return;
        }
        json_t* version = json_object_get(root, "version");
        json_t* rng = json_object_get(root, "rngState");
        json_t* length = json_object_get(root, "length");
        json_t* mode = json_object_get(root, "mode");
        json_t* density = json_object_get(root, "density");
        json_t* complexity = json_object_get(root, "complexity");
        json_t* range = json_object_get(root, "range");
        json_t* events = json_object_get(root, "events");
        if (!json_is_object(root) || !integerInRange(version, 2, 7) ||
            !integerInRange(rng, 1, UINT32_MAX) || !number(length) ||
            !integerInRange(mode, 0, 7) || !number(density) || !number(complexity) ||
            !integerInRange(range, 1, 32) || !json_is_array(events) ||
            json_array_size(events) < 1 || json_array_size(events) > motive::kMaxEvents) {
            rejectSavedState();
            return;
        }
        motive::Score saved;
        saved.length = json_number_value(length);
        saved.mode = int(json_integer_value(mode));
        saved.settings.length = saved.length;
        saved.settings.mode = saved.mode;
        saved.settings.density = json_number_value(density);
        saved.settings.complexity = json_number_value(complexity);
        saved.settings.range = int(json_integer_value(range));
        json_t* character = json_object_get(root, "character");
        if (character) {
            if ((!json_is_array(character) || json_array_size(character) != 6) && !json_is_object(character)) {
                rejectSavedState();
                return;
            }
            double* values[] = {&saved.settings.character.connectedness,
                &saved.settings.character.accentFrequency, &saved.settings.character.punctuation,
                &saved.settings.character.articulationContrast, &saved.settings.character.consistency,
                &saved.settings.character.harmonicSensitivity, &saved.settings.character.metricAttachment,
                &saved.settings.character.space};
            const char* names[] = {"connectedness", "accentFrequency", "punctuation",
                "articulationContrast", "consistency", "harmonicSensitivity", "metricAttachment", "space"};
            const int count = json_is_array(character) ? 6 : 8;
            for (int i = 0; i < count; ++i) {
                json_t* value = json_is_array(character) ? json_array_get(character, i) :
                                json_object_get(character, names[i]);
                if (!number(value)) {
                    rejectSavedState();
                    return;
                }
                *values[i] = json_number_value(value);
            }
        }
        saved.count = int(json_array_size(events));
        if (json_integer_value(version) >= 6) {
            json_t* budget = json_object_get(root, "attackBudget");
            if (!json_is_array(budget) || json_array_size(budget) != 4) {
                rejectSavedState();
                return;
            }
            int* values[] = {&saved.budget.minimum, &saved.budget.target,
                             &saved.budget.maximum, &saved.budget.realized};
            for (int i = 0; i < 4; ++i) {
                json_t* value = json_array_get(budget, i);
                if (!integerInRange(value, 1, motive::kMaxEvents)) {
                    rejectSavedState();
                    return;
                }
                *values[i] = int(json_integer_value(value));
            }
        }
        for (int i = 0; i < saved.count; ++i) {
            json_t* event = json_array_get(events, i);
            json_t* onset = json_object_get(event, "onset");
            json_t* span = json_object_get(event, "span");
            json_t* available = json_object_get(event, "available");
            json_t* duration = json_object_get(event, "duration");
            json_t* degree = json_object_get(event, "degree");
            json_t* accent = json_object_get(event, "accent");
            json_t* group = json_object_get(event, "group");
            if (!json_is_object(event) || !number(onset) || !number(span) || !number(available) || !number(duration) ||
                !integerInRange(degree, -32, 32) || !number(accent) ||
                !integerInRange(group, 0, motive::kMaxEvents - 1)) {
                rejectSavedState();
                return;
            }
            auto& e = saved.events[i];
            e.onset = json_number_value(onset);
            e.span = json_number_value(span);
            e.available = json_number_value(available);
            e.duration = json_number_value(duration);
            e.degree = int(json_integer_value(degree));
            e.accent = json_number_value(accent);
            e.group = int(json_integer_value(group));
        }
        if (!motive::validScore(saved)) {
            rejectSavedState();
            return;
        }
        if (json_integer_value(version) <= 5)
            motive::quantizeRhythm(saved);
        // The event list remains authoritative even if planning metadata is unusable.
        bool planRestored = json_integer_value(version) != 2 &&
                            motive::planJson::read(json_object_get(root, "plan"), saved);
        if (!planRestored) {
            if (json_integer_value(version) >= 6) {
                rejectSavedState();
                return;
            }
            saved.plan = motive::MotivePlan{};
            motive::inferPlan(saved);
        }
        if (json_integer_value(version) >= 6) {
            if (!motive::planJson::readWritten(json_object_get(root, "written"), saved) ||
                !motive::validScore(saved) || !motive::validPlan(saved) ||
                saved.budget.target != motive::densityBudget(saved.settings.density, saved.length).target) {
                rejectSavedState();
                return;
            }
            json_t* metric = json_object_get(root, "metricHierarchy");
            json_t* gestural = json_object_get(root, "gesturalHierarchy");
            if (!metric && !gestural) {
                for (int i = 0; i < saved.written.count; ++i)
                    if (saved.written.events[i].hierarchy != -1) {
                        rejectSavedState();
                        return;
                    }
                if (!motive::buildMetricStructure(saved, true) ||
                    !motive::buildGesturalStructure(saved, true)) {
                    rejectSavedState();
                    return;
                }
            }
            else if (!motive::planJson::readMetric(metric, saved) ||
                     !motive::planJson::readGestural(gestural, saved)) {
                rejectSavedState();
                return;
            }
        }
        if (json_integer_value(version) >= 4 && planRestored &&
            !motive::planJson::readExpression(json_object_get(root, "expression"), saved))
            WARN("Otonal Motive: invalid expression metadata; reconstructing expression");
        if (json_integer_value(version) >= 5 && planRestored &&
            !motive::planJson::readPerformance(json_object_get(root, "performance"), saved))
            WARN("Otonal Motive: invalid performance metadata; reconstructing interpretation");
        try {
            engine.commit(saved);
        }
        catch (const std::invalid_argument& error) {
            WARN("Otonal Motive: cannot commit saved score: %s", error.what());
            rejectSavedState();
            return;
        }
        engine.rng.state = std::uint32_t(json_integer_value(rng));
        initialized = true;
        publishSnapshot();
    }

    void onReset(const ResetEvent& event) override {
        Module::onReset(event);
        engine.stop();
        initialized = false;
        previewReady = false;
        nextPending = false;
        knobsReady = false;
        suggestScreen(MotiveScreen::Compose);
        displayCountdown = 0;
        trigPulse.reset();
        resetTrigger.reset();
        startTrigger.reset();
        buttonTrigger.reset();
        playButtonTrigger.reset();
    }
};

#include "MotiveDisplay.hpp"

struct MotiveWidget : app::ModuleWidget {
    Motive* motiveModule = nullptr;
    MotiveSnapshot displayState;
    std::array<RoundSmallBlackKnob*, 7> knobs{};

    static float column(int i) { return 8.14f + 13.f * i; }
    static float row(int i) { return 76.f + 12.f * i; }

    static Vec knobPosition(unsigned i, int rowOffset = 0) {
        if (i == 6) return Vec(column(3), row(rowOffset));
        return Vec(column(i % 3), row((i < 3 ? 0 : 2) + rowOffset));
    }

    MotiveWidget(Motive* module) {
        motiveModule = module;
        setModule(module);
        setPanel(createPanel(asset::plugin(pluginInstance, "res/Motive.svg")));
        addChild(createWidget<ScrewSilver>(Vec(RACK_GRID_WIDTH, 0)));
        addChild(createWidget<ScrewSilver>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
        addChild(createWidget<ScrewSilver>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
        addChild(createWidget<ScrewSilver>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
        auto* logo = new widget::SvgWidget;
        logo->setSvg(window::Svg::load(asset::plugin(pluginInstance, "res/soccocore_transparent.svg")));
        auto* transform = new widget::TransformWidget;
        transform->box.pos = Vec((box.size.x - mm2px(11.f)) / 2.f, mm2px(119.5f));
        float scale = mm2px(11.f) / logo->box.size.x;
        transform->box.size = logo->box.size.mult(scale);
        transform->scale(Vec(scale, scale));
        transform->addChild(logo);
        addChild(transform);
        auto* displayFrame = createWidget<app::LedDisplay>(mm2px(Vec(1.5f, 15.5f)));
        displayFrame->box.size = mm2px(Vec(78.28f, 51.f));
        addChild(displayFrame);
        auto* display = new MotiveDisplay;
        display->snapshot = &displayState;
        display->box.pos = mm2px(Vec(3.f, 17.5f));
        display->box.size = mm2px(Vec(75.28f, 47.f));
        display->configureAdvanced(module);
        addChild(display);
        auto* edge = createWidget<app::LedDisplaySeparator>(mm2px(Vec(3.f, 65.5f)));
        edge->box.size.x = mm2px(75.28f);
        addChild(edge);
        const int params[] = {Motive::BPM_PARAM, Motive::LENGTH_PARAM, Motive::DENSITY_PARAM,
                              Motive::COMPLEXITY_PARAM, Motive::RANGE_PARAM, Motive::MODE_PARAM,
                              Motive::VARIATION_PARAM};
        for (unsigned i = 0; i < knobs.size(); ++i) {
            Vec pos = knobPosition(i);
            knobs[i] = createParamCentered<RoundSmallBlackKnob>(mm2px(pos), module, params[i]);
            addParam(knobs[i]);
            addInput(createInputCentered<PJ301MPort>(mm2px(knobPosition(i, 1)), module, Motive::knobInput(i)));
        }
        addParam(createParamCentered<CKD6>(mm2px(Vec(column(4), row(0))), module, Motive::RESET_PARAM));
        addParam(createParamCentered<CKD6>(mm2px(Vec(column(4), row(2))), module, Motive::PLAY_PARAM));
        addInput(createInputCentered<PJ301MPort>(mm2px(Vec(column(4), row(1))), module, Motive::RESET_INPUT));
        addInput(createInputCentered<PJ301MPort>(mm2px(Vec(column(4), row(3))), module, Motive::START_INPUT));
        const int outputs[] = {Motive::PITCH_OUTPUT, Motive::GATE_OUTPUT, Motive::TRIG_OUTPUT, Motive::ACCENT_OUTPUT};
        for (int i = 0; i < 4; ++i)
            addOutput(createOutputCentered<PJ301MPort>(mm2px(Vec(column(5), row(i))), module, outputs[i]));
        addOutput(createOutputCentered<PJ301MPort>(mm2px(Vec(column(3), row(3))), module,
                                                   Motive::VELOCITY_OUTPUT));
    }

    void step() override {
        if (motiveModule)
            displayState = motiveModule->snapshots.read();
        ModuleWidget::step();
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
        float titleWidth = std::max(nvgTextBounds(args.vg, 0, 0, "otonal", nullptr, nullptr),
                                    nvgTextBounds(args.vg, 0, 0, "cantus", nullptr, nullptr));
        float titleSize = 10.f * mm2px(Vec(12.f, 0.f)).x / titleWidth;
        label(40.64f, 7.5f, titleSize, "otonal");
        label(40.64f, 12.f, titleSize, "motive");
        const char* names[] = {"BPM", "LENGTH", "DENSITY", "COMPLEX", "RANGE", "MODE", "VAR"};
        for (unsigned i = 0; i < knobs.size(); ++i) {
            if (displayState.overridden[i]) {
                const auto& box = knobs[i]->box;
                Vec center = box.getCenter();
                nvgBeginPath(args.vg);
                nvgCircle(args.vg, center.x, center.y, box.size.x * .5f);
                nvgFillColor(args.vg, nvgRGBA(140, 140, 140, 190));
                nvgFill(args.vg);
                nvgFillColor(args.vg, nvgRGB(145, 145, 145));
            }
            Vec pos = knobPosition(i);
            label(pos.x, pos.y - ((i >= 3 && i < 6) ? 6.35f : 7.f), 8.f, names[i]);
            nvgFillColor(args.vg, nvgRGB(235, 239, 240));
        }
        label(column(4), row(0) - 7.f, 8.f, "COMMIT");
        label(column(4), row(2) - 6.35f, 8.f, "PLAY");
        const char* outs[] = {"V/OCT", "GATE", "TRIG", "DYN"};
        nvgFillColor(args.vg, nvgRGB(0, 0, 0));
        for (int i = 0; i < 4; ++i)
            label(column(5), row(i) - 5.5f, 8.f, outs[i]);
        label(column(3), row(3) - 5.5f, 8.f, "VEL");
    }
};

Model* modelMotive = createModel<Motive, MotiveWidget>("Motive");
