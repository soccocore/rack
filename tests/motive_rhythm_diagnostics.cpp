#include "../src/motive_rhythm.hpp"

#include <chrono>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <set>
#include <sstream>
#include <string>

using namespace motive;

namespace {

const char* characters[] = {"regular", "syncopated", "additive", "proportional",
    "well-formed", "balanced-irregular", "gestural", "fragmented", "nonmetrical"};
const char* hierarchies[] = {"binary", "ternary", "mixed", "2+2+3", "2+3+2",
    "3+2+2", "3+4", "4+3"};

struct Aggregate {
    int count = 0, paired = 0;
    double npvi = 0., tenney = 0., coverage = 0., clarity = 0., syncopation = 0.;
    double elapsed = 0., worst = 0.;
    std::set<std::string> patterns;
};

struct Runner {
    std::ofstream summary, events;
    std::map<std::string, Aggregate> groups;
    bool example[int(RhythmCharacter::Count)] = {};
    bool completeEvents = false;
    int id = 0;

    Runner(const std::string& directory, bool complete)
        : summary(directory + "/rhythm-summary.csv"), events(directory + "/rhythm-events.csv"),
          completeEvents(complete) {
        summary << "corpus,id,seed,length,density,complexity,range,mode,attacks,character,hierarchy,"
                   "metric_strength,target_complexity,mean_duration,min_duration,max_duration,cv,"
                   "distinct_durations,duration_categories,entropy,category_entropy,npvi,tenney,tolerant_tenney,"
                   "structural_tenney,mathematical_complexity,subdivision_proxy,dotted_events,triplet_events,"
                   "complete_triplet_events,incomplete_triplet_events,alignment,syncopation,pulse_clarity,"
                   "pulse_ambiguity,pulse_stability,quarter_coverage,centroid,centroid_displacement,"
                   "balance,evenness,opening_fraction,middle_fraction,ending_fraction,gestures,derived_gestures,"
                   "transformation_flags,literal_recurrence,transformed_recurrence,coherence,"
                   "pair_only,mean_performed_deviation,generation_us,mean_onset_depth,max_onset_depth,"
                   "binary_onsets,ternary_onsets,unclassified_onsets\n";
        events << "corpus,id,event,gesture,source_gesture,cell,written_onset,written_duration,ticks,"
                  "performed_onset,performed_duration,pitch_degree,pitch_voltage,metric_importance,local_syncopation,"
                  "duration_contrast,tenney,subdivision_proxy,structural,structural_importance,articulation,expressive_emphasis\n";
        summary << std::setprecision(10);
        events << std::setprecision(10);
    }

    bool sample(const char* corpus, unsigned seedId, const Settings& settings, bool matched,
                int requiredCount = 0) {
        unsigned seed = seedId * 2654435761u;
        Engine engine(seed);
        auto start = std::chrono::steady_clock::now();
        engine.reset(settings);
        double micros = std::chrono::duration<double, std::micro>(
            std::chrono::steady_clock::now() - start).count();
        const Score& s = engine.base;
        if (requiredCount && s.count != requiredCount) return false;
        const rhythm::Measures m = rhythm::measure(s);
        const int character = int(s.plan.rhythm.character);
        const int hierarchy = int(s.plan.rhythm.hierarchy);
        double minimum = s.length, maximum = 0., variance = 0., performed = 0., structuralHeight = 0.;
        int regions[3] = {}, derived = 0, transforms = 0;
        for (int k = 0; k < s.plan.groups; ++k) {
            derived += s.plan.gestures[k].source >= 0;
            unsigned bits = s.plan.gestures[k].transforms;
            while (bits) { transforms += bits & 1; bits >>= 1; }
        }
        const double mean = s.length / s.count;
        bool paired = s.count >= 2 && s.count % 2 == 0;
        std::ostringstream pattern;
        for (int i = 0; i < s.count; ++i) {
            double span = s.events[i].span;
            minimum = std::min(minimum, span);
            maximum = std::max(maximum, span);
            variance += (span - mean) * (span - mean);
            performed += std::abs(performedSpan(s, i) - span) / span;
            ++regions[std::min(2, int(3. * s.events[i].onset / s.length))];
            const auto& group = s.plan.gestures[s.events[i].group];
            double end = group.first + group.size < s.count ?
                s.events[group.first + group.size].onset : s.length;
            int groupTicks = int(std::round((end - s.events[group.first].onset) * notation::ticksPerBeat));
            structuralHeight += rhythm::tenney(int(std::round(span * notation::ticksPerBeat)), groupTicks);
            pattern << int(std::round(span * notation::ticksPerBeat)) << ':';
            if (i % 2 == 1)
                paired &= std::abs(span + s.events[i - 1].span - .5) < 1e-8;
        }
        ++id;
        summary << corpus << ',' << id << ',' << seed << ',' << s.length << ','
                << settings.density << ',' << settings.complexity << ',' << settings.range << ','
                << settings.mode << ',' << s.count << ',' << characters[character] << ','
                << hierarchies[hierarchy] << ',' << s.plan.rhythm.metricStrength << ','
                << s.plan.rhythm.complexity << ',' << mean << ',' << minimum << ',' << maximum << ','
                << std::sqrt(variance / s.count) / mean << ',' << m.distinct << ',' << m.categories << ','
                << m.entropy << ',' << m.categoryEntropy << ',' << m.npvi << ',' << m.tenney << ','
                << m.proportional << ',' << structuralHeight / s.count << ','
                << rhythm::mathematicalComplexity(s, m) << ',' << m.subdivision << ',' << m.dotted << ',' << m.triplets << ','
                << m.completeTripletEvents << ',' << m.incompleteTripletEvents << ',' << m.alignment << ','
                << m.syncopation << ',' << m.pulseClarity << ',' << m.pulseAmbiguity << ','
                << m.pulseStability << ',' << m.quarterCoverage << ',' << m.centroid << ','
                << m.centroidDisplacement << ',' << m.balance << ',' << m.evenness << ','
                << double(regions[0]) / s.count << ',' << double(regions[1]) / s.count << ','
                << double(regions[2]) / s.count << ',' << s.plan.groups << ',' << derived << ','
                << transforms << ',' << m.recurrence << ',' << m.transformedRecurrence << ','
                << m.coherence << ',' << paired << ',' << performed / s.count << ',' << micros << ','
                << m.meanSubdivisionDepth << ',' << m.maxSubdivisionDepth << ','
                << m.binarySubdivisions << ',' << m.ternarySubdivisions << ','
                << m.unclassifiedSubdivisions << '\n';
        if (completeEvents || (!example[character] && settings.complexity >= 0. && s.count >= 4) ||
            (matched && seedId == 1)) {
            if (settings.complexity >= 0. && s.count >= 4) example[character] = true;
            for (int i = 0; i < s.count; ++i) {
                const auto& e = s.events[i];
                const auto& g = s.plan.gestures[e.group];
                int ticks = int(std::round(e.span * notation::ticksPerBeat));
                int previous = i ? int(std::round(s.events[i - 1].span * notation::ticksPerBeat)) : ticks;
                events << corpus << ',' << id << ',' << i << ',' << e.group << ',' << g.source << ','
                       << int(g.cell) << ',' << e.onset << ',' << e.span << ',' << ticks << ','
                       << s.interpretation.events[i].onset << ',' << performedSpan(s, i) << ','
                       << e.degree << ',' << modePitch(s.mode, e.degree) << ','
                       << rhythm::metricImportance(s.plan.rhythm.hierarchy,
                           int(std::round(e.onset * notation::ticksPerBeat))) << ','
                       << rhythm::localSyncopation(s, i) << ','
                       << (i ? 2. * std::abs(ticks - previous) / (ticks + previous) : 0.) << ','
                       << rhythm::tenney(ticks, previous) << ','
                       << rhythm::bounded(std::log2(std::max(1., 96. / ticks)) / 4.) << ','
                       << structural(s, i) << ',' << s.interpretation.events[i].importance << ','
                       << int(s.interpretation.events[i].articulation) << ',' << e.accent << '\n';
            }
        }
        if (matched) {
            std::ostringstream key;
            key << "density=" << settings.density << " complexity=" << settings.complexity;
            Aggregate& a = groups[key.str()];
            ++a.count;
            a.paired += paired;
            a.npvi += m.npvi; a.tenney += m.tenney; a.coverage += m.quarterCoverage;
            a.clarity += m.pulseClarity; a.syncopation += m.syncopation;
            a.elapsed += micros; a.worst = std::max(a.worst, micros);
            a.patterns.insert(pattern.str());
        }
        return true;
    }

    void report() const {
        for (const auto& entry : groups) {
            const auto& a = entry.second;
            std::cout << entry.first << " n=" << a.count << " unique=" << a.patterns.size()
                      << " nPVI=" << a.npvi / a.count << " tenney=" << a.tenney / a.count
                      << " quarterCoverage=" << a.coverage / a.count
                      << " pairOnly=" << double(a.paired) / a.count
                      << " pulse=" << a.clarity / a.count << " sync=" << a.syncopation / a.count
                      << " mean_us=" << a.elapsed / a.count << " worst_us=" << a.worst << '\n';
        }
    }
};

} // namespace

int main(int argc, char** argv) {
    if (argc != 2 && !(argc == 3 && std::string(argv[2]) == "--all-events")) {
        std::cerr << "Provide an existing output directory and optionally --all-events\n";
        return 2;
    }
    Runner run(argv[1], argc == 3);
    if (!run.summary || !run.events) {
        std::cerr << "Cannot open output CSV files\n";
        return 2;
    }
    Settings s;
    s.length = 4.;
    s.range = 8;
    for (double density : {0., 10.})
        for (double complexity : {-10., -5., 0., 3., 6., 8., 9., 10.})
            for (unsigned seed = 1; seed <= 1000; ++seed) {
                s.density = density;
                s.complexity = complexity;
                s.mode = seed % 8;
                run.sample("matched", seed, s, true);
            }
    for (double complexity : {-10., -5., 0., 3., 6., 8., 9., 10.}) {
        s.density = 0.;
        s.complexity = complexity;
        int accepted = 0;
        for (unsigned seed = 1; accepted < 1000 && seed <= 100000; ++seed) {
            s.mode = seed % 8;
            accepted += run.sample("fixed-count-filtered", seed, s, false, 9);
        }
        if (accepted != 1000) {
            std::cerr << "Could not obtain fixed-count sample\n";
            return 1;
        }
    }
    unsigned seed = 100000;
    for (double length : {1., 2., 3.5, 4., 7.5, 8., 12., 16.})
        for (double density : {-10., -6., 0., 5., 10.})
            for (double complexity : {-10., -8., -6., -4., -3., -2., 0.,
                                      2., 3., 4., 6., 8., 9., 10.})
                for (int repeat = 0; repeat < 20; ++repeat) {
                    s.length = length;
                    s.density = density;
                    s.complexity = complexity;
                    s.mode = repeat % 8;
                    s.range = 8;
                    run.sample("balanced", ++seed, s, false);
                }
    run.report();
    if (!run.summary || !run.events) {
        std::cerr << "Error writing CSV files\n";
        return 1;
    }
}
