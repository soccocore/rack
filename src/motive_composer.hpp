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
