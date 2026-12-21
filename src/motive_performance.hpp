#pragma once

#include "motive_expression.hpp"
#include <array>
#include <cstdint>

namespace motive {

enum class Articulation : std::uint8_t { Legato, Rearticulated, Portato, Staccato, Count };

struct PerformanceEvent {
    double onset = 0.;
    float importance = 0.f, harmonicTension = 0.f;
    float modalHeight = 0.f, structuralHeight = 0.f, localHeight = 0.f;
    float gapSeconds = 0.f, gapFraction = 0.f;
    Articulation articulation = Articulation::Legato;
};

struct PerformancePlan {
    int count = 0, groups = 0;
    float motivePhrasing = 0.f, gesturePhrasing = 0.f, durationContrast = 0.f;
    float harmonicEmphasis = 0.f, agogicEmphasis = 0.f, punctuation = 0.f;
    float repeatedNotes = 0.f, timingStrength = 0.f, connectedness = 0.f;
    float dynamicTiming = 0.f, expectation = 0.f, accentStrength = 0.f;
    std::uint8_t timingRelation = 0;
    std::array<Articulation, kMaxEvents> gestures{};
    std::array<PerformanceEvent, kMaxEvents> events{};
};

struct Score;
struct Rng;
struct VariationCorrespondence;
bool operator==(const PerformancePlan& a, const PerformancePlan& b);
bool validPerformance(const Score& score);
void generatePerformance(Score& score, Rng& rng);
// With a correspondence, timing and articulation are inherited from corresponding base
// attacks even when attack counts or written positions differ; removed attacks are never used.
void varyPerformance(Score& score, const Score& base, Rng& rng, double amount,
                     const VariationCorrespondence* correspondence = nullptr,
                     bool preserveCategories = false);
bool constrainPerformanceToWrittenPassages(Score& score);
// Performed inter-onset interval, including any written silence.
double performedSpan(const Score& score, int index);
// Before articulation, capped at a following written rest.
double performedNoteEnd(const Score& score, int index);
double performanceScoreTime(const Score& score, int index, double performedBeat);

}
