#include "../src/MotiveRack.cpp"
#include "motive_rest_fixture.hpp"

#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <memory>

rack::plugin::Plugin* pluginInstance = nullptr;

struct Harness {
    std::unique_ptr<Motive> owned{new Motive};
    Motive& module = *owned;
    rack::engine::Module::ProcessArgs args;

    Harness() {
        module.engine.rng.state = 12345;
        module.previewEngine.rng.state = 67890;
        args.sampleRate = 48000.f;
        args.sampleTime = 1.f / args.sampleRate;
        for (auto& input : module.inputs)
            input.channels = 1;
        module.inputs[Motive::VARIATION_CV_INPUT].setVoltage(-10.f);
        module.inputs[Motive::DENSITY_CV_INPUT].setVoltage(-10.f);
        module.process(args);
    }

    void start() {
        module.inputs[Motive::START_INPUT].setVoltage(0.f);
        module.process(args);
        module.inputs[Motive::START_INPUT].setVoltage(10.f);
        module.process(args);
    }

    void commitRichPreview() {
        module.inputs[Motive::LENGTH_CV_INPUT].setVoltage(8.f);
        module.inputs[Motive::DENSITY_CV_INPUT].setVoltage(6.f);
        module.inputs[Motive::COMPLEXITY_CV_INPUT].setVoltage(8.f);
        module.inputs[Motive::RANGE_CV_INPUT].setVoltage(7.f);
        module.inputs[Motive::MODE_CV_INPUT].setVoltage(5.f);
        module.inputs[Motive::RESET_INPUT].setVoltage(10.f);
        module.process(args);
        module.inputs[Motive::RESET_INPUT].setVoltage(0.f);
        module.process(args);
        assert(module.engine.base.plan.groups > 1);
        assert(motive::validPlan(module.engine.base));
    }
};

static void checkPitchOutput() {
    Harness h;
    h.module.inputs[Motive::BPM_CV_INPUT].channels = 0;
    auto& score = h.module.engine.base;
    score = motive::Score{};
    score.mode = 4;
    score.settings.mode = 4;
    score.count = 4;
    const int degrees[] = {0, 2, -1, 3};
    for (int i = 0; i < score.count; ++i) {
        auto& event = score.events[i];
        event.onset = i;
        event.span = 1.;
        event.available = 1.;
        event.duration = .5;
        event.degree = degrees[i];
        event.accent = .7;
    }
    assert(motive::validScore(score));
    h.module.engine.commit(score);
    for (int i = 0; i < score.count; ++i) {
        auto& event = score.interpretation.events[i];
        event.onset = score.events[i].onset;
        event.articulation = motive::Articulation::Legato;
        event.gapSeconds = event.gapFraction = 0.f;
    }
    h.start();
    for (int sample = 0; sample < 96000; ++sample) {
        if (sample > 0)
            h.module.process(h.args);
        int event = sample / 24000;
        double expected = motive::modePitch(4, degrees[event]);
        assert(std::abs(h.module.outputs[Motive::PITCH_OUTPUT].getVoltage() - expected) < 1e-6);
        assert(h.module.outputs[Motive::GATE_OUTPUT].getVoltage() == 10.f);
        if (sample % 24000 == 0)
            assert(h.module.outputs[Motive::TRIG_OUTPUT].getVoltage() == 10.f);
        assert(h.module.engine.playing);
    }
    h.module.process(h.args);
    assert(!h.module.engine.playing);
    assert(h.module.outputs[Motive::GATE_OUTPUT].getVoltage() == 0.f);
    assert(h.module.outputs[Motive::UNUSED_EOC_OUTPUT].getVoltage() == 0.f);
}

static void checkSimultaneousDensityStress() {
    Harness h;
    h.module.inputs[Motive::LENGTH_CV_INPUT].setVoltage(10.f);
    h.module.inputs[Motive::COMPLEXITY_CV_INPUT].setVoltage(10.f);
    h.module.inputs[Motive::VARIATION_CV_INPUT].setVoltage(-10.f);
    std::vector<double> timings, following;
    double total = 0., followingTotal = 0.;
    for (int i = 0; i < 128; ++i) {
        h.module.inputs[Motive::RESET_INPUT].setVoltage(0.f);
        h.module.inputs[Motive::START_INPUT].setVoltage(0.f);
        // R6.1: the sample after COMMIT composes the new NEXT.
        const bool composing = h.module.nextPending;
        const auto before = std::chrono::steady_clock::now();
        h.module.process(h.args);
        const double next = std::chrono::duration<double, std::micro>(
            std::chrono::steady_clock::now() - before).count();
        if (composing) {
            assert(!h.module.nextPending);
            if (i > 0)
                assert(h.module.engine.playing && h.module.engine.performance == h.module.engine.base);
            following.push_back(next);
            followingTotal += next;
        }
        h.module.inputs[Motive::DENSITY_CV_INPUT].setVoltage(float((i * 13) % 21 - 10));
        h.module.inputs[Motive::RESET_INPUT].setVoltage(10.f);
        h.module.inputs[Motive::START_INPUT].setVoltage(10.f);
        const auto start = std::chrono::steady_clock::now();
        h.module.process(h.args);
        const double elapsed = std::chrono::duration<double, std::micro>(
            std::chrono::steady_clock::now() - start).count();
        timings.push_back(elapsed);
        total += elapsed;
        assert(h.module.engine.noteOn && h.module.engine.playing);
        assert(h.module.engine.base == h.module.previewEngine.base);
        assert(h.module.engine.performance == h.module.engine.base);
        assert(motive::validScore(h.module.engine.base));
    }
    std::sort(timings.begin(), timings.end());
    std::printf("Simultaneous Density/COMMIT/PLAY process mean %.1f us, p50 %.1f us, p95 %.1f us, "
                "p99 %.1f us, worst %.1f us\n",
                total / timings.size(), timings[63], timings[120], timings[125], timings.back());
    std::sort(following.begin(), following.end());
    const std::size_t n = following.size();
    assert(n >= 127);
    std::printf("Following sample (new NEXT, playing) mean %.1f us, p50 %.1f us, p95 %.1f us, "
                "p99 %.1f us, worst %.1f us\n", followingTotal / n, following[n / 2],
                following[n * 95 / 100], following[n * 99 / 100], following.back());
}

// R6.1 section 4: CURRENT/NEXT workflow.
static void checkCommitWorkflow() {
    Harness h;
    h.module.inputs[Motive::DENSITY_CV_INPUT].setVoltage(3.f);
    h.module.inputs[Motive::LENGTH_CV_INPUT].setVoltage(2.f);
    h.module.inputs[Motive::RESET_INPUT].setVoltage(10.f);
    h.module.process(h.args);
    assert(h.module.initialized && h.module.nextPending && !h.module.engine.playing);
    assert(h.module.engine.base.settings.density == 3.);
    h.module.inputs[Motive::RESET_INPUT].setVoltage(0.f);
    h.module.process(h.args);
    assert(!h.module.nextPending);
    typedef std::unique_ptr<motive::Score> Owned;
    auto copy = [](const motive::Score& s) { return Owned(new motive::Score(s)); };
    Owned current = copy(h.module.engine.base), next = copy(h.module.previewEngine.base);
    assert(!(*current == *next) && current->settings == next->settings);  // A | B

    std::vector<double> commitTimes, nextTimes;
    auto timed = [&](std::vector<double>& out) {
        const auto before = std::chrono::steady_clock::now();
        h.module.process(h.args);
        out.push_back(std::chrono::duration<double, std::micro>(
            std::chrono::steady_clock::now() - before).count());
    };
    auto release = [&]() {
        h.module.inputs[Motive::RESET_INPUT].setVoltage(0.f);
        h.module.inputs[Motive::START_INPUT].setVoltage(0.f);
        h.module.params[Motive::RESET_PARAM].setValue(0.f);
        if (h.module.nextPending) timed(nextTimes);
        else h.module.process(h.args);
    };
    auto commit = [&](bool button, bool play) {
        const std::uint32_t playbackRng = h.module.engine.rng.state;
        if (button) h.module.params[Motive::RESET_PARAM].setValue(1.f);
        else h.module.inputs[Motive::RESET_INPUT].setVoltage(10.f);
        if (play) h.module.inputs[Motive::START_INPUT].setVoltage(10.f);
        timed(commitTimes);
        // The displayed NEXT becomes CURRENT exactly; COMMIT alone never starts playback.
        assert(h.module.engine.base == *next);
        assert(h.module.engine.playing == play);
        if (play) assert(h.module.engine.performance == *next && h.module.engine.noteOn);
        release();
        // A fresh NEXT is composed without touching CURRENT, the performance or its RNG.
        assert(!h.module.nextPending && h.module.engine.base == *next);
        assert(!(h.module.previewEngine.base == *next));
        assert(h.module.previewEngine.base.settings == next->settings);
        if (play) assert(h.module.engine.performance == *next && h.module.engine.playing);
        assert(h.module.engine.rng.state == playbackRng);
        *current = *next;
        *next = h.module.previewEngine.base;
    };
    for (int i = 0; i < 2; ++i) {  // PLAY, PLAY: A | B, plays A
        h.start();
        assert(h.module.engine.performance == *current && h.module.previewEngine.base == *next);
    }
    release();
    commit(false, false);           // COMMIT: B | C
    h.start();                      // PLAY: plays B
    assert(h.module.engine.performance == *current && h.module.previewEngine.base == *next);
    release();
    commit(true, false);            // COMMIT (button): C | D
    commit(false, true);            // COMMIT + PLAY: D | E, plays D

    // Rapid successive commits with constant controls keep producing new compositions.
    int distinct = 0;
    for (int i = 0; i < 40; ++i) {
        const Owned previous = copy(*current);
        commit(i % 2 == 0, i % 3 == 0);
        distinct += !(*current == *previous);
    }
    assert(distinct >= 38);
    {
        // Commit samples here have unchanged controls (no recomposition); a third include PLAY.
        auto report = [](const char* label, std::vector<double> v) {
            std::sort(v.begin(), v.end());
            double sum = 0.;
            for (double x : v) sum += x;
            std::printf("%s: %zu samples, mean %.1f us, p50 %.1f us, worst %.1f us\n", label, v.size(),
                        sum / v.size(), v[v.size() / 2], v.back());
        };
        report("COMMIT sample (unchanged controls)", commitTimes);
        report("Following sample (composes NEXT)", nextTimes);
    }

    // Changing the composition settings after COMMIT changes NEXT only.
    h.module.inputs[Motive::COMPLEXITY_CV_INPUT].setVoltage(7.f);
    for (int i = 0; i < 1000; ++i) h.module.process(h.args);
    assert(h.module.engine.base == *current);
    assert(h.module.previewEngine.base.settings.complexity == 7.);
    *next = h.module.previewEngine.base;

    // COMMIT under continuous modulation samples the controls once (sample-and-hold).
    for (int i = 0; i < 60; ++i) {
        for (int k = 0; k < 37; ++k) {
            h.module.inputs[Motive::DENSITY_CV_INPUT].setVoltage(std::sin(.01f * (i * 37 + k)) * 9.f);
            h.module.process(h.args);
        }
        const motive::Settings sampled = h.module.sampledSettings();
        h.module.inputs[Motive::RESET_INPUT].setVoltage(10.f);
        h.module.process(h.args);
        assert(h.module.engine.base.settings.density == sampled.density);
        assert(h.module.engine.base == h.module.previewEngine.base && h.module.nextPending);
        h.module.inputs[Motive::RESET_INPUT].setVoltage(0.f);
        h.module.process(h.args);
        assert(!h.module.nextPending && !(h.module.engine.base == h.module.previewEngine.base));
    }

    // Save and reload keep CURRENT exactly; the reloaded module composes its own NEXT.
    *current = h.module.engine.base;
    h.module.publishSnapshot();
    json_t* saved = h.module.dataToJson();
    Harness restored;
    restored.module.dataFromJson(saved);
    json_decref(saved);
    assert(restored.module.engine.base == *current);
    for (int i = 0; i < 1000; ++i) restored.module.process(restored.args);
    assert(restored.module.engine.base == *current && !restored.module.engine.playing);
}

static void measureDensePreview() {
    Harness h;
    auto& module = h.module;
    module.inputs[Motive::LENGTH_CV_INPUT].setVoltage(10.f);
    module.inputs[Motive::DENSITY_CV_INPUT].setVoltage(10.f);
    std::array<double, 128> timings{};
    double total = 0.;
    for (std::size_t i = 0; i < timings.size(); ++i) {
        module.inputs[Motive::COMPLEXITY_CV_INPUT].setVoltage(i % 2 ? 10.f : 9.f);
        const auto start = std::chrono::steady_clock::now();
        const bool changed = module.updatePreview();
        timings[i] = std::chrono::duration<double, std::micro>(
            std::chrono::steady_clock::now() - start).count();
        total += timings[i];
        assert(changed && module.previewEngine.base.count == 64);
    }
    std::sort(timings.begin(), timings.end());
    std::printf("Dense 16-beat preview mean %.1f us, p50 %.1f us, p95 %.1f us, "
                "p99 %.1f us, worst %.1f us\n",
                total / timings.size(), timings[63], timings[120], timings[125], timings.back());
}

static void checkDynamicsOutput() {
    Harness h;
    assert(h.module.outputs[Motive::ACCENT_OUTPUT].getVoltage() == 5.f);
    h.module.inputs[Motive::BPM_CV_INPUT].setVoltage(10.f);
    h.start();
    float previous = h.module.outputs[Motive::ACCENT_OUTPUT].getVoltage();
    assert(previous == 5.f);
    for (int i = 0; i < 24000 && h.module.engine.playing; ++i) {
        h.module.process(h.args);
        float current = h.module.outputs[Motive::ACCENT_OUTPUT].getVoltage();
        assert(std::isfinite(current) && current >= 2.f && current <= 10.f);
        assert(std::abs(current - previous) < .01f);
        previous = current;
    }
    assert(!h.module.engine.playing);
    for (int i = 0; i < 100; ++i) {
        h.module.process(h.args);
        assert(h.module.outputs[Motive::ACCENT_OUTPUT].getVoltage() == previous);
    }
}

static void checkVelocityOutput() {
    Harness h;
    assert(std::abs(h.module.outputs[Motive::VELOCITY_OUTPUT].getVoltage() -
                    700.f / 127.f) < 1e-5f);
    motive::Score score;
    score.count = 4;
    for (int i = 0; i < score.count; ++i) {
        auto& event = score.events[i];
        event.onset = i;
        event.span = event.available = event.duration = 1.;
        event.degree = i < 2 ? 0 : i;
    }
    h.module.engine.commit(score);
    auto& base = h.module.engine.base;
    for (int i = 0; i < base.expression.motiveCount; ++i)
        base.expression.motive[i].value = base.expression.motive[i].slope = 0.f;
    for (int i = 0; i < base.expression.gestureCount; ++i)
        base.expression.gesture[i].value = base.expression.gesture[i].slope = 0.f;
    const motive::Emphasis emphasis[] = {motive::Emphasis::None, motive::Emphasis::Accent,
                                         motive::Emphasis::Marcato, motive::Emphasis::Withdrawal};
    for (int i = 0; i < base.count; ++i) {
        base.expression.accents[i].emphasis = emphasis[i];
        base.interpretation.events[i].importance = .4f;
        base.interpretation.events[i].onset = i;
        base.interpretation.events[i].articulation = motive::Articulation::Rearticulated;
        base.interpretation.events[i].gapSeconds = .02f;
        base.interpretation.events[i].gapFraction = .1f;
    }
    assert(motive::validExpression(base) && motive::validPerformance(base));
    const float expected[] = {70.f, 87.f, 108.f, 54.f};
    h.start();
    int note = 0;
    float held = h.module.outputs[Motive::VELOCITY_OUTPUT].getVoltage();
    assert(std::abs(held - 10.f * expected[0] / 127.f) < 1e-5f);
    while (h.module.engine.playing) {
        h.module.process(h.args);
        float velocity = h.module.outputs[Motive::VELOCITY_OUTPUT].getVoltage();
        if (h.module.engine.noteOn) {
            ++note;
            assert(note < 4 && h.module.outputs[Motive::GATE_OUTPUT].getVoltage() == 10.f);
            assert(h.module.outputs[Motive::TRIG_OUTPUT].getVoltage() == 10.f);
            assert(std::abs(velocity - 10.f * expected[note] / 127.f) < 1e-5f);
            held = velocity;
        }
        else
            assert(velocity == held);
    }
    assert(note == 3);
}

static void checkAdvancedSettings() {
    Harness h;
    h.commitRichPreview();
    const motive::Score base = h.module.engine.base;
    const motive::Score preview = h.module.previewEngine.base;
    const auto rng = h.module.engine.rng.state;
    const auto previewRng = h.module.previewEngine.rng.state;
    h.module.params[Motive::GATE_SEPARATION_PARAM].setValue(1.5f);
    h.module.params[Motive::VELOCITY_CENTER_PARAM].setValue(42.f);
    h.module.params[Motive::VELOCITY_DEPTH_PARAM].setValue(0.f);
    h.module.params[Motive::DYNAMICS_DEPTH_PARAM].setValue(0.f);
    h.module.params[Motive::RUBATO_PARAM].setValue(0.f);
    for (int i = 0; i < 1000; ++i) h.module.process(h.args);
    assert(h.module.engine.base == base && h.module.previewEngine.base == preview);
    assert(h.module.engine.rng.state == rng && h.module.previewEngine.rng.state == previewRng);
    h.start();
    assert(std::abs(h.module.outputs[Motive::VELOCITY_OUTPUT].getVoltage() -
                    420.f / 127.f) < 1e-5f);
    assert(h.module.engine.base == base);

    h.module.params[Motive::CONNECTEDNESS_PARAM].setValue(.2f);
    h.module.params[Motive::ACCENT_FREQUENCY_PARAM].setValue(0.f);
    for (int i = 0; i < 1000; ++i) h.module.process(h.args);
    assert(h.module.engine.base == base);
    assert(std::abs(h.module.previewEngine.base.settings.character.connectedness - .2) < 1e-6);
    for (int i = 0; i < h.module.previewEngine.base.count; ++i)
        assert(h.module.previewEngine.base.expression.accents[i].emphasis == motive::Emphasis::None);
    const motive::Score newPreview = h.module.previewEngine.base;
    h.module.inputs[Motive::RESET_INPUT].setVoltage(10.f);
    h.module.process(h.args);
    assert(h.module.engine.base == newPreview);
    json_t* saved = h.module.dataToJson();
    Harness restored;
    restored.module.dataFromJson(saved);
    assert(restored.module.engine.base == newPreview);
    json_decref(saved);
}

static void checkBpmPrecision() {
    struct DisplayQuantity : Motive::BpmQuantity {
        float getValue() override {
            return getParam()->getValue();
        }
    };
    Harness h;
    h.module.inputs[Motive::BPM_CV_INPUT].channels = 0;
    DisplayQuantity quantity;
    quantity.module = &h.module;
    quantity.paramId = Motive::BPM_PARAM;
    h.module.params[Motive::BPM_PARAM].setValue(123.75f);
    assert(h.module.tempo() == 124.f);
    assert(quantity.getDisplayValue() == 124.f);
    assert(quantity.getDisplayValueString() == "124");

    h.module.inputs[Motive::BPM_CV_INPUT].channels = 1;
    h.module.inputs[Motive::BPM_CV_INPUT].setVoltage(1.25f);
    assert(h.module.tempo() == 73.f);
    // R6.1: the R6 mapping is unchanged from 0 to 10 V and continues below 0 V to 1 BPM.
    const float volts[] = {0.f, 5.f, 10.f, 12.f, -.1f, -.28f, -.3f, -5.f};
    const float bpm[] = {15.f, 248.f, 480.f, 480.f, 10.f, 2.f, 1.f, 1.f};
    for (int i = 0; i < 8; ++i) {
        h.module.inputs[Motive::BPM_CV_INPUT].setVoltage(volts[i]);
        assert(h.module.tempo() == bpm[i]);
    }
    h.module.inputs[Motive::BPM_CV_INPUT].channels = 0;
    h.module.params[Motive::BPM_PARAM].setValue(123.25f);
    assert(h.module.tempo() == 123.f && quantity.getDisplayValueString() == "123");
    // Knob range 1-480 with a 120 BPM default; values saved by R6 are unchanged.
    auto* configured = h.module.getParamQuantity(Motive::BPM_PARAM);
    assert(configured->getMinValue() == 1.f && configured->getMaxValue() == 480.f &&
           configured->getDefaultValue() == 120.f && configured->snapEnabled);
    for (float value : {1.f, 2.f, 14.f, 15.f, 480.f}) {
        h.module.params[Motive::BPM_PARAM].setValue(value);
        assert(h.module.tempo() == value);
    }
}

static void checkComplexityControl() {
    Harness h;
    for (float value : {-10.f, -9.f, -7.f, -5.f, -3.f, 0.f, 10.f}) {
        h.module.inputs[Motive::COMPLEXITY_CV_INPUT].channels = 0;
        h.module.params[Motive::COMPLEXITY_PARAM].setValue(value);
        motive::Settings knob = h.module.sampledSettings();
        h.module.inputs[Motive::COMPLEXITY_CV_INPUT].channels = 1;
        h.module.inputs[Motive::COMPLEXITY_CV_INPUT].setVoltage(value);
        h.module.params[Motive::COMPLEXITY_PARAM].setValue(-value);
        motive::Settings cv = h.module.sampledSettings();
        assert(knob.complexity == value && cv == knob);
        motive::Engine fromKnob(7654), fromCv(7654);
        fromKnob.reset(knob);
        fromCv.reset(cv);
        assert(fromKnob.base == fromCv.base);
    }
}

static void checkSavedArticulationMigration() {
    Harness h;
    motive::Score expected = h.module.engine.base;
    json_t* data = h.module.dataToJson();
    json_object_set_new(data, "version", json_integer(2));
    json_object_del(data, "plan");
    const auto& c = expected.settings.character;
    json_t* legacyCharacter = json_array();
    for (double value : {c.connectedness, c.accentFrequency, c.punctuation,
                         c.articulationContrast, c.consistency, c.harmonicSensitivity})
        json_array_append_new(legacyCharacter, json_real(value));
    json_object_set_new(data, "character", legacyCharacter);
    json_t* events = json_object_get(data, "events");
    for (int i = 0; i < expected.count; ++i) {
        json_t* event = json_array_get(events, i);
        auto& e = expected.events[i];
        json_object_set_new(event, "available", json_real(e.span * .5));
        json_object_set_new(event, "duration", json_real(e.span * .25));
    }
    // Legacy articulations now match the written full-span duration.
    expected.plan = motive::MotivePlan{};
    motive::inferPlan(expected);
    assert(motive::buildMelodicSkeleton(expected, true));
    expected.settings.character.metricAttachment = .6;
    expected.settings.character.space = .3;
    assert(motive::buildMetricStructure(expected, true));
    assert(motive::buildGesturalStructure(expected, true));
    expected.interpretation = motive::PerformancePlan{};
    motive::Rng reconstruction;
    motive::generatePerformance(expected, reconstruction);
    reconstruction = motive::Rng{};
    motive::generateExpression(expected, reconstruction);
    Harness restored;
    restored.module.dataFromJson(data);
    json_decref(data);
    assert(restored.module.initialized);
    assert(restored.module.engine.base.plan.inferred && motive::validPlan(restored.module.engine.base));
    assert(restored.module.engine.base == expected);
    assert(restored.module.engine.performance == expected);
    assert(restored.module.engine.rng.state == h.module.engine.rng.state);
    auto snapshot = restored.module.snapshots.read();
    assert(snapshot.base == expected && snapshot.performance == expected);
    restored.module.inputs[Motive::BPM_CV_INPUT].setVoltage(10.f);
    restored.start();
    assert(restored.module.engine.performance == expected);
    for (int i = 0; i < 6000; ++i) {
        assert(restored.module.outputs[Motive::GATE_OUTPUT].getVoltage() == 10.f);
        restored.module.process(restored.args);
    }
    assert(!restored.module.engine.playing);
}

static void checkPlanPersistence() {
    Harness h;
    h.commitRichPreview();
    const auto& base = h.module.engine.base;
    assert(!base.plan.inferred);
    assert(motive::validMelodicSkeleton(base) && !base.plan.skeletonInferred);
    h.module.inputs[Motive::VARIATION_CV_INPUT].setVoltage(10.f);
    h.start();
    assert(!(h.module.engine.performance == base));
    json_t* data = h.module.dataToJson();
    Harness restored;
    restored.module.dataFromJson(data);
    assert(restored.module.initialized && !restored.module.engine.playing);
    assert(restored.module.engine.base == base && restored.module.engine.base.plan == base.plan);
    assert(restored.module.engine.rng.state == h.module.engine.rng.state);
    restored.start();
    assert(restored.module.engine.performance == base);

    json_t* oldRhythm = json_deep_copy(data);
    json_t* oldPlan = json_object_get(oldRhythm, "plan");
    json_object_set_new(oldPlan, "version", json_integer(1));
    json_object_del(oldPlan, "rhythm");
    restored.module.dataFromJson(oldRhythm);
    assert(restored.module.initialized && restored.module.engine.base.events == base.events);
    auto inferredRhythm = restored.module.engine.base.plan.rhythm;
    assert(motive::validMelodicSkeleton(restored.module.engine.base));
    assert(restored.module.engine.base.plan.skeletonInferred);
    restored.module.dataFromJson(oldRhythm);
    assert(restored.module.engine.base.plan.rhythm.character == inferredRhythm.character);
    assert(restored.module.engine.base.plan.rhythm.hierarchy == inferredRhythm.hierarchy);
    assert(restored.module.engine.base.plan.skeleton == base.plan.skeleton);
    json_decref(oldRhythm);

    json_t* old = json_deep_copy(data);
    json_object_set_new(old, "version", json_integer(3));
    json_object_del(old, "expression");
    json_object_del(old, "performance");
    json_object_del(old, "written");
    json_object_del(old, "metricHierarchy");
    json_object_del(old, "gesturalHierarchy");
    json_object_del(old, "attackBudget");
    motive::Score legacyExpected = base;
    motive::quantizeRhythm(legacyExpected);
    restored.module.dataFromJson(old);
    const auto reconstructed = restored.module.engine.base;
    assert(motive::validExpression(reconstructed));
    assert(reconstructed.events == legacyExpected.events && reconstructed.plan == base.plan);
    restored.module.dataFromJson(old);
    assert(restored.module.engine.base == reconstructed);
    json_decref(old);

    json_t* oldExpression = json_deep_copy(data);
    json_object_set_new(oldExpression, "version", json_integer(4));
    json_object_del(oldExpression, "performance");
    json_t* expression = json_object_get(oldExpression, "expression");
    json_object_set_new(expression, "version", json_integer(1));
    json_t* oldAccents = json_object_get(expression, "accents");
    for (std::size_t i = 0; i < json_array_size(oldAccents); ++i)
        json_array_remove(json_array_get(oldAccents, i), 7);
    auto expectedLegacyExpression = base.expression;
    expectedLegacyExpression.accentDepth = motive::kAccentDepth;
    json_t* interpretations = json_object_get(expression, "interpretations");
    for (std::size_t i = 0; i < json_array_size(interpretations); ++i)
        json_array_remove(json_array_get(interpretations, i), 3);
    restored.module.dataFromJson(oldExpression);
    assert(motive::validExpression(restored.module.engine.base));
    assert(motive::validPerformance(restored.module.engine.base));
    for (int i = 0; i <= 16; ++i) {
        double beat = base.length * i / 16.;
        assert(std::abs(motive::evaluateExpression(restored.module.engine.base.expression, beat, 120.).voltage -
                        motive::evaluateExpression(expectedLegacyExpression, beat, 120.).voltage) < 1e-8);
    }
    const auto legacyExpression = restored.module.engine.base;
    restored.module.dataFromJson(oldExpression);
    assert(restored.module.engine.base == legacyExpression);
    json_decref(oldExpression);

    json_t* r2Expression = json_deep_copy(data);
    expression = json_object_get(r2Expression, "expression");
    json_object_set_new(expression, "version", json_integer(3));
    json_object_set_new(expression, "accentDepth", json_real(motive::kExpressiveAccentDepth));
    oldAccents = json_object_get(expression, "accents");
    for (std::size_t i = 0; i < json_array_size(oldAccents); ++i)
        json_array_remove(json_array_get(oldAccents, i), 7);
    auto expectedR2 = base.expression;
    expectedR2.accentDepth = motive::kExpressiveAccentDepth;
    restored.module.dataFromJson(r2Expression);
    assert(motive::validExpression(restored.module.engine.base));
    for (double bpm : {30., 120., 480.})
        for (int i = 0; i <= 32; ++i) {
            double beat = base.length * i / 32.;
            assert(std::abs(motive::evaluateExpression(restored.module.engine.base.expression, beat, bpm).voltage -
                            motive::evaluateExpression(expectedR2, beat, bpm).voltage) < 1e-8);
        }
    json_decref(r2Expression);

    json_t* corruptExpression = json_deep_copy(data);
    json_t* points = json_object_get(json_object_get(corruptExpression, "expression"), "gesture");
    json_array_set_new(json_array_get(points, 1), 0, json_real(-1.));
    restored.module.dataFromJson(corruptExpression);
    assert(restored.module.initialized && motive::validExpression(restored.module.engine.base));
    assert(restored.module.engine.base.events == base.events);
    json_decref(corruptExpression);

    json_t* corruptPerformance = json_deep_copy(data);
    json_t* performanceEvents = json_object_get(json_object_get(corruptPerformance, "performance"), "events");
    json_array_set_new(json_array_get(performanceEvents, 0), 0, json_real(-1.));
    restored.module.dataFromJson(corruptPerformance);
    assert(restored.module.initialized && motive::validPerformance(restored.module.engine.base));
    assert(restored.module.engine.base.events == base.events);
    assert(restored.module.engine.base.expression == base.expression);
    json_decref(corruptPerformance);

    json_t* legacy = json_deep_copy(data);
    json_object_set_new(legacy, "version", json_integer(5));
    json_object_del(legacy, "written");
    json_object_del(legacy, "metricHierarchy");
    json_object_del(legacy, "gesturalHierarchy");
    json_object_del(legacy, "attackBudget");
    json_t* notes = json_object_get(legacy, "events");
    const double shift = .001;
    for (int i = 0; i < 2; ++i) {
        json_t* event = json_array_get(notes, i);
        double span = base.events[i].span + (i ? -shift : shift);
        for (const char* key : {"span", "duration", "available"})
            json_object_set_new(event, key, json_real(span));
        if (i) json_object_set_new(event, "onset", json_real(base.events[i].onset + shift));
    }
    restored.module.dataFromJson(legacy);
    json_decref(legacy);
    const auto& migrated = restored.module.engine.base;
    assert(migrated.count == base.count && migrated.length == base.length);
    for (int i = 0; i < migrated.count; ++i) {
        const auto& e = migrated.events[i];
        assert(e.degree == base.events[i].degree && e.duration == e.span);
        assert(std::abs(e.span * 96. - std::round(e.span * 96.)) < 1e-8);
    }
    assert(motive::validScore(migrated));

    json_object_set_new(data, "version", json_integer(5));
    json_object_del(data, "written");
    json_object_del(data, "metricHierarchy");
    json_object_del(data, "gesturalHierarchy");
    json_object_del(data, "attackBudget");
    motive::Score fallbackExpected = base;
    motive::quantizeRhythm(fallbackExpected);
    auto checkFallback = [&]() {
        restored.module.dataFromJson(data);
        const auto& loaded = restored.module.engine.base;
        assert(restored.module.initialized && loaded.plan.inferred && motive::validPlan(loaded));
        assert(loaded.settings == base.settings && loaded.count == base.count);
        for (int i = 0; i < loaded.count; ++i)
            assert(loaded.events[i] == fallbackExpected.events[i]);
        assert(restored.module.engine.rng.state == h.module.engine.rng.state);
    };
    json_t* plan = json_object_get(data, "plan");
    json_t* first = json_array_get(json_object_get(plan, "gestures"), 0);
    json_object_set_new(first, "size", json_integer(65536 + base.plan.gestures[0].size));
    checkFallback();
    json_object_set_new(first, "size", json_integer(base.plan.gestures[0].size));
    json_object_set_new(first, "source", json_integer(0));
    checkFallback();
    json_object_set_new(first, "source", json_integer(-1));
    points = json_object_get(json_object_get(plan, "primary"), "points");
    json_array_set_new(json_array_get(points, 1), 0, json_real(-1.));
    checkFallback();
    json_object_del(data, "plan");
    checkFallback();
    json_decref(data);
}

static void checkWrittenPersistence() {
    Harness source;
    motive::Score score;
    score.count = 2;
    score.plan.groups = 1;
    score.plan.gestures[0].size = 2;
    score.events[0].accent = score.events[1].accent = .5;
    auto& written = score.written;
    written.length = motive::RationalBeat(4);
    written.count = 3;
    written.events[0].onset = motive::RationalBeat(0);
    written.events[0].duration = motive::RationalBeat(1, 5);
    written.events[0].attack = 0;
    written.events[0].gesture = 0;
    written.events[1].kind = motive::WrittenEventKind::Rest;
    written.events[1].onset = motive::RationalBeat(1, 5);
    written.events[1].duration = motive::RationalBeat(4, 5);
    written.events[1].gesture = 0;
    written.events[2].onset = motive::RationalBeat(1);
    written.events[2].duration = motive::RationalBeat(3);
    written.events[2].attack = 1;
    written.events[2].gesture = 0;
    assert(motive::compileWrittenTimeline(score));
    source.module.engine.commit(score);
    source.module.publishSnapshot();
    json_t* data = source.module.dataToJson();
    assert(json_integer_value(json_object_get(data, "version")) == 7);
    Harness restored;
    restored.module.dataFromJson(data);
    assert(restored.module.initialized);
    assert(restored.module.engine.base == source.module.engine.base);
    assert(restored.module.engine.base.written.events[0].duration == motive::RationalBeat(1, 5));
    assert(restored.module.engine.base.settings.character.metricAttachment == .6);
    assert(restored.module.engine.base.settings.character.space == .3);

    json_t* legacy = json_deep_copy(data);
    json_object_set_new(legacy, "version", json_integer(6));
    json_t* character = json_object_get(legacy, "character");
    json_t* oldCharacter = json_array();
    const char* oldNames[] = {"connectedness", "accentFrequency", "punctuation",
        "articulationContrast", "consistency", "harmonicSensitivity"};
    for (const char* name : oldNames)
        json_array_append(oldCharacter, json_object_get(character, name));
    json_object_set_new(legacy, "character", oldCharacter);
    json_t* oldPlan = json_object_get(legacy, "plan");
    json_object_set_new(oldPlan, "version", json_integer(2));
    json_t* oldRhythm = json_object_get(oldPlan, "rhythm");
    for (const char* name : {"construction", "relationship", "development",
             "complexityTrajectory", "targetComplexity", "localComplexityCeiling", "metricSeed"})
        json_object_del(oldRhythm, name);
    json_object_del(legacy, "metricHierarchy");
    json_object_del(legacy, "gesturalHierarchy");
    json_t* oldWrittenEvents = json_object_get(json_object_get(legacy, "written"), "events");
    for (std::size_t i = 0; i < json_array_size(oldWrittenEvents); ++i)
        json_object_set_new(json_array_get(oldWrittenEvents, i), "hierarchy", json_integer(-1));
    Harness migrated;
    migrated.module.dataFromJson(legacy);
    assert(migrated.module.initialized);
    assert(migrated.module.engine.base.settings.character.metricAttachment == .6);
    assert(migrated.module.engine.base.settings.character.space == .3);
    assert(migrated.module.engine.base.metric.inferred);
    assert(migrated.module.engine.base.gestural.inferred);
    assert(migrated.module.engine.base.written.count == source.module.engine.base.written.count);
    for (int i = 0; i < source.module.engine.base.written.count; ++i) {
        const auto& actual = migrated.module.engine.base.written.events[i];
        const auto& expected = source.module.engine.base.written.events[i];
        assert(actual.onset == expected.onset && actual.duration == expected.duration);
        assert(actual.kind == expected.kind && actual.attack == expected.attack);
    }
    json_decref(legacy);

    for (int defect = 0; defect < 13; ++defect) {
        json_t* invalid = json_deep_copy(data);
        json_t* events = json_object_get(json_object_get(invalid, "written"), "events");
        json_t* note = json_array_get(events, 0);
        json_t* rest = json_array_get(events, 1);
        if (defect == 0)
            json_array_set_new(json_object_get(note, "duration"), 1, json_integer(0));
        if (defect == 1) {
            json_array_set_new(json_object_get(note, "duration"), 0, json_integer(2));
            json_array_set_new(json_object_get(note, "duration"), 1, json_integer(10));
        }
        if (defect == 2)
            json_object_set_new(rest, "attack", json_integer(0));
        if (defect == 3)
            json_object_set_new(rest, "kind", json_integer(9));
        if (defect == 4)
            json_object_set_new(rest, "hierarchy", json_integer(0));
        if (defect == 5)
            json_array_set_new(json_object_get(invalid, "attackBudget"), 1, json_integer(1));
        if (defect == 6) {
            json_t* nodes = json_object_get(json_object_get(invalid, "metricHierarchy"), "nodes");
            json_object_set_new(json_array_get(nodes, 0), "parent", json_integer(0));
        }
        if (defect == 7) {
            json_t* nodes = json_object_get(json_object_get(invalid, "metricHierarchy"), "nodes");
            json_object_set_new(json_array_get(nodes, 1), "next", json_integer(1));
        }
        if (defect == 8) {
            json_t* nodes = json_object_get(json_object_get(invalid, "gesturalHierarchy"), "nodes");
            json_object_set_new(json_array_get(nodes, 0), "child", json_integer(0));
        }
        if (defect == 9) {
            json_t* nodes = json_object_get(json_object_get(invalid, "gesturalHierarchy"), "nodes");
            json_object_set_new(json_array_get(nodes, 1), "attacks", json_integer(1));
        }
        if (defect == 10)
            json_object_del(invalid, "metricHierarchy");
        if (defect == 11)
            json_array_set_new(json_object_get(note, "duration"), 0, json_integer(-1));
        if (defect == 12) {
            json_array_set_new(json_object_get(note, "duration"), 1, json_integer(100));
            json_array_set_new(json_object_get(rest, "onset"), 1, json_integer(100));
            json_array_set_new(json_object_get(rest, "duration"), 0, json_integer(99));
            json_array_set_new(json_object_get(rest, "duration"), 1, json_integer(100));
        }
        restored.module.dataFromJson(invalid);
        assert(!restored.module.initialized);
        json_decref(invalid);
    }
    json_decref(data);

    motive::Settings settings;
    settings.complexity = 10.;
    bool recorded = false;
    for (unsigned seed = 1; seed <= 300 && !recorded; ++seed) {
        source.module.engine.rng.state = seed * 2654435761u;
        source.module.engine.reset(settings);
        recorded = !source.module.engine.base.gestural.inferred;
    }
    assert(recorded);
    source.module.publishSnapshot();
    data = source.module.dataToJson();
    restored.module.dataFromJson(data);
    assert(restored.module.initialized &&
           restored.module.engine.base == source.module.engine.base);
    json_decref(data);

    auto quintuplet = std::unique_ptr<motive::Score>(new motive::Score);
    quintuplet->count = 6;
    quintuplet->plan.groups = 1;
    quintuplet->plan.gestures[0].size = 6;
    quintuplet->written.length = motive::RationalBeat(4);
    quintuplet->written.count = 6;
    for (int i = 0; i < 6; ++i) {
        auto& event = quintuplet->written.events[i];
        event.onset = i < 5 ? motive::RationalBeat(i, 5) : motive::RationalBeat(1);
        event.duration = i < 5 ? motive::RationalBeat(1, 5) : motive::RationalBeat(3);
        event.kind = motive::WrittenEventKind::Note;
        event.attack = i;
        event.gesture = 0;
        event.hierarchy = i < 5 ? i + 2 : 7;
    }
    assert(motive::compileWrittenTimeline(*quintuplet));
    auto& tree = quintuplet->gestural;
    tree.count = 8;
    tree.nodes[0].firstChild = 1;
    tree.nodes[0].endWritten = 6;
    tree.nodes[0].attacks = 6;
    auto& group = tree.nodes[1];
    group.parent = 0;
    group.depth = 1;
    group.firstChild = 2;
    group.nextSibling = 7;
    group.endWritten = 5;
    group.attacks = 5;
    group.kind = motive::GesturalNodeKind::Subdivision;
    group.actual = 5;
    group.normal = 4;
    group.nominalUnit = motive::RationalBeat(1, 4);
    for (int i = 0; i < 5; ++i) {
        auto& leaf = tree.nodes[2 + i];
        leaf.parent = 1;
        leaf.depth = 2;
        leaf.firstWritten = i;
        leaf.endWritten = i + 1;
        leaf.attacks = 1;
        leaf.kind = motive::GesturalNodeKind::Note;
        leaf.nextSibling = i == 4 ? -1 : i + 3;
    }
    auto& last = tree.nodes[7];
    last.parent = 0;
    last.depth = 1;
    last.firstWritten = 5;
    last.endWritten = 6;
    last.attacks = 1;
    last.kind = motive::GesturalNodeKind::Note;
    assert(motive::validGesturalStructure(*quintuplet));
    source.module.engine.commit(*quintuplet);
    source.module.publishSnapshot();
    data = source.module.dataToJson();
    restored.module.dataFromJson(data);
    assert(restored.module.initialized &&
           restored.module.engine.base == source.module.engine.base);
    json_t* nodes = json_object_get(json_object_get(data, "gesturalHierarchy"), "nodes");
    json_object_set_new(json_array_get(nodes, 1), "actual", json_integer(4));
    restored.module.dataFromJson(data);
    assert(!restored.module.initialized);
    json_decref(data);
}

static void checkVariationPersistence() {
    // R5c section 59: save and restore preserve the skeleton and committed relationships, legacy
    // motives infer the skeleton deterministically, and Variation behaves identically afterwards.
    Harness source;
    source.commitRichPreview();
    source.module.publishSnapshot();
    const auto base = std::unique_ptr<motive::Score>(new motive::Score(source.module.engine.base));
    assert(base->plan.skeletonCount > 0 && motive::validMelodicSkeleton(*base));
    json_t* data = source.module.dataToJson();
    Harness restored;
    restored.module.dataFromJson(data);
    assert(restored.module.initialized && restored.module.engine.base == *base);
    for (int k = 0; k < base->plan.skeletonCount; ++k)
        assert(restored.module.engine.base.plan.skeleton[k] == base->plan.skeleton[k]);
    for (int i = 0; i < base->count; ++i)
        assert(restored.module.engine.base.interpretation.events[i].articulation ==
               base->interpretation.events[i].articulation);
    for (int i = 0; i < base->written.count; ++i)
        if (base->written.events[i].kind == motive::WrittenEventKind::Rest)
            assert(motive::classifyRest(restored.module.engine.base, i) == motive::classifyRest(*base, i));

    json_t* legacy = json_deep_copy(data);
    json_t* plan = json_object_get(legacy, "plan");
    json_object_set_new(plan, "version", json_integer(3));
    json_object_del(plan, "skeleton");
    json_object_del(plan, "skeletonInferred");
    Harness first, second;
    first.module.dataFromJson(legacy);
    second.module.dataFromJson(legacy);
    json_decref(legacy);
    const motive::Score& inferred = first.module.engine.base;
    assert(first.module.initialized && second.module.initialized);
    assert(inferred.plan.skeletonCount > 0 && inferred.plan.skeletonInferred);
    assert(motive::validMelodicSkeleton(inferred));
    assert(inferred == second.module.engine.base);
    assert(inferred.written == base->written && inferred.metric == base->metric);
    for (int i = 0; i < base->count; ++i) assert(inferred.events[i].degree == base->events[i].degree);

    for (float volts : {-10.f, 0.f, 10.f}) {
        source.module.inputs[Motive::VARIATION_CV_INPUT].setVoltage(volts);
        restored.module.inputs[Motive::VARIATION_CV_INPUT].setVoltage(volts);
        first.module.inputs[Motive::VARIATION_CV_INPUT].setVoltage(volts);
        restored.module.engine.rng.state = source.module.engine.rng.state;
        source.start();
        restored.start();
        first.start();
        const motive::Score& varied = source.module.engine.performance;
        assert(restored.module.engine.performance == varied);
        assert(source.module.engine.base == *base && restored.module.engine.base == *base);
        assert(motive::validScore(varied) && motive::validScore(first.module.engine.performance));
        assert(motive::validCorrespondence(*base, varied, source.module.engine.variationReport.correspondence));
        assert(motive::preservesCommittedIdentity(*base, varied) || volts == 10.f);
        assert(varied.metric == base->metric && varied.written.length == base->written.length);
        if (volts == -10.f) assert(varied == *base);
        if (volts == 10.f)
            assert(source.module.engine.variationReport.realized == motive::VariationStrategy::Independent);
    }
    json_decref(data);
}

static void checkRestOutputs() {
    Harness h;
    auto& module = h.module;
    module.inputs[Motive::BPM_CV_INPUT].channels = 0;
    module.params[Motive::BPM_PARAM].setValue(60.f);
    module.params[Motive::FORCE_RETRIGGER_PARAM].setValue(1.f);
    module.params[Motive::MINIMUM_GAP_PARAM].setValue(100.f);
    h.args.sampleRate = 1000.f;
    h.args.sampleTime = .001f;

    motive::Score score;
    score.count = 2;
    score.written.length = motive::RationalBeat(4);
    score.written.count = 4;
    using motive::RationalBeat;
    using motive::WrittenEventKind;
    for (int i = 0; i < score.written.count; ++i) {
        auto& event = score.written.events[i];
        event.onset = RationalBeat(i);
        event.duration = RationalBeat(1);
        event.kind = i % 2 ? WrittenEventKind::Rest : WrittenEventKind::Note;
        event.attack = i % 2 ? -1 : i / 2;
    }
    module.engine.commit(score);
    for (int i = 0; i < score.count; ++i) {
        auto& event = module.engine.base.interpretation.events[i];
        event.articulation = motive::Articulation::Legato;
        event.gapSeconds = event.gapFraction = 0.f;
    }

    h.start();
    auto voltage = [&](Motive::OutputId port) { return module.outputs[port].getVoltage(); };
    float pitch = voltage(Motive::PITCH_OUTPUT), velocity = voltage(Motive::VELOCITY_OUTPUT);
    for (int sample = 0; sample <= 4000; ++sample) {
        if (sample)
            module.process(h.args);
        const bool sounding = sample < 1000 || (sample >= 2000 && sample < 3000);
        const bool attack = sample == 0 || sample == 2000;
        assert(voltage(Motive::GATE_OUTPUT) == (sounding ? 10.f : 0.f));
        assert(voltage(Motive::TRIG_OUTPUT) == (attack ? 10.f : 0.f));
        assert(module.engine.playing == (sample < 4000));
        assert(voltage(Motive::PITCH_OUTPUT) == pitch);
        if (attack)
            velocity = voltage(Motive::VELOCITY_OUTPUT);
        assert(voltage(Motive::VELOCITY_OUTPUT) == velocity);
        if (!sounding && sample < 4000)
            assert(module.engine.currentEvent() == -1);
    }
}

static void checkCvOverrides() {
    Harness a;
    const int cv[] = {Motive::BPM_CV_INPUT, Motive::LENGTH_CV_INPUT, Motive::DENSITY_CV_INPUT,
                      Motive::COMPLEXITY_CV_INPUT, Motive::RANGE_CV_INPUT, Motive::MODE_CV_INPUT,
                      Motive::VARIATION_CV_INPUT};
    for (int input : cv)
        a.module.inputs[input].channels = 0;
    for (unsigned i = 0; i < 7; ++i) {
        auto& port = a.module.inputs[cv[i]];
        port.channels = 1;
        port.setVoltage(0.f);
        for (int frame = 0; frame < 800; ++frame)
            a.module.process(a.args);
        auto flags = a.module.snapshots.read().overridden;
        for (unsigned j = 0; j < flags.size(); ++j)
            assert(flags[j] == (i == j));
        port.channels = 0;
    }
    for (int frame = 0; frame < 800; ++frame)
        a.module.process(a.args);
    for (bool flag : a.module.snapshots.read().overridden)
        assert(!flag);
}

static void checkInstanceAndVariationSampling() {
    Harness a, b;
    a.commitRichPreview();
    b.commitRichPreview();
    const auto base = std::unique_ptr<motive::Score>(new motive::Score(b.module.engine.base));
    const auto rng = b.module.engine.rng.state;
    const auto previewRng = b.module.previewEngine.rng.state;
    a.module.params[Motive::VARIATION_PARAM].setValue(10.f);
    a.start(); // Connected -10 V overrides the knob.
    assert(a.module.engine.performance == *base);
    a.module.inputs[Motive::VARIATION_CV_INPUT].setVoltage(0.f);
    a.module.inputs[Motive::DENSITY_CV_INPUT].setVoltage(-5.f);
    for (int i = 0; i < 1000; ++i)
        a.module.process(a.args);
    assert(a.module.engine.performance == *base && a.module.engine.rng.state == rng);
    assert(a.module.previewEngine.rng.state != previewRng);
    assert(!b.module.engine.playing && b.module.engine.base == *base);
    assert(b.module.engine.rng.state == rng && b.module.previewEngine.rng.state == previewRng);

    auto reference = std::unique_ptr<motive::Engine>(new motive::Engine{rng});
    reference->commit(*base);
    reference->start(.5);
    a.start();
    assert(a.module.engine.performance == reference->performance);
    a.module.inputs[Motive::VARIATION_CV_INPUT].channels = 0;
    a.module.process(a.args);
    assert(a.module.engine.performance == reference->performance);
    reference->start(1.);
    a.start();
    assert(a.module.engine.performance == reference->performance);
    assert(a.module.engine.base == *base && b.module.engine.base == *base);
    assert(b.module.engine.rng.state == rng && !b.module.engine.playing);
}

static void checkPreviewCommit() {
    Harness h;
    const auto initialBase =
        std::unique_ptr<motive::Score>(new motive::Score(h.module.engine.base));
    h.start();
    const auto initialPerformance =
        std::unique_ptr<motive::Score>(new motive::Score(h.module.engine.performance));
    const std::uint32_t playbackRng = h.module.engine.rng.state;
    h.module.inputs[Motive::DENSITY_CV_INPUT].setVoltage(3.f);
    h.module.inputs[Motive::COMPLEXITY_CV_INPUT].setVoltage(7.f);
    h.module.inputs[Motive::RANGE_CV_INPUT].setVoltage(8.f);
    h.module.inputs[Motive::LENGTH_CV_INPUT].setVoltage(5.f);
    h.module.inputs[Motive::MODE_CV_INPUT].setVoltage(5.f);
    for (int i = 0; i < 1000; ++i)
        h.module.process(h.args);
    assert(h.module.engine.playing && h.module.engine.position > 0.);
    assert(h.module.engine.base == *initialBase);
    assert(h.module.engine.performance == *initialPerformance);
    assert(h.module.engine.rng.state == playbackRng);
    const auto preview =
        std::unique_ptr<motive::Score>(new motive::Score(h.module.previewEngine.base));
    assert(preview->mode == 4 && preview->length == 8.5);
    assert(preview->count > initialBase->count);
    assert(motive::validScore(*preview));
    for (int i = 0; i < 1000; ++i)
        h.module.process(h.args);
    assert(h.module.previewEngine.base == *preview);

    h.module.inputs[Motive::RESET_INPUT].setVoltage(10.f);
    h.module.process(h.args);
    assert(!h.module.engine.playing);
    assert(h.module.outputs[Motive::GATE_OUTPUT].getVoltage() == 0.f);
    assert(h.module.outputs[Motive::TRIG_OUTPUT].getVoltage() == 0.f);
    assert(h.module.engine.base == *preview && h.module.engine.performance == *preview);
    auto snapshot = std::unique_ptr<MotiveSnapshot>(
        new MotiveSnapshot(h.module.snapshots.read()));
    assert(snapshot->preview == snapshot->performance && !snapshot->playing);
    h.module.inputs[Motive::RESET_INPUT].setVoltage(0.f);
    h.module.process(h.args);
    h.start();
    assert(h.module.engine.performance == *preview);

    h.module.inputs[Motive::VARIATION_CV_INPUT].setVoltage(10.f);
    h.start();
    assert(h.module.engine.base == *preview);
    assert(!(h.module.engine.performance == *preview));
    *snapshot = h.module.snapshots.read();
    assert(snapshot->performance == h.module.engine.performance && snapshot->playing);
    auto variation =
        std::unique_ptr<motive::Score>(new motive::Score(h.module.engine.performance));
    h.start();
    assert(!(h.module.engine.performance == *variation));
    // R6.1: COMMIT replaced NEXT with a fresh composition of the same settings.
    assert(!(h.module.previewEngine.base == *preview));
    assert(h.module.previewEngine.base.settings == preview->settings);
    *variation = h.module.previewEngine.base;

    h.module.params[Motive::RESET_PARAM].setValue(1.f);
    h.module.process(h.args);
    assert(!h.module.engine.playing && h.module.engine.performance == *variation);
}

static void checkPlayButton() {
    Harness h;
    h.commitRichPreview();
    const auto base = h.module.engine.base;
    h.module.params[Motive::PLAY_PARAM].setValue(1.f);
    h.module.process(h.args);
    assert(h.module.engine.noteOn && h.module.engine.performance == base);
    h.module.process(h.args);
    assert(!h.module.engine.noteOn && h.module.engine.position > 0.);
    h.start();
    assert(h.module.engine.noteOn && h.module.engine.position == 0.);
    h.module.params[Motive::PLAY_PARAM].setValue(0.f);
    h.module.process(h.args);
    h.module.inputs[Motive::VARIATION_CV_INPUT].setVoltage(10.f);
    h.module.params[Motive::PLAY_PARAM].setValue(1.f);
    h.module.process(h.args);
    assert(h.module.engine.noteOn && h.module.engine.position == 0.);
    assert(h.module.engine.base == base && !(h.module.engine.performance == base));
}

static void checkPlaybackHighlight() {
    MotiveSnapshot snapshot;
    MotiveDisplay display;
    display.snapshot = &snapshot;
    display.screen = MotiveScreen::Play;
    display.box.size = rack::mm2px(rack::math::Vec(75.28f, 47.f));
    auto& score = snapshot.performance;
    score.length = 2.25;
    score.count = 3;
    score.settings.complexity = -10.;
    score.events[0].onset = 0.;
    score.events[0].span = 1.25;
    score.events[1].onset = 1.25;
    score.events[1].span = .5;
    score.events[2].onset = 1.75;
    score.events[2].span = .5;
    display.ensureLayout(score);
    assert(display.engraving.glyphs.size() >= 4);

    snapshot.playing = true;
    snapshot.gate = true;
    snapshot.activeEvent = 0;
    snapshot.position = 1.5;
    snapshot.scorePosition = .5;
    assert(display.highlightedGlyph() == 0);
    snapshot.scorePosition = 1.1;
    assert(display.highlightedGlyph() == 1);
    snapshot.activeEvent = 1;
    snapshot.scorePosition = 1.25;
    assert(display.engraving.glyphs[display.highlightedGlyph()].event == 1);
    snapshot.activeEvent = 2;
    snapshot.scorePosition = 1.75;
    assert(display.engraving.glyphs[display.highlightedGlyph()].event == 2);
    snapshot.gate = false;
    assert(display.highlightedGlyph() == -1);
    snapshot.gate = true;
    snapshot.playing = false;
    assert(display.highlightedGlyph() == -1);
    snapshot.playing = true;
    display.screen = MotiveScreen::Base;
    assert(display.highlightedGlyph() == -1);

    Harness h;
    h.start();
    h.module.publishSnapshot();
    const MotiveSnapshot actual = h.module.snapshots.read();
    assert(actual.position == h.module.engine.position);
    assert(actual.scorePosition == h.module.engine.scorePosition());
    assert(actual.activeEvent == h.module.engine.currentEvent());
    assert(actual.gate == h.module.engine.gate);
}

static void checkEngravingCache() {
    Harness h;
    MotiveSnapshot snapshot = h.module.snapshots.read();
    MotiveDisplay display;
    display.snapshot = &snapshot;
    display.box.size = rack::mm2px(rack::math::Vec(75.28f, 47.f));
    display.ensureLayout(snapshot.preview);
    assert(!display.engraving.glyphs.empty());
    display.engraving.glyphs[0].x = -1.f;
    snapshot.position += .1;
    snapshot.scorePosition += .2;
    snapshot.gate = !snapshot.gate;
    display.ensureLayout(snapshot.preview);
    assert(display.engraving.glyphs[0].x == -1.f);
    snapshot.preview.events[0].degree += 1;
    display.ensureLayout(snapshot.preview);
    assert(display.engraving.glyphs[0].x >= 0.f);

    motive::Score dense;
    dense.length = 16.;
    dense.count = motive::kMaxEvents;
    dense.settings.complexity = -10.;
    for (int i = 0; i < dense.count; ++i) {
        dense.events[i].onset = i / 16.;
        dense.events[i].span = 1. / 16.;
        dense.events[i].degree = i % 8;
    }
    auto start = std::chrono::steady_clock::now();
    display.ensureLayout(dense);
    auto initial = std::chrono::duration<double, std::micro>(
        std::chrono::steady_clock::now() - start).count();
    assert(display.engraving.glyphs.size() == 256 && display.engraving.systemCount == 2);
    start = std::chrono::steady_clock::now();
    for (int i = 0; i < 10000; ++i)
        display.ensureLayout(dense);
    auto cached = std::chrono::duration<double, std::micro>(
        std::chrono::steady_clock::now() - start).count() / 10000.;
    std::printf("256-note initial layout %.3f us; cached check %.3f us\n", initial, cached);
}

static void checkScreenSelection() {
    Harness h;
    MotiveSnapshot snapshot = h.module.snapshots.read();
    MotiveDisplay display;
    display.snapshot = &snapshot;
    display.box.size = rack::mm2px(rack::math::Vec(75.28f, 47.f));
    auto refresh = [&]() {
        snapshot = h.module.snapshots.read();
        display.step();
    };
    auto clickTab = [&](int tab) {
        rack::widget::EventContext context;
        rack::widget::Widget::ButtonEvent event;
        event.context = &context;
        event.button = GLFW_MOUSE_BUTTON_LEFT;
        event.action = GLFW_PRESS;
        event.pos = rack::math::Vec(display.box.size.x * (tab + .5f) / 4.f, 12.f);
        display.onButton(event);
        assert(event.isConsumed());
    };
    assert(display.screen == MotiveScreen::Compose);
    assert(display.score() == snapshot.preview);
    clickTab(2);
    refresh();
    assert(display.screen == MotiveScreen::Base && display.score() == snapshot.base);
    h.start();
    refresh();
    assert(display.screen == MotiveScreen::Base);
    const motive::Score base = h.module.engine.base;
    const motive::Score performance = h.module.engine.performance;
    const int knobs[] = {Motive::BPM_PARAM, Motive::LENGTH_PARAM, Motive::DENSITY_PARAM,
                         Motive::COMPLEXITY_PARAM, Motive::RANGE_PARAM, Motive::MODE_PARAM,
                         Motive::VARIATION_PARAM};
    for (int knob : knobs) {
        clickTab(2);
        h.module.params[knob].setValue(h.module.params[knob].getValue() + 1.f);
        for (int i = 0; i < 800; ++i)
            h.module.process(h.args);
        refresh();
        assert(display.screen == MotiveScreen::Compose && display.score() == snapshot.preview);
        assert(h.module.engine.base == base && h.module.engine.performance == performance);
    }
    clickTab(1);
    refresh();
    assert(display.screen == MotiveScreen::Play && display.score() == snapshot.performance);
    clickTab(2);
    h.module.inputs[Motive::DENSITY_CV_INPUT].setVoltage(3.f);
    for (int i = 0; i < 1000; ++i)
        h.module.process(h.args);
    refresh();
    assert(display.screen == MotiveScreen::Base);
    assert(!(snapshot.preview == snapshot.base));

    h.module.params[Motive::BPM_PARAM].setValue(122.f);
    h.module.inputs[Motive::RESET_INPUT].setVoltage(10.f);
    h.module.process(h.args);
    refresh();
    assert(display.screen == MotiveScreen::Play && !snapshot.playing);
    assert(display.score() == snapshot.preview && snapshot.base == snapshot.preview);
    clickTab(2);
    h.module.inputs[Motive::RESET_INPUT].setVoltage(0.f);
    h.module.process(h.args);
    h.module.params[Motive::RESET_PARAM].setValue(1.f);
    h.module.process(h.args);
    refresh();
    assert(display.screen == MotiveScreen::Play);
    h.module.params[Motive::RESET_PARAM].setValue(0.f);
    h.module.inputs[Motive::VARIATION_CV_INPUT].setVoltage(10.f);
    h.start();
    refresh();
    assert(display.screen == MotiveScreen::Play && snapshot.playing);
    assert(display.score() == h.module.engine.performance);
    assert(!(snapshot.performance == snapshot.base));
    clickTab(2);
    refresh();
    assert(display.screen == MotiveScreen::Base && display.score() == snapshot.base);
}

static bool exportSmokeFixture(const char* path) {
    Harness h;
    auto score = std::unique_ptr<motive::Score>(new motive::Score);
    motive::fixtures::crossingRest(*score);
    if (!motive::compileWrittenTimeline(*score))
        return false;
    h.module.engine.commit(*score);
    h.module.publishSnapshot();
    json_t* data = h.module.dataToJson();
    Harness restored;
    restored.module.dataFromJson(data);
    const bool ok = restored.module.initialized &&
        restored.module.engine.base == h.module.engine.base &&
        json_dump_file(data, path, JSON_INDENT(2)) == 0;
    json_decref(data);
    return ok;
}

int main(int argc, char** argv) {
    if (argc != 1) {
        if (argc == 3 && std::string(argv[1]) == "--export-smoke")
            return exportSmokeFixture(argv[2]) ? 0 : 1;
        std::fprintf(stderr, "Usage: motive-rack-tests [--export-smoke MODULE_DATA_JSON]\n");
        return 2;
    }
    std::printf("MotiveSnapshot=%zu MotiveSnapshots=%zu Motive=%zu bytes\n",
                sizeof(MotiveSnapshot), sizeof(MotiveSnapshots), sizeof(Motive));
    checkPitchOutput();
    checkSimultaneousDensityStress();
    measureDensePreview();
    checkDynamicsOutput();
    checkVelocityOutput();
    checkAdvancedSettings();
    checkBpmPrecision();
    checkComplexityControl();
    checkSavedArticulationMigration();
    checkPlanPersistence();
    checkWrittenPersistence();
    checkVariationPersistence();
    checkRestOutputs();
    checkCvOverrides();
    checkInstanceAndVariationSampling();
    checkPreviewCommit();
    checkCommitWorkflow();
    checkPlayButton();
    checkPlaybackHighlight();
    checkEngravingCache();
    checkScreenSelection();
    Harness h;
    assert(h.module.initialized && !h.module.engine.playing);
    h.module.inputs[Motive::MODE_CV_INPUT].setVoltage(5.f);
    h.module.inputs[Motive::RESET_INPUT].setVoltage(10.f);
    h.module.inputs[Motive::START_INPUT].setVoltage(10.f);
    h.module.process(h.args);
    assert(h.module.engine.playing && h.module.engine.position == 0.);
    assert(h.module.engine.base.mode == 4);
    assert(h.module.outputs[Motive::TRIG_OUTPUT].getVoltage() == 10.f);
    assert(h.module.outputs[Motive::GATE_OUTPUT].getVoltage() == 10.f);
    motive::Score saved = h.module.engine.base;
    h.module.inputs[Motive::MODE_CV_INPUT].setVoltage(0.f);
    h.module.inputs[Motive::RESET_INPUT].setVoltage(0.f);
    h.module.process(h.args);
    h.start();
    assert(h.module.engine.base == saved && h.module.engine.performance == saved);
    json_t* data = h.module.dataToJson();
    Harness restored;
    restored.module.dataFromJson(data);
    assert(restored.module.engine.base == saved);
    assert(!restored.module.engine.playing);
    json_object_set_new(data, "version", json_integer(1));
    restored.module.dataFromJson(data);
    assert(!restored.module.initialized);
    restored.module.process(restored.args);
    assert(restored.module.initialized && motive::validScore(restored.module.engine.base));
    json_decref(data);
    std::puts("Motive corrected Rack adapter tests passed.");
}
