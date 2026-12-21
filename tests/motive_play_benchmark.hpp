// Shared PLAY benchmark (R5c section 66). It uses only the Engine interface common to R5b and
// R5c, so the same cohorts can be timed against the archived R5b sources for comparison.
// Include motive.hpp (either revision) before this header.
#pragma once

#include <algorithm>
#include <chrono>
#include <memory>
#include <numeric>
#include <ostream>
#include <string>
#include <vector>

namespace motive_benchmark {

inline double microseconds(std::chrono::steady_clock::time_point begin) {
    return std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - begin).count();
}

inline void report(std::ostream& out, const std::string& revision, const std::string& cohort,
                   std::vector<double> us) {
    if (us.empty()) return;
    std::sort(us.begin(), us.end());
    const std::size_t n = us.size();
    const double mean = std::accumulate(us.begin(), us.end(), 0.) / n;
    out << revision << ',' << cohort << ',' << n << ',' << mean << ',' << us[n / 2] << ','
        << us[std::min(n - 1, n * 95 / 100)] << ',' << us[std::min(n - 1, n * 99 / 100)] << ','
        << us.back() << '\n';
}

inline void header(std::ostream& out) {
    out << "revision,cohort,samples,mean_us,p50_us,p95_us,p99_us,worst_us\n";
}

inline motive::Settings settings(double length, double density, double complexity, unsigned seed) {
    motive::Settings s;
    s.length = length;
    s.density = density;
    s.complexity = complexity;
    s.mode = int(seed % 8u);
    s.range = 8 + int(seed % 3u) * 4;
    s.character.space = (seed % 4u) * .25;
    s.character.metricAttachment = (seed % 5u) * .25;
    return s;
}

// At least 1,000 observations per cohort so p99 is not just the second slowest start.
inline void run(std::ostream& out, const std::string& revision, int bases = 128, int repeats = 8) {
    using namespace motive;
    struct Cohort { const char* name; double length, density, complexity, variation; };
    const Cohort cohorts[] = {
        {"exact-recall", 4., 0., 0., 0.},
        {"variation-0.25", 4., 0., 0., .25},
        {"variation-0.50", 4., 0., 0., .5},
        {"variation-0.75", 4., 0., 0., .75},
        {"variation-0.95", 4., 0., 0., .95},
        {"maximum-independent", 4., 0., 0., 1.},
        {"dense-16-beat-v0.50", 16., 10., 0., .5},
        {"dense-16-beat-v0.90", 16., 10., 0., .9},
        {"dense-16-beat-maximum", 16., 10., 0., 1.},
        {"maximum-complexity-v0.60", 8., 4., 10., .6},
        {"maximum-complexity-maximum", 8., 4., 10., 1.},
    };
    std::unique_ptr<Engine> engine;
    std::unique_ptr<Score> copy(new Score);
    std::vector<double> composition;
    for (const auto& cohort : cohorts) {
        std::vector<double> us;
        for (int b = 1; b <= bases; ++b) {
            engine.reset(new Engine(unsigned(b) * 2654435761u + 17u));
            const auto controls = settings(cohort.length, cohort.density, cohort.complexity, unsigned(b));
            const auto beginReset = std::chrono::steady_clock::now();
            engine->reset(controls);
            composition.push_back(microseconds(beginReset));
            for (int r = 0; r < repeats; ++r) {
                const auto begin = std::chrono::steady_clock::now();
                engine->start(cohort.variation, 120.);
                us.push_back(microseconds(begin));
            }
        }
        report(out, revision, cohort.name, us);
    }
    report(out, revision, "composition-reset", composition);

    // Multiple rapid PLAY triggers: eight consecutive starts without playback in between.
    std::vector<double> each, burst, commitPlay, block, perSample;
    each.reserve(bases * repeats * 8);
    for (int b = 1; b <= bases; ++b) {
        engine.reset(new Engine(unsigned(b) * 7919u + 3u));
        engine->reset(settings(8., 6., 6., unsigned(b)));
        for (int r = 0; r < repeats; ++r) {
            const auto first = std::chrono::steady_clock::now();
            for (int k = 0; k < 8; ++k) {
                const auto begin = std::chrono::steady_clock::now();
                engine->start(.2 + .1 * k, 120.);
                each.push_back(microseconds(begin));
            }
            burst.push_back(microseconds(first));
        }
        // Simultaneous COMMIT and PLAY in one processing step.
        *copy = engine->base;
        for (int r = 0; r < repeats; ++r) {
            const auto begin = std::chrono::steady_clock::now();
            engine->commit(*copy);
            engine->start(.6, 120.);
            commitPlay.push_back(microseconds(begin));
        }
        // Continuous audio-rate playback at 48 kHz, timed in 64-sample blocks.
        engine->start(.6, 120.);
        for (int k = 0; k < 400; ++k) {
            if (!engine->playing || engine->end) engine->start(.6, 120.);
            const auto begin = std::chrono::steady_clock::now();
            for (int s = 0; s < 64; ++s) engine->advance(120., 48000.);
            const double t = microseconds(begin);
            block.push_back(t);
            perSample.push_back(t / 64.);
        }
    }
    report(out, revision, "rapid-play-each", each);
    report(out, revision, "rapid-play-burst-8", burst);
    report(out, revision, "simultaneous-commit-play", commitPlay);
    report(out, revision, "audio-rate-block-64", block);
    report(out, revision, "audio-rate-per-sample", perSample);
}

}
