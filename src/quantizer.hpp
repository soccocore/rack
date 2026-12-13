#pragma once

#include <array>

namespace quantizer {

constexpr int kDegrees = 8;
constexpr int kOthers = kDegrees - 1;
constexpr int kMinPitches = 1;
constexpr int kMaxPitches = kOthers;
constexpr unsigned kAllDegrees = (1u << kDegrees) - 1;

// Row r starts with cantus harmonic 8 + r, followed by the other seven
// harmonics in the order the PITCHES control enables them.
constexpr int OTONAL_HARMONY[kDegrees][kDegrees] = {
    { 8, 12, 10, 15,  9, 14, 11, 13 },
    { 9, 12, 15, 10,  8, 14, 11, 13 },
    {10, 15, 12,  8,  9, 14, 11, 13 },
    {11,  8, 12, 10, 15,  9, 14, 13 },
    {12,  8, 10, 15,  9, 14, 11, 13 },
    {13,  8, 12, 10, 15,  9, 14, 11 },
    {14,  8, 12, 10, 15,  9, 11, 13 },
    {15, 10, 12,  8,  9, 14, 11, 13 }
};

// Degree d is harmonic 8 + d. An index is octave * 8 + degree, so index 0 is
// harmonic 8 at 0 V, matching cantus::voltage().
int degreeOf(int index);
int harmonicOf(int index);
float voltage(int index);

// Nearest index whose degree bit is set in mask; ties resolve downward.
int quantize(float volts, unsigned mask);

// Degree bits of the nearest harmonic to each voltage, in any octave.
unsigned degreeMask(const float* volts, int count);

// Quantizes volts to mask. If mask is empty, holds lastVolts when its pitch is
// in fallbackMask, and otherwise moves it to the nearest fallbackMask pitch.
int quantizeOrHold(float volts, float lastVolts, unsigned mask, unsigned fallbackMask);

// Applies manual and OMIT exclusions, preserving a manually enabled fallback.
int quantizeWithExclusions(float volts, float lastVolts, unsigned tableMask,
                           unsigned available, unsigned avoided);

// The seven other degrees in OTONAL_HARMONY order for the cantus index.
std::array<int, kOthers> rank(int cantusIndex);

int pitchCount(float knob, float cv, bool connected);
unsigned enabledMask(const std::array<int, kOthers>& order, int count,
                     bool includeCantus, int cantusDegree);
unsigned selectedMask(const std::array<int, kOthers>& order, int count,
                      bool includeCantus, int cantusDegree, bool rootConnected);

}
