// Matched-seed comparison of committed motives. Compiles unchanged against the R5c baseline and
// the R6 tree; every measure is computed here from the written result (never from plan labels)
// so both revisions are described by the same yardstick.
//   motive-comparison <output.csv> [seeds per cell = 3]
#include "motive.hpp"
#include "motive_engraving.hpp"
#include "motive_r5b.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <memory>
#include <string>

using namespace motive;

namespace {

int oddPart(std::int64_t d) {
    while (d > 0 && d % 2 == 0) d /= 2;
    return int(d);
}

double indigestibility(std::int64_t n) {
    double r = 0.;
    for (std::int64_t p = 2; p * p <= n; ++p)
        while (n % p == 0) { r += 2. * (p - 1.) * (p - 1.) / p; n /= p; }
    if (n > 1) r += 2. * (n - 1.) * (n - 1.) / n;
    return r;
}

struct Row {
    // pitch
    double rangeUse = 0., meanInterval = 0., intervalEntropy = 0., repeats = 0., oscillation = 0.;
    double recurrence = 0., characteristic = 0., distinct = 0., climaxUnique = 0., leapRecovery = -1., tension = 0.;
    double stepsOnShort = -1., leapsOnHeavy = -1., stepsAll = -1., heavierAll = -1.;
    int maxRun = 0;
    // rhythm
    double overall = 0., mathematical = 0., compositional = 0., alignment = 0., silence = 0.;
    double subdivision = 0., tupletNotes = 0., awkward = 0., beatOnsets = 0., npvi = 0.;
    int distinctDurations = 0, rests = 0;
    double shortest = 0.;
    // notation
    int proportional = 0, crowded = 0, collisions = 0, extended = 0, systems = 0;
    // timing and variation
    double composeUs = 0., playMidUs = 0., playIndependentUs = 0., distanceMid = 0., distanceHigh = 0.;
};

void pitchMeasures(const Score& s, Row& r) {
    const int n = s.count;
    if (n < 2) return;
    int low = s.events[0].degree, high = low, zeros = 0, run = 1, osc = 0;
    int histogram[129] = {};
    double sum = 0.;
    for (int i = 1; i < n; ++i) {
        const int d = s.events[i].degree - s.events[i - 1].degree;
        low = std::min(low, s.events[i].degree);
        high = std::max(high, s.events[i].degree);
        sum += std::abs(d);
        ++histogram[std::max(-64, std::min(64, d)) + 64];
        if (!d) { ++zeros; r.maxRun = std::max(r.maxRun, ++run); }
        else run = 1;
        if (i >= 3) {
            const int a = s.events[i - 2].degree - s.events[i - 3].degree;
            const int b = s.events[i - 1].degree - s.events[i - 2].degree;
            osc += d && a == d && b == -d && std::abs(d) <= 2;
        }
    }
    r.maxRun = std::max(r.maxRun, 1);
    r.rangeUse = double(high - low) / std::max(1, s.settings.range);
    r.meanInterval = sum / (n - 1);
    r.repeats = double(zeros) / (n - 1);
    r.oscillation = n > 3 ? double(osc) / (n - 3) : 0.;
    double entropy = 0.;
    for (int k = 0; k < 129; ++k)
        if (histogram[k]) {
            const double p = double(histogram[k]) / (n - 1);
            entropy -= p * std::log2(p);
        }
    r.intervalEntropy = n > 2 ? entropy / std::log2(std::min(n - 1, 16)) : 0.;
    bool seen[129] = {};
    int distinct = 0;
    for (int i = 0; i < n; ++i) if (!seen[s.events[i].degree + 64]) { seen[s.events[i].degree + 64] = true; ++distinct; }
    r.distinct = double(distinct) / n;
    int atHigh = 0;
    for (int i = 0; i < n; ++i) atHigh += s.events[i].degree == high;
    r.climaxUnique = atHigh == 1;
    // Identity: share of 3-interval shapes that recur elsewhere (transposed, inverted or retrograde).
    if (n >= 7) {
        int windows = 0, recurring = 0, shaped = 0, shapedRecurring = 0;
        for (int a = 0; a + 3 < n; ++a) {
            ++windows;
            bool leap = false;
            for (int j = 0; j < 3; ++j) leap |= std::abs(s.events[a + j + 1].degree - s.events[a + j].degree) >= 2;
            shaped += leap;
            bool found = false;
            for (int b = 0; b + 3 < n && !found; ++b) {
                if (std::abs(a - b) < 3) continue;
                bool exact = true, inverted = true, retrograde = true;
                for (int j = 0; j < 3; ++j) {
                    const int x = s.events[a + j + 1].degree - s.events[a + j].degree;
                    const int y = s.events[b + j + 1].degree - s.events[b + j].degree;
                    const int z = s.events[b + 3 - j].degree - s.events[b + 2 - j].degree;
                    exact &= x == y;
                    inverted &= x == -y;
                    retrograde &= x == -z;
                }
                found = exact || inverted || retrograde;
            }
            recurring += found;
            shapedRecurring += found && leap;
        }
        r.recurrence = double(recurring) / windows;
        r.characteristic = shaped ? double(shapedRecurring) / shaped : 0.;
    }
    int leaps = 0, recovered = 0, shortNotes = 0, shortSteps = 0, heavyLeaps = 0, steps = 0, heavier = 0;
    const double mean = s.length / n;
    for (int i = 1; i < n; ++i) {
        const int d = s.events[i].degree - s.events[i - 1].degree;
        steps += std::abs(d) <= 2;
        {
            const int w = s.written.attackToWritten[i], v = s.written.attackToWritten[i - 1];
            heavier += metricImportanceAt(s, s.written.events[w].onset) + s.events[i].span / mean >=
                       metricImportanceAt(s, s.written.events[v].onset) + s.events[i - 1].span / mean;
        }
        if (std::abs(d) >= 3) {
            ++leaps;
            if (i + 1 < n) {
                const int e = s.events[i + 1].degree - s.events[i].degree;
                recovered += e * d < 0 && std::abs(e) <= 2;
            }
            const int w = s.written.attackToWritten[i], v = s.written.attackToWritten[i - 1];
            const double heavy = metricImportanceAt(s, s.written.events[w].onset) + s.events[i].span / mean;
            const double before = metricImportanceAt(s, s.written.events[v].onset) + s.events[i - 1].span / mean;
            heavyLeaps += heavy >= before;
        }
        if (s.events[i - 1].span < .75 * mean) {
            ++shortNotes;
            shortSteps += std::abs(d) <= 2;
        }
    }
    if (leaps) {
        r.leapRecovery = double(recovered) / leaps;
        r.leapsOnHeavy = double(heavyLeaps) / leaps;
    }
    if (shortNotes) r.stepsOnShort = double(shortSteps) / shortNotes;
    r.stepsAll = double(steps) / (n - 1);
    r.heavierAll = double(heavier) / (n - 1);
    double tension = 0.;
    for (int i = 0; i < n; ++i) tension += tenneyHeight(s.mode, 0, s.events[i].degree) / 12.;
    r.tension = tension / n;
}

void rhythmMeasures(const Score& s, Row& r) {
    const auto m = r5b::measure(s);
    r.overall = m.overall;
    r.mathematical = m.mathematical;
    r.compositional = m.compositional;
    r.alignment = m.alignment;
    r.silence = m.silence;
    r.npvi = m.npviIntervals;
    RationalBeat values[kMaxWrittenEvents];
    int kinds = 0, tuplet = 0, awkward = 0, onBeat = 0;
    double subdivision = 0.;
    r.shortest = 1e9;
    for (int i = 0; i < s.written.count; ++i) {
        const auto& e = s.written.events[i];
        bool known = false;
        for (int k = 0; k < kinds; ++k) known |= values[k] == e.duration;
        if (!known) values[kinds++] = e.duration;
        r.shortest = std::min(r.shortest, e.duration.beats());
        if (e.kind == WrittenEventKind::Rest) { ++r.rests; continue; }
        tuplet += oddPart(e.duration.denominator()) > 1;
        awkward += oddPart(e.duration.numerator()) > 3 && e.duration.denominator() > 1 &&
                   oddPart(e.duration.denominator()) > 1;
        onBeat += e.onset.denominator() == 1;
        // Barlow indigestibility of the subdivision needed to reach the onset within its beat.
        subdivision += indigestibility(e.onset.denominator());
    }
    r.distinctDurations = kinds;
    r.tupletNotes = double(tuplet) / s.count;
    r.awkward = double(awkward) / s.count;
    r.beatOnsets = double(onBeat) / s.count;
    r.subdivision = subdivision / s.count;
}

void notationMeasures(const Score& s, Row& r) {
    const auto l = engraving::layout(s, 284.5f, 177.6f);
    r.proportional = l.unrenderable;
    r.crowded = l.crowded;
    r.collisions = l.collisionKinds.major();
    r.extended = l.collisionKinds.extended();
    r.systems = l.systemCount;
}

double micros(std::chrono::steady_clock::time_point a, std::chrono::steady_clock::time_point b) {
    return std::chrono::duration<double, std::micro>(b - a).count();
}

}

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: motive-comparison <output.csv> [seeds]\n");
        return 2;
    }
    const int seeds = argc > 2 ? std::atoi(argv[2]) : 3;
    std::ofstream out(argv[1]);
    out << "length,density,complexity,range,attachment,space,seed,attacks,"
           "range_use,mean_interval,interval_entropy,repeats,max_run,oscillation,recurrence,characteristic,distinct_pitch,"
           "climax_unique,leap_recovery,leaps_on_heavy,steps_on_short,steps_all,heavier_all,tension,"
           "r5b_overall,r5b_mathematical,r5b_compositional,alignment,silence,npvi,subdivision,tuplet_notes,"
           "awkward_units,beat_onsets,distinct_durations,rests,shortest,"
           "proportional,crowded,collisions,extended,systems,compose_us,play_mid_us,play_independent_us,"
           "distance_mid,distance_high\n";
    const double lengths[] = {2., 4., 8.};
    const double densities[] = {-8., -3., 2., 7.};
    const double complexities[] = {-10., -6., -2., 2., 6., 10.};
    const int ranges[] = {4, 10, 24};
    const double attachments[] = {0., .5, 1.};
    const double spaces[] = {0., .3, .7};
    std::unique_ptr<Engine> engine;
    std::uint32_t counter = 0;
    for (double length : lengths)
    for (double density : densities)
    for (double complexity : complexities)
    for (int range : ranges)
    for (double attachment : attachments)
    for (double space : spaces)
    for (int seed = 1; seed <= seeds; ++seed) {
        Settings s;
        s.length = length; s.density = density; s.complexity = complexity; s.range = range;
        s.mode = int(counter % 8);
        s.character.metricAttachment = attachment; s.character.space = space;
        ++counter;
        engine.reset(new Engine(counter * 2654435761u + 0x9E3779B9u));
        Row r;
        auto t0 = std::chrono::steady_clock::now();
        engine->reset(s);
        auto t1 = std::chrono::steady_clock::now();
        r.composeUs = micros(t0, t1);
        engine->commit(engine->base);
        const Score& base = engine->base;
        pitchMeasures(base, r);
        rhythmMeasures(base, r);
        notationMeasures(base, r);
        t0 = std::chrono::steady_clock::now();
        engine->start(.5);
        t1 = std::chrono::steady_clock::now();
        r.playMidUs = micros(t0, t1);
        r.distanceMid = engine->variationReport.distance.overall;
        engine->start(.9);
        r.distanceHigh = engine->variationReport.distance.overall;
        t0 = std::chrono::steady_clock::now();
        engine->start(1.);
        t1 = std::chrono::steady_clock::now();
        r.playIndependentUs = micros(t0, t1);
        out << length << ',' << density << ',' << complexity << ',' << range << ',' << attachment << ','
            << space << ',' << seed << ',' << base.count << ','
            << r.rangeUse << ',' << r.meanInterval << ',' << r.intervalEntropy << ',' << r.repeats << ','
            << r.maxRun << ',' << r.oscillation << ',' << r.recurrence << ',' << r.characteristic << ',' << r.distinct << ','
            << r.climaxUnique << ',' << r.leapRecovery << ',' << r.leapsOnHeavy << ',' << r.stepsOnShort << ',' << r.stepsAll << ',' << r.heavierAll << ','
            << r.tension << ',' << r.overall << ',' << r.mathematical << ',' << r.compositional << ','
            << r.alignment << ',' << r.silence << ',' << r.npvi << ',' << r.subdivision << ','
            << r.tupletNotes << ',' << r.awkward << ',' << r.beatOnsets << ',' << r.distinctDurations << ','
            << r.rests << ',' << r.shortest << ',' << r.proportional << ',' << r.crowded << ','
            << r.collisions << ',' << r.extended << ',' << r.systems << ',' << r.composeUs << ','
            << r.playMidUs << ',' << r.playIndependentUs << ',' << r.distanceMid << ',' << r.distanceHigh << '\n';
    }
    return 0;
}
