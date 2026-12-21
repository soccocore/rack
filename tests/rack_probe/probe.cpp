// Standalone test plugin, never linked or distributed with Soccocore.
#include <rack.hpp>
#include <algorithm>
#include <array>
#include <chrono>
#include <fstream>
#include <vector>

using namespace rack;

struct Probe : Module {
    enum { Pitch, Trigger, Gate, Dynamics, Velocity, Audio, Inputs };
    enum { Commit, Play, Variation, Density, Outputs };
    static constexpr int rate = 48000, lead = rate / 4, period = 5 * rate / 4;
    static constexpr int frames = lead + 7 * period;
    using Sample = std::array<float, Inputs>;
    std::vector<Sample> capture = std::vector<Sample>(frames);
    int frame = 0;

    Probe() {
        config(0, Inputs, Outputs, 0);
    }

    // Optional uncompressed legacy fixture. Never write the user's patch or its contents.
    void checkLegacy(Module* motive) {
        const auto path = asset::user("legacy.vcv");
        if (!system::exists(path)) return;
        json_t* patch = json_load_file(path.c_str(), 0, nullptr);
        json_t* modules = json_object_get(patch, "modules");
        int passed = 0, total = 0;
        size_t i;
        json_t* original;
        json_array_foreach(modules, i, original) {
            const auto* model = json_string_value(json_object_get(original, "model"));
            const auto* plugin = json_string_value(json_object_get(original, "plugin"));
            if (!model || !plugin || std::string(model) != "Motive" || std::string(plugin) != "soccocore")
                continue;
            ++total;
            auto* data = json_object_get(original, "data");
            auto* params = json_object_get(original, "params");
            motive->paramsFromJson(params);
            motive->dataFromJson(data);
            auto* saved = motive->dataToJson();
            auto* plan = json_object_get(saved, "plan");
            bool ok = json_integer_value(json_object_get(data, "version")) == 6 &&
                      json_integer_value(json_object_get(saved, "version")) == 7 &&
                      json_integer_value(json_object_get(plan, "version")) == 4 &&
                      json_is_true(json_object_get(plan, "skeletonInferred")) &&
                      json_array_size(json_object_get(plan, "skeleton")) > 0;
            for (auto key : {"events", "written", "metricHierarchy", "gesturalHierarchy", "rngState"})
                ok &= json_equal(json_object_get(data, key), json_object_get(saved, key));
            size_t j;
            json_t* param;
            json_array_foreach(params, j, param) {
                const auto id = json_integer_value(json_object_get(param, "id"));
                ok &= id >= 0 && id < motive->getNumParams() &&
                      motive->getParam(id).getValue() == float(json_number_value(json_object_get(param, "value")));
            }
            INFO("Probe: v6 migration %s; %d events, %d parameters, %d skeleton entries",
                 ok ? "PASS" : "FAIL", int(json_array_size(json_object_get(data, "events"))),
                 int(json_array_size(params)), int(json_array_size(json_object_get(plan, "skeleton"))));
            passed += ok;
            json_decref(saved);
        }
        json_decref(patch);
        if (!total || passed != total) WARN("Legacy Motive verification failed: %d of %d", passed, total);
    }

    // Rack's headless CLI loads the patch but has no audio device to drive it.
    // Step the real graph as its master once all modules and cables are loaded.
    void run() {
        auto* host = APP->engine;
        const auto matches = [host](int id, const char* plugin, const char* model) {
            const auto* m = host->getModule(id);
            return m && m->model->plugin->slug == plugin && m->model->slug == model;
        };
        if (host->getMasterModule() || host->getNumCables() != 13 || host->getNumModules() != 4 ||
            !matches(2, "soccocore", "Motive") || !matches(3, "Fundamental", "VCO") ||
            !matches(4, "Fundamental", "VCA-1")) {
            WARN("Motive probe requires the isolated signal-test patch");
            return;
        }
        auto* motive = host->getModule(2);
        host->setMasterModule(this);
        host->setSuggestedSampleRate(rate);
        const auto inputName = [host](int id, int port) {
            return host->getModule(id)->getInputInfo(port)->getFullName();
        };
        INFO("Probe: %.0f Hz; VCO 0: %s; VCA 0: %s, 1: %s", host->getSampleRate(),
             inputName(3, 0).c_str(), inputName(4, 0).c_str(), inputName(4, 1).c_str());
        using Clock = std::chrono::steady_clock;
        std::vector<double> times;
        times.reserve(frames / 64);
        for (int start = 0; start < frames; start += 64) {
            const int t = start - lead;
            // The second start is the PLAY button; the others use the PLAY jack.
            host->setParamValue(motive, 9, t == period ? 1.f : 0.f);
            // Use the COMMIT button for the first preview, then the CV jack.
            host->setParamValue(motive, 2, start == rate / 10 ? 1.f : 0.f);
            const auto begin = Clock::now();
            host->stepBlock(64);
            times.push_back(std::chrono::duration<double, std::micro>(Clock::now() - begin).count());
        }
        host->setMasterModule(nullptr);
        if (frame != frames) {
            WARN("Motive probe captured %d of %d frames", frame, frames);
            return;
        }
        std::sort(times.begin(), times.end());
        INFO("Probe: %d frames, %d blocks of 64; p99 %.2f us, worst %.2f us",
             frame, int(times.size()), times[times.size() * 99 / 100], times.back());
        std::ofstream file(asset::user("motive-signals.f32"), std::ios::binary);
        file.write(reinterpret_cast<const char*>(capture.data()), frames * sizeof(Sample));
        file.close();
        if (!file) WARN("Could not write Motive Rack signal capture");
        checkLegacy(motive);
    }

    void process(const ProcessArgs& args) override {
        if (frame >= frames || args.sampleRate != rate) return;
        const int t = frame - lead;
        const int phase = t < 0 ? -1 : t / period;
        const int beat = t % period;
        const bool start = t >= 0 && beat < 48 && phase != 1;
        const bool commit = (phase == 4 && beat == 96) || (phase == 6 && start);
        outputs[Commit].setVoltage(commit ? 10.f : 0.f);
        outputs[Play].setVoltage(start ? 10.f : 0.f);
        const int selection = (t + 480) / period;
        outputs[Variation].setVoltage(selection == 1 ? 0.f : selection == 2 ? 10.f : -10.f);
        outputs[Density].setVoltage(t >= 0 && t < 6 * period - 4800 ? -10.f : 10.f);
        for (int channel = 0; channel < Inputs; ++channel)
            capture[frame][channel] = inputs[channel].getVoltage();
        ++frame;
    }
};

struct ProbeWidget : ModuleWidget {
    explicit ProbeWidget(Probe* probe) {
        setModule(probe);
        box.size = Vec(RACK_GRID_WIDTH * 6, RACK_GRID_HEIGHT);
        for (int i = 0; i < Probe::Inputs; ++i)
            addInput(createInput<PJ301MPort>(Vec(10, 30 + 42 * i), probe, i));
        for (int i = 0; i < Probe::Outputs; ++i)
            addOutput(createOutput<PJ301MPort>(Vec(50, 30 + 42 * i), probe, i));
        if (probe && settings::headless) probe->run();
    }
};

void init(Plugin* plugin) {
    plugin->addModel(createModel<Probe, ProbeWidget>("Probe"));
}
