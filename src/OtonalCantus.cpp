#include "plugin.hpp"
#include "controller.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>

using namespace rack;

struct OtonalCantus : engine::Module {
    enum ParamId { STEPS_PARAM, MODE_PARAM, PARAMS_LEN };
    enum InputId { CLOCK_INPUT, RESET_INPUT, STEPS_INPUT, INPUTS_LEN };
    enum OutputId { OUT_OUTPUT, GATE_OUTPUT, OUTPUTS_LEN };
    enum LightId { STATUS_RED, STATUS_GREEN, STATUS_BLUE, LIGHTS_LEN };

    cantus::Controller controller{random::u64(), [](const char* reason) {
        WARN("Otonal Cantus: generation failed (%s); send Reset to retry", reason);
    }};
    dsp::SchmittTrigger clockTrigger;
    dsp::SchmittTrigger resetTrigger;
    std::atomic<unsigned> displayedSteps{12};
    std::atomic<bool> stepsCvActive{false};

    OtonalCantus() {
        config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
        configParam(STEPS_PARAM, 3.f, 64.f, 12.f, "Steps", " steps");
        getParamQuantity(STEPS_PARAM)->snapEnabled = true;
        configSwitch(MODE_PARAM, 0.f, 2.f, 0.f, "Playback", {"Loop", "New", "End"});
        configInput(CLOCK_INPUT, "Clock");
        configInput(RESET_INPUT, "Reset: generate a new cantus");
        configInput(STEPS_INPUT, "Steps (0-10 V overrides knob with 3-64 steps)");
        configOutput(OUT_OUTPUT, "Out (1 V/oct; 0 V when stopped)");
        configOutput(GATE_OUTPUT, "Gate (10 V running, 0 V stopped)");
        configLight(STATUS_RED, "Stopped");
        configLight(STATUS_GREEN, "Running");
    }

    void process(const ProcessArgs& args) override {
        (void) args;
        bool resetEdge = resetTrigger.process(inputs[RESET_INPUT].getVoltage(), .1f, 1.f);
        bool clockEdge = clockTrigger.process(inputs[CLOCK_INPUT].getVoltage(), .1f, 1.f);
        bool stepsConnected = inputs[STEPS_INPUT].isConnected();
        int steps = cantus::stepCount(params[STEPS_PARAM].getValue(),
                                      inputs[STEPS_INPUT].getVoltage(), stepsConnected);
        stepsCvActive.store(stepsConnected, std::memory_order_relaxed);
        controller.process(steps,
                           static_cast<cantus::Mode>(int(std::round(params[MODE_PARAM].getValue()))),
                           resetEdge, clockEdge);
        displayedSteps.store((unsigned(controller.currentStep()) << 8) | unsigned(steps),
                             std::memory_order_relaxed);
        outputs[OUT_OUTPUT].setVoltage(float(controller.seq.cv));
        outputs[GATE_OUTPUT].setVoltage(controller.seq.running ? 10.f : 0.f);
        lights[STATUS_RED].setBrightness(controller.seq.running ? 0.f : 1.f);
        lights[STATUS_GREEN].setBrightness(controller.seq.running ? 1.f : 0.f);
    }

    json_t* dataToJson() override {
        auto state = controller.snapshot();
        json_t* root = json_object();
        if (state.hasActive) {
            json_t* pitches = json_array();
            for (int i = 0; i < state.melody.length; ++i)
                json_array_append_new(pitches, json_integer(state.melody.pitches[i]));
            json_object_set_new(root, "pitches", pitches);
            json_object_set_new(root, "position", json_integer(state.position));
            json_object_set_new(root, "running", json_boolean(state.running));
            json_object_set_new(root, "ended", json_boolean(state.ended));
        }
        if (state.manualPending)
            json_object_set_new(root, "manualPending", json_true());
        if (state.resetPending) {
            json_object_set_new(root, "resetPending", json_true());
            json_object_set_new(root, "resetClocks", json_integer(state.resetClocks));
        }
        return root;
    }

    void rejectSavedState() {
        controller.restore(nullptr, -1, true);
        WARN("Otonal Cantus: saved state is invalid; send Reset to retry");
    }

    void dataFromJson(json_t* root) override {
        json_t* pitches = json_object_get(root, "pitches");
        json_t* position = json_object_get(root, "position");
        json_t* running = json_object_get(root, "running");
        json_t* ended = json_object_get(root, "ended");
        json_t* manualPending = json_object_get(root, "manualPending");
        json_t* resetPending = json_object_get(root, "resetPending");
        json_t* resetClocks = json_object_get(root, "resetClocks");
        if (!json_is_object(root) || (manualPending && !json_is_boolean(manualPending))) {
            rejectSavedState();
            return;
        }
        bool replaceOnStart = json_is_true(manualPending);
        if ((resetPending && !json_is_boolean(resetPending)) ||
            (resetClocks && (!json_is_integer(resetClocks) || json_integer_value(resetClocks) < 0)) ||
            (json_is_true(resetPending) && !replaceOnStart)) {
            rejectSavedState();
            return;
        }
        bool resetOnStart = json_is_true(resetPending);
        std::int64_t pendingClocks = resetClocks ? json_integer_value(resetClocks) : 0;
        if (!pitches && !position && !running && !ended) {
            controller.restore(nullptr, -1, false, false, false, replaceOnStart, resetOnStart, pendingClocks);
            return;
        }
        cantus::Melody melody;
        if (!json_is_array(pitches) || !json_is_integer(position) ||
            json_array_size(pitches) < cantus::kMinNotes || json_array_size(pitches) > cantus::kMaxNotes) {
            rejectSavedState();
            return;
        }
        melody.length = int(json_array_size(pitches));
        for (int i = 0; i < melody.length; ++i) {
            json_t* pitch = json_array_get(pitches, i);
            if (!json_is_integer(pitch) || json_integer_value(pitch) < cantus::kLow ||
                json_integer_value(pitch) > cantus::kHigh) {
                rejectSavedState();
                return;
            }
            melody.pitches[i] = int(json_integer_value(pitch));
        }
        json_int_t index = json_integer_value(position);
        bool isRunning = running ? json_is_true(running) : index >= 0;
        bool isEnded = ended && json_is_true(ended);
        if (index < -1 || index >= melody.length || !cantus::valid(melody) ||
            (running && !json_is_boolean(running)) || (ended && !json_is_boolean(ended)) ||
            (isRunning && index < 0) || (isEnded && (isRunning || index != melody.length - 1))) {
            rejectSavedState();
            return;
        }
        melody.warnings = cantus::review(melody);
        controller.restore(&melody, int(index), false, isRunning, isEnded, replaceOnStart, resetOnStart, pendingClocks);
    }

    void onReset(const ResetEvent& event) override {
        Module::onReset(event);
        controller.restore(nullptr, -1, false);
        clockTrigger.reset();
        resetTrigger.reset();
    }
};

struct StepsKnob : RoundSmallBlackKnob {
    void draw(const DrawArgs& args) override {
        nvgSave(args.vg);
        nvgTranslate(args.vg, box.size.x / 2.f, box.size.y / 2.f);
        nvgScale(args.vg, .85f, .85f);
        nvgTranslate(args.vg, -box.size.x / 2.f, -box.size.y / 2.f);
        RoundSmallBlackKnob::draw(args);
        if (module && static_cast<OtonalCantus*>(module)->stepsCvActive.load(std::memory_order_relaxed)) {
            nvgBeginPath(args.vg);
            nvgCircle(args.vg, box.size.x / 2.f, box.size.y / 2.f, box.size.x / 2.f);
            nvgFillColor(args.vg, nvgRGBA(0, 0, 0, 165));
            nvgFill(args.vg);
        }
        nvgRestore(args.vg);
    }
};

struct StepsDisplay : widget::TransparentWidget {
    OtonalCantus* module = nullptr;

    void draw(const DrawArgs& args) override {
        nvgBeginPath(args.vg);
        nvgRect(args.vg, 0, 0, box.size.x, box.size.y);
        nvgFillColor(args.vg, nvgRGB(20, 5, 5));
        nvgFill(args.vg);
        nvgStrokeColor(args.vg, nvgRGB(255, 255, 255));
        nvgStrokeWidth(args.vg, mm2px(Vec(.35f, 0.f)).x);
        nvgStroke(args.vg);
        const unsigned masks[] = {0x3f, 0x06, 0x5b, 0x4f, 0x66,
                                  0x6d, 0x7d, 0x07, 0x7f, 0x6f};
        const float segments[][4] = {
            {1.2f, 0.f, 4.f, 1.2f}, {5.2f, 1.2f, 1.2f, 3.8f},
            {5.2f, 6.2f, 1.2f, 3.8f}, {1.2f, 10.f, 4.f, 1.2f},
            {0.f, 6.2f, 1.2f, 3.8f}, {0.f, 1.2f, 1.2f, 3.8f},
            {1.2f, 5.f, 4.f, 1.2f}
        };
        unsigned state = module ? module->displayedSteps.load(std::memory_order_relaxed) : (4u << 8) | 32u;
        auto digits = cantus::stepDisplayDigits(int(state >> 8), int(state & 0xffu));
        float scale = std::min(1.f, (box.size.x - 4.f) / 38.f);
        float left = (box.size.x - 38.f * scale) / 2.f;
        float top = (box.size.y - 11.2f) / 2.f;
        nvgSave(args.vg);
        nvgTranslate(args.vg, left + 1.6f * scale, top);
        nvgScale(args.vg, scale, 1.f);
        nvgSkewX(args.vg, -.14f);
        for (int digit = 0; digit < 4; ++digit) {
            if (digits[digit] == -1)
                continue;
            unsigned mask = digits[digit] == -2 ? 0x40u : masks[digits[digit]];
            float x = digit * 8.4f + (digit >= 2 ? 4.8f : 0.f);
            for (int segment = 0; segment < 7; ++segment) {
                nvgBeginPath(args.vg);
                nvgRoundedRect(args.vg, x + segments[segment][0],
                               segments[segment][1], segments[segment][2], segments[segment][3], .4f);
                nvgFillColor(args.vg, mask & (1u << segment) ? nvgRGB(255, 65, 58) : nvgRGB(48, 8, 8));
                nvgFill(args.vg);
            }
        }
        nvgBeginPath(args.vg);
        nvgMoveTo(args.vg, 17.2f, 11.2f);
        nvgLineTo(args.vg, 20.2f, 0.f);
        nvgStrokeColor(args.vg, nvgRGB(255, 65, 58));
        nvgStrokeWidth(args.vg, 1.2f);
        nvgStroke(args.vg);
        nvgRestore(args.vg);
    }
};

struct OtonalCantusWidget : app::ModuleWidget {
    OtonalCantusWidget(OtonalCantus* module) {
        setModule(module);
        setPanel(createPanel(asset::plugin(pluginInstance, "res/OtonalCantus.svg")));
        addChild(createWidget<ScrewSilver>(Vec((box.size.x - RACK_GRID_WIDTH) / 2.f, 0)));
        addChild(createWidget<ScrewSilver>(Vec((box.size.x - RACK_GRID_WIDTH) / 2.f, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
        auto* logo = new widget::SvgWidget;
        logo->setSvg(window::Svg::load(asset::plugin(pluginInstance, "res/soccocore_transparent.svg")));
        auto* logoTransform = new widget::TransformWidget;
        logoTransform->box.pos = mm2px(Vec(2.12, 119.5));
        float logoScale = mm2px(Vec(11.f, 0.f)).x / logo->box.size.x;
        logoTransform->box.size = logo->box.size.mult(logoScale);
        logoTransform->scale(Vec(logoScale, logoScale));
        logoTransform->addChild(logo);
        addChild(logoTransform);
        auto* display = new StepsDisplay;
        display->module = module;
        display->box.pos = mm2px(Vec(1.62, 17.2));
        display->box.size = mm2px(Vec(12, 5));
        addChild(display);
        addParam(createParamCentered<StepsKnob>(mm2px(Vec(7.62, 30.9)), module, OtonalCantus::STEPS_PARAM));
        addInput(createInputCentered<PJ301MPort>(mm2px(Vec(7.62, 40.7)), module, OtonalCantus::STEPS_INPUT));
        addParam(createParamCentered<CKSSThreeHorizontal>(mm2px(Vec(7.62, 52.2)), module, OtonalCantus::MODE_PARAM));
        addInput(createInputCentered<PJ301MPort>(mm2px(Vec(7.62, 65.2)), module, OtonalCantus::CLOCK_INPUT));
        addInput(createInputCentered<PJ301MPort>(mm2px(Vec(7.62, 79.2)), module, OtonalCantus::RESET_INPUT));
        addOutput(createOutputCentered<PJ301MPort>(mm2px(Vec(7.62, 93.2)), module, OtonalCantus::OUT_OUTPUT));
        addOutput(createOutputCentered<PJ301MPort>(mm2px(Vec(7.62, 107.2)), module, OtonalCantus::GATE_OUTPUT));
        addChild(createLightCentered<SmallLight<RedGreenBlueLight>>(mm2px(Vec(7.62, 116.7)), module, OtonalCantus::STATUS_RED));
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
        label(7.62, 7.5, titleSize, "otonal");
        label(7.62, 12, titleSize, "cantus");
        label(7.62, 24.2, 8, "STEPS");
        label(3.4, 47.7, 5, "LOOP");
        label(7.62, 47.7, 5, "NEW");
        label(11.9, 47.7, 5, "END");
        label(7.62, 59.7, 8, "CLOCK");
        label(7.62, 73.7, 8, "RESET");
        nvgFillColor(args.vg, nvgRGB(0, 0, 0));
        label(7.62, 87.7, 8, "OUT");
        label(7.62, 101.7, 8, "GATE");
    }
};

Model* modelOtonalCantus = createModel<OtonalCantus, OtonalCantusWidget>("OtonalCantus");
