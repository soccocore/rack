// FROZEN R7 REFERENCE (soccocore Strings R7, 2026-12-25). Identical to src/strings_dsp.* at R7 except
// for the namespace (strings_r7) and include name. Used only by diagnostics for A/B comparison.
#pragma once
// Strings R7 acoustic simulation and physical performance layers.
// Independent of VCV Rack so the offline diagnostics run exactly this code.
// Units: force in newtons, bow velocity in m/s (signed), bow position as the
// fraction beta of the vibrating length measured from the bridge.

#include <cstdint>

namespace strings_r7 {

constexpr int kRailSize = 16384;          // per rail, power of two
constexpr int kRailMask = kRailSize - 1;
constexpr int kDispersionSections = 8;
constexpr int kMaxOversample = 4;
constexpr int kDecimationTapsPerPhase = 24;
constexpr int kMaxDecimationTaps = kMaxOversample * kDecimationTapsPerPhase;
constexpr int kMaxModes = 56;
constexpr int kControlBlock = 32;         // base-rate samples between coefficient designs
constexpr double kReferenceHz = 261.6255653005986; // Rack 0 V = C4
extern double kDispersionFitHz;          // fit frequency of the dispersion allpass (Hz)
extern double kMinimumInternalRate;      // oversampling chooses the smallest factor reaching this
extern double kTorsionRatio;             // default torsional / transverse wave impedance at the bow
extern double kTorsionCornerRatio;       // default torsional high-pass corner relative to f0
constexpr double kSafetyWaveVelocity = 40.;    // m/s, amplitude-dependent bridge loss knee
constexpr double kRecoveryWaveVelocity = 1000.; // m/s, state cleared only beyond this (numerical failure)
constexpr double kMinBeta = 0.008;
constexpr double kMaxBeta = 0.5;

// ---------------------------------------------------------------- friction
// Result of one bow-string junction solution.
struct FrictionResult {
    double delta = 0.;      // velocity added to each outgoing wave, f / (2 Z)
    double relative = 0.;   // bow velocity minus string velocity after interaction
    bool sticking = false;
};

struct FrictionCurve {
    double muStatic = 0.8;
    double muDynamic = 0.3;
    double v0 = 0.1;        // m/s, hyperbolic decay velocity of the friction curve
};

// Hyperbolic friction curve mu(dv) = muD + (muS - muD) v0 / (v0 + |dv|) with the
// McIntyre-Schumacher-Woodhouse/Friedlander hysteresis rule: the stick or slip state
// persists as long as a consistent solution exists. Closed-form quadratic, no iteration.
struct HyperbolicFriction {
    FrictionCurve curve;
    int state = 0;          // 0 stick (or free), +1 / -1 slip direction
    void reset() { state = 0; }
    // y: bow velocity minus incoming ("history") string velocity; a = F / (2 Z).
    FrictionResult solve(double y, double a);
};

// Memoryless comparison model: smooth exponential friction curve regularised near zero
// relative velocity, solved by bounded Newton iteration with bisection fallback.
struct SmoothFriction {
    FrictionCurve curve;
    double epsilon = 0.004; // m/s regularisation width
    double previous = 0.;
    int fallbacks = 0;
    void reset() { previous = 0.; }
    FrictionResult solve(double y, double a);
};

enum class FrictionModel { Hyperbolic = 0, Smooth = 1 };

// ---------------------------------------------------------------- inputs
struct Gesture {
    double force = 0.;      // N, >= 0
    double velocity = 0.;   // m/s, signed
    double beta = 0.1;      // contact point / vibrating length from bridge
};

// Absolute instrument construction, each normalised 0..1 (0.5 = ordinary cello).
struct Construction {
    double stiffness = 0.5;
    double damping = 0.5;
    double bodySize = 0.5;
    double bodyResonance = 0.5;
};

// Physical values derived from Construction (documented mappings).
struct ConstructionPhysics {
    double inharmonicity;   // B
    double sigma0;          // 1/s, frequency-independent decay rate
    double sigma2;          // 1/s at 1 kHz, multiplied by (f/1 kHz)^2
    double sizeScale;       // body dimension multiplier (frequencies scale 1/size)
    double qScale;          // body modal Q multiplier
};
ConstructionPhysics constructionPhysics(const Construction& c);

// Virtual string family impedance (kg/s) as a smooth function of pitch.
double stringImpedance(double hz);

// Body mode description at size 1.
struct BodyMode {
    double hz, q, gainDb, sign;
};
int cellobodyModes(const BodyMode** modes);

// ---------------------------------------------------------------- simulation
struct Observation {
    double bridgeForce = 0.;     // N at base rate (decimated)
    double stringVelocityAtBow = 0.;
    double relativeVelocity = 0.;
    double historyVelocity = 0.;      // incoming wave sum at the bow (diagnostic)
    double peakWave = 0.;             // largest travelling-wave velocity seen (m/s)
    double frictionLimit = 0.;        // F muS / (2 Z) (diagnostic)
    bool sticking = false;
    std::uint64_t slipOnsets = 0;     // cumulative stick->slip transitions
    std::uint64_t internalTicks = 0;
    std::uint64_t recoveries = 0;     // numerical recoveries (state cleared)
    double loopSamples = 0.;          // internal samples per period (target)
    double internalRate = 0.;
    double dispersionCoefficient = 0.;
    double lossGain = 0., lossPole = 0.;
    double impedance = 0.;
    bool pitchClamped = false;
};

class Instrument {
public:
    Instrument();
    void setSampleRate(double sampleRate, int forcedOversample = 0);
    void reset();                       // silence all state
    // Processes one base-rate sample. Returns radiated output in volts (before Level).
    float process(double pitchHz, const Gesture& gesture, const Construction& construction);

    double sampleRate() const { return baseRate; }
    int oversample() const { return os; }
    const Observation& observation() const { return obs; }
    double minimumPitch() const;
    double maximumPitch() const;
    // Displacement shape of the vibrating segment (bridge first), arbitrary units.
    void shape(float* out, int points) const;
    double stringEnergy() const;
    void setFrictionModel(FrictionModel m) { frictionModel = m; }
    HyperbolicFriction hyperbolic;
    SmoothFriction smooth;
    bool bodyEnabled = true;            // diagnostics: bypass body (output bridge force)
    double torsionRatio = kTorsionRatio;             // torsional / transverse impedance; 0 disables
    double torsionCornerRatio = kTorsionCornerRatio; // torsional high-pass corner / f0
    double outputGain = 3.0;            // volts per newton of radiated "pressure" units

private:
    void design(bool immediate);
    void designBody(double sizeScale, double qScale);
    void tick();
    void clearString();
    double lagrange(const float* rail, double delay) const;

    double baseRate = 48000., internalRate = 96000.;
    int os = 2;
    FrictionModel frictionModel = FrictionModel::Hyperbolic;

    float right[kRailSize];
    float left[kRailSize];
    int write = 0;
    double lossState = 0.;
    double apState[kDispersionSections];

    // smoothed controls
    double pitchSmoothed = 110.;
    double pitchTarget = 110., logPitch = 4.7, logPitchTarget = 4.7;
    Gesture g;
    Construction cs;
    bool primed = false;
    double gestureCoef = 0., constructionCoef = 0., pitchCoef = 0.;

    // per-internal-sample interpolated coefficients (current, step)
    double M = 100., dM = 0.;
    double xb = 10., dxb = 0.;
    double lossG = 0.99, dLossG = 0.;
    double lossA = 0.1, dLossA = 0.;
    double apA = 0., dApA = 0.;
    double force = 0., dForce = 0.;
    double bowV = 0., dBowV = 0.;
    double Z = 1.;
    double targetApA = 0.;
    int blockCounter = 0;
    double lastBodySize = -1., lastBodyQ = -1.;
    int bodyCountdown = 0;
    bool designValid = false;
    double lastPitch = -1., lastBeta = -1.;
    Construction lastCs;

    // decimation
    double decim[kMaxDecimationTaps];
    int decimTaps = 0;
    double history[kMaxDecimationTaps * 2];
    int historyPos = 0;

    // body
    int modeCount = 0;
    double modeRe[kMaxModes], modeIm[kMaxModes], modeGain[kMaxModes];
    double stateRe[kMaxModes], stateIm[kMaxModes];
    double directGain = 0.05, directHp = 0., directPrev = 0., hpCoef = 0.99;
    double dcPrevIn = 0., dcPrevOut = 0.;

    Observation obs;
    bool wasSticking = true;
    double prevDelta = 0., prevFr = 0., prevFl = 0.;
    int prevNr = -10, prevNl = -10;
    double torsionHistory = 0., torsionHp = 0.;
};

// ---------------------------------------------------------------- performance
// Physical performance layer: converts gate activity plus interventions into gestures.
struct GestureControl {
    bool replace = false;       // Replace mode and a cable connected
    double intervention = 0.;   // Modulate: knob + attenuated CV / 5 V (nominally -1..1)
    double replacement = 0.;    // Replace: attenuated CV in volts
};

struct PerformerInput {
    bool gate = false;
    double pitchHz = 110.;
    GestureControl force, velocity, position;
    bool finiteBow = false;
};

struct PerformerTuning {
    double bowSpeed = 0.15;         // m/s sustained automatic speed
    double attackAcceleration = 2.5;// m/s^2
    double reversalAcceleration = 3.0;
    double releaseDeceleration = 0.6;
    double schellengFraction = 0.6;  // sustained force as a fraction of the Schelleng maximum
    double attackForceFactor = 1.0; // attack force relative to the sustained force (Guettler)
    double landingTime = 0.006;     // s
    double liftTime = 0.045;        // s
    double bowLength = 0.62;        // m of usable hair
    double betaLow = 0.1;            // automatic contact point
    double attackForceTime = 0.08;  // s for attack force to settle to sustained force
};

// Voltage conventions shared by CV inputs and outputs.
double forceFromVolts(double v);       // 1 V = 1 N
double forceToVolts(double f);
double velocityFromVolts(double v);    // 1 V = 0.1 m/s, signed
double velocityToVolts(double v);
double betaFromVolts(double v);        // 0 V = mid-string, +2 V per halving toward bridge
double betaToVolts(double beta);

class Performer {
public:
    void setSampleRate(double rate) { dt = 1. / rate; }
    void reset();
    Gesture process(const PerformerInput& in);
    PerformerTuning tuning;
    // Introspection for display and diagnostics
    double travel = 0.31;           // m along the hair, 0 = frog
    int strokeDirection = 1;        // +1 down-bow, -1 up-bow
    bool bowOnString() const { return liftEnvelope > 0.; }
    double automaticForce() const { return autoForce; }
    double automaticVelocity() const { return autoVelocity; }
    double automaticBeta() const { return autoBeta; }
    int reversals = 0;
    bool reversing = false;
    int strokes() const { return strokesStarted; }

private:
    double dt = 1. / 48000.;
    bool gateWas = false;
    bool sustaining = false;
    double liftEnvelope = 0.;      // 0 bow lifted, 1 full contact
    double sinceAttack = 1e9;
    double autoForce = 0., autoVelocity = 0., autoBeta = 0.1;
    double velocityState = 0.;     // slew-limited signed automatic velocity
    double replaceSpeedEnvelope = 1.;
    int replaceDirection = 1;
    bool replaceReversing = false;
    int strokesStarted = 0;
    // Single-entry memo: transcendental mappings are recomputed only when their input moves by
    // more than `tolerance` (absolute, or relative to the input when `relative`). The resulting
    // sub-0.1 % steps are removed by the instrument's 1 ms gesture smoothing.
    struct Memo {
        double tolerance = 0.;
        bool relative = false;
        double in = -1e300, out = 0.;
        Memo(double tol = 0., bool rel = false) : tolerance(tol), relative(rel) {}
        template <typename F> double get(double x, F f) {
            double d = x - in, lim = relative ? tolerance * (in < 0. ? -in : in) : tolerance;
            if (d > lim || d < -lim || in == -1e300) { in = x; out = f(x); }
            return out;
        }
    };
    Memo memoZ{1e-3, true}, memoForceMult{5e-4}, memoVelocityMult{5e-4}, memoSpeedPow{1e-3},
        memoBeta{1e-3}, memoAutoBetaVolts{0.};
};

double schellengMaximumForce(double z, double speed, double beta, const FrictionCurve& c);

} // namespace strings_r7
