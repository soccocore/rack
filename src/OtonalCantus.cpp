#include "plugin.hpp"
#include "controller.hpp"

#include <cmath>

using namespace rack;

struct OtonalCantus : engine::Module {
    enum ParamId { NOTES_PARAM, MODE_PARAM, PARAMS_LEN };
    enum InputId { CLOCK_INPUT, NEW_INPUT, INPUTS_LEN };
    enum OutputId { PITCH_OUTPUT, OUTPUTS_LEN };
    enum LightId { STATUS_RED, STATUS_GREEN, STATUS_BLUE, LIGHTS_LEN };

    cantus::Controller controller{random::u64()};
    dsp::SchmittTrigger clockTrigger;
    dsp::SchmittTrigger newTrigger;

    OtonalCantus() {
        config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
        configParam(NOTES_PARAM, 3.f, 64.f, 12.f, "Notes in next melody", " notes");
        getParamQuantity(NOTES_PARAM)->snapEnabled = true;
        configSwitch(MODE_PARAM, 0.f, 1.f, 0.f, "Playback", {"Loop", "New"});
        configInput(CLOCK_INPUT, "Clock");
        configInput(NEW_INPUT, "Generate new cantus");
        configOutput(PITCH_OUTPUT, "Pitch (1 V/oct)");
        configLight(STATUS_RED, "Generation error");
        configLight(STATUS_GREEN, "Ready");
        configLight(STATUS_BLUE, "Generating");
    }

    void process(const ProcessArgs& args) override {
        (void) args;
        bool newEdge = newTrigger.process(inputs[NEW_INPUT].getVoltage(), .1f, 1.f);
        bool clockEdge = clockTrigger.process(inputs[CLOCK_INPUT].getVoltage(), .1f, 1.f);
        controller.process(int(std::round(params[NOTES_PARAM].getValue())),
                           params[MODE_PARAM].getValue() >= .5f, newEdge, clockEdge);
        outputs[PITCH_OUTPUT].setVoltage(float(controller.seq.cv));
        lights[STATUS_RED].setBrightness(controller.failed ? 1.f : 0.f);
        lights[STATUS_BLUE].setBrightness(!controller.failed && controller.busy() ? 1.f : 0.f);
        lights[STATUS_GREEN].setBrightness(!controller.failed && !controller.busy() &&
                                          (controller.seq.hasActive || controller.seq.hasReady) ? 1.f : 0.f);
    }

    json_t* dataToJson() override {
        json_t* root = json_object();
        if (controller.seq.hasActive) {
            json_t* pitches = json_array();
            for (int i = 0; i < controller.seq.active.length; ++i)
                json_array_append_new(pitches, json_integer(controller.seq.active.pitches[i]));
            json_object_set_new(root, "pitches", pitches);
            json_object_set_new(root, "position", json_integer(controller.seq.position));
        }
        return root;
    }

    void dataFromJson(json_t* root) override {
        json_t* pitches = json_object_get(root, "pitches");
        json_t* position = json_object_get(root, "position");
        if (!pitches && !position) {
            controller.restore(nullptr, -1, false);
            return;
        }
        cantus::Melody melody;
        if (!json_is_array(pitches) || !json_is_integer(position) ||
            json_array_size(pitches) < cantus::kMinNotes || json_array_size(pitches) > cantus::kMaxNotes) {
            controller.restore(nullptr, -1, true);
            return;
        }
        melody.length = int(json_array_size(pitches));
        for (int i = 0; i < melody.length; ++i) {
            json_t* pitch = json_array_get(pitches, i);
            if (!json_is_integer(pitch) || json_integer_value(pitch) < cantus::kLow ||
                json_integer_value(pitch) > cantus::kHigh) {
                controller.restore(nullptr, -1, true);
                return;
            }
            melody.pitches[i] = int(json_integer_value(pitch));
        }
        json_int_t index = json_integer_value(position);
        if (index < -1 || index >= melody.length || !cantus::valid(melody)) {
            controller.restore(nullptr, -1, true);
            return;
        }
        melody.warnings = cantus::review(melody);
        controller.restore(&melody, int(index), false);
    }

    void onReset(const ResetEvent& event) override {
        Module::onReset(event);
        controller.restore(nullptr, -1, false);
        clockTrigger.reset();
        newTrigger.reset();
    }
};

struct OtonalCantusWidget : app::ModuleWidget {
    OtonalCantusWidget(OtonalCantus* module) {
        setModule(module);
        setPanel(createPanel(asset::plugin(pluginInstance, "res/OtonalCantus.svg")));
        addChild(createWidget<ScrewSilver>(Vec(RACK_GRID_WIDTH, 0)));
        addChild(createWidget<ScrewSilver>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
        addParam(createParamCentered<RoundLargeBlackKnob>(mm2px(Vec(20.32, 34)), module, OtonalCantus::NOTES_PARAM));
        addParam(createParamCentered<CKSS>(mm2px(Vec(20.32, 56)), module, OtonalCantus::MODE_PARAM));
        addInput(createInputCentered<PJ301MPort>(mm2px(Vec(10.3, 78)), module, OtonalCantus::CLOCK_INPUT));
        addInput(createInputCentered<PJ301MPort>(mm2px(Vec(30.3, 78)), module, OtonalCantus::NEW_INPUT));
        addOutput(createOutputCentered<PJ301MPort>(mm2px(Vec(20.32, 99)), module, OtonalCantus::PITCH_OUTPUT));
        addChild(createLightCentered<SmallLight<RedGreenBlueLight>>(mm2px(Vec(20.32, 119)), module, OtonalCantus::STATUS_RED));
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
        label(20.32, 7, 11, "soccocore");
        label(20.32, 14, 10, "OTONAL CANTUS");
        label(20.32, 24, 10, "NOTES");
        label(8, 56, 9, "LOOP");
        label(32, 56, 9, "NEW");
        label(10.3, 69, 9, "CLOCK");
        label(30.3, 69, 9, "NEW");
        label(20.32, 90, 9, "PITCH CV");
        label(20.32, 114, 9, "STATUS");
    }
};

Model* modelOtonalCantus = createModel<OtonalCantus, OtonalCantusWidget>("OtonalCantus");
