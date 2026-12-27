#pragma once
// Bowed Strings R8.2, the musician: left hand, bow arm and listening.
//
// Requested pitch, gate and interventions come in; the finger on each string and one bow gesture go
// out. The musician moves at control rate (16 samples) and reacts to notes and gates on the sample
// they arrive. Everything it does passes through the physical instrument in strings_dsp.*.

#include "strings_dsp.hpp"

namespace strings {

constexpr int kControlStep = 16;           // samples between decisions of the musician
constexpr double kOpenTolerance = 1.;      // cents: an open string is used only for its own pitch

// One bow parameter as the Maestro sees it. Modulate adds `intervention` to what the musician does;
// Replace hands the parameter over entirely and the musician does not touch it.
struct GestureControl {
    bool replace = false;
    double intervention = 0.;   // force, velocity: octaves; position: technique -1..+1 and beyond; inclination: strings
    double replacement = 0.;    // volts, see the conversions below
};

struct PerformerInput {
    bool gate = false;
    double pitchHz = 110.;
    GestureControl force, velocity, position, inclination;
    bool finiteBow = false;
    double human = 1.;               // physical variability: 0 mechanical, 1 an ordinary player, 3 exaggerated
    double intensity = 0.;           // -1..1, musical intensity (hook for R9)
    int forcedString = -1;           // -1 Auto, else 0..3 (sul C .. sul A)
    // left hand
    bool directPitch = false;        // V/OCT followed exactly: no fingers, no intonation
    double intonation = 1.;          // placement uncertainty (multiplied by human)
    double portamento = 0.;          // audible travel of legato shifts
    double vibratoDepth = 0.;        // one-sided cents
    double vibratoRate = 5.2;        // Hz
    bool vibratoContinuous = false;
    double vibratoDelay = .25, vibratoDevelopment = .35;   // s
    double vibratoVariability = .3;
    // listening
    double adaptation = .35;         // authority of the musician's corrections (bow force, intonation), 0..1
    bool adaptInstrument = false;    // also compensate what a transformed instrument does
    const Construction* construction = nullptr;
    const Observation* feedback = nullptr;
};

enum class FingerAction { None = 0, Place, Release, PlaceBehindRelease, LiftToOpen, FromOpen, Shift, Slide, StringChange };

struct HandTrace {
    double intendedHz = 0., executedHz = 0.;
    double placementCents = 0.;      // error of the current note when the finger landed
    double offsetCents = 0.;         // where the finger is now, without vibrato
    double involuntaryCents = 0., vibratoCents = 0., vibratoAmplitude = 0., adaptCents = 0.;
    double handSemitone = 0.;        // first finger, semitones above the open string
    int string = 0, finger = 0;      // finger 0: open string
    FingerAction action = FingerAction::None;
    double shift = 0.;
    long events = 0, shifts = 0, crossings = 0, preparedEvents = 0;
    bool prepared = false;
};

class LeftHand {
public:
    void setSampleRate(double rate) { dt = 1. / rate; }
    void reset();
    void seed(std::uint64_t v) { rng.seed(v ^ 0x5bd1e9955bd1e995ull); }
    // Every sample: follows V/OCT and recognises notes. True when a finger moved to a new note.
    bool follow(const PerformerInput& in);
    // Control rate: intonation, vibrato, travel. `regular` steps are kControlStep samples long. May also
    // move a finger (an open string that no longer fits the note), which `tr.events` then shows.
    void control(const PerformerInput& in, double seconds, bool regular, bool soundOn, double adaptCents, const double share[kStrings]);
    void phrase(double variability);  // an attack after silence: vibrato develops afresh
    StopControl stop[kStrings];
    double executedHz = 110.;
    int string = 0;
    bool open = false;
    double openPitch(int s) const { return openHz[s]; }
    double stays = .15;                 // s a free finger stays on a string the bow has left
    double staysAlternating = .35;      // the same while the music goes back and forth between two strings
    double alternation = .35;           // s within which returning to a string counts as going back and forth
    double bowForceFactor = 1., bowSpeedFactor = 1.;   // the bow arm eases while a finger moves
    HandTrace tr;

private:
    struct Placement { int string; double semis; bool open; };
    Placement choose(double logHz, const PerformerInput& in, bool legato) const;
    void noteEvent(double from, double to, const PerformerInput& in, bool prepared);
    void updateTuning(const PerformerInput& in);
    double centsAt(double mm) const;
    void publish(const PerformerInput& in);

    double dt = 1. / 48000.;
    Random rng;
    bool primed = false;
    double openLog[kStrings], openHz[kStrings] = {0., 0., 0., 0.};
    double lastHz = -1., lastLog = 0., targetLog = 0., fromLog = 0.;
    bool pending = false, gateWas = false, articulating = true;
    double pendingStart = 0., pendingQuiet = 0., sinceRise = 1e9;
    double slideSum = 0., slideRate = 0.;
    double semis = 0., hand = 2.;
    int finger = 0;
    bool down[5] = {};
    double fingerMm[5] = {};              // placement residual of each finger that is down
    double held[kStrings] = {};           // s until a finger left behind on another string lifts
    double damps[kStrings] = {};          // s of these during which it rests on the string and silences it
    double left[kStrings] = {};           // s since the bow was last meant for this string
    FingerAction action = FingerAction::None;
    double since = 1e9, travel = 0., landing = 0., port = 0.;
    double x = 0., v = 0., xTarget = 0.;  // mm along the string, + towards the bridge
    double correctIn = -1., correctDelay = .08, zeta = .7, omega = 25.;
    bool correcting = false;
    double ouFast = 0., ouSlow = 0., involuntaryMm = 0.;
    double phase = 0., amp = 0., age = 1e9, rateOu = 0., depthOu = 0., cycleGain = 1., vib = 0.;
    double hScale = 1., ratio = 1., path = 0.;
    bool travelling = false;
};

struct PerformerTuning {
    double bowSpeed = .15, bowLength = .62, beta = .1;
    double landingTime = .006, liftTime = .045, releaseDeceleration = .6;
    // Sustained force as a fraction of the Schelleng maximum: per string at the nut, rising by the
    // given amount per semitone up the string (measured regime map, regime_map.csv).
    // Regular motion starts below these values and the bowed pitch passes through zero error at them
    // (more force flattens the note, less lets the stiffness sharpen it).
    double kappa[kStrings] = {.77, .75, .74, .615}, kappaRise[kStrings] = {.003, .003, .004, .0025};
    double kappaHigh[kStrings] = {.006, .008, .004, 0.};   // additional rise per semitone beyond the octave
    double kappaWidthLow = .4, kappaWidthHigh = .08, kappaWidthHigh2 = .32;   // wider hair needs more force
    // Contact-point technique t: 0 ordinary, +1 molto sul ponticello, -1 extreme sul tasto. Towards the
    // bridge the distance shrinks geometrically to `bridgeDistance` at +1; from `splitAt` on, the force is
    // chosen so that the string slips n times per period, n growing to (focus / f0) at +1. The bow slows
    // near the bridge (`nearSpeed`), as a player does to keep the dynamic, and recovers beyond +1.
    double bridgeDistance = .0065;   // m
    double tastoBeta = .235;         // contact point at -1
    double splitAt = .28;
    double focusHz = 1800., focusRise = .4;   // partials the bow aims at for +1: focus (f0 / 150 Hz)^rise
    double splitMax = 1.35;          // furthest exponent of n, reached at +1.25
    double nearSpeed = .42, farSpeed = .25;   // slower by this share towards the bridge, faster over the fingerboard
    double slipLaw[kStrings] = {.9, .8, .62, .4}, slipPower = 1.1;   // slips^power = slipLaw * Fmax / F (regime_map.csv)
    // Attack: bow acceleration (m/s^2) and force re the sustained force, per string (guettler maps).
    double attackAcceleration[kStrings] = {2.3, 3.5, 4.5, 6.5}, attackForce[kStrings] = {1.35, 1.35, 1.35, 1.35};
    double attackHoldMax = .15, attackWithdraw = .1;
    double leanIn = 1.5, leanTime = .3;   // a string that keeps splitting is pressed, up to this much more, until it grips
    // A string whose flyback breaks in two (double flyback) and does not recover within `patience` periods
    // is eased by this share for this long, then taken up again.
    double relief = .75, reliefTime = .1, patience = 35.;
    double reversalTime = .2, reversalSkew = .85, reversalBite = .12, reversalAcceleration = 3.;
    double frogWeight = .22, compensation = .8, compensationTime = .4, contactDrift = .1;
    double placementTime = .06;      // s, the bow follows a change of string length towards its new contact point
    double crossingPlacement = .03, flightPlacement = .004;   // s, the same while the arm crosses to another string, and in the air on a leap
    double weightFrom = .3, weightOver = .5, weightTime = .005;   // part of the roll in which the arm's weight changes from one string's to the other's; s
    double crossingTime = .032;      // s, neighbouring strings: a plain transfer of weight at unbroken speed
    double crossingBite = .6, ringing = 1.;    // extra weight until a silent string speaks; less for one left within `ringing` s
    double speedForce = 1.;          // force follows a deliberate change of speed with this power
    bool handCoordination = true;
    double disturbance = 1.;         // diagnostics: an execution error the musician does not know about
};

// Replace conventions: 1 V = 1 N; 1 V = 0.1 m/s; position 0 V mid-string, +2 V per halving of the
// distance to the bridge; inclination 1 V per string, 0 V = C string.
double forceFromVolts(double v);
double velocityFromVolts(double v);
double betaFromVolts(double v);
double betaToVolts(double beta);
constexpr double kMinBeta = 1. / 4096.;    // of the voltage convention; what a string resolves is reported

struct PerformerTrace {
    double motorForce = 0., motorSpeed = 0., motorPosition = 0., slowForce = 0., slowSpeed = 0., slowPosition = 0.;
    double lever = 1., acceleration = 0., kappa = 0., attackExtra = 0.;
    double adaptForce = 0., ownership = 0., authority = 0., slipsPerPeriod = 0., irregularity = 0.;
    double technique = 0.;           // -1 sul tasto .. 0 ordinary .. +1 sul ponticello and beyond
    double slipsWanted = 1.;         // slips per period the technique aims at (1 = Helmholtz motion)
    double nominalForce = 0., crossing = 0.;
    bool established = false;
};

class Performer {
public:
    void setSampleRate(double rate) { dt = 1. / rate; hand.setSampleRate(rate); }
    void reset();
    void seed(std::uint64_t v) { rng.seed(v); seedValue = v; hand.seed(v); }
    Gesture process(const PerformerInput& in);
    const StopControl (&stops() const)[kStrings] { return hand.stop; }
    double executedPitch() const { return hand.executedHz; }
    const PerformerTrace& trace() const { return tr; }
    PerformerTuning tuning;
    LeftHand hand;
    double travel = .31;             // m of hair used, from the frog
    int strokeDirection = 1, reversals = 0;
    bool reversing = false;
    int strokes() const { return strokesStarted; }
    bool bowOnString() const { return lift > 0.; }
    double beta() const { return betaNow; }

private:
    void control(const PerformerInput& given, double seconds, bool regular);
    void observe(const PerformerInput& in, double seconds);
    void updateMotor();
    void newStroke();
    void aimBow(const PerformerInput& in, bool prepared);
    void followFinger(const PerformerInput& in);
    double& learned();               // cents the ear has taught the hand for this string and position

    double dt = 1. / 48000.;
    Random rng;
    std::uint64_t seedValue = 1;
    int countdown = 0, elapsed = 0;
    bool gateWas = false, sustaining = false, primed = false;
    bool fromAir = true;             // the present stroke began with the bow off the strings
    double hs = 1.;
    Gesture now, step;
    double lift = 0., velocityState = 0., sinceAttack = 1e9, sinceRelease = 1e9, betaNow = .1;
    // humanized motion
    double motor[3] = {}, slow[3] = {}, slowRate[3] = {};
    double strokeForce = 1., strokeSpeed = 1., strokePosition = 0., strokeAccel = 2.5, strokeAttack = 1., attackScale = 1.;
    int strokesStarted = 0;
    double compensationState = 0., revTimer = 0., revDuration = .2, revStart = 0.;
    double bite = 0.;
    bool frogReversal = false;
    double replaceEnvelope = 1.;
    int replaceDirection = 1;
    bool replaceReversing = false;
    // bow arm
    double forceFrom = 0.;           // N, what the arm carried when it began to cross
    double angle = 0., angleFrom = 0., angleTo = 0., crossTimer = 1e9, crossTime = .07, support = 1., sinceNote = 1e9;
    double away[kStrings] = {1e9, 1e9, 1e9, 1e9}, grip = 0.;   // s since the bow left each string
    bool crossing = false, leap = false;
    double contactPoint = .069;
    // listening
    int heard = -1;
    std::uint64_t obsSlips = 0, obsTicks = 0, heardFrom = 0;
    double obsDeviation = 0.;
    double winTime = 0., winSlips = 0., winPeriods = 0., winDev = 0., winBroken = 0., pendingError = 0.;
    bool pendingValid = false, established = false, raucousOnset = false;
    double adaptForce = 0., withdraw = 0., press = 0., easing = 0., easeLeft = 0.;
    std::uint64_t obsBroken = 0;
    bool struggling = false;         // the last window heard a split tone nobody asked for
    double pitchTime = 0., pitchLog = 0., pitchCount = 0., adaptCents = 0., placed[kStrings][8] = {};
    std::uint64_t pitchFirst = 0, pitchSlips = 0;
    long handEvents = 0;
    PerformerTrace tr;
};

extern double kAdaptGain;

} // namespace strings
