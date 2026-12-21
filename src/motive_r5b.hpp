#pragma once

#include "motive.hpp"

namespace motive {
namespace r5b {

struct Measures {
    double barlow = 0.;
    double tenney = 0.;
    double approximateTenney = 0.;
    double hierarchy = 0.;
    double durationEntropy = 0.;
    double approximateEntropy = 0.;
    double npviNotes = 0.;
    double npviIntervals = 0.;
    double npviTimeline = 0.;
    double mathematical = 0.;
    double compositional = 0.;
    double overall = 0.;
    double coherence = 0.;
    double alignment = 0.;
    double silence = 0.;
    double occupancy = 1.;
    double requestedSilence = 0.;
    double targetSilence = 0.;
    double feasibleSilence = 0.;
    double localComplexityMaximum = 0.;
    double localComplexity = 0.;
    double localComplexityTarget = 0.;
    int rests = 0;
    int maxDepth = 0;
    bool fallback = false, silenceAdapted = false;
};

double integerIndigestibility(std::uint32_t value);
double tenneyHeight(const RationalBeat& first, const RationalBeat& second);
double nPvi(const RationalBeat* durations, int count);
double localComplexityTarget(const RhythmPlan& plan, double position);
double targetSilenceFraction(double space, double variation);
enum class MeasureScope { Variation, Selection, Diagnostics };
Measures measure(const Score& score, MeasureScope scope = MeasureScope::Diagnostics);
double selectionScore(const Score& score, const Measures& measures);

}
}
