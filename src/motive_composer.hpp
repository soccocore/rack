#pragma once

#include "motive.hpp"

namespace motive {

// One definition of the rhythmic vocabulary that Complexity opens, shared by the composer and
// by Variation. Below the triplet threshold rhythm is binary (even, dotted, additive 2+3).
constexpr double kTripletComplexity = .35;
constexpr double kQuintupletComplexity = .42;
constexpr double kSeptupletComplexity = .62;
constexpr double kNestedTupletComplexity = .62;
// Every composed duration lies on this grid (2^6 * 3 * 5 * 7 per beat) so Variation's exact
// rational operations stay bounded.
constexpr int kRhythmGrid = 6720;

// R6.1: Complexity scales the influence of Space. There are no written rests at or below -6 V,
// and Space has its full R6 influence from +2 V. Settings keep the raw Space value; every reader
// applies this once to the raw value.
inline double spaceInfluence(double complexity) {
    const double x = (complexity + 6.) / 8.;
    return x > 0. ? (x < 1. ? x : 1.) : 0.;
}

inline double effectiveSpace(const Settings& settings) {
    const double space = settings.character.space;
    return (space > 0. ? (space < 1. ? space : 1.) : 0.) * spaceInfluence(settings.complexity);
}

namespace composer {

// Working memory for one engine's compositions; allocated once, outside the audio path.
struct Workspace;
Workspace* createWorkspace();
void destroyWorkspace(Workspace* workspace);

// Composes one complete candidate: metre, written rhythm with rests, pitches, plan, metric and
// gestural hierarchies and melodic skeleton. Performance and expression are not generated.
// With a metric reference the committed metrical hierarchy is reused exactly.
// Allocation-free and bounded; safe on the audio thread.
void compose(Score& score, const Settings& settings, Rng& rng, const Score* metricReference,
             Workspace& workspace);

// Pitch-centred quality used to choose between candidates and by Variation's cost:
// recurrence of the germ, contour clarity, range use, repetition and leap handling.
double melodicQuality(const Score& score);

}
}
