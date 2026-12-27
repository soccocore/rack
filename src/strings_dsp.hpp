#pragma once
// Bowed Strings R8.2, physical instrument: four persistent strings, one bow, one bridge, one body.
// Independent of VCV Rack, so the offline diagnostics run exactly this code.
//
// Units are SI: force in newtons, bow velocity in m/s (signed), distances in metres, impedance in
// kg/s, mobility in s/kg. Strings are numbered 0 = C (IV), 1 = G (III), 2 = D (II), 3 = A (I).
// The equations, their sources and the approximations are in docs/Strings/R82-MATHEMATICS.md.

#include <cstdint>

namespace strings {

// Four float lanes: one per string, or four body modes. This is the GCC/Clang vector extension, so
// the same source compiles to SSE and NEON without intrinsics.
typedef float V4 __attribute__((vector_size(16)));

constexpr int kStrings = 4;
constexpr int kRailSize = 16384;          // per travelling-wave rail, power of two
constexpr int kRailPad = 4;               // mirrored cells so four taps can be read without wrapping
constexpr int kDispersionSections = 8;
constexpr int kMaxOversample = 4;
constexpr int kDecimationTapsPerPhase = 24;
constexpr int kMaxDecimationTaps = kMaxOversample * kDecimationTapsPerPhase;
constexpr int kBodyGroups = 13;           // 52 radiating body modes in groups of four
constexpr int kBridgeGroups = 5;          // 20 bridge-mobility modes in groups of four
constexpr int kContacts = 3;              // contact points across the bow hair
constexpr int kControlBlock = 32;         // base-rate samples between coefficient designs
constexpr double kReferenceHz = 261.6255653005986;   // Rack 0 V = C4
constexpr double kOpenLength = 0.69;      // m, vibrating length of the open strings
constexpr double kRecoveryVelocity = 1000.;   // m/s: only a numerical failure reaches this

// Small deterministic random source (xorshift64*), seeded for reproducible diagnostics.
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

// ---------------------------------------------------------------- the strings
// Measured properties of one set of cello strings (D'Addario Kaplan Solutions; Mansour, Woodhouse
// & Scavone 2016, Part 1, Table I). Everything else about a string is derived from these. The loss
// coefficients are refitted to the Q factors plotted in their Figure 1: the values printed in the
// table give twice the plotted Q for the C and G strings.
struct StringSpec {
    const char* name;
    double hz;             // standard tuning
    double tension;        // N at standard tuning
    double density;        // kg/m
    double bending;        // EI, N m^2
    double etaF, etaB, etaA;   // loss coefficients: friction, bending, air (1/s)
};
const StringSpec& stringSpec(int s);

// Construction of the instrument relative to the reference cello: a default-constructed value IS
// the reference. Ratios are in octaves (log2), so 0 always means "unchanged".
struct Construction {
    double stiffness = 0.;     // log2 multiplier of the bending stiffness (and so of the inharmonicity)
    double damping = 0.;       // log2 multiplier of the strings' own losses
    double bodySize = 0.;      // log2 multiplier of the linear body dimensions
    double bodyResonance = 0.; // log2 multiplier of the body's modal Q
    double coupling = 0.;      // log2 multiplier of the bridge mobility (-12 and below: rigid bridge)
    double rosin = 0.;         // friction character e: 0 = reference curve, + sticky, - smooth
    double bowWidth = .008;    // m, effective width of hair on the string
    double finger = .5;        // prominence of finger noise and finger-pad absorption, 0..1
    double mute = 0.;          // absorption applied to strings the bow is not playing, 0..1
    double ring = 0.;          // log2 multiplier of the losses of strings the bow is not playing
    double openHz[kStrings] = {65.40639132514966, 97.99885899543733, 146.8323839587038, 220.};
};

struct FrictionCurve {
    double muStatic = 0.8, muDynamic = 0.3;
    double v0 = 0.1;           // m/s, decay velocity of the hyperbolic friction curve
};
FrictionCurve rosinFriction(double e);
double rosinGrain(double e);   // relative micro-fluctuation of friction at a load of kTextureForce

// Properties of one string as tuned and constructed.
struct StringPhysics {
    double hz = 0., tension = 0., impedance = 0., speed = 0.;
    double inharmonicity = 0.;                 // B of the open string; a stopped string has B (L0/L)^2
    double lossScale = 1., etaF = 0., etaA = 0., etaB = 0.;   // 1/Q = (etaF + etaA/w + etaB b)/(1 + b), b = bend w^2
    double bend = 0.;                          // EI / (T c^2), s^2
};
StringPhysics stringPhysics(int s, const Construction& c);
double decayRate(const StringPhysics& p, double hz);   // 1/s, open string without body or finger
constexpr double kLeastQ = 150.;           // of a string partial, as in the simulations of the same paper

double schellengMaximumForce(double z, double speed, double beta, const FrictionCurve& c);

// Bridge mobility modes and radiating body modes of the reference instrument.
struct BridgeMode { double hz, q, mobility, icX, icY; };   // peak mobility (s/kg), rotation centre (mm)
int bridgeModes(const BridgeMode** modes);
double notchAngle(int s);                                   // rad, on the bridge curve
double notchShape(int mode, int s);                         // relative motion of notch s in that mode
struct BodyMode { double hz, q, gainDb, sign; };
int bodyModes(const BodyMode** modes);

// ---------------------------------------------------------------- the bow
struct Gesture {
    double force = 0.;         // N, total normal force of the bow, >= 0
    double velocity = 0.;      // m/s, signed
    double distance = .069;    // m, contact point measured from the bridge
    double inclination = 0.;   // string units: 0 C, 1 G, 2 D, 3 A; half-integers touch two strings
};

constexpr double kStringAngle = 0.3455;    // rad between neighbouring notches (19.8 degrees)
constexpr double kBridgeRadius = 0.0433;   // m, radius of the notch curve
constexpr double kHairTension = 70.;       // N
double inclinationDegrees(double inclination);

// Normal force on each string for a compliant hair ribbon resting on four compliant strings.
// height: how far each string is pushed down by a stopping finger at the bow (m); compliance in m/N.
// flatness 0: the real bridge curve; 1: all strings level.
void contactForces(double force, double inclination, const double height[kStrings],
                   const double compliance[kStrings], double flatness, double out[kStrings]);
// How far the hair sinks per newton (m/N) on a string of tension T and length L bowed at distance y.
double contactCompliance(double y, double L, double tension);
// The total force at which a bow resting squarely on one string starts to touch its neighbours.
double forceTouchingNeighbours(double compliance);

// ---------------------------------------------------------------- the left hand, as the strings feel it
struct StopControl {
    bool open = true;          // vibrates from the nut at its tuned pitch
    double hz = 0.;            // frequency set by the stopping finger (ignored when open)
    double pressure = 1.;      // 0 touching lightly .. 1 firmly stopped
    double slide = 0.;         // octaves per second of a sliding finger
    bool jump = false;         // this sample: a new stopping point (finger placed or lifted)
    double ramp = .003;        // s, how long the finger takes to land or lift
    double impulse = 0.;       // m/s, transverse impulse at the stopping point (one shot)
    double impulseMs = .6;
};

struct StringObservation {
    double hz = 0.;            // frequency set by the current stopping point
    double loopSamples = 0.;   // nominal period in internal samples
    double force = 0.;         // N
    double velocity = 0.;      // string velocity under the bow, m/s
    double distance = 0.;      // m, contact point actually resolved by the simulation
    double nearest = 0.;       // m, closest contact point this string can resolve at this sample rate
    bool sticking = false;
    // Slip timing at the centre of the hair, exact to one internal sample.
    std::uint64_t slipOnsets = 0, lastSlip = 0;
    double deviation = 0.;     // sum over slips of |interval - period| / period, each at most 1
    std::uint64_t brokenSlips = 0;   // slips within a quarter period of the last one: the flyback in two pieces
    int regular = 0;           // consecutive intervals within 4 % of the period
};
struct Observation {
    StringObservation string[kStrings];
    int bowed = 0;             // string carrying most of the bow force
    int contacts = 0;          // strings touched by the bow
    double bridgeForce = 0.;   // N at base rate
    double internalRate = 0.;
    std::uint64_t internalTicks = 0;
    std::uint64_t recoveries = 0;       // numerical failures (state cleared)
    std::uint64_t quietClears = 0;      // strings below -240 dB set to exact rest
    std::uint64_t transitions = 0;      // finger landings and lifts
    bool pitchClamped = false;
};

class Instrument {
public:
    Instrument();
    void setSampleRate(double sampleRate, int forcedOversample = 0);
    void reset();
    void seed(std::uint64_t value) { rng.seed(value); }
    // One base-rate sample. Returns the radiated sound in volts (before Level).
    float process(const StopControl (&stops)[kStrings], const Gesture& gesture, const Construction& construction);

    double sampleRate() const { return baseRate; }
    int oversample() const { return os; }
    const Observation& observation() const { return obs; }
    const StringPhysics& physics(int s) const { return phys[s]; }
    double minimumPitch() const { return internalRate / (2. * (kRailSize - 256)); }
    double maximumPitch() const { return internalRate / 18.; }
    double minimumDistance(int s) const;                    // m, closest contact point resolved on this string
    double stringEnergy(int s) const;                       // J (kinetic + potential) in the travelling waves
    double bridgeEnergy() const;                            // J stored in the bridge-mobility modes
    void shape(int s, float* out, int points) const;        // displacement, bridge first
    void pluck(int s, double position, double velocity);    // diagnostics: triangular velocity pulse
    double flatness = 0.;                                   // 0: real bridge curve .. 1: level strings
    double outputGain = 3.0;
    bool bodyEnabled = true;

private:
    // Everything about a string's terminations that depends on where it is stopped, tabulated every
    // 50 cents and interpolated, so vibrato and glissando cost no filter design.
    struct Node {
        std::uint32_t version = 0, bridge = 0;
        float kInt, lInt, kFin, lFin, ap, tauBridge;
    };
    static constexpr int kNodesPerOctave = 24, kNodes = 12 * kNodesPerOctave;
    static constexpr double kNodeBase = 1.5;    // log2 Hz of node 0 (2.83 Hz)

    struct Contact {
        double weight[kContacts] = {0., 1., 0.};
        double spacing = 0.;
        double yTrans = 0., yAll = 0., torsHp = 0., torsQ = 0.;
        double prevD[kContacts] = {}, prevFr[kContacts] = {}, prevFl[kContacts] = {};
        int prevNr[kContacts] = {-10, -10, -10}, prevNl[kContacts] = {-10, -10, -10};
        double tors[kContacts] = {};
        double grain[kContacts] = {}, texture = 0.;
        int state[kContacts] = {};         // 0 stick, +1 / -1 slip direction (friction hysteresis)
        bool live = false;                 // carried force on the previous tick
    };
    // A finger landing on or leaving a vibrating string. The old termination keeps running until the
    // finger has settled; the finger itself is a scattering junction whose reflection moves 0 <-> 1.
    struct Transition {
        bool active = false, placing = false;
        int shift = 0, age = 0, length = 1;
        double M = 0.;
        float ap = 0.f, g = 0.f, a = 0.f, keep = 1.f;
        float st[kDispersionSections];
        float loss = 0.f;
    };

    void design();
    void aim(int s, bool immediate);
    Node node(int s, double log2Hz);
    void computeNode(int s, int index, Node& out);
    double bridgeDelay(int s, double w) const;
    void designBridge();
    void designBody();
    void beginTransition(int s, double ramp);
    void runTransitions(V4& nut);
    void fitRing(int s, double delay);
    void clearString(int s);
    double fingerAbsorption(int s, double idle) const;
    void tick();
    void bow(int s, double normal);
    float readRight(int s, double delay) const;
    void setWeights(int s);

    double baseRate = 48000., internalRate = 96000.;
    int os = 2;
    Random rng;

    float right[kStrings][kRailSize + kRailPad];       // leaves the bridge
    float left[2][kStrings][kRailSize + kRailPad];     // leaves the stopping point (current and old)
    float scratch[kRailSize];
    int side[kStrings] = {};
    std::uint32_t mask[kStrings];
    std::uint32_t now = 0;

    // terminations, one lane per string
    V4 ap, apStep, gn, gnStep, an, anStep, gb, gbStep, ab, abStep, keep, keepStep;
    V4 apState[kDispersionSections];
    V4 nutState, bridgeState;
    double M[kStrings], dM[kStrings], x[kStrings], dx[kStrings];
    struct Target { float ap, gn, an, gb, ab, keep; double M, x; } goal[kStrings];
    int iM[kStrings];
    V4 weights[kStrings];
    bool ramping = false, laneRamp[kStrings] = {};

    StringPhysics phys[kStrings];
    Construction cs;
    bool primed = false;
    double logHz[kStrings], logTarget[kStrings], stopHz[kStrings], stopLog[kStrings];
    bool isOpen[kStrings];
    double pressure[kStrings], slide[kStrings];
    double lastLog[kStrings], lastBeta[kStrings], lastExtra[kStrings];
    bool lastOpen[kStrings];
    std::uint32_t nodeVersion[kStrings], aimedVersion[kStrings], bridgeVersion = 1;
    Node nodes[kStrings][kNodes];
    int refresh = 0;
    double designed[8], designedHz[kStrings];
    int blockCounter = 0;

    // bow
    double force = 0., velocity = 0., dForce = 0., dVelocity = 0., distance = .069, inclination = 0.;
    double share[kStrings] = {1., 0., 0., 0.}, dShare[kStrings] = {};
    Contact contact[kStrings];
    FrictionCurve curve;
    double grain = 0., grainRho = 0., grainKick = 0.;
    double gestureCoef = 0., pitchCoef = 0., constructionCoef = 0., placeCoef = 0.;

    Transition transition[kStrings];
    int transitions = 0;
    int impulseString = 0;
    double impulse = 0., impulseLeft = 0., impulseLength = 1.;

    // bridge: modes with one rotation centre each, coupled to the four notches
    V4 mg[kBridgeGroups], mk[kBridgeGroups], ma[kBridgeGroups], mden[kBridgeGroups], mca[kBridgeGroups], ms1[kBridgeGroups], ms2[kBridgeGroups];
    V4 phi[kStrings][kBridgeGroups];
    double modeG[4 * kBridgeGroups], modeK[4 * kBridgeGroups], modeA[4 * kBridgeGroups];
    V4 junction[kStrings];     // (Z^-1 + C)^-1, by column
    V4 admittance;             // 1 / Z
    bool coupled = false;
    int bridgeCountdown = 0;
    bool bridgeStale = true;

    // decimation to the base rate: total bridge force and its bass-to-treble moment
    float taps[kMaxDecimationTaps];
    int tapCount = 0;
    float history[2][2 * kMaxDecimationTaps];
    int historyPos = 0;
    float lastForce[2];

    // radiating body
    V4 bodyRe[kBodyGroups], bodyIm[kBodyGroups], bodyGain[kBodyGroups], bodyA[kBodyGroups], bodyB[kBodyGroups];
    V4 stateRe[kBodyGroups], stateIm[kBodyGroups];
    double directGain = .05, directHp = 0., directPrev = 0., hpCoef = .99, dcIn = 0., dcOut = 0., dcCoef = 0.;

    V4 activity;
    int quiet[kStrings] = {};
    Observation obs;
};

// Calibration constants exposed to the diagnostics.
extern double kMinimumInternalRate;      // oversampling: smallest factor reaching this rate
extern double kDispersionFitHz;          // partial at which the dispersion cascade is fitted
extern double kTorsionRatio;             // torsional / transverse wave impedance
extern double kTorsionCornerRatio;       // corner of the torsional admittance relative to f0
extern double kContactWeights[kContacts];
extern double kBridgePitchHarmonics;     // harmonics over which the bridge's phase delay is averaged
extern double kResidualQ;                // Q of the losses that are neither string, finger nor body
extern double kFingerLoss;               // 1/s, finger-pad absorption at Finger 0.5
extern double kTextureForce;             // N, load at which friction fluctuates by rosinGrain()
extern double kGeometryCompliance;       // fraction of the static compliance used for the bow contact

} // namespace strings
