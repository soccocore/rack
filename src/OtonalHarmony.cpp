#include "plugin.hpp"
#include "DensityKnob.hpp"
#include "density.hpp"
#include "harmony.hpp"
#include <atomic>
#include <cmath>
#include <cstdio>

using namespace rack;

struct OtonalHarmony : engine::Module {
    enum ParamId { DENSITY_PARAM, UNUSED_ORDER_PARAM, UNUSED_POLY_PARAM, PARAMS_LEN };
    enum InputId { PITCH_INPUT, DENSITY_INPUT, INPUTS_LEN };
    enum OutputId { DYNAMIC_OUTPUT, GATE_OUTPUT, FIXED_OUTPUT, OUTPUTS_LEN };
    enum LightId { LIGHTS_LEN };

    std::atomic<unsigned> notes{0};
    std::atomic<unsigned> available{harmony::kAllHarmonics};
    std::atomic<int> root{1};
    std::atomic<bool> densityCvActive{false};
    int lastRoot = -1;
    int lastCount = 0;
    unsigned lastAvailable = 0;
    bool invalidInput = false;
    bool invalidDensityCv = false;
    harmony::PolyOutput dynamicOutput;
    harmony::PolyOutput fixedOutput;

    OtonalHarmony() {
        config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
        configParam(DENSITY_PARAM, float(harmony::kMinNotes), float(harmony::kMaxNotes), 4.f,
                    "Density", " notes");
        getParamQuantity(DENSITY_PARAM)->snapEnabled = true;
        configParam(UNUSED_ORDER_PARAM, 0.f, 1.f, 0.f, "Legacy order (unused)");
        configParam(UNUSED_POLY_PARAM, 0.f, 1.f, 0.f, "Legacy voices (unused)");
        configInput(PITCH_INPUT, "Pitch (1 V/oct, first channel)");
        configInput(DENSITY_INPUT, "Density (0-10 V overrides knob with 1-15 notes)");
        configOutput(DYNAMIC_OUTPUT, "Dynamic chord (polyphonic 1 V/oct)");
        configOutput(GATE_OUTPUT, "Fixed harmonic gates (polyphonic 0/10 V)");
        configOutput(FIXED_OUTPUT, "Fixed harmonics (polyphonic 1 V/oct)");
        harmony::chord(1, harmony::kMinNotes);
    }

    void process(const ProcessArgs& args) override {
        (void) args;
        int selectedRoot = harmony::rootHarmonic(inputs[PITCH_INPUT].isConnected(),
                                                inputs[PITCH_INPUT].getVoltage());
        if (selectedRoot == 0) {
            if (!invalidInput)
                WARN("Otonal Generator: non-finite pitch input; holding the last root");
            invalidInput = true;
            selectedRoot = lastRoot >= 1 ? lastRoot : 1;
        }
        else {
            invalidInput = false;
        }
        bool cvConnected = inputs[DENSITY_INPUT].isConnected();
        float cv = inputs[DENSITY_INPUT].getVoltage();
        int count;
        if (cvConnected && !std::isfinite(cv)) {
            if (!invalidDensityCv)
                WARN("Otonal Generator: non-finite density CV; holding the last density");
            invalidDensityCv = true;
            count = lastCount ? lastCount : density::count(params[DENSITY_PARAM].getValue(), 0.f, false, harmony::kMaxNotes);
        }
        else {
            invalidDensityCv = false;
            count = density::count(params[DENSITY_PARAM].getValue(), cv, cvConnected, harmony::kMaxNotes);
        }
        densityCvActive.store(cvConnected, std::memory_order_relaxed);
        unsigned enabled = available.load(std::memory_order_relaxed);
        if (selectedRoot != lastRoot || count != lastCount || enabled != lastAvailable) {
            unsigned mask = harmony::chord(selectedRoot, count, enabled);
            dynamicOutput = harmony::polyOutput(mask, false);
            fixedOutput = harmony::polyOutput(mask, true);
            notes.store(mask, std::memory_order_relaxed);
            root.store(selectedRoot, std::memory_order_relaxed);
            lastRoot = selectedRoot;
            lastCount = count;
            lastAvailable = enabled;
        }
        for (int c = 0; c < dynamicOutput.channels; ++c)
            outputs[DYNAMIC_OUTPUT].setVoltage(dynamicOutput.pitches[c], c);
        for (int c = 0; c < fixedOutput.channels; ++c) {
            outputs[FIXED_OUTPUT].setVoltage(fixedOutput.pitches[c], c);
            outputs[GATE_OUTPUT].setVoltage(fixedOutput.gates[c], c);
        }
        outputs[DYNAMIC_OUTPUT].setChannels(dynamicOutput.channels);
        outputs[FIXED_OUTPUT].setChannels(fixedOutput.channels);
        outputs[GATE_OUTPUT].setChannels(fixedOutput.channels);
    }

    json_t* dataToJson() override {
        json_t* data = json_object();
        json_object_set_new(data, "availableHarmonics",
                            json_integer(available.load(std::memory_order_relaxed)));
        return data;
    }

    void dataFromJson(json_t* data) override {
        json_t* value = json_object_get(data, "availableHarmonics");
        if (!value) {
            available.store(harmony::kAllHarmonics, std::memory_order_relaxed);
            return;
        }
        json_int_t mask = json_integer_value(value);
        if (!json_is_integer(value) || mask <= 0 ||
            mask > harmony::kAllHarmonics || (mask & 1)) {
            WARN("Otonal Generator: invalid saved harmonic selection; enabling all harmonics");
            available.store(harmony::kAllHarmonics, std::memory_order_relaxed);
            return;
        }
        available.store(unsigned(mask), std::memory_order_relaxed);
    }

    void onReset(const ResetEvent& event) override {
        Module::onReset(event);
        available.store(harmony::kAllHarmonics, std::memory_order_relaxed);
    }
};

void setHarmonyAvailability(OtonalHarmony* module, unsigned mask) {
    if (!module)
        return;
    if (!mask || (mask & ~harmony::kAllHarmonics)) {
        WARN("Otonal Generator: at least one harmonic must remain enabled");
        return;
    }
    if (mask == module->available.load(std::memory_order_relaxed))
        return;
    auto* action = new history::ModuleChange;
    action->name = "change available harmonics";
    action->moduleId = module->id;
    action->oldModuleJ = module->toJson();
    module->available.store(mask, std::memory_order_relaxed);
    action->newModuleJ = module->toJson();
    APP->history->push(action);
}

struct HarmonyDisplay : app::LedDisplay {
    OtonalHarmony* module = nullptr;

    void drawLayer(const DrawArgs& args, int layer) override {
        LedDisplay::drawLayer(args, layer);
        if (layer != 1)
            return;
        unsigned mask = module ? module->notes.load(std::memory_order_relaxed)
                               : harmony::chord(1, 4);
        int root = module ? module->root.load(std::memory_order_relaxed) : 1;
        unsigned available = module ? module->available.load(std::memory_order_relaxed)
                                    : harmony::kAllHarmonics;
        float margin = mm2px(.3f);
        float top = mm2px(1.5f);
        float height = (box.size.y - 2.f * top) / float(harmony::kMaxNotes);
        float left = mm2px(6.f), right = box.size.x - mm2px(1.5f);
        nvgFontFaceId(args.vg, APP->window->uiFont->handle);
        nvgFontSize(args.vg, 9.f);
        nvgTextAlign(args.vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
        for (int n = 1; n <= harmony::kMaxNotes; ++n) {
            float y = top + (15 - n) * height;
            Rect cell(Vec(left, y + margin), Vec(right - left, height - 2.f * margin));
            nvgBeginPath(args.vg);
            nvgRect(args.vg, RECT_ARGS(cell));
            NVGcolor color = mask & (1u << n) ? SCHEME_YELLOW
                           : available & (1u << n) ? nvgRGB(0x40, 0x40, 0x40)
                           : nvgRGB(0x66, 0x24, 0x24);
            nvgFillColor(args.vg, color);
            nvgFill(args.vg);
            if (n == root) {
                nvgBeginPath(args.vg);
                nvgRect(args.vg, cell.pos.x + .75f, cell.pos.y + .75f,
                        cell.size.x - 1.5f, cell.size.y - 1.5f);
                nvgStrokeColor(args.vg, nvgRGB(255, 65, 58));
                nvgStrokeWidth(args.vg, 1.5f);
                nvgStroke(args.vg);
            }
            char text[16];
            std::snprintf(text, sizeof(text), "%d", n);
            nvgFillColor(args.vg, nvgRGB(0xb0, 0xb0, 0xb0));
            nvgText(args.vg, left / 2.f, y + height / 2.f, text, nullptr);
        }
    }

    void onButton(const ButtonEvent& e) override {
        if (module && e.button == GLFW_MOUSE_BUTTON_LEFT && e.action == GLFW_PRESS) {
            float top = mm2px(1.5f);
            float height = (box.size.y - 2.f * top) / float(harmony::kMaxNotes);
            if (e.pos.x >= 0.f && e.pos.x < box.size.x - mm2px(1.5f) &&
                e.pos.y >= top && e.pos.y < top + height * harmony::kMaxNotes) {
                int note = harmony::kMaxNotes - int((e.pos.y - top) / height);
                unsigned bit = 1u << note;
                unsigned current = module->available.load(std::memory_order_relaxed);
                setHarmonyAvailability(module, (e.mods & GLFW_MOD_SHIFT) ? bit : current ^ bit);
                e.consume(this);
                return;
            }
        }
        LedDisplay::onButton(e);
    }
};

struct OtonalHarmonyWidget : app::ModuleWidget {
    OtonalHarmonyWidget(OtonalHarmony* module) {
        setModule(module);
        setPanel(createPanel(asset::plugin(pluginInstance, "res/OtonalHarmony.svg")));
        addChild(createWidget<ScrewSilver>(Vec((box.size.x - RACK_GRID_WIDTH) / 2.f, 0)));
        addChild(createWidget<ScrewSilver>(Vec((box.size.x - RACK_GRID_WIDTH) / 2.f, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
        auto* display = createWidget<HarmonyDisplay>(mm2px(Vec(1.5, 15.5)));
        display->box.size = mm2px(Vec(22.4, 51));
        display->module = module;
        addChild(display);
        addParam(createParamCentered<DensityKnob<OtonalHarmony>>(mm2px(Vec(6.9, 87.2)), module, OtonalHarmony::DENSITY_PARAM));
        addInput(createInputCentered<PJ301MPort>(mm2px(Vec(6.9, 98)), module, OtonalHarmony::DENSITY_INPUT));
        addOutput(createOutputCentered<PJ301MPort>(mm2px(Vec(18.5, 87.2)), module, OtonalHarmony::FIXED_OUTPUT));
        addOutput(createOutputCentered<PJ301MPort>(mm2px(Vec(18.5, 98)), module, OtonalHarmony::GATE_OUTPUT));
        addInput(createInputCentered<PJ301MPort>(mm2px(Vec(6.9, 112)), module, OtonalHarmony::PITCH_INPUT));
        addOutput(createOutputCentered<PJ301MPort>(mm2px(Vec(18.5, 112)), module, OtonalHarmony::DYNAMIC_OUTPUT));
        auto* logo = new widget::SvgWidget;
        logo->setSvg(window::Svg::load(asset::plugin(pluginInstance, "res/soccocore_transparent.svg")));
        auto* transform = new widget::TransformWidget;
        transform->box.pos = mm2px(Vec(7.2, 119.5));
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
        nvgFontSize(args.vg, 10.f);
        float titleWidth = std::max(nvgTextBounds(args.vg, 0, 0, "otonal", nullptr, nullptr),
                                    nvgTextBounds(args.vg, 0, 0, "cantus", nullptr, nullptr));
        float titleSize = 10.f * mm2px(Vec(12.f, 0.f)).x / titleWidth;
        label(12.7, 7.5, titleSize, "otonal");
        label(12.7, 12, titleSize, "generator");
        label(6.9, 80.5, 8, "DENSITY");
        label(6.9, 106.5, 8, "IN");
        nvgFillColor(args.vg, nvgRGB(0, 0, 0));
        label(18.5, 81.9, 8, "FIXED");
        label(18.5, 92.7, 8, "GATE");
        label(18.5, 106.5, 8, "OUT");
    }

    void appendContextMenu(ui::Menu* menu) override {
        auto* harmonyModule = dynamic_cast<OtonalHarmony*>(module);
        if (!harmonyModule)
            return;
        menu->addChild(new ui::MenuSeparator);
        menu->addChild(createMenuLabel("Available harmonics"));
        menu->addChild(createMenuItem("Enable all", "", [=]() {
            setHarmonyAvailability(harmonyModule, harmony::kAllHarmonics);
        }));
        menu->addChild(createMenuItem("Enable h8-h15", "", [=]() {
            setHarmonyAvailability(harmonyModule, 0xff00u);
        }));
        menu->addChild(createMenuItem("Enable odd harmonics", "", [=]() {
            setHarmonyAvailability(harmonyModule, 0xaaaau);
        }));
        menu->addChild(createMenuItem("Enable even harmonics", "", [=]() {
            setHarmonyAvailability(harmonyModule, 0x5554u);
        }));
    }
};

Model* modelOtonalHarmony = createModel<OtonalHarmony, OtonalHarmonyWidget>("OtonalHarmony");
