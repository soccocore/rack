#pragma once
// Bowed Strings R8.2: operating ranges CLASS, CONT and ELEC.
//
// A range says how far a control may go; the control says how far it does go. All mappings share one
// neutral point, so an instrument at neutral settings is the same cello in every range, and close to
// neutral the three ranges feel alike: the additional territory of CONT and ELEC opens cubically
// towards the ends of the knob. The numbers and their reasons are in docs/Strings/R82-PARAMETER-RANGES.md.

#include "strings_performer.hpp"

#include <string>

namespace strings {

enum Ranged {
    // performance
    kForce, kVelocity, kPosition, kInclination, kHuman, kVibratoDepth, kVibratoRate, kBowWidth, kIntonation, kPortamento,
    // instrument
    kStiffness, kDamping, kSize, kResonance, kRosin, kCoupling, kSympathetic, kBridgeCurve,
    kRangedCount
};
constexpr int kPerformanceCount = kStiffness;   // the first group

struct RangeSpec {
    const char* name;
    double knobLo, knobHi, neutral;       // knob travel and its neutral point
    double value;                         // physical value at neutral
    double below[3], above[3];            // physical change at the low and high end in CLASS, CONT, ELEC
    double curve;                         // exponent of the CLASS part (1 = linear)
    bool geometric;                       // extents interpolate geometrically between ranges
};
const RangeSpec& rangeSpec(int p);

// range: 0 CLASS, 1 CONT, 2 ELEC, continuous in between. The knob is clamped to its travel, so CV added
// to a knob can never reach beyond the knob's own ends.
double rangedValue(int p, double knob, double range);
double knobFor(int p, double value, double range);    // inverse (clamped to the travel)
bool withinRange(int p, double value, double range);
double rangeLow(int p, double range);
double rangeHigh(int p, double range);
std::string describe(int p, double value);            // value with units, for tooltips
const char* about(int p);                             // one line on what the control does

// Precedence: parameter override, then group override, then the master. -1 inherits.
double effectiveRange(int p, double master, int group, int individual);

// Fills the musician's and the instrument's inputs from physical values.
void applyRanged(int p, double value, PerformerInput& in, Construction& c, double& flatness);

// Knob values saved by R7-R8.1.1 mapped to the same physical value: the range that contains it (never
// below CONT, whose territory includes what those knobs reached) and the new knob position. With a
// cable driving the old attenuverter (`driven`), range and amount are chosen so that the modulation
// reaches what it reached before; between the ends the new knob law is finer near the neutral point.
struct Migrated { double knob; int range; double amount; };
Migrated migrateKnob(int p, double oldKnob, double amount = 1., bool driven = false);
double legacyValue(int p, double oldKnob);

// Tuning
enum Tuning { kStandard, kPureFifths, kCustom };
void openStrings(int tuning, const double customCents[kStrings], double hz[kStrings]);
std::string pitchName(double hz);                     // "D3 +14.0 c, 148.02 Hz"
bool parsePitch(const std::string& text, int string, double& cents);   // "D3+14", "147.2", "147.2 Hz", "-14 c"

} // namespace strings
