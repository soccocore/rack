#include "../src/motive_r5b.hpp"
#include "../src/motive_rhythm.hpp"
#include "motive_hierarchy_export.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <numeric>
#include <set>
#include <sstream>
#include <string>
#include <tuple>
#include <vector>

using namespace motive;

namespace {

const char* constructions[] = {"divisive", "additive", "proportional",
    "well-formed", "balanced", "mixed"};
const char* relationships[] = {"reinforcing", "syncopating", "displacing",
    "cross-grouping", "independent"};
const char* metricHierarchies[] = {"binary", "ternary", "mixed", "2+2+3",
    "2+3+2", "3+2+2", "3+4", "4+3"};
const char* developments[] = {"stable", "elaborating", "simplifying",
    "accelerating", "decelerating", "alternating", "fragmenting",
    "accumulating", "departing-returning", "symmetrical"};

struct Means {
    std::uint64_t count = 0;
    double values[21] = {};
    std::set<std::string> patterns;
    std::vector<double> times;

    void add(const Score& score, const r5b::Measures& measures, double elapsed,
             const rhythm::Measures& legacy, bool matched) {
        ++count;
        const double sample[] = {
            score.plan.rhythm.targetComplexity, measures.mathematical,
            measures.compositional, measures.overall, measures.localComplexityMaximum,
            measures.localComplexity, measures.localComplexityTarget, measures.coherence,
            measures.alignment, measures.requestedSilence, measures.targetSilence,
            measures.feasibleSilence, measures.silence, measures.occupancy,
            double(measures.rests), double(score.count), legacy.npvi, legacy.tenney,
            measures.npviNotes, measures.npviIntervals, measures.npviTimeline
        };
        for (int i = 0; i < 21; ++i) values[i] += sample[i];
        times.push_back(elapsed);
        if (matched) {
            std::ostringstream pattern;
            for (int i = 0; i < score.written.count; ++i) {
                const auto& event = score.written.events[i];
                pattern << int(event.kind) << ':' << event.duration.numerator()
                        << '/' << event.duration.denominator() << ';';
            }
            patterns.insert(pattern.str());
        }
    }

    double mean(int index) const { return count ? values[index] / count : 0.; }
};

struct Diagnostics {
    std::string directory;
    std::ofstream summary, events, hierarchy, gestures, validation;
    std::map<std::tuple<double, double, double>, Means> complexity;
    std::map<std::pair<double, double>, Means> attachment;
    std::map<std::pair<double, double>, Means> space;
    std::map<std::tuple<std::string, double, double>, Means> historical;
    std::map<std::string, std::vector<double> > performance;
    std::uint64_t validationFailures = 0;
    std::uint64_t generated = 0;
    std::uint64_t exported = 0;

    explicit Diagnostics(const std::string& directory)
        : directory(directory),
          summary(directory + "/r5b-summary.csv"),
          events(directory + "/r5b-events.csv"),
          hierarchy(directory + "/subdivision-hierarchy.csv"),
          gestures(directory + "/gesture-summary.csv"),
          validation(directory + "/validation-failures.csv") {
        summary << "score_id,corpus,seed,length,density,attack_min,attack_target,attack_max,"
                   "attacks,complexity,target_complexity,metric_attachment,space,construction,"
                   "relationship,development,metric_hierarchy,gestures,written_events,rests,"
                   "local_complexity_ceiling,simplicity_reference,upper_reference,target_error,"
                   "requested_silence,target_silence,feasible_silence,realized_silence,occupancy,"
                   "barlow,tenney,approx_tenney,hierarchy_complexity,duration_entropy,"
                   "approx_entropy,npvi_notes,npvi_intervals,npvi_timeline,mathematical,"
                   "compositional,overall,local_maximum,local_complexity,local_target,coherence,"
                   "alignment,max_depth,recurrence,transformed_recurrence,distinct_durations,"
                   "tuplets,source_gestures,transformed_gestures,silence_adapted,generation_us\n";
        events << "score_id,example_label,event_id,attack,kind,onset_num,onset_den,duration_num,"
                  "duration_den,note_duration,inter_onset_interval,gesture,hierarchy,metric_importance,"
                  "relationship,performed_onset,performed_interval,performed_note_end,articulation,"
                  "gap_fraction,emphasis,velocity,rest_function\n";
        hierarchy << "score_id,example_label," << diagnostics::nodeColumns;
        gestures << "score_id,example_label,gesture_id,first_attack,attack_count,musical_function,"
                    "construction,development,relationship,source,transforms,written_onset,"
                    "written_duration,written_silence,target_complexity,realized_complexity,"
                    "metric_agreement,recurrence\n";
        validation << "score_id,corpus,seed,reason\n";
        summary << std::setprecision(10);
        events << std::setprecision(10);
        hierarchy << std::setprecision(10);
        gestures << std::setprecision(10);
    }

    void exportStructure(const std::string& id, const std::string& label,
                        const Score& score, const r5b::Measures& measured) {
        for (int i = 0; i < score.written.count; ++i) {
            const auto& event = score.written.events[i];
            const int attack = event.attack;
            const RationalBeat interval = attack >= 0 ?
                (attack + 1 < score.count ?
                    score.written.events[score.written.attackToWritten[attack + 1]].onset :
                    score.written.length) - event.onset :
                event.duration;
            const double metric = metricImportanceAt(score, event.onset);
            const double performedOnset = attack >= 0 ?
                score.interpretation.events[attack].onset : event.onset.beats();
            const double performedInterval = attack >= 0 ?
                performedSpan(score, attack) : event.duration.beats();
            const double performedEnd = attack >= 0 ?
                performedNoteEnd(score, attack) : performedOnset + event.duration.beats();
            const bool endsAtScore = event.onset + event.duration == score.written.length;
            const bool nextIsDifferentGesture = i + 1 < score.written.count &&
                score.written.events[i + 1].kind == WrittenEventKind::Note &&
                score.written.events[i + 1].gesture != event.gesture;
            const char* restFunction = event.kind == WrittenEventKind::Rest ?
                (endsAtScore ? "terminal" :
                 (nextIsDifferentGesture ? "gesture-separating" : "internal")) : "";
            events << id << ',' << label << ',' << i << ',' << attack << ','
                   << (event.kind == WrittenEventKind::Note ? "note" : "rest") << ','
                   << event.onset.numerator() << ',' << event.onset.denominator() << ','
                   << event.duration.numerator() << ',' << event.duration.denominator() << ','
                   << event.duration.beats() << ',' << interval.beats() << ','
                   << event.gesture << ',' << event.hierarchy << ',' << metric << ','
                   << relationships[int(score.plan.rhythm.relationship)] << ','
                   << performedOnset << ',' << performedInterval << ',' << performedEnd << ','
                   << (attack >= 0 ? int(score.interpretation.events[attack].articulation) : -1) << ','
                   << (attack >= 0 ? score.interpretation.events[attack].gapFraction : 0.) << ','
                   << (attack >= 0 ? score.events[attack].accent : 0.) << ','
                   << (attack >= 0 ? velocityForNote(score, attack, 120., RenderingSettings{}) : 0.)
                   << ',' << restFunction << '\n';
        }

        diagnostics::exportNodes(hierarchy, id, label, score);

        const auto legacy = rhythm::measure(score, true);
        for (int group = 0; group < score.plan.groups; ++group) {
            const auto& gesture = score.plan.gestures[group];
            const int first = score.written.attackToWritten[gesture.first];
            const int nextAttack = gesture.first + gesture.size;
            const RationalBeat end = nextAttack < score.count ?
                score.written.events[score.written.attackToWritten[nextAttack]].onset :
                score.written.length;
            double writtenSilence = 0.;
            for (int i = first; i < score.written.count &&
                 score.written.events[i].onset < end; ++i)
                if (score.written.events[i].kind == WrittenEventKind::Rest)
                    writtenSilence += score.written.events[i].duration.beats();
            const double local = diagnostics::localComplexity(score, group);
            gestures << id << ',' << label << ',' << group << ',' << gesture.first << ','
                     << gesture.size << ",rhythmic," << constructions[int(
                         score.plan.rhythm.construction)] << ','
                     << developments[int(score.plan.rhythm.development)] << ','
                     << relationships[int(score.plan.rhythm.relationship)] << ','
                     << gesture.source << ',' << gesture.transforms << ','
                     << score.written.events[first].onset.beats() << ','
                     << (end - score.written.events[first].onset).beats() << ','
                     << writtenSilence << ',' << score.plan.rhythm.targetComplexity << ','
                     << local << ',' << measured.alignment << ','
                     << legacy.transformedRecurrence << '\n';
        }
        ++exported;
    }

    bool sample(const std::string& corpus, std::uint32_t seed, Settings settings,
                const std::string& exampleLabel = "") {
        settings.mode = int(seed % kModeCount);
        Engine engine(seed);
        const auto start = std::chrono::steady_clock::now();
        try {
            engine.reset(settings);
        }
        catch (const std::exception& error) {
            const std::string id = corpus + "-" + std::to_string(seed) + "-" +
                std::to_string(generated + 1);
            ++generated;
            ++validationFailures;
            validation << id << ',' << corpus << ',' << seed << ','
                       << error.what() << '\n';
            std::cerr << "R5b generation failed for " << id << ": "
                      << error.what() << '\n';
            return false;
        }
        const double elapsed = std::chrono::duration<double, std::micro>(
            std::chrono::steady_clock::now() - start).count();
        const Score& score = engine.base;
        const std::string id = corpus + "-" + std::to_string(seed) + "-" +
            std::to_string(generated + 1);
        ++generated;
        if (!validScore(score) || !validWrittenTimeline(score) ||
            !validMetricStructure(score) || !validGesturalStructure(score) ||
            score.count < score.budget.minimum || score.count > score.budget.maximum) {
            ++validationFailures;
            validation << id << ',' << corpus << ',' << seed << ",invalid score, timeline, "
                       << "hierarchy, or attack budget\n";
            return false;
        }
        const r5b::Measures measured = r5b::measure(score);
        const rhythm::Measures legacy = rhythm::measure(score, true);
        const auto& plan = score.plan.rhythm;
        std::set<std::uint64_t> durations;
        int tuplets = 0, sources = 0, transforms = 0;
        for (int i = 0; i < score.written.count; ++i) {
            const auto& event = score.written.events[i];
            durations.insert((std::uint64_t(std::uint32_t(event.duration.numerator())) << 32) |
                             std::uint32_t(event.duration.denominator()));
        }
        for (int i = 0; i < score.gestural.count; ++i)
            tuplets += score.gestural.nodes[i].kind == GesturalNodeKind::Subdivision &&
                       score.gestural.nodes[i].actual > 2;
        for (int i = 0; i < score.plan.groups; ++i) {
            sources += score.plan.gestures[i].source >= 0;
            transforms += score.plan.gestures[i].transforms != 0;
        }
        summary << id << ',' << corpus << ',' << seed << ',' << score.length << ','
                << settings.density << ',' << score.budget.minimum << ','
                << score.budget.target << ',' << score.budget.maximum << ','
                << score.count << ',' << settings.complexity << ','
                << plan.targetComplexity << ',' << settings.character.metricAttachment
                << ',' << settings.character.space << ','
                << constructions[int(plan.construction)] << ','
                << relationships[int(plan.relationship)] << ','
                << developments[int(plan.development)] << ','
                << metricHierarchies[int(plan.hierarchy)] << ',' << score.plan.groups << ','
                << score.written.count << ',' << measured.rests << ','
                << plan.localComplexityCeiling << ",0,1,"
                << std::abs(measured.overall - plan.targetComplexity) << ','
                << measured.requestedSilence << ',' << measured.targetSilence << ','
                << measured.feasibleSilence << ',' << measured.silence << ','
                << measured.occupancy << ',' << measured.barlow << ',' << measured.tenney
                << ',' << measured.approximateTenney << ',' << measured.hierarchy << ','
                << measured.durationEntropy << ',' << measured.approximateEntropy << ','
                << measured.npviNotes << ',' << measured.npviIntervals << ','
                << measured.npviTimeline << ',' << measured.mathematical << ','
                << measured.compositional << ',' << measured.overall << ','
                << measured.localComplexityMaximum << ',' << measured.localComplexity << ','
                << measured.localComplexityTarget << ',' << measured.coherence << ','
                << measured.alignment << ',' << measured.maxDepth << ','
                << legacy.recurrence << ',' << legacy.transformedRecurrence << ','
                << durations.size() << ',' << tuplets << ',' << sources << ','
                << transforms << ',' << measured.silenceAdapted << ',' << elapsed << '\n';

        const std::string key = corpus + ":" + std::to_string(settings.complexity);
        performance[key].push_back(elapsed);
        if (corpus == "complexity-grid")
            complexity[std::make_tuple(settings.complexity,
                settings.character.metricAttachment, settings.character.space)].add(
                    score, measured, elapsed, legacy, false);
        if (corpus == "attachment-sweep")
            attachment[std::make_pair(settings.complexity,
                settings.character.metricAttachment)].add(score, measured, elapsed, legacy, false);
        if (corpus == "space-sweep")
            space[std::make_pair(settings.character.space, settings.complexity)].add(
                score, measured, elapsed, legacy, false);
        if (corpus == "historical-default" || corpus == "historical-space-zero" ||
            corpus == "historical-fixed-count")
            historical[std::make_tuple(corpus, settings.density,
                settings.complexity)].add(score, measured, elapsed, legacy, true);
        if (!exampleLabel.empty())
            exportStructure(id, exampleLabel, score, measured);
        return true;
    }

    void writeAggregates() {
        std::ofstream response(directory + "/complexity-response.csv");
        std::ofstream attach(directory + "/metric-attachment.csv");
        std::ofstream spaceFile(directory + "/space-interaction.csv");
        std::ofstream historicalFile(directory + "/historical-matched.csv");
        std::ofstream performanceFile(directory + "/performance.csv");
        if (!response || !attach || !spaceFile || !historicalFile || !performanceFile) {
            std::cerr << "Cannot open R5b aggregate diagnostic output files\n";
            return;
        }
        response << "complexity,metric_attachment,space,samples,target,mathematical,"
                    "compositional,overall,local_maximum,local_complexity,local_target,"
                    "coherence,alignment,requested_silence,target_silence,feasible_silence,"
                    "realized_silence,occupancy,rests,attacks,legacy_npvi,legacy_tenney,"
                    "npvi_notes,npvi_intervals,npvi_timeline\n";
        for (const auto& entry : complexity) {
            const auto& key = entry.first;
            const Means& m = entry.second;
            response << std::get<0>(key) << ',' << std::get<1>(key) << ','
                     << std::get<2>(key) << ',' << m.count;
            for (int i = 0; i < 21; ++i) response << ',' << m.mean(i);
            response << '\n';
        }
        attach << "complexity,metric_attachment,samples,mathematical,compositional,overall,"
                  "coherence,alignment,silence,occupancy,rests,attacks\n";
        for (const auto& entry : attachment) {
            const Means& m = entry.second;
            attach << entry.first.first << ',' << entry.first.second << ',' << m.count;
            for (int i : {1, 2, 3, 7, 8, 12, 13, 14, 15})
                attach << ',' << m.mean(i);
            attach << '\n';
        }
        spaceFile << "space,complexity,samples,requested_silence,target_silence,"
                     "feasible_silence,realized_silence,occupancy,rests,attacks,"
                     "mathematical,compositional,coherence,npvi_notes,npvi_intervals,npvi_timeline\n";
        for (const auto& entry : space) {
            const Means& m = entry.second;
            spaceFile << entry.first.first << ',' << entry.first.second << ',' << m.count;
            for (int i : {9, 10, 11, 12, 13, 14, 15, 1, 2, 7, 18, 19, 20})
                spaceFile << ',' << m.mean(i);
            spaceFile << '\n';
        }
        historicalFile << "corpus,density,complexity,samples,unique_timelines,legacy_npvi,"
                          "legacy_tenney,mathematical,compositional,overall,attacks\n";
        for (const auto& entry : historical) {
            const Means& m = entry.second;
            historicalFile << std::get<0>(entry.first) << ',' << std::get<1>(entry.first)
                           << ',' << std::get<2>(entry.first) << ',' << m.count << ','
                           << m.patterns.size();
            for (int i : {16, 17, 1, 2, 3, 15}) historicalFile << ',' << m.mean(i);
            historicalFile << '\n';
        }
        performanceFile << "cohort,samples,mean_us,p50_us,p95_us,p99_us,worst_us\n";
        for (auto& entry : performance) {
            auto& times = entry.second;
            std::sort(times.begin(), times.end());
            const std::size_t n = times.size();
            performanceFile << entry.first << ',' << n << ','
                            << (n ? std::accumulate(times.begin(), times.end(), 0.) / n : 0.)
                            << ',' << (n ? times[(n - 1) * 50 / 100] : 0.)
                            << ',' << (n ? times[(n - 1) * 95 / 100] : 0.)
                            << ',' << (n ? times[(n - 1) * 99 / 100] : 0.)
                            << ',' << (n ? times.back() : 0.) << '\n';
        }
        std::cout << "Generated " << generated << " scores; " << validationFailures
                  << " validation failures; exported " << exported
                  << " representative structural examples.\n";
    }
};

std::uint32_t seedFor(int a, int b, int c, int d, int e, int repeat) {
    std::uint32_t value = 0x9e3779b9u;
    const int indices[] = {a, b, c, d, e, repeat};
    for (int index : indices) {
        value ^= std::uint32_t(index + 1) + 0x9e3779b9u + (value << 6) + (value >> 2);
        value *= 0x85ebca6bu;
    }
    return value ? value : 1;
}

}

int main(int argc, char** argv) {
    const bool smoke = argc == 3 && std::string(argv[2]) == "--smoke";
    const bool single = argc == 9 && std::string(argv[2]) == "--single";
    if (argc != 2 && !smoke && !single) {
        std::cerr << "Provide an existing output directory, optionally --smoke or "
                     "--single seed length density complexity attachment space\n";
        return 2;
    }
    Diagnostics run(argv[1]);
    if (!run.summary || !run.events || !run.hierarchy || !run.gestures || !run.validation) {
        std::cerr << "Cannot open R5b diagnostic output files\n";
        return 2;
    }
    const double complexities[] = {-10., -9., -8., -7., -6., -5., -4., -3., -2.,
        -1., 0., 1., 2., 3., 4., 5., 6., 7., 8., 9., 10.};
    const double lengths[] = {1., 2., 3.5, 4., 5.5, 7.5, 8., 12., 16.};
    const double densities[] = {-10., -6., 0., 5., 10.};
    const double attachments[] = {0., .3, .6, 1.};
    const double spaces[] = {0., .3, .6, 1.};
    const double interactionComplexities[] = {-10., 0., 10.};
    Settings settings;
    if (single) {
        const std::uint32_t seed = std::uint32_t(std::strtoul(argv[3], nullptr, 10));
        settings.length = std::strtod(argv[4], nullptr);
        settings.density = std::strtod(argv[5], nullptr);
        settings.complexity = std::strtod(argv[6], nullptr);
        settings.character.metricAttachment = std::strtod(argv[7], nullptr);
        settings.character.space = std::strtod(argv[8], nullptr);
        const bool ok = run.sample("single-replay", seed, settings, "replay");
        run.writeAggregates();
        return ok ? 0 : 1;
    }
    if (smoke) {
        for (int ci = 0; ci < 21; ++ci)
            for (int ai = 0; ai < 2; ++ai)
                for (int si = 0; si < 2; ++si) {
                    settings.complexity = complexities[ci];
                    settings.character.metricAttachment = ai ? 1. : 0.;
                    settings.character.space = si ? 1. : 0.;
                    std::string label;
                    if (ci == 0 && ai == 0 && si == 0) label = "simple-independent";
                    if (ci == 0 && ai == 1 && si == 0) label = "simple-metrical";
                    if (ci == 20 && ai == 0 && si == 0) label = "complex-independent";
                    if (ci == 20 && ai == 1 && si == 0) label = "complex-metrical";
                    if (!run.sample("complexity-grid",
                        seedFor(ci, 0, 0, ai, si, 0), settings, label))
                        return 1;
                }
        run.writeAggregates();
        return run.validationFailures ? 1 : 0;
    }
    for (int ci = 0; ci < 21; ++ci)
        for (int li = 0; li < 9; ++li)
            for (int di = 0; di < 5; ++di)
                for (int ai = 0; ai < 4; ++ai)
                    for (int si = 0; si < 4; ++si)
                        for (int repeat = 0; repeat < 8; ++repeat) {
                            settings.complexity = complexities[ci];
                            settings.length = lengths[li];
                            settings.density = densities[di];
                            settings.character.metricAttachment = attachments[ai];
                            settings.character.space = spaces[si];
                            std::string label;
                            if (li == 3 && di == 2 && si == 0 && repeat == 0) {
                                if (ci == 0 && ai == 0) label = "simple-independent";
                                if (ci == 0 && ai == 3) label = "simple-metrical";
                                if (ci == 20 && ai == 0) label = "complex-independent";
                                if (ci == 20 && ai == 3) label = "complex-metrical";
                            }
                            if (!run.sample("complexity-grid",
                                seedFor(ci, li, di, ai, si, repeat), settings, label))
                                return 1;
                        }

    for (int ci = 0; ci < 3; ++ci)
        for (int ai = 0; ai < 4; ++ai)
            for (int repeat = 0; repeat < 100; ++repeat) {
                settings.length = 4.;
                settings.density = 0.;
                settings.complexity = interactionComplexities[ci];
                settings.character.metricAttachment = attachments[ai];
                settings.character.space = .3;
                if (!run.sample("attachment-sweep",
                    seedFor(ci, ai, 0, 0, 0, repeat), settings))
                    return 1;
            }

    for (int ci = 0; ci < 3; ++ci)
        for (int si = 0; si < 4; ++si)
            for (int repeat = 0; repeat < 100; ++repeat) {
                settings.length = 4.;
                settings.density = 0.;
                settings.complexity = interactionComplexities[ci];
                settings.character.metricAttachment = .6;
                settings.character.space = spaces[si];
                if (!run.sample("space-sweep",
                    seedFor(ci, si, 1, 0, 0, repeat), settings))
                    return 1;
            }

    for (double density : {0., 10.})
        for (double complexity : {-10., -5., 0., 3., 6., 8., 9., 10.})
            for (unsigned seed = 1; seed <= 1000; ++seed) {
                settings.length = 4.;
                settings.range = 8;
                settings.density = density;
                settings.complexity = complexity;
                settings.character.metricAttachment = .6;
                settings.character.space = .3;
                if (!run.sample("historical-default", seed * 2654435761u, settings))
                    return 1;
                settings.character.space = 0.;
                if (!run.sample("historical-space-zero", seed * 2654435761u, settings))
                    return 1;
                if (density == 0.) {
                    if (!run.sample("historical-fixed-count", seed * 2654435761u, settings))
                        return 1;
                }
            }
    run.writeAggregates();
    return run.validationFailures ? 1 : 0;
}
