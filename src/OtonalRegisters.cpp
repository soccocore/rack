#include "plugin.hpp"
#include "quantizer.hpp"
#include "registers.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>

using namespace rack;

struct OtonalRegisters : engine::Module {
    enum ParamId { ROOT_PARAM, LOW_DENSITY_PARAM, MID_DENSITY_PARAM, HIGH_DENSITY_PARAM, PARAMS_LEN };
    enum InputId {
        ROOT_INPUT,
        LOW_PITCH_INPUT, MID_PITCH_INPUT, HIGH_PITCH_INPUT,
        LOW_CV_INPUT, MID_CV_INPUT, HIGH_CV_INPUT,
        LOW_OMIT_INPUT, MID_OMIT_INPUT, HIGH_OMIT_INPUT,
        INPUTS_LEN
    };
    enum OutputId { FUNDAMENTAL_OUTPUT, LOW_OUTPUT, MID_OUTPUT, HIGH_OUTPUT, OUTPUTS_LEN };
    enum LightId { LIGHTS_LEN };

    float lastOutput[registers::COUNT][PORT_MAX_CHANNELS] = {};
    std::atomic<unsigned> enabled[registers::COUNT];
    std::atomic<unsigned> omitted[registers::COUNT];
    std::atomic<unsigned> playing[registers::COUNT];
    std::atomic<int> rootDegree{0};
    int cachedRoot = -1;
    int cachedCount[2] = {-1, -1};
    bool cachedInclude = false;
    unsigned cachedChord = 0;
    unsigned lowerSelected[2] = {};

    OtonalRegisters() {
        config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
        configSwitch(ROOT_PARAM, 0.f, 1.f, 1.f, "Include root", {"Off", "On"});
        const char* names[] = {"Low", "Middle", "Upper"};
        // Keep the now-unused low density parameter and input IDs for old patches.
        const int maxima[] = {2, 3, 7};
        const int defaults[] = {1, 2, 3};
        for (int r = 0; r < registers::COUNT; ++r) {
            std::string prefix = names[r];
            configParam(LOW_DENSITY_PARAM + r, 1.f, float(maxima[r]), float(defaults[r]),
                        prefix + " density", " pitches beside the root");
            getParamQuantity(LOW_DENSITY_PARAM + r)->snapEnabled = true;
            configInput(LOW_PITCH_INPUT + r, prefix + " pitch (polyphonic 1 V/oct)");
            configInput(LOW_CV_INPUT + r, prefix + " density CV (0-10 V overrides knob)");
            configInput(LOW_OMIT_INPUT + r, prefix + " omit (polyphonic 1 V/oct)");
            configOutput(LOW_OUTPUT + r, prefix + " quantized pitch (polyphonic 1 V/oct)");
            enabled[r].store(0, std::memory_order_relaxed);
            omitted[r].store(0, std::memory_order_relaxed);
            playing[r].store(0, std::memory_order_relaxed);
        }
        configInput(ROOT_INPUT, "Root (1 V/oct)");
        configOutput(FUNDAMENTAL_OUTPUT, "Fundamental (-3 V)");
    }

    void process(const ProcessArgs& args) override {
        (void) args;
        int rootIndex = quantizer::quantize(inputs[ROOT_INPUT].getVoltage(), 0xffu);
        int root = quantizer::degreeOf(rootIndex);
        bool includeRoot = params[ROOT_PARAM].getValue() > .5f;
        int counts[registers::COUNT] = {1, 0, 0};
        const int maxima[] = {1, 3, 7};
        for (int r = registers::MIDDLE; r < registers::COUNT; ++r) {
            counts[r] = registers::density(params[LOW_DENSITY_PARAM + r].getValue(),
                                            inputs[LOW_CV_INPUT + r].getVoltage(),
                                            inputs[LOW_CV_INPUT + r].isConnected(), maxima[r]);
        }

        unsigned selected[registers::COUNT];
        unsigned playable[registers::COUNT];
        selected[registers::UPPER] = quantizer::enabledMask(
            quantizer::rank(rootIndex), counts[registers::UPPER], includeRoot, root);
        unsigned upperOmit = quantizer::degreeMask(inputs[HIGH_OMIT_INPUT].getVoltages(),
                                                    inputs[HIGH_OMIT_INPUT].getChannels());
        playable[registers::UPPER] = selected[registers::UPPER] & ~upperOmit;
        unsigned chord = playable[registers::UPPER] ? playable[registers::UPPER]
                                                      : selected[registers::UPPER];
        if (cachedRoot != root || cachedInclude != includeRoot || cachedChord != chord ||
            cachedCount[0] != counts[0] || cachedCount[1] != counts[1]) {
            for (int r = registers::LOW; r <= registers::MIDDLE; ++r)
                lowerSelected[r] = registers::selected(static_cast<registers::Register>(r),
                                                        chord, root, counts[r], includeRoot);
            cachedRoot = root;
            cachedInclude = includeRoot;
            cachedChord = chord;
            cachedCount[0] = counts[0];
            cachedCount[1] = counts[1];
        }
        for (int r = 0; r < registers::COUNT; ++r) {
            if (r != registers::UPPER) {
                selected[r] = lowerSelected[r];
                unsigned remove = quantizer::degreeMask(inputs[LOW_OMIT_INPUT + r].getVoltages(),
                                                        inputs[LOW_OMIT_INPUT + r].getChannels());
                playable[r] = selected[r] & ~remove;
            }
            int channels = std::max(inputs[LOW_PITCH_INPUT + r].getChannels(), 1);
            unsigned playingMask = 0;
            for (int c = 0; c < channels; ++c) {
                int index = registers::quantizeOrHold(
                    static_cast<registers::Register>(r), inputs[LOW_PITCH_INPUT + r].getVoltage(c),
                    lastOutput[r][c], playable[r], selected[r]);
                lastOutput[r][c] = quantizer::voltage(index);
                outputs[LOW_OUTPUT + r].setVoltage(lastOutput[r][c], c);
                playingMask |= 1u << quantizer::degreeOf(index);
            }
            outputs[LOW_OUTPUT + r].setChannels(channels);
            enabled[r].store(playable[r], std::memory_order_relaxed);
            omitted[r].store(selected[r] & ~playable[r], std::memory_order_relaxed);
            playing[r].store(inputs[LOW_PITCH_INPUT + r].isConnected() ? playingMask : 0u,
                             std::memory_order_relaxed);
        }
        rootDegree.store(root, std::memory_order_relaxed);
        outputs[FUNDAMENTAL_OUTPUT].setVoltage(-3.f);
        outputs[FUNDAMENTAL_OUTPUT].setChannels(1);
    }
};

struct RegisterDisplay : app::LedDisplay {
    OtonalRegisters* module = nullptr;
    int reg = 0;

    void drawLayer(const DrawArgs& args, int layer) override {
        LedDisplay::drawLayer(args, layer);
        if (layer != 1)
            return;
        int first = 2 << reg;
        unsigned enabled = module ? module->enabled[reg].load(std::memory_order_relaxed) : 0u;
        unsigned omitted = module ? module->omitted[reg].load(std::memory_order_relaxed) : 0u;
        unsigned playing = module ? module->playing[reg].load(std::memory_order_relaxed) : 0u;
        int root = module ? module->rootDegree.load(std::memory_order_relaxed) : 0;
        float bottom = box.size.y - mm2px(1.5f);
        float height = box.size.y - mm2px(3.f);
        float left = mm2px(5.f), right = box.size.x - mm2px(1.5f);
        float margin = mm2px(.3f);
        nvgFontFaceId(args.vg, APP->window->uiFont->handle);
        nvgFontSize(args.vg, 9.f);
        nvgTextAlign(args.vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
        for (int h = first; h < first * 2; ++h) {
            int degree = h * 8 / first - 8;
            unsigned bit = 1u << degree;
            float y0 = bottom - height * float(std::log2(float(h) / first));
            float y1 = bottom - height * float(std::log2(float(h + 1) / first));
            Rect cell(Vec(left, y1 + margin), Vec(right - left, y0 - y1 - 2.f * margin));
            NVGcolor fill = playing & bit ? SCHEME_YELLOW
                          : enabled & bit ? nvgRGB(0x7f, 0x6b, 0x0a)
                          : omitted & bit ? nvgRGB(0x6a, 0x18, 0x18) : nvgRGB(0x40, 0x40, 0x40);
            nvgBeginPath(args.vg);
            nvgRect(args.vg, RECT_ARGS(cell));
            nvgFillColor(args.vg, fill);
            nvgFill(args.vg);
            if (degree == root) {
                nvgBeginPath(args.vg);
                nvgRect(args.vg, cell.pos.x + .75f, cell.pos.y + .75f,
                        cell.size.x - 1.5f, cell.size.y - 1.5f);
                nvgStrokeColor(args.vg, nvgRGB(255, 65, 58));
                nvgStrokeWidth(args.vg, 1.5f);
                nvgStroke(args.vg);
            }
            char text[16];
            std::snprintf(text, sizeof(text), "%d", h);
            nvgFillColor(args.vg, nvgRGB(0xb0, 0xb0, 0xb0));
            nvgText(args.vg, left / 2.f, (y0 + y1) / 2.f, text, nullptr);
        }
    }
};

struct OtonalRegistersWidget : app::ModuleWidget {
    OtonalRegistersWidget(OtonalRegisters* module) {
        setModule(module);
        setPanel(createPanel(asset::plugin(pluginInstance, "res/OtonalRegisters.svg")));
        addChild(createWidget<ScrewSilver>(Vec(0, 0)));
        addChild(createWidget<ScrewSilver>(Vec(box.size.x - RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
        addInput(createInputCentered<PJ301MPort>(mm2px(Vec(12.7, 21)), module, OtonalRegisters::ROOT_INPUT));
        addParam(createParamCentered<CKSS>(mm2px(Vec(38.1, 21)), module, OtonalRegisters::ROOT_PARAM));
        addOutput(createOutputCentered<PJ301MPort>(mm2px(Vec(63.5, 21)), module, OtonalRegisters::FUNDAMENTAL_OUTPUT));
        for (int r = 0; r < registers::COUNT; ++r) {
            float x = 12.7f + r * 25.4f;
            auto* display = createWidget<RegisterDisplay>(mm2px(Vec(x - 11.2f, 30)));
            display->box.size = mm2px(Vec(22.4f, 40));
            display->module = module;
            display->reg = r;
            addChild(display);
            if (r != registers::LOW) {
                addParam(createParamCentered<RoundSmallBlackKnob>(mm2px(Vec(x - 5.8f, 81.5)), module,
                                                                 OtonalRegisters::LOW_DENSITY_PARAM + r));
                addInput(createInputCentered<PJ301MPort>(mm2px(Vec(x + 5.8f, 81.5)), module,
                                                           OtonalRegisters::LOW_CV_INPUT + r));
            }
            addInput(createInputCentered<PJ301MPort>(mm2px(Vec(x, 96)), module,
                                                       OtonalRegisters::LOW_OMIT_INPUT + r));
            addInput(createInputCentered<PJ301MPort>(mm2px(Vec(x - 5.8f, 111)), module,
                                                       OtonalRegisters::LOW_PITCH_INPUT + r));
            addOutput(createOutputCentered<PJ301MPort>(mm2px(Vec(x + 5.8f, 111)), module,
                                                          OtonalRegisters::LOW_OUTPUT + r));
        }
        auto* logo = new widget::SvgWidget;
        logo->setSvg(window::Svg::load(asset::plugin(pluginInstance, "res/soccocore_transparent.svg")));
        auto* transform = new widget::TransformWidget;
        transform->box.pos = mm2px(Vec(32.6, 120));
        float scale = mm2px(11.f) / logo->box.size.x;
        transform->box.size = logo->box.size.mult(scale);
        transform->scale(Vec(scale, scale));
        transform->addChild(logo);
        addChild(transform);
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
        label(38.1, 7.5, 12, "otonal registers");
        label(12.7, 15, 8, "ROOT");
        label(38.1, 15, 8, "ROOT ON/OFF");
        label(63.5, 15, 8, "h1 OUT");
        label(42.2, 19, 5, "ON");
        label(42.2, 23, 5, "OFF");
        for (int r = 0; r < registers::COUNT; ++r) {
            float x = 12.7f + r * 25.4f;
            if (r != registers::LOW) {
                label(x - 5.8f, 75.5, 7, "DENSITY");
                label(x + 5.8f, 75.5, 7, "CV");
            }
            label(x, 90.5, 7, "OMIT");
            label(x - 5.8f, 105.5, 7, "IN");
            label(x + 5.8f, 105.5, 7, "OUT");
        }
    }
};

Model* modelOtonalRegisters = createModel<OtonalRegisters, OtonalRegistersWidget>("OtonalRegisters");
