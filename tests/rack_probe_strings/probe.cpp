// Standalone test plugin for Strings (R7 checks extended up to R8.2), never linked or distributed with Soccocore.
// Rack's headless CLI loads the patch but has no audio device; the probe steps the real
// engine graph itself and records Strings' outputs while driving V/OCT, GATE and gesture CV.
#include <rack.hpp>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <fstream>
#include <vector>

using namespace rack;

struct StringsProbe : Module {
    enum { Audio, Force, Velocity, Position, Inputs };
    enum { Pitch, Gate, ForceCv, VelocityCv, HumanizeCv, RosinCv, VibDepthCv, VibRateCv, InclinationCv, RangeCv, Outputs };
    static constexpr int rate = 48000;
    static constexpr int frames = 32 * rate;
    using Sample = std::array<float, Inputs>;
    std::vector<Sample> capture = std::vector<Sample>(frames);
    int frame = 0;

    StringsProbe() { config(0, Inputs, Outputs, 0); }

    // Phases (seconds): 0-2 gate at C3; 2-3 release; 3-5 legato glide C2->C3 with gate held;
    // 5-7 no gate, Force and Velocity in Replace (manual excitation); 7-8 those cables removed;
    // 8-10 finite bow with gate held at G2; 10-14 (R8) finite bow at D3 with Humanization and Rosin
    // CV swept by +-5 V sines (attenuverters at 100 %); 14-18 (R8.1) legato D3-E3-F3-G3 steps with
    // vibrato depth CV +3 V (about +-12.5 cents) and a slow rate CV; 18-22 (R8.1.1) separately
    // articulated E3-E4-E3-G#3 (1 s each, gate low for the last 100 ms, pitch changes with the gate);
    // 22-26 (R8.2) INCL in Replace rolls the bow from the C to the A string over four open strings;
    // 26-32 (R8.2) E3 with POSITION at its right end while the range CV goes from CLASS to ELEC.
    void process(const ProcessArgs& args) override {
        if (frame >= frames || args.sampleRate != rate) return;
        double t = frame / double(rate);
        double pitch = -1.;
        bool gate = t < 2. || (t >= 3. && t < 5.) || (t >= 8. && t < 18.) || (t >= 18. && t < 22. && std::fmod(t - 18., 1.) < .9) || t >= 22.05;
        if (t >= 3. && t < 5.) pitch = -2. + std::min(1., std::max(0., (t - 3.5) / 1.));
        if (t >= 8.) pitch = std::log2(98. / 261.6255653);
        if (t >= 10.) pitch = std::log2(146.83 / 261.6255653);
        if (t >= 14.) {
            const double steps[] = {146.83, 164.81, 174.61, 196.};
            pitch = std::log2(steps[std::min(3, (int)((t - 14.) / 1.))] / 261.6255653);
        }
        if (t >= 18.) pitch = std::log2(kArticulated[std::min(3, (int)(t - 18.))] / 261.6255653);
        if (t >= 22.) pitch = std::log2(97.99885899543733 / 261.6255653005986);
        if (t >= 26.) pitch = std::log2(164.81 / 261.6255653);
        outputs[Pitch].setVoltage((float)pitch);
        outputs[Gate].setVoltage(gate ? 10.f : 0.f);
        outputs[ForceCv].setVoltage(4.f);      // 4 N when Replace is active
        outputs[VelocityCv].setVoltage(1.5f);  // 0.15 m/s when Replace is active
        outputs[HumanizeCv].setVoltage(t >= 10. && t < 18. ? (float)(5. * std::sin(2. * M_PI * .7 * t)) : 0.f);
        outputs[RosinCv].setVoltage(t >= 10. && t < 14. ? (float)(5. * std::sin(2. * M_PI * .43 * t)) : 0.f);
        outputs[InclinationCv].setVoltage((float)std::min(3., std::max(0., (t - 22.3) * 3. / 3.4)));
        outputs[RangeCv].setVoltage(t < 26. ? 5.f : (float)std::min(10., std::max(0., (t - 27.) * 2.5)));   // 5 V: CONT
        outputs[VibDepthCv].setVoltage(t >= 14. && t < 18. ? 3.f : 0.f);
        outputs[VibRateCv].setVoltage(t >= 14. && t < 18. ? (float)(.5 * std::sin(2. * M_PI * .3 * t)) : 0.f);
        for (int c = 0; c < Inputs; ++c) capture[frame][c] = inputs[c].getVoltage();
        ++frame;
    }

    static constexpr double kArticulated[4] = {164.81, 329.63, 164.81, 207.65};

    // YIN fundamental (Hz) of the audio channel in [t0, t1), searched within +-1.3 octaves of `nominal`.
    static double yinHz(const std::vector<Sample>& v, double t0, double t1, double nominal) {
        int a = (int)(t0 * rate), n = (int)((t1 - t0) * rate);
        int lo = (int)(rate / (nominal * 2.5)), hi = std::min(n / 2, (int)(rate / (nominal / 2.5)));
        std::vector<double> d(hi + 2, 0.);
        double run = 0.;
        int best = -1;
        for (int tau = 1; tau <= hi + 1; ++tau) {
            double s = 0.;
            for (int i = 0; i < n - hi - 1; ++i) { double e = v[a + i][Audio] - v[a + i + tau][Audio]; s += e * e; }
            run += s;
            d[tau] = s * tau / std::max(1e-12, run);
        }
        for (int tau = std::max(2, lo); tau <= hi; ++tau)
            if (d[tau] < .15 && d[tau] <= d[tau - 1] && d[tau] <= d[tau + 1]) { best = tau; break; }
        if (best < 0) {
            best = std::max(2, lo);
            for (int tau = std::max(2, lo); tau <= hi; ++tau) if (d[tau] < d[best]) best = tau;
        }
        double den = d[best - 1] - 2. * d[best] + d[best + 1];
        double shift = std::fabs(den) > 1e-12 ? .5 * (d[best - 1] - d[best + 1]) / den : 0.;
        return rate / (best + shift);
    }

    // Level (dB) at the previous fundamental relative to the new one, Hann window [t0, t1).
    static double previousDb(const std::vector<Sample>& v, double t0, double t1, double prev, double next) {
        int a = (int)(t0 * rate), n = (int)((t1 - t0) * rate);
        double pr = 0., pi = 0., nr = 0., ni = 0.;
        for (int i = 0; i < n; ++i) {
            double w = (.5 - .5 * std::cos(2. * M_PI * i / (n - 1))) * v[a + i][Audio], t = i / double(rate);
            pr += w * std::cos(2. * M_PI * prev * t); pi -= w * std::sin(2. * M_PI * prev * t);
            nr += w * std::cos(2. * M_PI * next * t); ni -= w * std::sin(2. * M_PI * next * t);
        }
        return 10. * std::log10(std::max(1e-18, pr * pr + pi * pi) / std::max(1e-18, nr * nr + ni * ni));
    }

    static double rmsOf(const std::vector<Sample>& v, int ch, double t0, double t1) {
        int a = (int)(t0 * rate), b = (int)(t1 * rate);
        double s = 0.;
        for (int i = a; i < b; ++i) s += double(v[i][ch]) * v[i][ch];
        return std::sqrt(s / std::max(1, b - a));
    }

    void run() {
        auto* host = APP->engine;
        auto matches = [host](int id, const char* plugin, const char* model) {
            const auto* m = host->getModule(id);
            return m && m->model->plugin->slug == plugin && m->model->slug == model;
        };
        if (host->getMasterModule() || host->getNumModules() != 2 || !matches(2, "soccocore", "Strings")) {
            WARN("Strings probe requires the isolated strings-test patch");
            return;
        }
        Module* strings = host->getModule(2);
        INFO("StringsProbe: loaded %s %s; resonance attenuverter from patch = %.2f (expect -0.50); bow mode = %.0f",
             strings->model->plugin->slug.c_str(), strings->model->plugin->version.c_str(),
             host->getParamValue(strings, 19), host->getParamValue(strings, 9));
        INFO("StringsProbe: R8 params after loading a patch without them: humanize %.2f rosin %.2f width %.2f finger %.2f coupling %.2f "
             "(expect defaults 0.50 0.50 0.50 0.50 0.30)", host->getParamValue(strings, 20), host->getParamValue(strings, 21),
             host->getParamValue(strings, 24), host->getParamValue(strings, 25), host->getParamValue(strings, 26));
        INFO("StringsProbe: R8.1 params after loading a patch without them: vib depth %.2f rate %.3f intonation %.2f "
             "adaptation %.2f adapt-instrument %.0f vib mode %.0f portamento %.2f pitch mode %.0f "
             "(expect 0.00 0.431 0.50 0.35 0 0 0.00 0)", host->getParamValue(strings, 27), host->getParamValue(strings, 28),
             host->getParamValue(strings, 31), host->getParamValue(strings, 32), host->getParamValue(strings, 33),
             host->getParamValue(strings, 34), host->getParamValue(strings, 38), host->getParamValue(strings, 39));
        INFO("StringsProbe: R8.2 after loading a patch from before R8.2: range switch %.0f (expect 1 = CONT), stiffness override %.0f, "
             "string %.0f, tuning %.0f, sympathetic %.2f, group ranges %.0f %.0f (expect 0 0 0 0.50 0 0)", host->getParamValue(strings, 40),
             host->getParamValue(strings, 65), host->getParamValue(strings, 45), host->getParamValue(strings, 46), host->getParamValue(strings, 51),
             host->getParamValue(strings, 53), host->getParamValue(strings, 54));
        // Knob, CV amount and range override of every ranged parameter, as the module holds them now.
        struct { const char* name; int knob, amount; } ranged[] = {
            {"force", 0, 13}, {"velocity", 1, 14}, {"position", 2, 15}, {"inclination", 41, 43}, {"human", 20, 22}, {"vibrato depth", 27, 29},
            {"vibrato rate", 28, 30}, {"bow width", 24, -1}, {"intonation", 31, -1}, {"portamento", 38, -1}, {"stiffness", 3, 16}, {"damping", 4, 17},
            {"size", 5, 18}, {"resonance", 6, 19}, {"rosin", 21, 23}, {"coupling", 26, -1}, {"sympathetic", 51, -1}, {"bridge curve", 52, -1}};
        for (int p = 0; p < 18; ++p)
            INFO("StringsProbe: loaded %-14s knob %+.4f amount %+.2f override %.0f", ranged[p].name, host->getParamValue(strings, ranged[p].knob),
                 ranged[p].amount < 0 ? 0.f : host->getParamValue(strings, ranged[p].amount), host->getParamValue(strings, 55 + p));
        host->setParamValue(strings, 22, 1.f);   // Humanization CV attenuverter
        host->setParamValue(strings, 23, 1.f);   // Rosin CV attenuverter
        host->setMasterModule(this);
        host->setSuggestedSampleRate(rate);
        using Clock = std::chrono::steady_clock;
        std::vector<double> times;
        for (int start = 0; start < frames; start += 64) {
            double t = start / double(rate);
            // Replace mode for force (param 10) and velocity (11) during 5-8 s.
            float replace = t >= 5. && t < 8. ? 1.f : 0.f;
            host->setParamValue(strings, 10, replace);
            host->setParamValue(strings, 11, replace);
            host->setParamValue(strings, 9, t >= 8. && t < 14. ? 1.f : 0.f);   // finite bow 8-14 s
            host->setParamValue(strings, 42, t >= 22. && t < 26. ? 1.f : 0.f);  // INCL in Replace
            host->setParamValue(strings, 2, t >= 26. ? 1.f : 0.f);              // POSITION at the bridge end
            if (start == 7 * rate) {
                for (int64_t id : {3, 4}) {
                    engine::Cable* cable = host->getCable(id);
                    if (cable) { host->removeCable(cable); delete cable; }
                }
            }
            auto begin = Clock::now();
            host->stepBlock(64);
            times.push_back(std::chrono::duration<double, std::micro>(Clock::now() - begin).count());
        }
        host->setMasterModule(nullptr);
        if (frame != frames) {
            WARN("Strings probe captured %d of %d frames", frame, frames);
            return;
        }
        int nonfinite = 0;
        float peak = 0.f;
        for (auto& s : capture)
            for (float x : s) { if (!std::isfinite(x)) ++nonfinite; else peak = std::max(peak, std::fabs(x)); }
        // The slowest blocks and when they happened: the same moments in every run would mean the module.
        std::vector<std::pair<double, double>> slow;
        for (size_t i = 0; i < times.size(); ++i) slow.push_back({times[i], i * 64. / rate});
        std::partial_sort(slow.begin(), slow.begin() + 5, slow.end(), [](const std::pair<double, double>& a, const std::pair<double, double>& b) { return a.first > b.first; });
        INFO("StringsProbe: slowest blocks: %.0f us at %.3f s, %.0f us at %.3f s, %.0f us at %.3f s, %.0f us at %.3f s, %.0f us at %.3f s", slow[0].first, slow[0].second,
             slow[1].first, slow[1].second, slow[2].first, slow[2].second, slow[3].first, slow[3].second, slow[4].first, slow[4].second);
        std::sort(times.begin(), times.end());
        INFO("StringsProbe: %d frames; p50 %.2f us, p99 %.2f us, worst %.2f us per 64-frame block (budget %.0f us)",
             frame, times[times.size() / 2], times[times.size() * 99 / 100], times.back(), 64e6 / rate);
        INFO("StringsProbe: nonfinite %d, peak %.3f V", nonfinite, peak);
        const char* names[] = {"note C3", "release", "legato glide", "replace no gate", "cables removed", "finite bow G2",
                               "R8 human+rosin CV", "R8.1 legato+vibrato", "R8.1.1 articulated",
                               "R8.2 INCL on C", "R8.2 INCL on A", "R8.2 pos, CLASS", "R8.2 pos, ELEC"};
        const double edges[][2] = {{.5, 2.}, {2.3, 3.}, {3.6, 5.}, {5.5, 7.}, {7.5, 8.}, {8.5, 10.}, {10.5, 14.}, {14.3, 18.},
                                   {18., 22.}, {22.4, 22.8}, {25.3, 26.}, {26.5, 27.}, {31.2, 32.}};
        for (int k = 1; k < 4; ++k) {
            double rise = 18. + k, to = kArticulated[k];
            INFO("StringsProbe: articulated note %d (%.2f Hz after %.2f Hz): previous fundamental %+.1f dB re new at 5-45 ms; sounding "
                 "%+.1f c at 60-160 ms, %+.1f c at 160-300 ms", k, to, kArticulated[k - 1],
                 previousDb(capture, rise + .005, rise + .045, kArticulated[k - 1], to),
                 1200. * std::log2(yinHz(capture, rise + .06, rise + .16, to) / to),
                 1200. * std::log2(yinHz(capture, rise + .16, rise + .30, to) / to));
        }
        for (int p = 0; p < 13; ++p)
            INFO("StringsProbe: phase %-16s audio rms %.3f V, force %.2f V, velocity %.2f V, position %.2f V", names[p],
                 rmsOf(capture, Audio, edges[p][0], edges[p][1]), rmsOf(capture, Force, edges[p][0], edges[p][1]),
                 rmsOf(capture, Velocity, edges[p][0], edges[p][1]), rmsOf(capture, Position, edges[p][0], edges[p][1]));
        std::ofstream file(asset::user("strings-signals.f32"), std::ios::binary);
        file.write(reinterpret_cast<const char*>(capture.data()), frames * sizeof(Sample));
        if (!file) WARN("Could not write Strings capture");
    }
};

constexpr double StringsProbe::kArticulated[4];

struct StringsProbeWidget : ModuleWidget {
    explicit StringsProbeWidget(StringsProbe* probe) {
        setModule(probe);
        box.size = Vec(RACK_GRID_WIDTH * 6, RACK_GRID_HEIGHT);
        for (int i = 0; i < StringsProbe::Inputs; ++i)
            addInput(createInput<PJ301MPort>(Vec(10, 30 + 42 * i), probe, i));
        for (int i = 0; i < StringsProbe::Outputs; ++i)
            addOutput(createOutput<PJ301MPort>(Vec(50, 30 + 42 * i), probe, i));
        if (probe && settings::headless) probe->run();
    }
};

// Live views for Rack's -t option (screenshots of every model): a real Strings module that has played
// for a while, with its display clicked to the tab or page to inspect.
struct StringsView : ModuleWidget {
    struct Scene { double hz; float inclination, position; int range, tab, page, override1, override2; };
    static Scene scene(int k) {
        static const Scene scenes[] = {
            {164.81, 0.f, 0.f, 0, 0, 0, -1, -1},      // E3 in CLASS
            {164.81, .48f, .5f, 1, 0, 0, -1, -1},     // E3 with the open A, near the bridge, CONT
            {146.83, 0.f, 0.f, 0, 2, 0, -1, -1},
            {146.83, 0.f, 0.f, 1, 2, 0, 0, 2}};       // CONT with a CLASS performer group and ELEC stiffness
        if (k < 4) return scenes[k];
        return {146.83, 0.f, 0.f, 1, 1, k - 4, -1, -1};   // ADV pages
    }    ModuleWidget* inner = nullptr;
    // Rack would ask its engine to remove a module the engine never had: leave it (this process ends).
    ~StringsView() override { if (inner) removeChild(inner); }
    explicit StringsView(int k) {
        box.size = Vec(RACK_GRID_WIDTH * 16, RACK_GRID_HEIGHT);
        Model* model = plugin::getModel("soccocore", "Strings");
        if (!model) return;
        const Scene s = scene(k);
        Module* m = model->createModule();
        auto param = [&](const char* name, float v) {   // by name, so the views survive new parameters
            for (size_t i = 0; i < m->paramQuantities.size(); ++i)
                if (m->paramQuantities[i] && m->paramQuantities[i]->name.rfind(name, 0) == 0) { m->params[i].setValue(v); return; }
            WARN("StringsView: no parameter named %s", name);
        };
        param("Operating range", (float)s.range);
        param("Bow inclination", s.inclination);
        param("Bow position", s.position);
        param("Bow length", 1.f);
        if (s.override1 >= 0) param("Performance range", (float)(s.override1 + 1));
        if (s.override2 >= 0) param("String stiffness range", (float)(s.override2 + 1));
        for (int i : {0, 1}) m->inputs[i].channels = 1;
        m->inputs[0].setVoltage((float)std::log2(s.hz / 261.6255653));
        m->inputs[1].setVoltage(10.f);
        Module::ProcessArgs args;
        args.sampleRate = 48000.f;
        args.sampleTime = 1.f / 48000.f;
        for (int i = 0; i < 48000 * 3; ++i) { args.frame = i; m->process(args); }
        ModuleWidget* w = inner = model->createModuleWidget(m);
        addChild(w);
        for (widget::Widget* c : w->children) {
            if (std::string(typeid(*c).name()).find("StringsDisplay") == std::string::npos) continue;
            auto click = [&](float x, float y) {
                widget::EventContext context;
                widget::Widget::ButtonEvent e;
                e.context = &context;
                e.pos = Vec(x, y);
                e.button = GLFW_MOUSE_BUTTON_LEFT;
                e.action = GLFW_PRESS;
                c->onButton(e);
            };
            click(c->box.size.x * (s.tab + .5f) / 3.f, 8.f);
            for (int p = 0; p < s.page; ++p) click(c->box.size.x * .9f, 30.f);
        }
    }
};
template <int K> struct StringsViewOf : StringsView { explicit StringsViewOf(Module*) : StringsView(K) {} };
template <int K> void addView(Plugin* plugin) {
    static const char* names[] = {"ViewString", "ViewDouble", "ViewRange", "ViewRangeMix", "ViewAdv01", "ViewAdv02", "ViewAdv03", "ViewAdv04",
                                  "ViewAdv05", "ViewAdv06", "ViewAdv07", "ViewAdv08", "ViewAdv09", "ViewAdv10"};
    plugin->addModel(createModel<Module, StringsViewOf<K>>(names[K]));
}

void init(Plugin* plugin) {
    plugin->addModel(createModel<StringsProbe, StringsProbeWidget>("Probe"));
    addView<0>(plugin); addView<1>(plugin); addView<2>(plugin); addView<3>(plugin); addView<4>(plugin);
    addView<5>(plugin); addView<6>(plugin); addView<7>(plugin); addView<8>(plugin); addView<9>(plugin);
    addView<10>(plugin); addView<11>(plugin); addView<12>(plugin); addView<13>(plugin);
}