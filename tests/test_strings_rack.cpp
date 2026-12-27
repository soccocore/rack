// The Bowed Strings module (src/StringsRack.cpp) inside Rack's own engine, without a window: what the
// native contracts cannot see. Cables with their one-sample delay, presets, bypass, saving.
#include <common.hpp>
#include <context.hpp>
#include <engine/Engine.hpp>
#include <plugin.hpp>
#include <random.hpp>
#undef PRIVATE      // this host builds an engine of its own, which rack.hpp keeps from plugins

#include "../src/StringsRack.cpp"
#include "strings_analysis.hpp"

#include <cstdio>
#include <memory>

rack::Plugin* pluginInstance;

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++failures; std::printf("FAIL %s:%d: ", __FILE__, __LINE__); \
    std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

struct Source : Module {
    float volts[2] = {};
    Source() { config(0, 0, 2, 0); }
    void process(const ProcessArgs&) override { for (int i = 0; i < 2; ++i) outputs[i].setVoltage(volts[i]); }
};
struct Through : Module {      // any module in a cable: one more sample
    Through() { config(0, 1, 1, 0); }
    void process(const ProcessArgs&) override { outputs[0].setVoltage(inputs[0].getVoltage()); }
};
struct Sink : Module {
    std::vector<float> audio;
    bool on = false;
    Sink() { config(0, 1, 0, 0); }
    void process(const ProcessArgs&) override { if (on) audio.push_back(inputs[0].getVoltage()); }
};

struct Rig {
    std::vector<Module*> modules;
    std::vector<engine::Cable*> cables;
    template <class T> T* add(T* m) { APP->engine->addModule(m); modules.push_back(m); return m; }
    engine::Cable* wire(Module* out, int o, Module* in, int i) {
        auto* c = new engine::Cable;
        c->outputModule = out; c->outputId = o; c->inputModule = in; c->inputId = i;
        APP->engine->addCable(c);
        cables.push_back(c);
        return c;
    }
    ~Rig() {
        for (auto* c : cables) { APP->engine->removeCable(c); delete c; }
        for (auto* m : modules) { APP->engine->removeModule(m); delete m; }
    }
};
static Strings* newStrings() { return static_cast<Strings*>(modelStrings->createModule()); }
static void play(double seconds) { APP->engine->stepBlock((int)(48000. * seconds)); }
static float volts(double hz) { return (float)std::log2(hz / 261.6255653005986); }

static const int kOldParams = Strings::RANGE_PARAM;      // R8.1.1 had the parameters before this one

// A preset or module as R8.1.1 wrote it.
static json_t* oldPreset(const float* knob, bool bypassed) {
    json_t* root = json_object();
    json_object_set_new(root, "plugin", json_string("soccocore"));
    json_object_set_new(root, "model", json_string("Strings"));
    json_object_set_new(root, "version", json_string("2.1.1"));
    json_t* params = json_array();
    for (int id = 0; id < kOldParams; ++id) {
        json_t* p = json_object();
        json_object_set_new(p, "id", json_integer(id));
        json_object_set_new(p, "value", json_real(knob[id]));
        json_array_append_new(params, p);
    }
    json_object_set_new(root, "params", params);
    if (bypassed) json_object_set_new(root, "bypass", json_true());
    json_t* data = json_object();
    json_object_set_new(data, "stringsVersion", json_integer(3));
    json_object_set_new(root, "data", data);
    return root;
}
static std::vector<float> oldKnobs() {
    Strings m;
    std::vector<float> k(kOldParams);
    for (int i = 0; i < kOldParams; ++i) k[i] = m.paramQuantities[i]->getDefaultValue();
    k[Strings::FORCE_PARAM] = .5f; k[Strings::VELOCITY_PARAM] = -.6f; k[Strings::POSITION_PARAM] = 1.f;
    k[Strings::HUMANIZE_PARAM] = 1.f; k[Strings::VIB_DEPTH_PARAM] = .6f;
    k[Strings::STIFFNESS_PARAM] = .8f; k[Strings::DAMPING_PARAM] = .2f; k[Strings::SIZE_PARAM] = .6f; k[Strings::COUPLING_PARAM] = 0.f;
    return k;
}

// An old preset plays as it did, whatever the module was set to before.
static void presetsKeepPhysicalValues() {
    const std::vector<float> old = oldKnobs();
    for (int group = 0; group < 4; ++group) {
        Rig rig;
        auto* m = rig.add(newStrings());
        m->params[Strings::PERFORMANCE_RANGE_PARAM].setValue((float)group);
        m->params[Strings::INSTRUMENT_RANGE_PARAM].setValue((float)group);
        m->params[Strings::STRING_PARAM].setValue(2.f);
        m->params[Strings::TUNING_PARAM].setValue(2.f);
        m->params[Strings::INCLINATION_PARAM].setValue(.3f);
        play(.01);
        json_t* j = oldPreset(old.data(), false);
        APP->engine->moduleFromJson(m, j);
        json_decref(j);
        play(1.);
        for (int p = 0; p < strings::kRangedCount; ++p) {
            if (p == strings::kInclination || p == strings::kSympathetic || p == strings::kBridgeCurve) continue;
            const int id = Strings::wire(p).knob;
            const double want = strings::legacyValue(p, old[id]), got = strings::rangedValue(p, m->params[id].getValue(), m->effectiveRange(p));
            CHECK(std::fabs(want - got) < 1e-3 * std::max(1., std::fabs(want)), "group range %d, %s: %s has become %s", group, strings::rangeSpec(p).name, strings::describe(p, want).c_str(), strings::describe(p, got).c_str());
        }
        CHECK(m->params[Strings::STRING_PARAM].getValue() == 0.f && m->params[Strings::TUNING_PARAM].getValue() == 0.f && m->params[Strings::INCLINATION_PARAM].getValue() == 0.f, "what R8.1.1 did not know must be neutral");
    }
}

// Cables of a loading patch arrive after the module: their CV amounts are converted once, and never later.
static void cablesAreConvertedOnce() {
    const std::vector<float> old = oldKnobs();
    for (int bypassed = 0; bypassed < 2; ++bypassed) {
        Rig rig;
        auto* m = newStrings();
        json_t* j = oldPreset(old.data(), bypassed);
        m->fromJson(j);
        json_decref(j);
        rig.add(m);
        auto* s = rig.add(new Source);
        rig.wire(s, 0, m, Strings::VELOCITY_INPUT);
        const float knob = m->params[Strings::VELOCITY_PARAM].getValue(), amount = m->params[Strings::VELOCITY_ATTEN_PARAM].getValue();
        CHECK(amount > 0.f && amount < .95f, "the CV amount of a connected input must be converted (%.3f)", amount);
        json_t* saved = m->toJson();
        std::unique_ptr<Strings> copy(newStrings());
        copy->fromJson(saved);
        json_decref(saved);
        bool same = true;
        for (int i = 0; i < Strings::PARAMS_LEN; ++i) same = same && copy->params[i].getValue() == m->params[i].getValue();
        CHECK(same && copy->awaitingCables == 0, "saved and loaded again, nothing may move");
        play(1.5);
        CHECK(m->isBypassed() == (bypassed == 1) && m->awaitingCables == 0, "a second after loading the module must stop waiting for cables (bypassed %d, %d samples left)", bypassed, m->awaitingCables);
        m->params[Strings::FORCE_PARAM].setValue(-.8f);
        m->params[Strings::FORCE_ATTEN_PARAM].setValue(.25f);
        rig.wire(s, 1, m, Strings::FORCE_INPUT);
        CHECK(m->params[Strings::FORCE_PARAM].getValue() == -.8f && m->params[Strings::FORCE_ATTEN_PARAM].getValue() == .25f, "a cable plugged in later must leave the knobs alone");
        CHECK(m->params[Strings::VELOCITY_PARAM].getValue() == knob && m->params[Strings::VELOCITY_ATTEN_PARAM].getValue() == amount, "converted knobs must stay");
    }
}

// FINE moves a held note off its open string: hand, bow and sound go together.
static void fineTuneMovesAHeldNote() {
    Rig rig;
    auto* m = rig.add(newStrings());
    auto* s = rig.add(new Source);
    auto* k = rig.add(new Sink);
    m->params[Strings::HUMANIZE_PARAM].setValue(0.f);
    rig.wire(s, 0, m, Strings::VOCT_INPUT); rig.wire(s, 1, m, Strings::GATE_INPUT); rig.wire(m, Strings::AUDIO_OUTPUT, k, 0);
    for (double note : {146.8323839587038, 220., 97.99885899543733}) {
        m->params[Strings::FINE_PARAM].setValue(0.f);
        s->volts[0] = volts(note); s->volts[1] = 0.f;
        play(.4);
        s->volts[1] = 10.f;
        play(1.);
        for (double target : {-20., -30., 20., 0.}) {
            double at = m->params[Strings::FINE_PARAM].getValue();     // in the steps of a mouse drag
            while (std::fabs(at - target) > 1e-6) { at += clamp((float)(target - at), -2.f, 2.f); m->params[Strings::FINE_PARAM].setValue((float)at); APP->engine->stepBlock(800); }
            play(1.2);
            k->audio.clear(); k->on = true; play(1.); k->on = false;
            const auto p = strings_analysis::measurePitch(k->audio.data(), k->audio.size(), 48000., note * std::exp2(target / 1200.));
            CHECK(std::fabs(p.errorCents) < 3. && m->performer.hand.string == m->instrument.observation().bowed, "%.1f Hz, FINE %+.0f c: %+.1f c off, hand on %d, bow on %d", note, target, p.errorCents, m->performer.hand.string, m->instrument.observation().bowed);
        }
    }
}

// One more module in the pitch cable than in the gate cable: the bow still begins on the new string.
static void aLongerPitchCableIsHarmless() {
    Rig rig;
    auto* m = rig.add(newStrings());
    auto* s = rig.add(new Source);
    auto* t = rig.add(new Through);
    auto* k = rig.add(new Sink);
    m->params[Strings::HUMANIZE_PARAM].setValue(0.f);
    rig.wire(s, 0, t, 0); rig.wire(t, 0, m, Strings::VOCT_INPUT); rig.wire(s, 1, m, Strings::GATE_INPUT); rig.wire(m, Strings::AUDIO_OUTPUT, k, 0);
    const double notes[] = {164.81, 246.94, 73.42, 293.66, 110.};
    for (int i = 0; i < 5; ++i) {
        const int before = m->performer.hand.string;
        s->volts[0] = volts(notes[i]); s->volts[1] = 10.f;
        double old = 0.;
        for (int n = 0; n < 4800; ++n) { APP->engine->stepBlock(1); if (i && n > 192) old = std::max(old, m->instrument.observation().string[before].force); }
        CHECK(i == 0 || before == m->performer.hand.string || old < .01, "%.0f to %.0f Hz: %.2f N on the previous string", notes[i - 1], notes[i], old);
        play(.4);
        s->volts[1] = 0.f;
        play(.25);
    }
}

int main() {
    random::init();
    contextSet(new Context);
    APP->engine = new engine::Engine;
    APP->engine->setSampleRate(48000.f);
    pluginInstance = new Plugin;
    pluginInstance->slug = "soccocore";
    pluginInstance->version = "2.1.1";
    pluginInstance->addModel(modelStrings);
    rack::plugin::plugins.push_back(pluginInstance);
    struct Test { const char* name; void (*run)(); };
    const Test tests[] = {{"presets", presetsKeepPhysicalValues}, {"cables", cablesAreConvertedOnce}, {"fine tune", fineTuneMovesAHeldNote}, {"pitch cable", aLongerPitchCableIsHarmless}};
    for (const Test& t : tests) t.run();
    if (failures) std::printf("%d Strings Rack check(s) failed\n", failures);
    else std::printf("Strings Rack tests passed (%d groups)\n", (int)(sizeof tests / sizeof *tests));
    std::fflush(stdout);
    std::_Exit(failures ? 1 : 0);      // Rack's context expects a window when it is taken down
}
