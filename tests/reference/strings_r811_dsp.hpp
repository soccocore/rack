// FROZEN R8.1.1 REFERENCE (copy of src/strings_dsp.hpp at R8.1.1 release, namespace renamed to strings_r811).

#pragma once
// Strings acoustic simulation and physical performance layers (R8).
// Independent of VCV Rack so the offline diagnostics run exactly this code.
// Units: force in newtons, bow velocity in m/s (signed), bow position as the
// fraction beta of the vibrating length measured from the bridge.
//
// R8 additions are individually switchable (InstrumentFeatures, PerformerTuning::model) so
// that the R7 behaviour can be reproduced exactly by this code; tests/reference holds the
// frozen R7 source for null tests.

#include <cstdint>

namespace strings_r811 {

constexpr int kRailSize = 16384;          // per rail, power of two
constexpr int kRailMask = kRailSize - 1;
constexpr int kDispersionSections = 8;
constexpr int kMaxOversample = 4;
constexpr int kDecimationTapsPerPhase = 24;
constexpr int kMaxDecimationTaps = kMaxOversample * kDecimationTapsPerPhase;
constexpr int kMaxModes = 56;
constexpr int kCoupledModes = 16;         // bridge-admittance modes coupled to the string
constexpr int kMaxContacts = 3;           // finite bow width: contact points
constexpr int kControlBlock = 32;         // base-rate samples between coefficient designs
constexpr double kReferenceHz = 261.6255653005986; // Rack 0 V = C4
extern double kDispersionFitHz;          // fit frequency of the dispersion allpass (Hz)
extern double kMinimumInternalRate;      // oversampling chooses the smallest factor reaching this
extern double kTorsionRatio;             // default torsional / transverse wave impedance at the bow
extern double kTorsionCornerRatio;       // default torsional high-pass corner relative to f0
extern double kCouplingLossShare;        // share of the string loss re-assigned to body coupling
extern double kContactWeights[3];        // force distribution across the bow width (bridge side first)
constexpr double kSafetyWaveVelocity = 40.;    // m/s, amplitude-dependent bridge loss knee
constexpr double kRecoveryWaveVelocity = 1000.; // m/s, state cleared only beyond this (numerical failure)
constexpr double kMinBeta = 0.008;
constexpr double kMaxBeta = 0.5;
constexpr double kReferenceStringLength = 0.69; // m, open length of the virtual cello strings

// Small deterministic random source (xorshift64*). Seeded for reproducible diagnostics.
struct Random {
    std::uint64_t s = 0x9e3779b97f4a7c15ull;
    void seed(std::uint64_t v) { s = v ? v : 0x9e3779b97f4a7c15ull; spare = false; }
    std::uint64_t next() {
        s ^= s >> 12; s ^= s << 25; s ^= s >> 27;
        return s * 2685821657736338717ull;
    }
    double uniform() { return (next() >> 11) * (1. / 9007199254740992.); }   // [0, 1)
    double gaussian();
    bool spare = false;
    double spareValue = 0.;
};

// ---------------------------------------------------------------- friction
struct FrictionResult {
    double delta = 0.;      // velocity added at the contact (f times the contact admittance)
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
    FrictionResult solve(double y, double a);
};

// Memoryless comparison model: smooth exponential friction curve regularised near zero
// relative velocity, solved by bounded Newton iteration with bisection fallback.
struct SmoothFriction {
    FrictionCurve curve;
    double epsilon = 0.004;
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

// Absolute instrument and interaction properties, each normalised 0..1.
struct Construction {
    double stiffness = 0.5;
    double damping = 0.5;
    double bodySize = 0.5;
    double bodyResonance = 0.5;
    double rosin = 0.5;      // 0.5 reproduces the R7 friction curve
    double bowWidth = 0.5;   // 0 = point contact (R7); 1 = 16 mm (0.5: 8 mm, a slightly tilted ribbon)
    double finger = 0.5;     // left-hand finger interaction amount
    double coupling = 0.3;   // bridge-body mechanical coupling (0 = one-way, R7)
};

// Physical values derived from Construction (documented mappings).
struct ConstructionPhysics {
    double inharmonicity;   // B
    double sigma0;          // 1/s, frequency-independent decay rate
    double sigma2;          // 1/s at 1 kHz, multiplied by (f/1 kHz)^2
    double sizeScale;       // body dimension multiplier (frequencies scale 1/size)
    double qScale;          // body modal Q multiplier
    FrictionCurve friction; // rosin -> friction curve
    double grain;           // rosin -> relative micro-fluctuation of friction
    double bowWidthMeters;  // effective contact width
    double fingerAmount;
    double mobilityScale;   // bridge mobility multiplier (0 = no coupling)
};
ConstructionPhysics constructionPhysics(const Construction& c);
// Rosin 0..1 -> friction curve (0.5 = R7 curve). Used by the instrument and by the performer.
FrictionCurve rosinFriction(double rosin);

// Switches for the R8 acoustic additions (all false reproduces R7).
struct InstrumentFeatures {
    bool finiteWidth = true;      // several contacts across an effective bow width
    bool rosinTexture = true;     // stochastic micro-fluctuation of friction at each contact
    bool fingerModel = true;      // stopping-finger loss, finger events, length-dependent stiffness
    bool bodyCoupling = true;     // bridge admittance coupled back to the string
    bool rosinCurve = true;       // rosin modifies the friction curve (false: R7 curve)
    static InstrumentFeatures r7() {
        InstrumentFeatures f;
        f.finiteWidth = f.rosinTexture = f.fingerModel = f.bodyCoupling = f.rosinCurve = false;
        return f;
    }
};

// Virtual string family impedance (kg/s) as a smooth function of pitch.
double stringImpedance(double hz);
// Open-string frequency of the virtual string that would play `hz`, and its stopped length.
double openStringHz(double hz);
double vibratingLength(double hz);

// Body mode description at size 1.
struct BodyMode {
    double hz, q, gainDb, sign;
};
int cellobodyModes(const BodyMode** modes);
// Bridge-mobility (mechanical) modes: frequency, Q and effective modal mass at the bridge.
struct MobilityMode {
    double hz, q, massKg;
};
int bridgeMobilityModes(const MobilityMode** modes);

// ---------------------------------------------------------------- simulation
struct Observation {
    double bridgeForce = 0.;     // N at base rate (decimated)
    double bridgeVelocity = 0.;  // m/s of the coupled bridge (internal rate, last tick)
    double stringVelocityAtBow = 0.;
    double relativeVelocity = 0.;
    double historyVelocity = 0.;
    double peakWave = 0.;
    double frictionLimit = 0.;
    bool sticking = false;
    int contacts = 1;
    int contactsSticking = 0;
    std::uint64_t slipOnsets = 0;     // cumulative group stick->slip transitions
    std::uint64_t contactSlipOnsets = 0; // cumulative per-contact transitions (all contacts)
    std::uint64_t differentialTicks = 0; // ticks with contacts in different states
    std::uint64_t contactTicks = 0;      // ticks with the bow on the string
    std::uint64_t internalTicks = 0;
    std::uint64_t recoveries = 0;
    std::uint64_t fingerEvents = 0;
    double loopSamples = 0.;
    double internalRate = 0.;
    double dispersionCoefficient = 0.;
    double lossGain = 0., lossPole = 0.;
    double bridgePhaseDelay = 0.;     // samples, coupled bridge at f0 (compensated)
    double contactSpacing = 0.;       // samples between adjacent contacts
    double impedance = 0.;
    bool pitchClamped = false;
};

// Stopping-finger state supplied by the R8.1 left hand (performance layer). When `external` is
// false the instrument uses the R8 behaviour (finger events inferred from pitch jumps).
struct FingerControl {
    bool external = false;
    double contact = 1.;     // 0: no finger on the string (open string), 1: a finger touches it
    double pressure = 1.;    // 0: touching lightly (lossy boundary) .. 1: firmly stopped
    double impulse = 0.;     // one-shot transverse impulse at the stopping point (m/s); consumed by process()
    double impulseMs = .6;   // duration of that impulse
    double slideRate = 0.;   // octaves per second of the stopping finger along the string
};

class Instrument {
public:
    Instrument();
    FingerControl finger;   // R8.1: set by the caller before process() when external
    void setSampleRate(double sampleRate, int forcedOversample = 0);
    void reset();
    void seed(std::uint64_t value) { rng.seed(value); }
    // Processes one base-rate sample. Returns radiated output in volts (before Level).
    float process(double pitchHz, const Gesture& gesture, const Construction& construction);

    double sampleRate() const { return baseRate; }
    int oversample() const { return os; }
    const Observation& observation() const { return obs; }
    double minimumPitch() const;
    double maximumPitch() const;
    void shape(float* out, int points) const;
    double stringEnergy() const;
    void setFrictionModel(FrictionModel m) { frictionModel = m; }
    HyperbolicFriction hyperbolic;      // contact 0 (single-contact / R7 path)
    SmoothFriction smooth;
    InstrumentFeatures features;
    bool bodyEnabled = true;
    double torsionRatio = kTorsionRatio;
    double torsionCornerRatio = kTorsionCornerRatio;
    double outputGain = 3.0;

private:
    void design(bool immediate);
    void designBody(double sizeScale, double qScale);
    void designMobility(double sizeScale, double qScale, double mobilityScale);
    void tick();
    void clearString();
    double lagrange(const float* rail, double delay) const;
    void bridgeAdmittance(double w, double& re, double& im) const;

    double baseRate = 48000., internalRate = 96000.;
    int os = 2;
    FrictionModel frictionModel = FrictionModel::Hyperbolic;
    Random rng;

    float right[kRailSize];
    float left[kRailSize];
    int write = 0;
    double lossState = 0.;
    double apState[kDispersionSections];
    double fingerState = 0.;

    double pitchSmoothed = 110.;
    double pitchTarget = 110., logPitch = 4.7, logPitchTarget = 4.7;
    Gesture g;
    Construction cs;
    bool primed = false;
    double gestureCoef = 0., constructionCoef = 0., pitchCoef = 0.;

    double M = 100., dM = 0.;
    double xb = 10., dxb = 0.;
    double lossG = 0.99, dLossG = 0.;
    double lossA = 0.1, dLossA = 0.;
    double apA = 0., dApA = 0.;
    double fingerG = 1., dFingerG = 0., fingerA = 0., dFingerA = 0.;
    double spacing = 0., dSpacing = 0.;
    double force = 0., dForce = 0.;
    double bowV = 0., dBowV = 0.;
    double Z = 1.;
    double targetApA = 0.;
    int blockCounter = 0;
    double lastBodySize = -1., lastBodyQ = -1., lastMobility = -1.;
    int bodyCountdown = 0;
    bool designValid = false;
    double lastPitch = -1., lastBeta = -1.;
    Construction lastCs;

    // friction contacts (finite bow width)
    int contacts = 1;
    double contactWeight[kMaxContacts] = {1., 0., 0.};
    HyperbolicFriction contactFriction[kMaxContacts];
    double prevDelta[kMaxContacts] = {}, prevFr[kMaxContacts] = {}, prevFl[kMaxContacts] = {};
    int prevNr[kMaxContacts] = {-10, -10, -10}, prevNl[kMaxContacts] = {-10, -10, -10};
    double torsionHistory[kMaxContacts] = {};
    bool contactSticking[kMaxContacts] = {true, true, true};
    double grainState[kMaxContacts] = {};
    double grainRho = 0., grainKick = 0., grain = 0.;
    FrictionCurve curve;
    double torsionHp = 0.;
    bool wasSticking = true;

    // stopping finger
    double fingerEnvelope = 0., fingerEnvelopeStep = 0.;   // transient extra damping
    double fingerImpulse = 0., fingerImpulseLeft = 0., fingerImpulseDur = 1.;
    double fingerDepth = 0.;
    double glideRate = 0.;      // octaves per second (smoothed)
    double lastLogTarget = 0.;
    int fingerRefractory = 0;
    double fingerTransientSigma = 0.;
    double fingerContactUsed = 1.;

    // bridge admittance (coupled modes, TPT state-variable band-pass per mode)
    int mobilityCount = 0;
    double mobG[kCoupledModes], mobK[kCoupledModes], mobDen[kCoupledModes], mobAmp[kCoupledModes];
    double mobS1[kCoupledModes], mobS2[kCoupledModes];
    double mobHz[kCoupledModes], mobQ[kCoupledModes];
    bool coupled = false;

    // decimation
    double decim[kMaxDecimationTaps];
    int decimTaps = 0;
    double history[kMaxDecimationTaps * 2];
    int historyPos = 0;

    // radiation body
    int modeCount = 0;
    double modeRe[kMaxModes], modeIm[kMaxModes], modeGain[kMaxModes];
    double stateRe[kMaxModes], stateIm[kMaxModes];
    double directGain = 0.05, directHp = 0., directPrev = 0., hpCoef = 0.99;
    double dcPrevIn = 0., dcPrevOut = 0.;

    Observation obs;
};

// ---------------------------------------------------------------- performance
struct GestureControl {
    bool replace = false;
    double intervention = 0.;
    double replacement = 0.;
};

struct PerformerInput {
    bool gate = false;
    double pitchHz = 110.;
    GestureControl force, velocity, position;
    bool finiteBow = false;
    double humanization = 0.5;   // 0 mechanical .. 1 exaggerated physical variability (R8)
    double intensity = 0.;       // -1..1 musical intensity request (hook for R9 interpretation)
    double bowWidth = 0.5;       // effective width the player is bowing with (Construction::bowWidth, 0 if point contact)
    double rosin = 0.5;          // rosin the player is bowing with (Construction::rosin; 0.5 if the R7 curve is used)
    // ---- R8.1 left hand, vibrato and adaptation (ignored by models 7 and 8)
    bool directPitch = false;        // Pitch Interpretation: true = Direct, false = Automatic
    double intonation = 0.5;         // Intonation Humanization 0..1 (scaled by the master Humanization)
    double portamento = 0.;          // 0 clean (no programmed pitch travel) .. 1 expressive portamento (R8.1: 0.15)
    double fingerTechnique = 0.5;    // prominence of physical finger interaction (= Construction::finger)
    double vibratoDepth = 0.;        // deliberate vibrato, ONE-SIDED depth in cents (peak-to-peak = 2x); 0 = off
    double vibratoRate = 5.2;        // Hz
    bool vibratoContinuous = false;  // Vibrato Mode: false = Automatic, true = Continuous
    double vibratoDelay = 0.25;      // s before automatic vibrato emerges
    double vibratoDevelopment = 0.35;// s, time constant of depth development
    double vibratoVariability = 0.3; // 0 = mechanically regular .. 1
    double adaptation = 0.35;        // authority of corrective (adaptive) behaviour, 0..1
    bool adaptInstrument = false;    // also compensate external construction changes
    const Construction* construction = nullptr;   // instrument being played (for attribution)
    const Observation* feedback = nullptr;        // previous-sample observation of the instrument
};

// R8.1 left-hand diagnostics.
struct LeftHandTrace {
    double intendedHz = 0., executedHz = 0.;
    double placementCents = 0.;   // initial placement error of the current note
    double offsetCents = 0.;      // current finger offset (placement + correction + involuntary), no vibrato
    double involuntaryCents = 0.;
    double vibratoCents = 0., vibratoAmplitude = 0.;
    double adaptCents = 0.;       // sounding-pitch correction (Include instrument changes)
    double handSemitone = 0.;     // position of the first finger, semitones above the open string
    int stringIndex = 0, finger = 0, transition = 0;
    double contact = 1., pressure = 1., shift = 0.;
    long events = 0, shifts = 0;
    bool prepared = false;        // current note was prepared while the bow was off / at the attack
    long preparedEvents = 0;
};

enum class Transition { None = 0, Place, Release, PlaceBehindRelease, LiftToOpen, FromOpen, Shift, Slide, StringChange };

// Stateful left hand: intended pitch -> executed pitch and stopping-finger control.
class LeftHand {
public:
    void setSampleRate(double rate) { dt = 1. / rate; }
    void reset();
    void seed(std::uint64_t value) { rng.seed(value ^ 0x5bd1e9955bd1e995ull); }
    // hScale: master humanization scale; soundOn: the bow is on the string; phraseStart: an attack
    // after silence (vibrato development restarts). Returns the executed pitch in Hz.
    double process(const PerformerInput& in, double hScale, bool soundOn, bool phraseStart, double adaptCents);
    FingerControl finger;
    double bowForceFactor = 1., bowSpeedFactor = 1.;   // two-hand coordination
    bool coordination = true;
    LeftHandTrace tr;

private:
    // prepared: the finger is placed while the bow is off or at a new attack (no audible travel).
    void noteEvent(double fromLog, double toLog, const PerformerInput& in, double hScale, bool prepared);
    void choosePlacement(double logHz, bool avoidOpen, int& string, double& semis) const;
    double lengthAt(int string, double semis) const;

    double dt = 1. / 48000.;
    Random rng;
    bool primed = false;
    double lastLog = 0.;                 // last intended log2 pitch
    double targetLog = 0.;               // intended log2 pitch of the current note (follows glides)
    double fromLog = 0.;                 // executed log2 pitch before the current transition
    bool pending = false;
    double pendingStart = 0., pendingQuiet = 0.;
    // R8.1.1 articulation: gate low, or within kOnsetWindow of a gate rise, the left hand prepares
    // the destination instead of travelling from the previous note.
    bool gateWas = false;
    double sinceGateRise = 1e9;
    double glideRate = 0.;
    // hand
    int string = 0;
    double semis = 0.;                   // target note, semitones above the open string
    double hand = 1.;                    // first-finger semitone
    int activeFinger = 0;                // 0 open, 1..4
    bool down[5] = {false, false, false, false, false};
    double fingerOffset[5] = {0., 0., 0., 0., 0.};   // stored placement residual (mm) per finger
    double sinceTransition = 1e9, sinceSound = 1e9;
    // transition
    Transition type = Transition::None;
    double tt = 1e9, tSwitch = 0., tTravel = 0., tLand = 0., pTravel = 1., shiftCm = 0.;
    double shiftFromLog = 0.;
    double pendingImpulse = 0.;
    bool impulseFired = true;
    // intonation (mm along the string; positive = toward the bridge = sharp)
    double x = 0., v = 0., xTarget = 0., x0 = 0.;
    double correctAt = 1e9, zeta = .7, omega = 25.;
    bool correcting = false;
    double ouFast = 0., ouSlow = 0.;
    int ctrl = 0;
    // vibrato
    double phase = 0., amp = 0., age = 1e9, rateOu = 0., depthOu = 0., cycleGain = 1., cycleNext = 1.;
    double lastSin = 0.;
    double now = 0., correctDelay = .08, involuntaryMm = 0., vibVar = 0.;
    double lastExecutedLog = 0., lastVibratoLog = 0.;
    // caches (per-sample cost)
    double cachedIntended = -1., cachedLogI = 0., cachedSemis = -1e9, cachedL = 0.69;
    double offsetL = -1., offsetX = 1e9, offsetCentsCached = 0., involuntaryCentsCached = 0.;
    double cachedExecLog = -1e9, cachedExecHz = 110.;
    double vibGrow = 0.;
    double ouDt = -1., ouRf = 0., ouRs = 0., ouRd = 0., ouRr = 0.;
};

struct PerformerTuning {
    int model = 81;                 // 7: R7 performer, 8: R8 performer (reference), 81: R8.1 (left hand, adaptation)
    // R8.1 attack: force factor 0.65 + 0.75 c (less correlated with acceleration than R8's 0.5 + 2c);
    // the extra force is held until vibration is established (or attackHoldMax), then withdrawn
    // with a raised cosine over attackWithdraw.
    double attackForceBase = 0.65;   // R8.1 attack force factor = base + slope * character
    double attackForceSlope = 0.75;
    double attackHoldMax = 0.15;    // s
    double attackWithdraw = 0.2;    // s
    bool handCoordination = true;   // bow adjustments during finger changes and shifts
    double disturbance = 1.;        // diagnostics only: unattributed force multiplier (a controlled execution error)
    // shared / R7
    double bowSpeed = 0.15;
    double attackAcceleration = 2.5;
    double reversalAcceleration = 3.0;
    double releaseDeceleration = 0.6;
    double schellengFraction = 0.6;
    double attackForceFactor = 1.0;
    double landingTime = 0.006;
    double liftTime = 0.045;
    double bowLength = 0.62;
    double betaLow = 0.1;
    double attackForceTime = 0.08;
    // R8 operating point
    double kappaLow = 0.55;         // sustained force fraction at C2 and below (point contact)
    double kappaHigh = 0.5;         // sustained force fraction from A3 upward (point contact)
    double kappaWidthLow = 0.4;     // added per unit bow width at C2 (a wide contact raises the minimum force)
    double kappaWidthHigh = 0.08;   // added per unit bow width from A3 upward ...
    double kappaWidthHigh2 = 0.32;  // ... plus this times width^2 (wide contacts narrow the upper window fastest)
    double betaMax = 0.1;           // automatic contact point cap on short (high) strings (0.1 = R7 constant)
    // R8 attack: character 0 gentle .. 1 scratchy; maps acceleration and force factor
    double attackCharacter = 0.6;
    double settleTime = 0.15;       // s, attack force settling time constant
    // R8 reversal
    double reversalTime = 0.2;      // s, total duration of the velocity reversal profile
    double reversalSkew = 0.85;     // <1 places the acceleration peak before zero velocity
    double reversalBite = 0.12;     // relative force increase as friction re-establishes
    // R8 bow mechanics
    double frogWeight = 0.22;       // relative extra force at the frog (bow weight / lever)
    double compensation = 0.8;      // fraction of the lever effect the player cancels
    double compensationTime = 0.4;  // s
    double contactDrift = 0.1;      // position volts across a full stroke (bow arc)
};

double forceFromVolts(double v);       // 1 V = 1 N
double forceToVolts(double f);
double velocityFromVolts(double v);    // 1 V = 0.1 m/s, signed
double velocityToVolts(double v);
double betaFromVolts(double v);        // 0 V = mid-string, +2 V per halving toward bridge
double betaToVolts(double beta);
double attackAccelerationFor(double character);
double attackForceFactorFor(double character);
double humanizationScale(double h);    // 0 -> 0, 0.5 -> 1, 1 -> 3
// R8.1 control mappings (knob 0..1 -> physical value)
double vibratoDepthCents(double k);    // ONE-SIDED depth: 0 (dead zone below 0.005), 200 k^2.3 (k 0.3 ~ +-12.5 c)
double vibratoRateHz(double k);        // 20 k^1.6 Hz (k 0.431 = 5.2 Hz)
double vibratoTimeSeconds(double k);   // 5 k^2.5 s (delay and development; k 0.3 = 0.25 s)

// Internal motor state exposed for diagnostics (all in relative units).
struct PerformerTrace {
    double motorForce = 0., motorSpeed = 0., motorPosition = 0.;   // fast deviations
    double slowForce = 0., slowSpeed = 0., slowPosition = 0.;      // slow intentional drift
    double lever = 1.;                                             // bow-mechanics force factor
    double acceleration = 0.;                                      // m/s^2 of the automatic bow
    double kappa = 0.;
    // R8.1
    double adaptForce = 0.;        // log2 force correction of the adaptive musician
    double authority = 0.;         // effective adaptation authority after attribution
    double slipsPerPeriod = 0., irregularity = 0.;   // last 50 ms observation window
    bool established = false;      // vibration established since the last attack
    double attackExtra = 0.;
};

class Performer {
public:
    void setSampleRate(double rate) { dt = 1. / rate; hand.setSampleRate(rate); }
    void reset();
    void seed(std::uint64_t value) { rng.seed(value); seedValue = value; hand.seed(value); }
    Gesture process(const PerformerInput& in);
    PerformerTuning tuning;
    double travel = 0.31;
    int strokeDirection = 1;
    bool bowOnString() const { return liftEnvelope > 0.; }
    double automaticForce() const { return autoForce; }
    double automaticVelocity() const { return autoVelocity; }
    double automaticBeta() const { return autoBeta; }
    const PerformerTrace& trace() const { return tr; }
    int reversals = 0;
    bool reversing = false;
    int strokes() const { return strokesStarted; }
    // R8.1: executed pitch and stopping finger for the instrument (model 81; otherwise the
    // requested pitch and an R8 finger).
    double executedPitch() const { return executedHz; }
    const FingerControl& fingerControl() const { return hand.finger; }
    LeftHand hand;

private:
    void observe(const PerformerInput& in);
    double executedHz = 110.;
    // adaptive musician (R8.1)
    std::uint64_t obsSlips = 0, obsTicks = 0, lastSlipTick = 0;
    bool obsPrimed = false;
    double winTime = 0., winSlips = 0., winPeriods = 0., winDev = 0., winIntervals = 0.;
    double pendingError = 0.;
    bool pendingValid = false;
    double adaptForce = 0.;
    int regularRun = 0;
    bool established = false, raucousOnset = false;
    double holdTimer = 0., withdraw = 0.;
    // sounding-pitch observation (Include instrument changes)
    double pitchWinTime = 0., pitchWinLog = 0., pitchWinN = 0.;
    long handEventsSeen = 0;   // R8.1.1: a note event discards the partial sounding-pitch window
    // R8.1.1: sounding-pitch corrections learned per half-octave register (C2 .. C6), recalled at a new note.
    double adaptBins[9] = {0., 0., 0., 0., 0., 0., 0., 0., 0.};
    static int adaptBinOf(double hz);
    std::uint64_t pitchFirstTick = 0, pitchLastTick = 0, pitchSlips = 0;
    double adaptCents = 0.;
    Gesture processR7(const PerformerInput& in);
    Gesture processR8(const PerformerInput& in);
    Gesture applyInterventions(const PerformerInput& in, double vMult);
    void updateMotor(double h);
    void newStrokeVariation(double h);

    double dt = 1. / 48000.;
    Random rng;
    std::uint64_t seedValue = 1;
    bool gateWas = false;
    bool sustaining = false;
    double liftEnvelope = 0.;
    double sinceAttack = 1e9, sinceRelease = 1e9;
    double autoForce = 0., autoVelocity = 0., autoBeta = 0.1;
    double velocityState = 0.;
    double replaceSpeedEnvelope = 1.;
    int replaceDirection = 1;
    bool replaceReversing = false;
    int strokesStarted = 0;
    PerformerTrace tr;
    // R8 state
    int controlCounter = 0;
    double motor[3] = {0., 0., 0.}, motorPrev[3] = {0., 0., 0.}, motorNext[3] = {0., 0., 0.};
    double slow[3] = {0., 0., 0.}, slowRate[3] = {0., 0., 0.};
    double slowPrev[3] = {0., 0., 0.}, slowNext[3] = {0., 0., 0.};
    double strokeForce = 1., strokeSpeed = 1., strokePosition = 0.;
    double strokeCharacter = 0.6, strokeAccel = 2.5, strokeAttackFactor = 1.;
    double attackScale = 1.;
    double compensationState = 0.;
    double revTimer = 0., revDuration = .2, revStart = 0., biteTimer = 1e9, biteGain = 1.;
    bool frogReversal = false;
    double prevVelocity = 0.;
    double cachedRosin = 0.5;
    FrictionCurve cachedCurve;
    // R8 cached operating point and control-rate interpolation
    double opF = -1., opRosin = -1., opWidth = -1., opIntensity = -9., opKappa = 0., opBaseVolts = 0.;
    double opSpeedMul = 1., opNominal = 0.;
    bool opChanged = true, controlPrimed = false;
    int segmentLength = 16;
    double speedFacPrev = 1., speedFacNext = 1., speedFacCur = 1.;
    double forceFacPrev = 1., forceFacNext = 1., forceFacCur = 1.;
    double betaPrev = .1, betaNext = .1, betaCur = .1;
    double attackDecay = 0., attackDecayCoef = 0., biteDecay = 0., biteDecayCoef = 0., decayDt = -1.;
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
        memoBeta{1e-3}, memoAutoBetaVolts{0.}, memoPositionMult{5e-4};
};

double schellengMaximumForce(double z, double speed, double beta, const FrictionCurve& c);
extern double kAdaptGain;

} // namespace strings_r811
