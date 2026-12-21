#include "motive.hpp"

#include <algorithm>
#include <chrono>
#include <iostream>
#include <memory>
#include <numeric>
#include <vector>

using namespace motive;
using Clock = std::chrono::steady_clock;

static double micros(Clock::time_point start) {
    return std::chrono::duration<double, std::micro>(Clock::now() - start).count();
}

static void report(const char* operation, std::vector<double>& samples) {
    std::sort(samples.begin(), samples.end());
    const auto at = [&](double p) {
        return samples[std::min(samples.size() - 1, std::size_t(p * (samples.size() - 1)))];
    };
    std::cout << operation << ',' << samples.size() << ','
              << std::accumulate(samples.begin(), samples.end(), 0.) / samples.size()
              << ',' << at(.5) << ',' << at(.95) << ',' << at(.99) << ','
              << samples.back() << '\n';
}

int main() {
    auto engine = std::unique_ptr<Engine>(new Engine(123456));
    Settings settings;
    settings.length = 16.;
    settings.density = 10.;
    settings.complexity = 10.;
    engine->reset(settings);
    auto score = std::unique_ptr<Score>(new Score(engine->base));
    std::vector<double> compose, commit, recall, intermediate, maximum, advance;
    for (int i = 0; i < 1000; ++i) {
        auto start = Clock::now();
        engine->reset(settings);
        compose.push_back(micros(start));
        start = Clock::now();
        engine->commit(*score);
        commit.push_back(micros(start));
        start = Clock::now();
        engine->start(0.);
        recall.push_back(micros(start));
        start = Clock::now();
        engine->start(.5);
        intermediate.push_back(micros(start));
        start = Clock::now();
        engine->start(1.);
        maximum.push_back(micros(start));
    }
    engine->start(0.);
    for (int i = 0; i < 50000; ++i) {
        auto start = Clock::now();
        engine->advance(120., 48000.);
        advance.push_back(micros(start));
    }
    std::cout << "operation,samples,mean_us,median_us,p95_us,p99_us,worst_us\n";
    report("compose_dense16", compose);
    report("commit_dense16", commit);
    report("recall_dense16", recall);
    report("variation_dense16", intermediate);
    report("maximum_dense16", maximum);
    report("advance", advance);
    std::cout << "size_score," << sizeof(Score) << "\nsize_engine," << sizeof(Engine) << '\n';
}
