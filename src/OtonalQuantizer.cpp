#include "plugin.hpp"
#include "DensityKnob.hpp"
#include "quantizer.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>

using namespace rack;

struct OtonalQuantizer : engine::Module {
    // UNUSED_PARAM was the removed roughness switch; keeping its slot preserves
    // CANTUS_PARAM's id in saved patches.
    enum ParamId { PITCHES_PARAM, UNUSED_PARAM, CANTUS_PARAM, PARAMS_LEN };
    enum InputId { CANTUS_INPUT, PITCH_INPUT, PITCHES_INPUT, AVOID_INPUT, INPUTS_LEN };
    enum OutputId { PITCH_OUTPUT, OUTPUTS_LEN };
    enum LightId { LIGHTS_LEN };

    int lastCantusIndex = 0;
    std::array<int, quantizer::kOthers> order{};
    float lastOutput[PORT_MAX_CHANNELS] = {};

    // Shared with the display; written by the audio thread only.
    std::atomic<unsigned> enabledNotes{0};
    std::atomic<unsigned> avoidedNotes{0};
    std::atomic<unsigned> playingNotes{0};
    std::atomic<unsigned> availableNotes{quantizer::kAllDegrees};
    std::atomic<int> cantusDegree{-1};
    std::atomic<bool> densityCvActive{false};

    OtonalQuantizer() {
        config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
        configParam(PITCHES_PARAM, float(quantizer::kMinPitches), float(quantizer::kMaxPitches), 3.f,
                    "Density", " beside the root");
        getParamQuantity(PITCHES_PARAM)->snapEnabled = true;
        configSwitch(CANTUS_PARAM, 0.f, 1.f, 1.f, "Omit root", {"On", "Off"});
        configInput(CANTUS_INPUT, "Root (1 V/oct cantus firmus from Otonal Cantus)");
        configInput(PITCH_INPUT, "Pitch to quantize (1 V/oct, polyphonic)");
        configInput(PITCHES_INPUT, "Density (0-10 V overrides knob with 1-7 pitches)");
        configInput(AVOID_INPUT, "Omit (polyphonic 1 V/oct; removes these pitches while OMIT is on)");
        configOutput(PITCH_OUTPUT, "Quantized pitch (1 V/oct)");
        configBypass(PITCH_INPUT, PITCH_OUTPUT);
        updateOrder(0);
    }

    void updateOrder(int cantusIndex) {
        order = quantizer::rank(cantusIndex);
        lastCantusIndex = cantusIndex;
    }

    void process(const ProcessArgs& args) override {
        (void) args;
        bool rootConnected = inputs[CANTUS_INPUT].isConnected();
        int cantusIndex = rootConnected ? quantizer::quantize(inputs[CANTUS_INPUT].getVoltage(), 0xffu) : 0;
        if (cantusIndex != lastCantusIndex)
            updateOrder(cantusIndex);
        bool cvConnected = inputs[PITCHES_INPUT].isConnected();
        int count = quantizer::pitchCount(params[PITCHES_PARAM].getValue(),
                                          inputs[PITCHES_INPUT].getVoltage(), cvConnected);
        bool includeCantus = params[CANTUS_PARAM].getValue() > .5f;
        int rootDegree = quantizer::degreeOf(cantusIndex);
        unsigned tableMask = quantizer::selectedMask(order, count, includeCantus, rootDegree, rootConnected);
        unsigned avoided = 0;
        if (!includeCantus && inputs[AVOID_INPUT].isConnected())
            avoided = tableMask & quantizer::degreeMask(inputs[AVOID_INPUT].getVoltages(),
                                                        inputs[AVOID_INPUT].getChannels());
        unsigned available = availableNotes.load(std::memory_order_relaxed);
        unsigned mask = tableMask & available & ~avoided;
        int channels = std::max(inputs[PITCH_INPUT].getChannels(), 1);
        unsigned playing = 0;
        for (int c = 0; c < channels; ++c) {
            int index = quantizer::quantizeWithExclusions(inputs[PITCH_INPUT].getVoltage(c), lastOutput[c],
                                                          tableMask, available, avoided);
            playing |= 1u << quantizer::degreeOf(index);
            lastOutput[c] = quantizer::voltage(index);
            outputs[PITCH_OUTPUT].setVoltage(lastOutput[c], c);
        }
        outputs[PITCH_OUTPUT].setChannels(channels);
        enabledNotes.store(mask, std::memory_order_relaxed);
        avoidedNotes.store(avoided, std::memory_order_relaxed);
        playingNotes.store(inputs[PITCH_INPUT].isConnected() ? playing : 0u, std::memory_order_relaxed);
        cantusDegree.store(rootConnected ? rootDegree : -1, std::memory_order_relaxed);
        densityCvActive.store(cvConnected, std::memory_order_relaxed);
    }

    json_t* dataToJson() override {
        json_t* data = json_object();
        json_object_set_new(data, "availableNotes",
                            json_integer(availableNotes.load(std::memory_order_relaxed)));
        return data;
    }

    void dataFromJson(json_t* data) override {
        json_t* value = json_object_get(data, "availableNotes");
        if (!value) {
            availableNotes.store(quantizer::kAllDegrees, std::memory_order_relaxed);
            return;
        }
        json_int_t mask = json_integer_value(value);
        if (!json_is_integer(value) || mask <= 0 || mask > quantizer::kAllDegrees) {
            WARN("Otonal Quantizer: invalid saved harmonic selection; enabling all harmonics");
            availableNotes.store(quantizer::kAllDegrees, std::memory_order_relaxed);
            return;
        }
        availableNotes.store(unsigned(mask), std::memory_order_relaxed);
    }

    void onReset(const ResetEvent& event) override {
        Module::onReset(event);
        availableNotes.store(quantizer::kAllDegrees, std::memory_order_relaxed);
    }
};

void setQuantizerAvailability(OtonalQuantizer* module, unsigned mask) {
    if (!module)
        return;
    if (!mask || (mask & ~quantizer::kAllDegrees)) {
        WARN("Otonal Quantizer: at least one harmonic must remain enabled");
        return;
    }
    if (mask == module->availableNotes.load(std::memory_order_relaxed))
        return;
    auto* action = new history::ModuleChange;
    action->name = "change available harmonics";
    action->moduleId = module->id;
    action->oldModuleJ = module->toJson();
    module->availableNotes.store(mask, std::memory_order_relaxed);
    action->newModuleJ = module->toJson();
    APP->history->push(action);
}

// One cell per harmonic, stacked by exact log2 pitch from h8 (bottom) to h16
// (top), so each cell's height is the size of the step to the next harmonic.
struct HarmonicDisplay : app::LedDisplay {
    OtonalQuantizer* module = nullptr;

    void drawLayer(const DrawArgs& args, int layer) override {
        LedDisplay::drawLayer(args, layer);
        if (layer != 1)
            return;
        unsigned enabled, avoided = 0, playing = 0, available = quantizer::kAllDegrees;
        int cantus = -1;
        if (module) {
            enabled = module->enabledNotes.load(std::memory_order_relaxed);
            avoided = module->avoidedNotes.load(std::memory_order_relaxed);
            playing = module->playingNotes.load(std::memory_order_relaxed);
            available = module->availableNotes.load(std::memory_order_relaxed);
            cantus = module->cantusDegree.load(std::memory_order_relaxed);
        }
        else {
            enabled = quantizer::enabledMask(quantizer::rank(0), 3, true, 0);
        }
        const float pad = mm2px(1.5f);
        const float margin = mm2px(.5f);
        const float left = mm2px(6.f), right = box.size.x - pad;
        const float bottom = box.size.y - pad, height = box.size.y - 2.f * pad;
        nvgFontFaceId(args.vg, APP->window->uiFont->handle);
        nvgFontSize(args.vg, 9.f);
        nvgTextAlign(args.vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
        for (int d = 0; d < quantizer::kDegrees; ++d) {
            float y0 = bottom - height * float(std::log2((8. + d) / 8.));
            float y1 = bottom - height * float(std::log2((9. + d) / 8.));
            Rect r(Vec(left, y1 + margin), Vec(right - left, y0 - y1 - 2.f * margin));
            nvgBeginPath(args.vg);
            nvgRect(args.vg, RECT_ARGS(r.grow(Vec(margin, margin))));
            nvgFillColor(args.vg, nvgRGB(0x12, 0x12, 0x12));
            nvgFill(args.vg);
            bool on = enabled & (1u << d);
            NVGcolor fill = !(available & (1u << d)) ? nvgRGB(0x6a, 0x18, 0x18)
                          : playing & (1u << d) ? SCHEME_YELLOW
                          : on ? nvgRGB(0x7f, 0x6b, 0x0a)
                          : avoided & (1u << d) ? nvgRGB(0x6a, 0x18, 0x18) : nvgRGB(0x40, 0x40, 0x40);
            nvgBeginPath(args.vg);
            nvgRect(args.vg, RECT_ARGS(r));
            nvgFillColor(args.vg, fill);
            nvgFill(args.vg);
            float cy = (y0 + y1) / 2.f;
            if (d == cantus) {
                nvgBeginPath(args.vg);
                nvgRect(args.vg, r.pos.x + .75f, r.pos.y + .75f, r.size.x - 1.5f, r.size.y - 1.5f);
                nvgStrokeColor(args.vg, nvgRGB(255, 65, 58));
                nvgStrokeWidth(args.vg, 1.5f);
                nvgStroke(args.vg);
            }
            char text[4];
            snprintf(text, sizeof(text), "%d", 8 + d);
            nvgFillColor(args.vg, nvgRGB(0xb0, 0xb0, 0xb0));
            nvgText(args.vg, left / 2.f, cy, text, nullptr);
        }
    }

    void onButton(const ButtonEvent& e) override {
        if (module && e.button == GLFW_MOUSE_BUTTON_LEFT && e.action == GLFW_PRESS) {
            const float pad = mm2px(1.5f);
            const float bottom = box.size.y - pad, height = box.size.y - 2.f * pad;
            if (e.pos.x >= 0.f && e.pos.x < box.size.x - pad) {
                for (int d = 0; d < quantizer::kDegrees; ++d) {
                    float y0 = bottom - height * float(std::log2((8. + d) / 8.));
                    float y1 = bottom - height * float(std::log2((9. + d) / 8.));
                    if (e.pos.y >= y1 && e.pos.y < y0) {
                        unsigned current = module->availableNotes.load(std::memory_order_relaxed);
                        setQuantizerAvailability(module, current ^ (1u << d));
                        e.consume(this);
                        return;
                    }
                }
            }
        }
        LedDisplay::onButton(e);
    }
};

struct OtonalQuantizerWidget : app::ModuleWidget {
    OtonalQuantizerWidget(OtonalQuantizer* module) {
        setModule(module);
        setPanel(createPanel(asset::plugin(pluginInstance, "res/OtonalQuantizer.svg")));
        addChild(createWidget<ScrewSilver>(Vec((box.size.x - RACK_GRID_WIDTH) / 2.f, 0)));
        addChild(createWidget<ScrewSilver>(Vec((box.size.x - RACK_GRID_WIDTH) / 2.f, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
        auto* logo = new widget::SvgWidget;
        logo->setSvg(window::Svg::load(asset::plugin(pluginInstance, "res/soccocore_transparent.svg")));
        auto* logoTransform = new widget::TransformWidget;
        logoTransform->box.pos = mm2px(Vec(7.2, 119.5));
        float logoScale = mm2px(Vec(11.f, 0.f)).x / logo->box.size.x;
        logoTransform->box.size = logo->box.size.mult(logoScale);
        logoTransform->scale(Vec(logoScale, logoScale));
        logoTransform->addChild(logo);
        addChild(logoTransform);
        auto* display = createWidget<HarmonicDisplay>(mm2px(Vec(1.5, 15.5)));
        display->box.size = mm2px(Vec(22.4, 51.));
        display->module = module;
        addChild(display);
        addInput(createInputCentered<PJ301MPort>(mm2px(Vec(12.7, 74.8)), module, OtonalQuantizer::CANTUS_INPUT));
        addParam(createParamCentered<DensityKnob<OtonalQuantizer>>(mm2px(Vec(6.9, 87.2)), module, OtonalQuantizer::PITCHES_PARAM));
        addParam(createParamCentered<CKSS>(mm2px(Vec(18.5, 87.2)), module, OtonalQuantizer::CANTUS_PARAM));
        addInput(createInputCentered<PJ301MPort>(mm2px(Vec(6.9, 98.)), module, OtonalQuantizer::PITCHES_INPUT));
        addInput(createInputCentered<PJ301MPort>(mm2px(Vec(18.5, 98.)), module, OtonalQuantizer::AVOID_INPUT));
        addInput(createInputCentered<PJ301MPort>(mm2px(Vec(6.9, 112.)), module, OtonalQuantizer::PITCH_INPUT));
        addOutput(createOutputCentered<PJ301MPort>(mm2px(Vec(18.5, 112.)), module, OtonalQuantizer::PITCH_OUTPUT));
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
        // Same size as the Otonal Cantus title.
        float titleWidth = std::max(nvgTextBounds(args.vg, 0, 0, "otonal", nullptr, nullptr),
                                    nvgTextBounds(args.vg, 0, 0, "cantus", nullptr, nullptr));
        float titleSize = 10.f * mm2px(Vec(12.f, 0.f)).x / titleWidth;
        label(12.7, 7.5, titleSize, "otonal");
        label(12.7, 12, titleSize, "quantizer");
        label(12.7, 69.3, 8, "ROOT");
        label(6.9, 80.5, 8, "DENSITY");
        label(18.5, 80.5, 8, "OMIT");
        nvgTextAlign(args.vg, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
        label(21.1, 85., 5, "OFF");
        label(21.1, 89.4, 5, "ON");
        nvgTextAlign(args.vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
        label(6.9, 106.5, 8, "IN");
        nvgFillColor(args.vg, nvgRGB(0, 0, 0));
        label(18.5, 106.5, 8, "OUT");
    }
};

Model* modelOtonalQuantizer = createModel<OtonalQuantizer, OtonalQuantizerWidget>("OtonalQuantizer");
