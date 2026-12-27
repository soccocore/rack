#include "strings_ranges.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace strings {
namespace {
inline double clampd(double x, double lo, double hi) { return x < lo ? lo : (x > hi ? hi : x); }

const RangeSpec kSpecs[kRangedCount] = {
    // name               knob          neutral value   below CLASS CONT ELEC     above CLASS CONT ELEC   curve geometric
    {"Bow force",         -1., 1., 0.,   0.,   {-.75, -3., -6.},     {.6, 2.3, 4.5},      1., false},    // octaves of force
    {"Bow velocity",      -1., 1., 0.,   0.,   {-1., -3., -6.},      {1., 2.7, 4.7},      1., false},    // octaves of speed
    {"Bow position",      -1., 1., 0.,   0.,   {-.45, -1., -1.88},   {.42, 1., 1.4},      1., false},    // technique
    {"Bow inclination",   -1., 1., 0.,   0.,   {-1., -2., -3.},      {1., 2., 3.},        1., false},    // strings
    {"Humanization",       0., 1., .5,   1.,   {-1., -1., -1.},      {.8, 2., 7.},        1., false},    // x an ordinary player
    {"Vibrato depth",      0., 1., 0.,   0.,   {0., 0., 0.},         {35., 120., 1200.},  1.5, true},    // one-sided cents
    {"Vibrato rate",       0., 1., .431, 5.2,  {-2., -4.7, -5.2},    {2.3, 6.8, 54.8},    1., true},     // Hz
    {"Bow hair width",     0., 1., .5,   8.,   {-4., -8., -8.},      {4., 8., 24.},       1., false},    // mm
    {"Intonation",         0., 1., .5,   1.,   {-1., -1., -1.},      {1., 2., 5.},        1., false},    // x an ordinary player
    {"Portamento",         0., 1., 0.,   0.,   {0., 0., 0.},         {1., 2., 4.},        1., false},
    {"String stiffness",   0., 1., .5,   0.,   {-1.5, -4., -8.7},    {1.5, 6., 12.},      1., false},    // octaves of bending stiffness
    {"String damping",     0., 1., .5,   0.,   {-1., -3., -7.},      {1., 3.5, 7.},       1., false},    // octaves of loss
    {"Body size",          0., 1., .5,   0.,   {-.2, -1., -3.},      {.2, 1., 3.},        1., false},    // octaves of length
    {"Body resonance",     0., 1., .5,   0.,   {-.7, -2.5, -4.},     {.7, 2.5, 5.},       1., false},    // octaves of Q
    {"Rosin",              0., 1., .5,   0.,   {-.3, -.7, -1.4},     {.3, .7, 1.4},       1., false},    // friction character
    {"Body coupling",      0., 1., .3,   0.,   {-1.5, -12., -12.},   {1., 2.5, 4.},       1., false},    // octaves of bridge mobility
    {"Sympathetic strings", 0., 1., .5,  0.,   {-1., -1., -1.},      {.7, 2., 7.},        1., false},    // <0 damped, >0 octaves less loss
    {"Bridge curve",       0., 1., 0.,   0.,   {0., 0., 0.},         {.25, .75, 1.},      1., false},    // 0 real .. 1 level
};

double extent(const double e[3], double range, bool geometric) {
    const double r = clampd(range, 0., 2.);
    const int i = r >= 1. ? 1 : 0;
    const double u = r - i;
    if (geometric && e[i] * e[i + 1] > 0.) return e[i] * std::pow(e[i + 1] / e[i], u);
    return e[i] + (e[i + 1] - e[i]) * u;
}
} // namespace

const RangeSpec& rangeSpec(int p) { return kSpecs[p]; }

double rangedValue(int p, double knob, double range) {
    const RangeSpec& s = kSpecs[p];
    knob = clampd(knob, s.knobLo, s.knobHi);
    const bool up = knob >= s.neutral;
    const double travel = up ? s.knobHi - s.neutral : s.neutral - s.knobLo;
    if (travel <= 0.) return s.value;
    const double u = std::fabs(knob - s.neutral) / travel;
    const double* e = up ? s.above : s.below;
    const double conventional = e[0] * (s.curve == 1. ? u : std::pow(u, s.curve));
    return s.value + conventional + (extent(e, range, s.geometric) - e[0]) * u * u * u;
}

double rangeLow(int p, double range) { return rangedValue(p, kSpecs[p].knobLo, range); }
double rangeHigh(int p, double range) { return rangedValue(p, kSpecs[p].knobHi, range); }

double knobFor(int p, double value, double range) {
    const RangeSpec& s = kSpecs[p];
    double lo = value >= s.value ? s.neutral : s.knobLo, hi = value >= s.value ? s.knobHi : s.neutral;
    if (value == s.value) return s.neutral;
    for (int i = 0; i < 60; ++i) {
        const double mid = .5 * (lo + hi);
        if (rangedValue(p, mid, range) < value) lo = mid; else hi = mid;
    }
    return .5 * (lo + hi);
}

bool withinRange(int p, double value, double range) {
    const double tolerance = 1e-9 + 1e-6 * std::fabs(value);
    return value >= rangeLow(p, range) - tolerance && value <= rangeHigh(p, range) + tolerance;
}

double effectiveRange(int p, double master, int group, int individual) {
    (void)p;
    return individual >= 0 ? individual : group >= 0 ? group : clampd(master, 0., 2.);
}

std::string describe(int p, double v) {
    char b[96];
    switch (p) {
    case kForce: std::snprintf(b, sizeof b, "x%.2f force", std::exp2(v)); break;
    case kVelocity: std::snprintf(b, sizeof b, "x%.2f speed (%.3f m/s)", std::exp2(v), .15 * std::exp2(v)); break;
    case kPosition: {
        const char* name = v < -.75 ? "extreme sul tasto" : v < -.2 ? "sul tasto" : v < .12 ? "ordinario" : v < .3 ? "brilliant"
                         : v < .5 ? "poco sul ponticello" : v < .8 ? "sul ponticello" : v <= 1.01 ? "molto sul ponticello" : "beyond the bridge edge";
        std::snprintf(b, sizeof b, "%+.2f, %s", v, name);
        break;
    }
    case kInclination: std::snprintf(b, sizeof b, "%+.2f strings from the played string", v); break;
    case kHuman: case kIntonation: std::snprintf(b, sizeof b, v <= 0. ? "off" : "x%.2f ordinary", v); break;
    case kVibratoDepth:
        if (v <= .3) std::snprintf(b, sizeof b, "off"); else std::snprintf(b, sizeof b, "+-%.1f cents", v);
        break;
    case kVibratoRate: std::snprintf(b, sizeof b, "%.2f Hz", v); break;
    case kBowWidth: std::snprintf(b, sizeof b, "%.1f mm", v); break;
    case kPortamento: std::snprintf(b, sizeof b, v <= 0. ? "clean" : "%.0f%%", 100. * v); break;
    case kStiffness: std::snprintf(b, sizeof b, "x%.3g bending stiffness", std::exp2(v)); break;
    case kDamping: std::snprintf(b, sizeof b, "x%.3g string losses", std::exp2(v)); break;
    case kSize: std::snprintf(b, sizeof b, "x%.2f cello dimensions", std::exp2(v)); break;
    case kResonance: std::snprintf(b, sizeof b, "x%.2f modal Q", std::exp2(v)); break;
    case kRosin: {
        const FrictionCurve f = rosinFriction(v);
        std::snprintf(b, sizeof b, "mu %.2f / %.2f, v0 %.0f mm/s", f.muStatic, f.muDynamic, 1000. * f.v0);
        break;
    }
    case kCoupling:
        if (v <= -11.9) std::snprintf(b, sizeof b, "rigid bridge"); else std::snprintf(b, sizeof b, "x%.2f mobility", std::exp2(v));
        break;
    case kSympathetic:
        if (v < 0.) std::snprintf(b, sizeof b, "%.0f%% damped", -100. * v);
        else if (v > 0.) std::snprintf(b, sizeof b, "losses / %.3g", std::exp2(v));
        else std::snprintf(b, sizeof b, "natural");
        break;
    case kBridgeCurve: std::snprintf(b, sizeof b, "%.0f%% flattened", 100. * v); break;
    default: std::snprintf(b, sizeof b, "%.3g", v);
    }
    return b;
}

const char* about(int p) {
    static const char* lines[kRangedCount] = {
        "Weight of the bow on the string, relative to what the musician would use",
        "Speed of the bow, relative to what the musician would use",
        "Contact point as a technique: fingerboard on the left, bridge on the right",
        "Turns the bow across the strings, relative to the string being played",
        "Natural variation of the bowing arm and hand",
        "Vibrato of stopped notes, evenly about the pitch",
        "Speed of the vibrato",
        "Width of hair in contact with the string",
        "How exactly the fingers land (multiplied by Humanization)",
        "Audible travel in legato shifts on one string",
        "Bending stiffness of the strings: harmonic to bell-like partials",
        "How fast the strings lose energy by themselves",
        "Linear dimensions of the body: its resonances move together",
        "Sharpness of the body's resonances",
        "Friction of the hair: smooth to sticky and granular",
        "How freely the bridge moves: what the body and the other strings feel",
        "Left: the hand damps the unplayed strings. Right: they ring longer than on a real cello",
        "Flattens the bridge, so that the bow can hold more strings at once"};
    return lines[p];
}

void applyRanged(int p, double v, PerformerInput& in, Construction& c, double& flatness) {
    switch (p) {
    case kForce: in.force.intervention = v; break;
    case kVelocity: in.velocity.intervention = v; break;
    case kPosition: in.position.intervention = v; break;
    case kInclination: in.inclination.intervention = v; break;
    case kHuman: in.human = v; break;
    case kVibratoDepth: in.vibratoDepth = v <= .3 ? 0. : v; break;
    case kVibratoRate: in.vibratoRate = v; break;
    case kBowWidth: c.bowWidth = .001 * v; break;
    case kIntonation: in.intonation = v; break;
    case kPortamento: in.portamento = v; break;
    case kStiffness: c.stiffness = v; break;
    case kDamping: c.damping = v; break;
    case kSize: c.bodySize = v; break;
    case kResonance: c.bodyResonance = v; break;
    case kRosin: c.rosin = v; break;
    case kCoupling: c.coupling = v; break;
    case kSympathetic: c.mute = v < 0. ? -v : 0.; c.ring = v > 0. ? -v : 0.; break;
    case kBridgeCurve: flatness = v; break;
    default: break;
    }
}

// What the knobs of R7 to R8.1.1 did, in today's physical units.
double legacyValue(int p, double k) {
    switch (p) {
    case kForce: case kVelocity: return 2. * k;
    case kPosition: {   // contact point beta 2^(-2k); same place at the reference string length
        const PerformerTuning t;
        const double ordinary = t.beta * kOpenLength;
        return k >= 0. ? 2. * k / std::log2(ordinary / t.bridgeDistance) : 2. * k / std::log2(t.tastoBeta / t.beta);
    }
    case kHuman: case kIntonation: k = clampd(k, 0., 1.); return 2. * k * (.5 + k);
    case kVibratoDepth: return k < .005 ? 0. : 200. * std::pow(k, 2.3);
    case kVibratoRate: return 20. * std::pow(clampd(k, 0., 1.), 1.6);
    case kBowWidth: return 16. * k;
    case kPortamento: return k;
    case kStiffness: return 5.2 * (k - .5) * std::log2(10.);
    case kDamping: return 7. * (k - .5);
    case kSize: return 4. * (k - .5);
    case kResonance: return 6. * (k - .5);
    case kRosin: return k - .5;
    case kCoupling: return k <= .005 ? -12. : std::max(-12., 2. * std::log2(k / .3));
    default: return kSpecs[p].value;
    }
}

Migrated migrateKnob(int p, double old, double amount, bool driven) {
    const RangeSpec& s = kSpecs[p];
    const double v = legacyValue(p, old);
    // What the modulation reached: with +-5 V, or with 10 V one way for a knob standing at its end.
    enum { kSteps = 24 };
    const bool bipolar = s.knobLo < 0.;
    const double from = bipolar ? -1. : old < .15 ? 0. : old > .85 ? -1. : -.5;
    double sweep[kSteps + 1], before[kSteps + 1], lo = v, hi = v;
    for (int i = 0; i <= kSteps && driven; ++i) {
        sweep[i] = from + (bipolar ? 2. : 1.) * i / kSteps;
        const double k = old + amount * sweep[i];
        before[i] = legacyValue(p, bipolar ? k : clampd(k, 0., 1.));
        lo = std::min(lo, before[i]); hi = std::max(hi, before[i]);
    }
    const int range = withinRange(p, lo, 1.) && withinRange(p, hi, 1.) ? 1 : 2;
    const double least = rangeLow(p, range), most = rangeHigh(p, range);
    Migrated m{knobFor(p, clampd(v, least, most), range), range, amount};
    if (!driven || amount == 0.) return m;
    auto miss = [&](double a) {
        double sum = 0.;
        for (int i = 0; i <= kSteps; ++i) {
            const double d = rangedValue(p, m.knob + a * sweep[i], range) - clampd(before[i], least, most);
            sum += d * d;
        }
        return sum;
    };
    const double sign = amount < 0. ? -1. : 1.;
    int best = 0;
    double error = miss(0.);
    for (int i = 1; i <= 100; ++i) {
        const double e = miss(.01 * i * sign);
        if (e < error) { error = e; best = i; }
    }
    m.amount = .01 * best * sign;
    return m;
}

// ---------------------------------------------------------------- tuning
void openStrings(int tuning, const double customCents[kStrings], double hz[kStrings]) {
    for (int s = 0; s < kStrings; ++s) {
        hz[s] = stringSpec(s).hz;
        if (tuning == kPureFifths) hz[s] = stringSpec(0).hz * std::pow(1.5, s);   // anchored on the low C
        else if (tuning == kCustom) hz[s] *= std::exp2(clampd(customCents[s], -1200., 1200.) / 1200.);
    }
}

std::string pitchName(double hz) {
    static const char* names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    if (!(hz > 0.)) return "-";
    const double midi = 69. + 12. * std::log2(hz / 440.);
    const int m = (int)std::lround(midi);
    char b[64];
    std::snprintf(b, sizeof b, "%s%d %+.1f c, %.2f Hz", names[((m % 12) + 12) % 12], m / 12 - 1, 100. * (midi - m), hz);
    return b;
}

bool parsePitch(const std::string& text, int string, double& cents) {
    std::string t;
    for (char ch : text) if (!std::isspace((unsigned char)ch)) t += (char)std::tolower((unsigned char)ch);
    if (t.empty()) return false;
    const double standard = stringSpec(string).hz;
    auto finish = [&](double hz) {
        if (!(hz > 0.)) return false;
        cents = clampd(1200. * std::log2(hz / standard), -1200., 1200.);
        return true;
    };
    if (t[0] >= 'a' && t[0] <= 'g') {
        static const int steps[] = {9, 11, 0, 2, 4, 5, 7};
        int semis = steps[t[0] - 'a'];
        std::size_t i = 1;
        while (i < t.size() && (t[i] == '#' || t[i] == 'b')) { semis += t[i] == '#' ? 1 : -1; ++i; }
        if (i >= t.size() || !(std::isdigit((unsigned char)t[i]) || t[i] == '-')) return false;
        char* end = nullptr;
        const long octave = std::strtol(t.c_str() + i, &end, 10);
        const double off = *end ? std::strtod(end, nullptr) : 0.;
        return finish(440. * std::exp2((semis - 9 + 12. * (octave - 4)) / 12. + off / 1200.));
    }
    char* end = nullptr;
    const double v = std::strtod(t.c_str(), &end);
    if (end == t.c_str()) return false;
    const std::string unit = end;
    if (unit == "c" || unit == "cents" || unit == "ct") { cents = clampd(v, -1200., 1200.); return true; }
    if (unit == "hz") return finish(v);
    if (unit.empty()) return v > 20. ? finish(v) : (cents = v, true);   // a bare number above 20 is a frequency
    return false;
}

} // namespace strings
