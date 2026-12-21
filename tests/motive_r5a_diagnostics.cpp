#include "../src/motive.hpp"
#include "../src/motive_rhythm.hpp"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <numeric>
#include <string>
#include <vector>

using namespace motive;
using Clock = std::chrono::steady_clock;

static double micros(Clock::time_point start) {
    return std::chrono::duration<double, std::micro>(Clock::now() - start).count();
}

static void report(std::ofstream& out, const char* name, std::vector<double>& values) {
    std::sort(values.begin(), values.end());
    const auto at = [&](double percentile) {
        return values[std::min(values.size() - 1, std::size_t(percentile * (values.size() - 1)))];
    };
    out << name << ',' << values.size() << ','
        << std::accumulate(values.begin(), values.end(), 0.) / values.size() << ','
        << at(.5) << ',' << at(.95) << ',' << at(.99) << ',' << values.back() << '\n';
}

static void structure(const Score& s, int id, unsigned seed, std::ofstream& summary,
                      std::ofstream& written, std::ofstream& metric, std::ofstream& gesture) {
    RationalBeat notes, rests;
    int restCount = 0, depth = 0;
    for (int i = 0; i < s.written.count; ++i) {
        const auto& e = s.written.events[i];
        if (e.kind == WrittenEventKind::Rest) {
            rests = rests + e.duration;
            ++restCount;
        }
        else notes = notes + e.duration;
        written << id << ',' << i << ',' << int(e.kind) << ',' << e.onset.numerator()
                << ',' << e.onset.denominator() << ',' << e.duration.numerator()
                << ',' << e.duration.denominator() << ',' << e.attack << ',';
        if (e.attack >= 0) written << s.events[e.attack].degree;
        written << ',' << e.gesture << ',' << e.hierarchy << ',' << e.onset.beats()
                << ',' << (e.onset + e.duration).beats() << ',';
        if (e.attack >= 0)
            written << s.interpretation.events[e.attack].onset << ','
                    << performedNoteEnd(s, e.attack);
        else written << ',';
        written << '\n';
    }
    for (int i = 0; i < s.metric.count; ++i) {
        const auto& n = s.metric.nodes[i];
        depth = std::max(depth, int(n.depth));
        metric << id << ',' << i << ',' << n.parent << ',' << int(n.depth) << ','
               << n.onset.numerator() << ',' << n.onset.denominator() << ','
               << n.duration.numerator() << ',' << n.duration.denominator() << ','
               << int(s.plan.rhythm.hierarchy) << ',' << n.importance << ','
               << n.firstChild << ',' << n.nextSibling << ',' << s.metric.inferred << '\n';
    }
    for (int i = 0; i < s.gestural.count; ++i) {
        const auto& n = s.gestural.nodes[i];
        depth = std::max(depth, int(n.depth));
        const auto begin = s.written.events[n.firstWritten].onset;
        const auto end = n.endWritten == s.written.count ? s.written.length :
                         s.written.events[n.endWritten].onset;
        const auto duration = end - begin;
        gesture << id << ',' << i << ',' << n.parent << ',' << int(n.depth) << ','
                << begin.numerator() << ',' << begin.denominator() << ','
                << duration.numerator() << ',' << duration.denominator() << ','
                << int(n.kind) << ',' << n.attacks << ',' << n.gesture << ','
                << n.proportion << ',' << n.firstWritten << ',' << n.endWritten << ','
                << n.source << ',' << n.inferred << ',' << int(n.actual) << ','
                << int(n.normal) << ',' << n.nominalUnit.numerator() << ','
                << n.nominalUnit.denominator() << '\n';
    }
    summary << id << ',' << seed << ',' << s.settings.density << ',' << s.settings.complexity
            << ',' << s.settings.range << ',' << s.mode << ',' << s.written.length.numerator()
            << ',' << s.written.length.denominator() << ',' << s.budget.target << ','
            << s.budget.minimum << ',' << s.budget.maximum << ',' << s.count << ','
            << s.written.count << ',' << restCount << ',' << notes.numerator() << ','
            << notes.denominator() << ',' << rests.numerator() << ',' << rests.denominator()
            << ',' << s.plan.groups << ',' << s.metric.count << ',' << s.gestural.count
            << ',' << depth << ',' << validScore(s) << '\n';
}

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "Provide an existing output directory\n";
        return 2;
    }
    const std::string dir = std::string(argv[1]) + "\\";
    std::ofstream density(dir + "density-sweep.csv"), summary(dir + "score-summary.csv"),
        written(dir + "written-events.csv"), metric(dir + "metric-hierarchy.csv"),
        gesture(dir + "gesture-hierarchy.csv"), performance(dir + "performance-summary.csv");
    if (!density || !summary || !written || !metric || !gesture || !performance) {
        std::cerr << "Cannot open output files\n";
        return 2;
    }
    density << "score_id,seed,length,density,complexity,target,minimum,maximum,realized,"
               "deviation,metric_hierarchy,gestures,hierarchy_depth,generation_us,inferred\n";
    summary << "score_id,seed,density,complexity,range,mode,length_num,length_den,target,"
               "minimum,maximum,attacks,written_events,rests,note_num,note_den,rest_num,"
               "rest_den,gestures,metric_nodes,gestural_nodes,max_depth,valid\n";
    written << "score_id,index,kind,onset_num,onset_den,duration_num,duration_den,attack,"
               "degree,gesture,node,compiled_onset,compiled_end,performed_onset,performed_end\n";
    metric << "score_id,index,parent,depth,start_num,start_den,duration_num,duration_den,"
              "group_type,importance,first_child,next_sibling,inferred\n";
    gesture << "score_id,index,parent,depth,start_num,start_den,duration_num,duration_den,"
               "kind,attacks,gesture,proportion,first_written,end_written,source,inferred,"
               "actual,normal,nominal_num,nominal_den\n";
    performance << "operation,samples,mean_us,median_us,p95_us,p99_us,worst_us\n";
    density << std::setprecision(10);
    auto engine = std::unique_ptr<Engine>(new Engine);
    Settings s;
    int id = 0;
    for (double length : {1., 1.5, 2., 2.5, 3., 3.5, 4., 4.5, 5.5, 7.5, 8., 12., 15.5, 16.})
        for (double d : {-10., -9., -8., -6., -5., -3., 0., 3., 5., 6., 8., 9., 10.})
            for (double complexity : {-10., -5., 0., 5., 10.})
                for (unsigned sample = 1; sample <= 100; ++sample) {
                    const unsigned seed = sample * 2654435761u;
                    s.length = length;
                    s.density = d;
                    s.complexity = complexity;
                    s.mode = sample % 8;
                    engine->rng.state = seed;
                    const auto start = Clock::now();
                    engine->reset(s);
                    const double elapsed = micros(start);
                    const Score& score = engine->base;
                    if (!validScore(score) || !validMetricStructure(score) ||
                        !validGesturalStructure(score) || score.count < score.budget.minimum ||
                        score.count > score.budget.maximum) {
                        std::cerr << "Invalid score at " << length << ',' << d << ','
                                  << complexity << ',' << seed << '\n';
                        return 1;
                    }
                    int depth = 0;
                    for (int i = 0; i < score.gestural.count; ++i)
                        depth = std::max(depth, int(score.gestural.nodes[i].depth));
                    ++id;
                    density << id << ',' << seed << ',' << length << ',' << d << ','
                            << complexity << ',' << score.budget.target << ','
                            << score.budget.minimum << ',' << score.budget.maximum << ','
                            << score.count << ',' << score.count - score.budget.target << ','
                            << int(score.plan.rhythm.hierarchy) << ',' << score.plan.groups << ','
                            << depth << ',' << elapsed << ',' << score.gestural.inferred << '\n';
                    if (sample == 1)
                        structure(score, id, seed, summary, written, metric, gesture);
                }
    auto restFixture = std::unique_ptr<Score>(new Score);
    restFixture->count = 3;
    restFixture->plan.groups = 1;
    restFixture->plan.gestures[0].size = 3;
    restFixture->written.length = RationalBeat(4);
    restFixture->written.count = 5;
    for (int i = 0; i < 5; ++i) {
        auto& event = restFixture->written.events[i];
        const RationalBeat onsets[] = {RationalBeat(0), RationalBeat(1, 2), RationalBeat(1),
                                       RationalBeat(2), RationalBeat(3)};
        event.onset = onsets[i];
        event.duration = i < 2 ? RationalBeat(1, 2) : RationalBeat(1);
        event.kind = i % 2 ? WrittenEventKind::Rest : WrittenEventKind::Note;
        event.attack = i % 2 ? -1 : i / 2;
        event.gesture = 0;
    }
    if (!compileWrittenTimeline(*restFixture)) {
        std::cerr << "Invalid rest fixture\n";
        return 1;
    }
    engine->commit(*restFixture);
    structure(engine->base, ++id, 0, summary, written, metric, gesture);
    s.length = 16.;
    s.density = 10.;
    s.complexity = 10.;
    engine->reset(s);
    std::vector<double> construction, budget, selection, compose, metricBuild, gestureBuild, commit,
        recall, variation, maximum, advance, simultaneous;
    auto working = std::unique_ptr<Score>(new Score(engine->base));
    Rng countRng;
    countRng.state = 12345;
    for (int i = 0; i < 500; ++i) {
        auto start = Clock::now();
        RationalBeat value(i + 1, 13);
        value = (value + RationalBeat(1, 7)) * RationalBeat(5, 3);
        construction.push_back(micros(start));
        start = Clock::now();
        const auto limits = densityBudget((i % 201) / 10. - 10., 16.);
        budget.push_back(micros(start));
        if (value.denominator() <= 0 || limits.minimum < 1) return 1;
        start = Clock::now();
        const int count = rhythm::selectAttackCount(limits, 16., working->plan, countRng);
        selection.push_back(micros(start));
        if (count < limits.minimum || count > limits.maximum) return 1;
        start = Clock::now();
        engine->reset(s);
        compose.push_back(micros(start));
        start = Clock::now();
        if (!buildMetricStructure(*working, false)) return 1;
        metricBuild.push_back(micros(start));
        start = Clock::now();
        if (!buildGesturalStructure(*working, true)) return 1;
        gestureBuild.push_back(micros(start));
        start = Clock::now();
        engine->commit(*working);
        commit.push_back(micros(start));
        start = Clock::now();
        engine->start(0.);
        recall.push_back(micros(start));
        start = Clock::now();
        engine->start(.5);
        variation.push_back(micros(start));
        start = Clock::now();
        engine->start(1.);
        maximum.push_back(micros(start));
        start = Clock::now();
        engine->commit(*working);
        engine->start(.5);
        simultaneous.push_back(micros(start));
    }
    constexpr int block = 240;
    constexpr int blocks = 600;
    for (int i = 0; i < blocks; ++i) {
        if (i % 300 == 0) engine->start(0.);
        const auto start = Clock::now();
        for (int frame = 0; frame < block; ++frame) engine->advance(120., 48000.);
        advance.push_back(micros(start) / block);
    }
    report(performance, "rational", construction);
    report(performance, "density_budget", budget);
    report(performance, "attack_count_selection_dense16", selection);
    report(performance, "composition_dense16", compose);
    report(performance, "metric_build", metricBuild);
    report(performance, "gesture_build", gestureBuild);
    report(performance, "commit_dense16", commit);
    report(performance, "recall_dense16", recall);
    report(performance, "variation_dense16", variation);
    report(performance, "maximum_dense16", maximum);
    report(performance, "advance_per_sample_240_sample_batches", advance);
    report(performance, "commit_and_play_dense16", simultaneous);
    performance << "size_written_event," << sizeof(WrittenEvent) << '\n'
                << "size_metric_node," << sizeof(MetricNode) << '\n'
                << "size_gestural_node," << sizeof(GesturalNode) << '\n'
                << "size_written_timeline," << sizeof(WrittenTimeline) << '\n'
                << "size_metric_structure," << sizeof(MetricStructure) << '\n'
                << "size_gestural_structure," << sizeof(GesturalStructure) << '\n'
                << "size_score," << sizeof(Score) << '\n'
                << "size_engine," << sizeof(Engine) << '\n';
    if (!density || !summary || !written || !metric || !gesture || !performance) {
        std::cerr << "Error writing output files\n";
        return 1;
    }
    std::cout << "Validated " << id - 1 << " density-sweep scores and one rest fixture\n";
}
