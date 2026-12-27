#include "strings_dsp.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace strings {

double kMinimumInternalRate = 88200.;
double kDispersionFitHz = 2000.;
double kTorsionRatio = 2.0;          // measured 2.1 (steel) to 3.3 (nylon), Woodhouse & Loach
double kTorsionCornerRatio = 5.5;
double kContactWeights[kContacts] = {.22, .56, .22};
double kBridgePitchHarmonics = 16.;
double kResidualQ = 1200.;
double kFingerLoss = .8;
double kGeometryCompliance = .5;
double kTextureForce = 9.;

namespace {
const double kPi = 3.14159265358979323846;

inline double clampd(double x, double lo, double hi) { return x < lo ? lo : (x > hi ? hi : x); }
inline bool finite(double x) { return x == x && x < 1e300 && x > -1e300; }
inline double smoothstep(double u) { u = clampd(u, 0., 1.); return u * u * (3. - 2. * u); }

#if defined(__clang__)
#define STRINGS_SHUFFLE(a, b, i, j, k, l) __builtin_shufflevector(a, b, i, j, k, l)
#else
typedef int I4 __attribute__((vector_size(16)));
#define STRINGS_SHUFFLE(a, b, i, j, k, l) __builtin_shuffle(a, b, (I4){i, j, k, l})
#endif
inline V4 splat(float x) { V4 v = {x, x, x, x}; return v; }
inline V4 loadu(const float* p) { V4 v; std::memcpy(&v, p, sizeof v); return v; }
inline float hsum(V4 v) { return (v[0] + v[2]) + (v[1] + v[3]); }
// Lane i of the result is the sum of the four lanes of argument i.
inline V4 sums(V4 a, V4 b, V4 c, V4 d) {
    V4 ab = STRINGS_SHUFFLE(a, b, 0, 4, 1, 5) + STRINGS_SHUFFLE(a, b, 2, 6, 3, 7);
    V4 cd = STRINGS_SHUFFLE(c, d, 0, 4, 1, 5) + STRINGS_SHUFFLE(c, d, 2, 6, 3, 7);
    return STRINGS_SHUFFLE(ab, cd, 0, 1, 4, 5) + STRINGS_SHUFFLE(ab, cd, 2, 3, 6, 7);
}

// Phase delay (samples) of the first-order allpass (a + z^-1) / (1 + a z^-1).
inline double allpassDelay(double w, double a) {
    return 1. - 2. * std::atan2(a * std::sin(w), 1. + a * std::cos(w)) / w;
}

// One-pole loop loss g (1 - a) / (1 - a z^-1) matched to the decay rates s1 at f1 and s2 at f2
// (per second) for a loop of fundamental f0.
struct OnePole { double g, a; };
OnePole designOnePole(double s1, double s2, double f0, double f2, double rate) {
    double w1 = 2. * kPi * f0 / rate, w2 = 2. * kPi * f2 / rate;
    double G1 = std::exp(-s1 / f0), G2 = std::exp(-s2 / f0);
    double c1 = std::cos(w1), c2 = std::cos(w2);
    double ratio = G2 / G1, a = 0.;
    if (ratio < .999999) {
        double r2 = ratio * ratio;
        double p = (c1 - r2 * c2) / (r2 - 1.);
        a = p <= -1. ? -p - std::sqrt(p * p - 1.) : .9;
    }
    a = clampd(a, 0., .95);
    double g = clampd(G1 * std::sqrt(1. - 2. * a * c1 + a * a) / (1. - a), 0., .999995);
    return {g, a};
}
inline double onePoleDelay(double w, double a) { return a > 0. ? std::atan2(a * std::sin(w), 1. - a * std::cos(w)) / w : 0.; }
// Two one-poles in series with small losses multiply to one whose kappa = a / (1 - a)^2 is the sum:
// this is how the loss is divided between the two sides of the bow and the finger.
inline double poleToKappa(double a) { double q = 1. - a; return a / (q * q); }
inline double kappaToPole(double k) {
    if (k <= 0.) return 0.;
    if (k < 1e-4) return k * (1. - 2. * k);
    return std::min(.97, 1. + (1. - std::sqrt(1. + 4. * k)) / (2. * k));
}

const StringSpec kSpecs[kStrings] = {
    {"C", 65.40639132514966, 131.5, 16.14e-3, 6.20e-4, 24.9e-5, 9.57e-2, .131},
    {"G", 97.99885899543733, 135.5, 7.40e-3, 1.88e-4, 40.4e-5, 28.1e-2, .069},
    {"D", 146.8323839587038, 135.9, 3.31e-3, 2.48e-4, 46.3e-5, 21.9e-2, .196},
    {"A", 220., 171.0, 1.85e-3, 3.26e-4, 43.1e-5, 16.5e-2, .229},
};

// Radiating body: identical to R7-R8.1 (the sound the Maestro approved). Low modes anchored on
// published cello measurements (A0 near 97 Hz, main body resonance near 174 Hz); the other
// frequencies, Q values and strengths are plausible design values, not one measured instrument.
struct BodyTable {
    BodyMode modes[4 * kBodyGroups];
    double linear[4 * kBodyGroups];
    int count = 0;
    BodyTable() {
        const BodyMode low[] = {
            {97., 20., -3., 1.},    {123., 30., -10., -1.}, {146., 28., -5., 1.},
            {174., 32., 3., 1.},   {197., 35., -4., -1.},  {219., 30., -1., 1.},
            {262., 30., -6., -1.}, {293., 28., -3., 1.},   {335., 30., -7., -1.},
            {371., 26., -4., 1.},  {415., 28., -8., -1.},  {462., 26., -5., 1.},
        };
        for (const auto& m : low) modes[count++] = m;
        std::uint32_t seed = 0x5eed1234u;
        auto rnd = [&]() {
            seed = seed * 1664525u + 1013904223u;
            return double(seed >> 8) / double(1u << 24);
        };
        const int generated = 40;
        for (int i = 0; i < generated; ++i) {
            double t = (i + .2 + .6 * rnd()) / generated;
            double hz = 500. * std::pow(14., t);
            double octaveFromHill = std::log2(hz / 1350.);
            double db = -7. + 6. * std::exp(-octaveFromHill * octaveFromHill / (2. * .6 * .6));
            if (hz > 3000.) db -= 10. * std::log2(hz / 3000.);
            db += 4. * (rnd() - .5);
            double q = 32. * std::pow(hz / 500., -.3);
            double sign = rnd() < .5 ? -1. : 1.;
            modes[count++] = {hz, q, db, sign};
        }
        for (int i = 0; i < count; ++i) linear[i] = modes[i].sign * std::pow(10., modes[i].gainDb / 20.);
    }
};
const BodyTable& bodyTable() { static BodyTable t; return t; }

// Bridge mobility (velocity per force at a notch, bowing direction): twenty modes fitted to the
// admittance measured on one cello (Mansour et al. Part 1, Fig. 4a), within 20 % rms in every band from
// 90 Hz to 6.5 kHz (tests/strings_bridge_fit.py). The last three broad modes stand for the overlapping modes
// above 1 kHz. Each mode turns the bridge about one centre, placed inside the regions measured by
// Zhang, Woodhouse & Stoppani (2016, Fig. 6): near the soundpost foot up to 200 Hz, between the feet
// above, inside the bridge above 1.2 kHz.
const BridgeMode kBridge[4 * kBridgeGroups] = {
    {97.2, 33.3, .0156, 24., 0.},    {189.3, 60., .0726, 19., -1.},   {191.1, 39., .0406, 17., -3.},   {199.8, 20.8, .0387, 28., 0.},
    {277.9, 15.9, .0045, -14., -6.}, {315.3, 35.1, .0452, -8., -6.},  {330.4, 60., .0108, -20., -8.},  {368.7, 35.7, .0355, -7., -4.},
    {388., 26.9, .0459, -10., -6.},  {434.7, 40.6, .0872, -16., -9.}, {542.7, 16.6, .0321, -14., -24.}, {647.3, 41.8, .0247, 0., -30.},
    {684.5, 60., .0270, -6., -33.},  {749.3, 11.9, .0215, -12., -36.}, {852.8, 23.9, .0312, -8., -28.}, {915.4, 54.3, .0035, -6., -22.},
    {966.3, 22.3, .0343, -6., -22.}, {1083.5, 6., .0276, -8., -34.},  {1680.5, 2.4, .0069, 8., 23.},   {2027.7, 3.2, .0176, 8., 23.},
};
const double kArcX = -8., kArcY = 51.5;   // mm, centre of the bridge-top curve (same figure)
// The same for the twelve low modes of the radiating body.
const double kBodyCentre[12][2] = {{24., 0.}, {18., -2.}, {17., -3.}, {19., -1.}, {28., 0.}, {-30., -4.},
                                   {-14., -6.}, {-8., -6.}, {-20., -8.}, {-7., -4.}, {-16., -9.}, {-5., -8.}};

double rotationShape(double icX, double icY, int s) {
    double th = notchAngle(s), R = 1000. * kBridgeRadius;
    return R + (kArcY - icY) * std::cos(th) - (icX - kArcX) * std::sin(th);
}
double normalisedShape(double icX, double icY, int s) {
    double sum = 0.;
    for (int j = 0; j < kStrings; ++j) { double v = rotationShape(icX, icY, j); sum += v * v; }
    return rotationShape(icX, icY, s) / std::sqrt(sum / kStrings);
}
// Orthonormal bass-to-treble tilt across the four strings.
inline double tilt(int s) { return (s - 1.5) / 1.118033988749895; }

inline void mirror(float* rail, std::uint32_t mask) { for (int i = 0; i < kRailPad; ++i) rail[mask + 1 + i] = rail[i]; }
inline void put(float* rail, std::uint32_t i, std::uint32_t mask, float v) {
    rail[i] = v;
    if (i < (std::uint32_t)kRailPad) rail[i + mask + 1] = v;
}
inline void add(float* rail, std::uint32_t i, std::uint32_t mask, float v) { i &= mask; put(rail, i, mask, rail[i] + v); }
} // namespace

double Random::gaussian() {
    if (spare) { spare = false; return spareValue; }
    double u = 0., v = 0., r = 0.;
    do {
        u = 2. * uniform() - 1.;
        v = 2. * uniform() - 1.;
        r = u * u + v * v;
    } while (r >= 1. || r == 0.);
    double m = std::sqrt(-2. * std::log(r) / r);
    spareValue = v * m;
    spare = true;
    return u * m;
}

const StringSpec& stringSpec(int s) { return kSpecs[s]; }
int bodyModes(const BodyMode** modes) { *modes = bodyTable().modes; return bodyTable().count; }
int bridgeModes(const BridgeMode** modes) { *modes = kBridge; return 4 * kBridgeGroups; }
double notchAngle(int s) { return (s - 1.5) * kStringAngle; }
double notchShape(int mode, int s) { return normalisedShape(kBridge[mode].icX, kBridge[mode].icY, s); }
double inclinationDegrees(double u) { return (u - 1.5) * kStringAngle * 180. / kPi; }

FrictionCurve rosinFriction(double e) {
    e = clampd(e, -1.5, 1.5);
    FrictionCurve f;
    f.muDynamic = .3 - .1 * e;
    f.muStatic = f.muDynamic + .5 * std::exp2(1.6 * e);
    f.v0 = .1 * std::exp2(-2.2 * e);
    return f;
}
double rosinGrain(double e) { double r = clampd(e + .5, 0., 2.) / .5; return std::min(.25, .03 * r * r); }

StringPhysics stringPhysics(int s, const Construction& c) {
    const StringSpec& spec = kSpecs[s];
    StringPhysics p;
    p.hz = clampd(c.openHz[s], 8., 1000.);
    p.speed = 2. * kOpenLength * p.hz;                 // retuning changes the tension, not the string
    p.tension = spec.density * p.speed * p.speed;
    p.impedance = spec.density * p.speed;
    const double k1 = kPi / kOpenLength;
    p.inharmonicity = std::exp2(c.stiffness) * spec.bending * k1 * k1 / p.tension;
    p.lossScale = std::exp2(c.damping);
    p.etaF = spec.etaF; p.etaA = spec.etaA; p.etaB = spec.etaB;
    p.bend = spec.bending / (p.tension * p.speed * p.speed);
    return p;
}
double decayRate(const StringPhysics& p, double hz) {
    double w = 2. * kPi * hz;
    const double b = p.bend * w * w;           // Valette's law, and a small loss that belongs to none of its terms
    const double inverseQ = std::min(1. / kLeastQ, (p.etaF + p.etaA / w + p.etaB * b) / (1. + b) + 1. / kResidualQ);
    return .5 * w * p.lossScale * inverseQ;
}

double schellengMaximumForce(double z, double speed, double beta, const FrictionCurve& c) {
    return 2. * z * std::fabs(speed) / (std::max(beta, 1e-3) * (c.muStatic - c.muDynamic));
}

// The hair is a line at height H above the arc centre, turned to the inclination. String j touches it
// when its own height h_j exceeds H and carries (h_j - H) / c_j. With two strings this is exactly the
// transition range of Schoonderwaldt & Demoucron (2012), Eq. (5), with the force shared in
// proportion to inclination.
void contactForces(double total, double u, const double height[kStrings], const double compliance[kStrings],
                   double flat, double out[kStrings]) {
    double h[kStrings];
    int order[kStrings] = {0, 1, 2, 3};
    const double R = kBridgeRadius * (1. - clampd(flat, 0., 1.));
    for (int j = 0; j < kStrings; ++j) {
        h[j] = R * (std::cos((j - u) * kStringAngle) - 1.) - height[j];
        out[j] = 0.;
    }
    for (int i = 1; i < kStrings; ++i)
        for (int k = i; k > 0 && h[order[k]] > h[order[k - 1]]; --k) std::swap(order[k], order[k - 1]);
    double sh = 0., s1 = 0., H = 0.;
    int used = 0;
    for (; used < kStrings; ++used) {
        int j = order[used];
        if (used > 0 && H >= h[j]) break;
        sh += h[j] / compliance[j];
        s1 += 1. / compliance[j];
        H = (sh - total) / s1;
    }
    for (int i = 0; i < used; ++i) { int j = order[i]; out[j] = std::max(0., (h[j] - H) / compliance[j]); }
}

double contactCompliance(double y, double L, double tension) {
    const double between = 2. * kBridgeRadius * std::sin(.5 * kStringAngle);
    y = std::min(y, .5 * L);
    return kGeometryCompliance * (y * (1. - y / L) / tension + .5 * between / kHairTension);
}
double forceTouchingNeighbours(double compliance) { return kBridgeRadius * (1. - std::cos(kStringAngle)) / compliance; }

// ---------------------------------------------------------------- instrument
Instrument::Instrument() {
    std::memset(right, 0, sizeof right);
    std::memset(left, 0, sizeof left);
    // How strongly each string moves with each bridge mode, and drives each radiating mode: the same
    // rotation of the bridge in both, described for the body by its mean and its bass-to-treble slope.
    for (int m = 0; m < 4 * kBridgeGroups; ++m)
        for (int s = 0; s < kStrings; ++s) phi[s][m >> 2][m & 3] = (float)notchShape(m, s);
    const BodyTable& table = bodyTable();
    for (int i = 0; i < table.count; ++i) {
        double icX = kArcX, icY = -1e4;    // far below: all four strings alike
        const double hz = table.modes[i].hz;
        if (i < 12) { icX = kBodyCentre[i][0]; icY = kBodyCentre[i][1]; }
        else if (hz < 1200.) { icX = -8.; icY = -28.; }
        else if (hz < 2000.) { icX = 8.; icY = 23.; }
        double mean = 0., slope = 0.;
        for (int s = 0; s < kStrings; ++s) {
            const double v = normalisedShape(icX, icY, s);
            mean += v / kStrings; slope += v * tilt(s) / kStrings;
        }
        bodyA[i >> 2][i & 3] = (float)mean;
        bodyB[i >> 2][i & 3] = (float)slope;
    }
    setSampleRate(48000.);
}

void Instrument::setSampleRate(double sampleRate, int forced) {
    baseRate = clampd(sampleRate, 8000., 1536000.);
    os = forced > 0 ? std::min(forced, kMaxOversample)
                    : (int)clampd(std::ceil(kMinimumInternalRate / baseRate - 1e-9), 1., kMaxOversample);
    internalRate = baseRate * os;
    tapCount = os > 1 ? os * kDecimationTapsPerPhase : 0;
    if (tapCount) {
        double fc = .45 / os, sum = 0., mid = .5 * (tapCount - 1), t[kMaxDecimationTaps];
        for (int i = 0; i < tapCount; ++i) {
            double d = i - mid;
            double sinc = d == 0. ? 2. * fc : std::sin(2. * kPi * fc * d) / (kPi * d);
            double w = 2. * kPi * i / (tapCount - 1);
            t[i] = sinc * (.35875 - .48829 * std::cos(w) + .14128 * std::cos(2. * w) - .01168 * std::cos(3. * w));
            sum += t[i];
        }
        for (int i = 0; i < tapCount; ++i) taps[i] = float(t[i] / sum);
    }
    const double block = kControlBlock / baseRate;
    gestureCoef = 1. - std::exp(-1. / (.001 * baseRate));
    pitchCoef = 1. - std::exp(-block / .0015);
    placeCoef = 1. - std::exp(-block / .002);
    constructionCoef = 1. - std::exp(-block / .02);
    hpCoef = std::exp(-2. * kPi * 120. / baseRate);
    dcCoef = 1. - 2. * kPi * 5. / baseRate;
    grainRho = std::exp(-1. / (.0003 * internalRate));   // rosin texture: 0.3 ms correlation, unit variance
    grainKick = std::sqrt(3. * (1. - grainRho * grainRho));
    reset();
}

void Instrument::reset() {
    now = 0;
    for (int s = 0; s < kStrings; ++s) {
        std::uint32_t size = 512;
        while (size < kRailSize && size < internalRate / (2. * kSpecs[s].hz) + 256.) size *= 2;
        mask[s] = size - 1;
        side[s] = 0;
        clearString(s);
        contact[s] = Contact();
        transition[s] = Transition();
        M[s] = x[s] = 100.; dM[s] = dx[s] = 0.;
        laneRamp[s] = false;
        nodeVersion[s] = aimedVersion[s] = 1;
        for (Node& n : nodes[s]) n.version = n.bridge = 0;
        logHz[s] = logTarget[s] = std::log2(kSpecs[s].hz);
        isOpen[s] = lastOpen[s] = true;
        pressure[s] = 1.; slide[s] = 0.;
        lastLog[s] = lastBeta[s] = lastExtra[s] = -1e9;
        designedHz[s] = 0.;
        stopHz[s] = kSpecs[s].hz; stopLog[s] = logHz[s];
        share[s] = s == 0 ? 1. : 0.;
        dShare[s] = 0.;
    }
    for (V4& v : ms1) v = splat(0.f);
    for (V4& v : ms2) v = splat(0.f);
    for (int g = 0; g < kBodyGroups; ++g) stateRe[g] = stateIm[g] = splat(0.f);
    ap = gn = an = gb = ab = keep = splat(0.f);
    apStep = gnStep = anStep = gbStep = abStep = keepStep = splat(0.f);
    activity = splat(0.f);
    std::memset(history, 0, sizeof history);
    lastForce[0] = lastForce[1] = 0.f;
    historyPos = 0;
    directHp = directPrev = dcIn = dcOut = 0.;
    primed = ramping = false;
    transitions = 0;
    impulseLeft = 0.;
    force = velocity = dForce = dVelocity = 0.;
    blockCounter = refresh = bridgeCountdown = 0;
    bridgeStale = true;
    for (double& d : designed) d = -1e9;
    obs = Observation();
    obs.internalRate = internalRate;
}

void Instrument::clearString(int s) {
    const std::size_t bytes = (mask[s] + 1 + kRailPad) * sizeof(float);
    std::memset(right[s], 0, bytes);
    std::memset(left[0][s], 0, bytes);
    std::memset(left[1][s], 0, bytes);
    for (V4& v : apState) v[s] = 0.f;
    nutState[s] = bridgeState[s] = 0.f;
    if (transition[s].active) { transition[s].active = false; --transitions; }
    quiet[s] = 0;
}

double Instrument::minimumDistance(int s) const {
    return phys[s].speed / internalRate;   // one internal sample from the bridge
}

// Four-point (cubic Lagrange) weights in memory order: delays n+2, n+1, n, n-1.
void Instrument::setWeights(int s) {
    iM[s] = (int)M[s];
    const float f = float(M[s] - iM[s]), D = f + 1.f, d2 = D - 2.f, d3 = D - 3.f;
    V4 w = {D * f * d2 * (1.f / 6.f), -D * f * d3 * .5f, D * d2 * d3 * .5f, -f * d2 * d3 * (1.f / 6.f)};
    weights[s] = w;
}
float Instrument::readRight(int s, double delay) const {
    int n = (int)delay;
    const float f = float(delay - n), D = f + 1.f, d2 = D - 2.f, d3 = D - 3.f;
    V4 w = {D * f * d2 * (1.f / 6.f), -D * f * d3 * .5f, D * d2 * d3 * .5f, -f * d2 * d3 * (1.f / 6.f)};
    return hsum(loadu(right[s] + ((now - n - 2) & mask[s])) * w);
}

// The rings are only as long as the string needs, so a voice stays inside the processor's cache.
void Instrument::fitRing(int s, double delay) {
    const std::uint32_t old = mask[s] + 1;
    std::uint32_t size = old;
    while (size < (std::uint32_t)kRailSize && size < delay + 256.) size *= 2;
    if (size == old && old > 512 && !transition[s].active && (delay + 256.) * 6. < old) size = old / 2;
    if (size == old) return;
    float* rails[3] = {right[s], left[0][s], left[1][s]};
    const std::uint32_t kept = std::min(old, size);
    for (float* r : rails) {
        std::memcpy(scratch, r, old * sizeof(float));
        std::memset(r, 0, (size + kRailPad) * sizeof(float));
        for (std::uint32_t k = 1; k <= kept; ++k) r[(now - k) & (size - 1)] = scratch[(now - k) & (old - 1)];
        mirror(r, size - 1);
    }
    mask[s] = size - 1;
}

// ---------------------------------------------------------------- design (control rate)
double Instrument::bridgeDelay(int s, double w) const {
    const float W = (float)std::tan(.5 * std::min(w, 3.));
    const V4 w1 = splat(W), w2 = splat(W * W);
    V4 real = splat(0.f), imag = splat(0.f);
    for (int g = 0; g < kBridgeGroups; ++g) {
        const V4 kgw = mk[g] * mg[g] * w1, dr = mg[g] * mg[g] - w2;
        const V4 a = ma[g] * phi[s][g] * phi[s][g] * kgw / (dr * dr + kgw * kgw);
        real += a * kgw;
        imag += a * dr;
    }
    const double Z = phys[s].impedance, re = Z * hsum(real), im = Z * hsum(imag);
    // reflection relative to a rigid bridge: (1 - YZ) / (1 + YZ)
    return -std::atan2(-im * (1. + re) - (1. - re) * im, (1. - re) * (1. + re) - im * im) / w;
}

void Instrument::computeNode(int s, int index, Node& out) {
    const StringPhysics& p = phys[s];
    const double f0 = clampd(std::exp2(kNodeBase + index / double(kNodesPerOctave)), minimumPitch(), .2 * internalRate);
    const double P = internalRate / f0, w1 = 2. * kPi / P;
    // One pole per side follows the string's losses best when it is matched near the tenth partial.
    const double f2 = std::max(1.01 * f0, clampd(10. * p.hz * std::pow(f0 / p.hz, .6), 3. * f0, .3 * internalRate));
    OnePole string = designOnePole(decayRate(p, f0), decayRate(p, f2), f0, f2, internalRate);
    // Finger pad: friction loss tripled against the open string (Saw's result, quoted by Mansour et
    // al. as a rough rule) plus a small frequency-independent absorption.
    const double amount = 2. * cs.finger, etaF = kSpecs[s].etaF;
    auto pad = [&](double f) { return amount * (kFingerLoss + etaF * 2. * kPi * f); };
    OnePole finger = designOnePole(pad(f0), pad(f2), f0, f2, internalRate);
    out.kInt = (float)poleToKappa(string.a);
    out.lInt = (float)std::log(string.g);
    out.kFin = (float)poleToKappa(finger.a);
    out.lFin = (float)std::log(finger.g);
    // The bowed period is set by the travelling corner, a broadband feature, so the bridge's phase
    // delay is compensated by its mean over the lower harmonics (as in R8).
    if (out.bridge != bridgeVersion) {
        double sum = 0.;
        int count = 0;
        for (int k = 1; k <= (int)kBridgePitchHarmonics && k * w1 < 2.8; ++k, ++count) sum += bridgeDelay(s, k * w1);
        out.tauBridge = (float)(count > 0 ? sum / count : 0.);
        out.bridge = bridgeVersion;
    }
    const double tau = out.tauBridge;

    const int K = kDispersionSections;
    const double stretch = f0 / p.hz, B = p.inharmonicity * stretch * stretch;
    const double loop = kappaToPole(out.kInt + out.kFin);
    double a = 0.;
    const double q = .5 * P / K, aMin = std::max(-.97, (1. - q) / (1. + q)), aMax = .9;
    if (aMin < aMax - 1e-6) {
        // The cascade is fitted at the fundamental and at one partial. Its number need not be whole:
        // a continuous choice keeps the coefficient continuous along the string.
        double n = std::max(2., std::min(kDispersionFitHz, .12 * internalRate) / f0);
        auto partial = [&](double k) { return k * f0 * std::sqrt((1. + B * k * k) / (1. + B)); };
        while (n > 2. && partial(n) > .4 * internalRate) n = std::max(2., .9 * n);
        const double fn = partial(n);
        if (fn < .45 * internalRate) {
            const double wn = 2. * kPi * fn / internalRate;
            const double T = P * (1. - std::sqrt((1. + B) / (1. + B * n * n)));
            const double other = onePoleDelay(w1, loop) - onePoleDelay(wn, loop) + tau - bridgeDelay(s, wn);
            auto miss = [&](double v) { return K * (allpassDelay(w1, v) - allpassDelay(wn, v)) + other - T; };
            if (miss(aMin) <= 0.) a = aMin;
            else if (miss(aMax) >= 0.) a = aMax;
            else {
                double lo = aMin, hi = aMax, v = clampd(out.version ? out.ap : 0., lo + 1e-6, hi - 1e-6);   // near the last solution
                for (int i = 0; i < 40; ++i) {
                    double g = miss(v);
                    if (std::fabs(g) < 1e-4) break;
                    if (g > 0.) lo = v; else hi = v;
                    double slope = (miss(v + 1e-6) - g) / 1e-6;
                    double next = slope < 0. ? v - g / slope : .5 * (lo + hi);
                    v = next > lo && next < hi ? next : .5 * (lo + hi);
                }
                a = v;
            }
        }
    }
    out.ap = (float)a;
    out.version = nodeVersion[s];
}

Instrument::Node Instrument::node(int s, double lf) {
    double at = clampd((lf - kNodeBase) * kNodesPerOctave, 0., kNodes - 1.001);
    int i = (int)at;
    float u = float(at - i);
    Node &a = nodes[s][i], &b = nodes[s][i + 1];
    if (a.version != nodeVersion[s]) computeNode(s, i, a);
    if (b.version != nodeVersion[s]) computeNode(s, i + 1, b);
    Node n = a;
    n.kInt += u * (b.kInt - a.kInt); n.lInt += u * (b.lInt - a.lInt);
    n.kFin += u * (b.kFin - a.kFin); n.lFin += u * (b.lFin - a.lFin);
    n.ap += u * (b.ap - a.ap); n.tauBridge += u * (b.tauBridge - a.tauBridge);
    return n;
}

// Share of the wave amplitude a finger takes on each round trip when it is not firmly down. Under the
// bow it slides or eases but still presses. Left behind on an unbowed string it only rests there: a
// dashpot of about twice the string's impedance, which absorbs half of the energy that reaches it.
double Instrument::fingerAbsorption(int s, double idle) const {
    if (isOpen[s]) return 0.;
    const double slack = 1. - pressure[s];
    return cs.finger * ((.16 + .44 * idle) * slack * slack + .003 * std::min(1., slide[s] / 2.));
}

// Aims one string's terminations at its current stopping point (ramped over the next block).
void Instrument::aim(int s, bool immediate) {
    const StringPhysics& p = phys[s];
    const double raw = std::exp2(logHz[s]);
    const double f0 = clampd(raw, minimumPitch(), maximumPitch());
    if (s == obs.bowed) obs.pitchClamped = f0 != raw;
    const Node nd = node(s, std::log2(f0));
    const double P = internalRate / f0, w1 = 2. * kPi / P;
    const double beta = clampd(distance * f0 / (p.hz * kOpenLength), 0., .5);   // share of the string between bow and bridge
    const double idle = clampd(1. - 4. * share[s], 0., 1.) * (s != obs.bowed);
    const double ring = idle > 0. && cs.ring != 0. ? std::exp2(cs.ring * idle) : 1.;
    const double fin = isOpen[s] ? 0. : 1.;
    const double kn = (1. - beta) * nd.kInt * ring + fin * nd.kFin, kb = beta * nd.kInt * ring;
    const double a1 = kappaToPole(kn), a2 = kappaToPole(kb);
    Target& t = goal[s];
    t.ap = nd.ap;
    t.an = (float)a1;
    t.gn = (float)(std::exp((1. - beta) * nd.lInt * ring + fin * nd.lFin) * (1. - a1));
    t.ab = (float)a2;
    t.gb = (float)(std::exp(beta * nd.lInt * ring) * (1. - a2));
    const double extra = fingerAbsorption(s, idle);
    t.keep = (float)((1. - extra) * (1. - .97 * cs.mute * idle));
    const double tb = onePoleDelay(w1, a2) + nd.tauBridge;
    // Everything in the loop is taken off the period at the fundamental, from the coefficients in use.
    t.M = std::max(3., .5 * (P - kDispersionSections * allpassDelay(w1, nd.ap) - onePoleDelay(w1, a1) - tb));
    t.x = clampd(distance * internalRate / p.speed - .5 * tb, 1., t.M - 1.);
    fitRing(s, std::max(t.M, M[s]));
    if (immediate) {
        ap[s] = t.ap; an[s] = t.an; gn[s] = t.gn; ab[s] = t.ab; gb[s] = t.gb; keep[s] = t.keep;
        apStep[s] = anStep[s] = gnStep[s] = abStep[s] = gbStep[s] = keepStep[s] = 0.f;
        M[s] = t.M; x[s] = t.x; dM[s] = dx[s] = 0.;
        setWeights(s);
        laneRamp[s] = false;
    }
    else {
        const double n = 1. / (os * kControlBlock);
        const float nf = (float)n;
        apStep[s] = (t.ap - ap[s]) * nf; anStep[s] = (t.an - an[s]) * nf; gnStep[s] = (t.gn - gn[s]) * nf;
        abStep[s] = (t.ab - ab[s]) * nf; gbStep[s] = (t.gb - gb[s]) * nf; keepStep[s] = (t.keep - keep[s]) * nf;
        dM[s] = (t.M - M[s]) * n; dx[s] = (t.x - x[s]) * n;
        laneRamp[s] = true;
    }
    lastLog[s] = logHz[s]; lastBeta[s] = beta; lastExtra[s] = extra + .97 * cs.mute * idle + cs.ring * idle; lastOpen[s] = isOpen[s];
    aimedVersion[s] = nodeVersion[s];
    designedHz[s] = f0;
    obs.string[s].hz = f0;
    obs.string[s].loopSamples = P;
}

void Instrument::designBridge() {
    const double size = std::exp2(cs.bodySize), q = std::exp2(.5 * cs.bodyResonance);
    const double level = cs.coupling <= -12. ? 0. : std::exp2(cs.coupling);
    double C[kStrings][kStrings] = {};
    for (int m = 0; m < 4 * kBridgeGroups; ++m) {
        const double hz = std::min(kBridge[m].hz / size, .45 * internalRate);
        const double g = std::tan(kPi * hz / internalRate), k = 1. / clampd(kBridge[m].q * q, .5, 3000.);
        const double den = 1. / (1. + g * (g + k)), A = level * kBridge[m].mobility * q / size;
        modeG[m] = g; modeK[m] = k; modeA[m] = A;
        mg[m >> 2][m & 3] = (float)g;
        mk[m >> 2][m & 3] = (float)k;
        ma[m >> 2][m & 3] = (float)A;
        mden[m >> 2][m & 3] = (float)den;
        mca[m >> 2][m & 3] = (float)(A * k * den);
        for (int i = 0; i < kStrings; ++i)
            for (int j = 0; j < kStrings; ++j) C[i][j] += double(phi[i][m >> 2][m & 3]) * phi[j][m >> 2][m & 3] * A * k * den * g;
    }
    // Junction force F = (Z^-1 + C)^-1 (2 v_in - history): symmetric positive definite, so the four
    // strings exchange energy reciprocally and the bridge can only store or absorb it.
    double a[kStrings][2 * kStrings] = {};
    for (int i = 0; i < kStrings; ++i) {
        for (int j = 0; j < kStrings; ++j) a[i][j] = C[i][j];
        a[i][i] += 1. / phys[i].impedance;
        a[i][kStrings + i] = 1.;
        admittance[i] = (float)(1. / phys[i].impedance);
    }
    for (int i = 0; i < kStrings; ++i) {
        const double d = 1. / a[i][i];
        for (double& v : a[i]) v *= d;
        for (int r = 0; r < kStrings; ++r) {
            if (r == i) continue;
            const double f = a[r][i];
            for (int k = 0; k < 2 * kStrings; ++k) a[r][k] -= f * a[i][k];
        }
    }
    for (int i = 0; i < kStrings; ++i)
        for (int j = 0; j < kStrings; ++j) junction[j][i] = (float)(.5 * (a[i][kStrings + j] + a[j][kStrings + i]));
    coupled = level > 0.;
    for (std::uint32_t& v : nodeVersion) ++v;
    ++bridgeVersion;
    bridgeStale = false;
}

void Instrument::designBody() {
    const BodyTable& table = bodyTable();
    const double size = std::exp2(cs.bodySize), q = std::exp2(cs.bodyResonance), gain = 2. * std::sqrt(q);
    for (int i = 0; i < table.count; ++i) {
        const int g = i >> 2, l = i & 3;
        double hz = table.modes[i].hz / size;
        const double fade = clampd((.45 * baseRate - hz) / (.1 * baseRate), 0., 1.);
        hz = std::min(hz, .45 * baseRate);
        const double r = std::exp(-kPi * hz / (clampd(table.modes[i].q * q, .5, 1500.) * baseRate)), th = 2. * kPi * hz / baseRate;
        bodyRe[g][l] = (float)(r * std::cos(th));
        bodyIm[g][l] = (float)(r * std::sin(th));
        bodyGain[g][l] = (float)(table.linear[i] * (1. - r) * gain * fade);
    }
    directGain = .06 / std::sqrt(q);
}

void Instrument::design() {
    // A finished ramp lands exactly on its target.
    if (ramping)
        for (int s = 0; s < kStrings; ++s)
            if (laneRamp[s]) {
                const Target& t = goal[s];
                ap[s] = t.ap; an[s] = t.an; gn[s] = t.gn; ab[s] = t.ab; gb[s] = t.gb; keep[s] = t.keep;
                apStep[s] = anStep[s] = gnStep[s] = abStep[s] = gbStep[s] = keepStep[s] = 0.f;
                M[s] = t.M; x[s] = t.x; dM[s] = dx[s] = 0.;
                setWeights(s);
                laneRamp[s] = false;
            }
    ramping = false;

    // Construction: what changed decides what must be redesigned.
    const double body[3] = {cs.bodySize, cs.bodyResonance, cs.coupling}, string[3] = {cs.stiffness, cs.damping, cs.finger};
    bool bodyMoved = false, stringMoved = false;
    for (int i = 0; i < 3; ++i) {
        bodyMoved = bodyMoved || std::fabs(body[i] - designed[i]) > 1e-6;
        stringMoved = stringMoved || std::fabs(string[i] - designed[3 + i]) > 1e-6;
    }
    for (int s = 0; s < kStrings; ++s) {
        const bool retuned = std::fabs(cs.openHz[s] - phys[s].hz) > 1e-9 * cs.openHz[s];
        if (retuned || stringMoved) { phys[s] = stringPhysics(s, cs); ++nodeVersion[s]; }
        bridgeStale = bridgeStale || retuned;
        if (isOpen[s]) logTarget[s] = std::log2(cs.openHz[s]);
    }
    for (int i = 0; i < 3; ++i) designed[3 + i] = string[i];
    if (bridgeCountdown > 0) --bridgeCountdown;
    if ((bodyMoved || bridgeStale) && bridgeCountdown == 0) {
        designBridge();
        if (bodyMoved) designBody();
        for (int i = 0; i < 3; ++i) designed[i] = body[i];
        bridgeCountdown = 4;
    }
    curve = rosinFriction(cs.rosin);
    grain = rosinGrain(cs.rosin);

    for (int s = 0; s < kStrings; ++s) {
        logHz[s] += pitchCoef * (logTarget[s] - logHz[s]);
        if (std::fabs(logTarget[s] - logHz[s]) < 1e-9) logHz[s] = logTarget[s];
    }

    // Which strings the hair rests on.
    double height[kStrings], compliance[kStrings], load[kStrings];
    for (int s = 0; s < kStrings; ++s) {
        const double L = kOpenLength * phys[s].hz * std::exp2(-logHz[s]), y = std::min(distance, .5 * L);
        const double stop = clampd(1. - L / kOpenLength, 0., 1.);
        height[s] = isOpen[s] ? 0. : (.0006 + .007 * stop) * y / L;   // typical fingerboard clearance
        compliance[s] = contactCompliance(y, L, phys[s].tension);
    }
    const double pressing = std::max(force, 1e-3);
    contactForces(pressing, inclination, height, compliance, flatness, load);
    int most = 0;
    const double n = 1. / (os * kControlBlock);
    obs.contacts = 0;
    for (int s = 0; s < kStrings; ++s) {
        const double want = load[s] / pressing;
        dShare[s] = (want - share[s]) * n;
        if (std::fabs(dShare[s]) < 1e-12 || obs.internalTicks == 0 || force == 0.) { share[s] = want; dShare[s] = 0.; }
        if (want > load[most] / pressing) most = s;
        if (want > 1e-3 && force > 1e-4) ++obs.contacts;
    }
    if (force > 1e-4) obs.bowed = most;

    refresh = (refresh + 1) % kStrings;
    for (int s = 0; s < kStrings; ++s) {
        const double beta = clampd(distance * std::exp2(logHz[s]) / (phys[s].hz * kOpenLength), 0., .5);
        const double idle = clampd(1. - 4. * share[s], 0., 1.) * (s != obs.bowed);
        const double extra = fingerAbsorption(s, idle) + .97 * cs.mute * idle + cs.ring * idle;
        const bool stale = aimedVersion[s] != nodeVersion[s] && (s == obs.bowed || share[s] > 0. || s == refresh);
        if (stale || logHz[s] != lastLog[s] || std::fabs(beta - lastBeta[s]) > 1e-5 || std::fabs(extra - lastExtra[s]) > 1e-5 ||
            isOpen[s] != lastOpen[s]) {
            aim(s, false);
            ramping = true;
        }
        // contact constants
        Contact& c = contact[s];
        const double Z = phys[s].impedance;
        const double hp = std::exp(-2. * kPi * clampd(kTorsionCornerRatio * designedHz[s], 1., .2 * internalRate) / internalRate);
        c.yTrans = .5 / Z;
        c.torsHp = hp;
        c.torsQ = .5 / (Z * kTorsionRatio);
        c.yAll = c.yTrans + hp * c.torsQ;
        // Three points can stand for the hair only if they are not too close; the limit is the same
        // distance at every sample rate (two samples at 96 kHz), so that the bow is the same bow.
        const double half = .5 * cs.bowWidth * internalRate / phys[s].speed, sp = std::max(2. * std::max(1., internalRate / 96000.), half);
        const double near = std::min(x[s], goal[s].x), far = goal[s].M - std::max(x[s], goal[s].x);
        // Outer hair needs room towards the bridge and the finger; below the minimum spacing its
        // weight keeps the second moment (the effective width) physical.
        const double room = clampd(.5 * (std::min(near, far) - sp - 1.), 0., 1.), rel = std::min(1., half / sp);
        const double outer = room * rel * rel;
        c.spacing = sp;
        c.weight[0] = outer > 1e-3 ? outer * kContactWeights[0] : 0.;
        c.weight[2] = outer > 1e-3 ? outer * kContactWeights[2] : 0.;
        c.weight[1] = 1. - c.weight[0] - c.weight[2];
        // The number of asperities and hairs in contact grows with the load, so the relative fluctuation
        // of friction falls as its square root: a light bow near the bridge is rougher than a heavy one.
        c.texture = std::min(.3, grain * std::sqrt(clampd(kTextureForce / std::max(1e-3, force * load[s] / pressing), .25, 64.)));
        obs.string[s].distance = goal[s].x * phys[s].speed / internalRate;
        obs.string[s].nearest = minimumDistance(s);
        // Strings below -240 dB are set to rest, so hosts without flush-to-zero never see denormals.
        if (activity[s] < 1e-22f && !contact[s].live) {
            if (++quiet[s] == 64) { clearString(s); quiet[s] = 64; ++obs.quietClears; }
        }
        else quiet[s] = 0;
    }
    activity = splat(0.f);
}

// ---------------------------------------------------------------- finger landing and lifting
void Instrument::beginTransition(int s, double ramp) {
    Transition& t = transition[s];
    if (t.active) { t.active = false; --transitions; }
    const double before = M[s];
    Transition old;
    old.ap = ap[s]; old.g = gn[s]; old.a = an[s]; old.keep = keep[s];
    for (int k = 0; k < kDispersionSections; ++k) old.st[k] = apState[k][s];
    old.loss = nutState[s];
    fitRing(s, std::max(before, .5 * internalRate / std::max(minimumPitch(), std::exp2(logHz[s]))));
    aim(s, true);
    const double after = M[s];
    const int shift = (int)std::lround(before - after);
    if (shift == 0) return;
    ++obs.transitions;
    const std::uint32_t m = mask[s];
    float* from = left[side[s]][s];
    side[s] ^= 1;
    float* to = left[side[s]][s];
    const int cells = (int)std::ceil(after) + 5;
    old.active = true;
    old.length = std::max(1, (int)(ramp * internalRate));
    if (shift > 0) {
        // Placing: the waves between finger and bridge carry on; the rest of the string keeps moving
        // behind the finger until it is firmly down.
        old.placing = true;
        old.shift = shift;
        old.M = after + shift;
        for (int d = 1; d <= cells; ++d) to[(now - d) & m] = from[(now - d - shift) & m];
        // The new termination's filters start as if they had already been listening.
        float st[kDispersionSections] = {}, loss = 0.f;
        const float a = ap[s];
        for (int k = 128; k >= 1; --k) {
            float v = readRight(s, after + k);
            for (float& q : st) { float y = a * v + q; q = v - a * y; v = y; }
            loss = gn[s] * v + an[s] * loss;
        }
        for (int k = 0; k < kDispersionSections; ++k) apState[k][s] = st[k];
        nutState[s] = loss;
    }
    else {
        // Lifting: the string behind the finger is at rest and starts to share the motion.
        old.placing = false;
        old.shift = -shift;
        old.M = after + shift;
        for (int d = (int)old.M + 3; d <= cells; ++d) put(right[s], (now - d) & m, m, 0.f);
        for (int d = 1; d <= old.shift; ++d) to[(now - d) & m] = 0.f;
        for (int d = old.shift + 1; d <= cells; ++d) to[(now - d) & m] = from[(now - d + old.shift) & m];
        for (V4& v : apState) v[s] = 0.f;
        nutState[s] = 0.f;
    }
    mirror(to, m);
    t = old;
    ++transitions;
}

// The finger is a dashpot on the string: a wave arriving at it is reflected by r and passed by 1 - r,
// which is passive for every r in 0..1. r follows a smooth ramp while the finger lands or lifts.
void Instrument::runTransitions(V4& nut) {
    for (int s = 0; s < kStrings; ++s) {
        Transition& t = transition[s];
        if (!t.active) continue;
        const std::uint32_t m = mask[s];
        const double done = smoothstep(double(t.age) / t.length), behind = smoothstep(double(t.age - t.shift) / t.length);
        float v = readRight(s, t.M);
        if (t.placing) v *= float(1. - behind);
        for (float& q : t.st) { float y = t.ap * v + q; q = v - t.ap * y; v = y; }
        t.loss = t.g * v + t.a * t.loss;
        const float echo = -t.loss * t.keep;
        if (t.placing) {
            float* old = left[side[s] ^ 1][s];
            const float arriving = old[(now - t.shift) & m];
            put(old, now & m, m, echo);
            nut[s] = float(done) * nut[s] + float(1. - done) * arriving;
        }
        else {
            float* rail = left[side[s]][s];
            const std::uint32_t at = (now - t.shift) & m;
            put(rail, at, m, float(1. - done) * echo + float(done) * rail[at]);
        }
        if (++t.age >= t.length + (t.placing ? 0 : t.shift)) { t.active = false; --transitions; }
    }
}

// ---------------------------------------------------------------- bow contact
namespace {
// Hyperbolic friction with the McIntyre-Schumacher-Woodhouse hysteresis rule: the present state
// (stick, or slip in one direction) persists as long as it has a solution. Closed form.
// y: free velocity of the contact relative to the string; a: normal force times contact mobility.
inline double friction(double y, double a, double muS, double muD, double v0, int& state) {
    auto root = [&](double yy, double& u) {
        const double B = v0 + a * muD - yy, C = v0 * (a * muS - yy), disc = B * B - 4. * C;
        if (disc < 0.) return false;
        const double r = std::sqrt(disc);
        u = B > 0. ? -2. * C / (B + r) : .5 * (r - B);
        return u > 0.;
    };
    double u = 0.;
    const bool holds = std::fabs(y) <= a * muS;
    int dir = state;
    if (dir == 0) {
        if (holds) return y;
        dir = y > 0. ? 1 : -1;
        if (!root(dir * y, u)) return y;
    }
    else if (!root(dir * y, u)) {
        if (holds) { state = 0; return y; }
        dir = y > 0. ? 1 : -1;
        if (!root(dir * y, u)) { state = 0; return y; }
    }
    state = dir;
    return dir * a * (muD + (muS - muD) * v0 / (v0 + u));
}
// Part of a contact's own previous injection that is still inside its reading kernel.
inline double overlap(int step, double f, double pf) {
    return step == 0 ? f * (1. - pf) : step == 1 ? (1. - f) * (1. - pf) + f * pf : step == 2 ? (1. - f) * pf : 0.;
}
}

void Instrument::bow(int s, double normal) {
    Contact& c = contact[s];
    if (!(normal > 0.)) {
        if (c.live) {
            for (int k = 0; k < kContacts; ++k) { c.prevD[k] = c.tors[k] = 0.; c.state[k] = 0; }
            c.live = false;
            obs.string[s].force = 0.;
        }
        return;
    }
    c.live = true;
    const std::uint32_t m = mask[s];
    float *R = right[s], *L = left[side[s]][s];
    const double span = M[s], invAll = 1. / c.yAll;
    const bool wide = c.weight[0] > 0.;
    const double centre = wide ? clampd(x[s], 1. + c.spacing, span - 1. - c.spacing) : clampd(x[s], 1., span - 1.);
    const bool was = c.state[1] == 0;
    for (int k = wide ? 0 : 1; k < (wide ? 3 : 2); ++k) {
        const double at = centre + (k - 1) * c.spacing, back = span - at;
        const int nr = (int)at, nl = (int)back;
        const double fr = at - nr, fl = back - nl;
        const std::uint32_t br = (now - nr - 1) & m, bl = (now - nl - 1) & m;
        const double heard = (1. - fr) * R[br + 1] + fr * R[br] + (1. - fl) * L[bl + 1] + fl * L[bl] -
                             c.prevD[k] * (overlap(nr - c.prevNr[k], fr, c.prevFr[k]) + overlap(nl - c.prevNl[k], fl, c.prevFl[k]));
        double muS = curve.muStatic, muD = curve.muDynamic;
        if (grain > 0.) {
            double& g = c.grain[k];
            g = grainRho * g + grainKick * (2. * rng.uniform() - 1.);
            const double r = 1. + c.texture * clampd(g, -3., 3.);
            muD = std::max(.05, muD * r);
            muS = std::max(muD + .02, muS * r);
        }
        const double delta = friction(velocity - heard - c.tors[k], normal * c.weight[k] * c.yAll, muS, muD, curve.v0, c.state[k]);
        const double f = delta * invAll, d = f * c.yTrans, q = f * c.torsQ;
        c.tors[k] = c.torsHp * (c.torsHp * q + c.tors[k] - q);
        add(R, br + 1, m, float((1. - fr) * d));
        add(R, br, m, float(fr * d));
        add(L, bl + 1, m, float((1. - fl) * d));
        add(L, bl, m, float(fl * d));
        c.prevD[k] = d; c.prevNr[k] = nr; c.prevFr[k] = fr; c.prevNl[k] = nl; c.prevFl[k] = fl;
        if (k == 1) obs.string[s].velocity = heard + d;
    }
    StringObservation& o = obs.string[s];
    if (was && c.state[1] != 0) {
        const double interval = o.loopSamples > 0. ? double(obs.internalTicks - o.lastSlip) / o.loopSamples : 2.;
        const double gap = std::fabs(interval - 1.);
        if (interval < .25) ++o.brokenSlips;
        o.deviation += std::min(1., gap);
        o.regular = gap < .04 ? o.regular + 1 : 0;
        o.lastSlip = obs.internalTicks;
        ++o.slipOnsets;
    }
    o.sticking = c.state[1] == 0;
    o.force = normal;
}

// ---------------------------------------------------------------- one internal sample
void Instrument::tick() {
    if (ramping) {
        ap += apStep; gn += gnStep; an += anStep; gb += gbStep; ab += abStep; keep += keepStep;
        for (int s = 0; s < kStrings; ++s)
            if (laneRamp[s]) { M[s] += dM[s]; x[s] += dx[s]; if (dM[s] != 0.) setWeights(s); }
    }
    force += dForce;
    velocity += dVelocity;

    V4 r[kStrings], l[kStrings];
    for (int s = 0; s < kStrings; ++s) {
        const std::uint32_t at = (now - iM[s] - 2) & mask[s];
        r[s] = loadu(right[s] + at) * weights[s];
        l[s] = loadu(left[side[s]][s] + at) * weights[s];
    }
    V4 v = sums(r[0], r[1], r[2], r[3]);
    const V4 arriving = sums(l[0], l[1], l[2], l[3]);
    if (transitions)
        for (int s = 0; s < kStrings; ++s) {
            const Transition& t = transition[s];
            if (t.active && !t.placing) v[s] *= float(smoothstep(double(t.age - t.shift) / t.length));
        }

    // Nut or finger: dispersion, losses, inverting reflection.
    for (V4& q : apState) { const V4 y = ap * v + q; q = v - ap * y; v = y; }
    nutState = gn * v + an * nutState;
    V4 nut = -nutState * keep;
    if (transitions) runTransitions(nut);
    if (impulseLeft > 0.) {
        const double u = std::sin(kPi * (1. - impulseLeft / impulseLength));
        nut[impulseString] += float(impulse * u * u);
        impulseLeft -= 1.;
    }

    // Bridge end: the string's losses between bow and bridge and an amplitude-dependent loss that
    // only acts beyond 40 m/s, then the four-port junction with the bridge modes.
    bridgeState = gb * arriving + ab * bridgeState;
    V4 u = bridgeState * splat(1.f / 40.f);
    u *= u;
    bridgeState /= splat(1.f) + u * u;
    const V4 in = bridgeState;
    V4 h[kStrings] = {splat(0.f), splat(0.f), splat(0.f), splat(0.f)};
    for (int g = 0; g < kBridgeGroups; ++g) {
        const V4 w = mca[g] * (ms1[g] - mg[g] * ms2[g]);
        for (int s = 0; s < kStrings; ++s) h[s] += phi[s][g] * w;
    }
    const V4 e = in + in - sums(h[0], h[1], h[2], h[3]);
    const V4 F = junction[0] * splat(e[0]) + junction[1] * splat(e[1]) + junction[2] * splat(e[2]) + junction[3] * splat(e[3]);
    const V4 f0 = splat(F[0]), f1 = splat(F[1]), f2 = splat(F[2]), f3 = splat(F[3]);
    for (int g = 0; g < kBridgeGroups; ++g) {
        const V4 w = phi[0][g] * f0 + phi[1][g] * f1 + phi[2][g] * f2 + phi[3][g] * f3;
        const V4 v1 = (ms1[g] + mg[g] * (w - ms2[g])) * mden[g], v2 = ms2[g] + mg[g] * v1;
        ms1[g] = v1 + v1 - ms1[g];
        ms2[g] = v2 + v2 - ms2[g];
    }
    const V4 back = in - F * admittance;

    for (int s = 0; s < kStrings; ++s) {
        share[s] += dShare[s];
        if (share[s] > 1e-6 || contact[s].live) bow(s, force * (share[s] > 1e-6 ? share[s] : 0.));
    }

    const float check = hsum(back * back) + hsum(nut * nut);
    if (!(check < (float)(kRecoveryVelocity * kRecoveryVelocity))) {
        for (int s = 0; s < kStrings; ++s) clearString(s);
        for (V4& q : ms1) q = splat(0.f);
        for (V4& q : ms2) q = splat(0.f);
        ++obs.recoveries;
        return;
    }
    activity += back * back + nut * nut;
    for (int s = 0; s < kStrings; ++s) {
        const std::uint32_t at = now & mask[s];
        put(right[s], at, mask[s], back[s]);
        put(left[side[s]][s], at, mask[s], nut[s]);
    }
    ++now;
    ++obs.internalTicks;

    const V4 lean = {-1.34164079f, -.447213595f, .447213595f, 1.34164079f};   // tilt(s)
    const float total = hsum(F), moment = hsum(F * lean);
    if (tapCount) {
        history[0][historyPos] = history[0][historyPos + tapCount] = total;
        history[1][historyPos] = history[1][historyPos + tapCount] = moment;
        historyPos = historyPos + 1 >= tapCount ? 0 : historyPos + 1;
    }
    else { lastForce[0] = total; lastForce[1] = moment; }
}

float Instrument::process(const StopControl (&stops)[kStrings], const Gesture& gesture, const Construction& construction) {
    Gesture g = gesture;
    if (!finite(g.force + g.velocity + g.distance + g.inclination)) {
        if (!finite(g.force)) g.force = force;
        if (!finite(g.velocity)) g.velocity = velocity;
        if (!finite(g.distance)) g.distance = distance;
        if (!finite(g.inclination)) g.inclination = inclination;
    }
    g.force = clampd(g.force, 0., 60.);
    g.velocity = clampd(g.velocity, -5., 5.);

    const bool first = !primed;
    if (force == 0. && g.force > 0.) blockCounter = 0;     // a bow that lands begins where it is put
    if (first || blockCounter <= 0) {
        // Construction and placement move at control rate: they are smoothed over milliseconds.
        Construction c = construction;
        double* now_[] = {&cs.stiffness, &cs.damping, &cs.bodySize, &cs.bodyResonance, &cs.coupling, &cs.rosin, &cs.bowWidth,
                          &cs.finger, &cs.mute, &cs.ring};
        const double want[] = {c.stiffness, c.damping, c.bodySize, c.bodyResonance, c.coupling, c.rosin, c.bowWidth,
                               c.finger, c.mute, c.ring};
        const double lo[] = {-14., -8., -4., -6., -14., -1.5, 0., 0., 0., -8.}, hi[] = {14., 8., 4., 6., 4., 1.5, .032, 1., 1., 4.};
        for (int i = 0; i < 10; ++i) {
            const double w = finite(want[i]) ? clampd(want[i], lo[i], hi[i]) : *now_[i];
            *now_[i] += (first ? 1. : constructionCoef) * (w - *now_[i]);
            if (std::fabs(w - *now_[i]) < 1e-7) *now_[i] = w;
        }
        for (int s = 0; s < kStrings; ++s) {
            const double w = finite(c.openHz[s]) ? clampd(c.openHz[s], 16., 880.) : cs.openHz[s];
            cs.openHz[s] *= std::exp2((first ? 1. : constructionCoef) * std::log2(w / cs.openHz[s]));
            if (std::fabs(w / cs.openHz[s] - 1.) < 1e-8) cs.openHz[s] = w;
        }
        const double place = first || force == 0. ? 1. : placeCoef;
        distance += place * (clampd(g.distance, .0005, 2.) - distance);
        inclination += place * (clampd(g.inclination, -1., 4.) - inclination);
    }

    if (first) {
        for (int s = 0; s < kStrings; ++s) {
            isOpen[s] = stops[s].open || !(stops[s].hz > 0.);
            logHz[s] = logTarget[s] = std::log2(isOpen[s] ? cs.openHz[s] : clampd(stops[s].hz, .01, 1e6));
            phys[s] = stringPhysics(s, cs);
        }
        for (int i = 0; i < 3; ++i) designed[3 + i] = -1e9;
        designBridge();
        designBody();
        designed[0] = cs.bodySize; designed[1] = cs.bodyResonance; designed[2] = cs.coupling;
        for (int s = 0; s < kStrings; ++s) aim(s, true);
        force = g.force; velocity = g.velocity;
        primed = true;
    }
    for (int s = 0; s < kStrings; ++s) {
        const StopControl& c = stops[s];
        const bool open = c.open || !(c.hz > 0.) || !finite(c.hz);
        if (!open) {
            const double hz = clampd(c.hz, .01, 1e6);
            if (hz != stopHz[s]) { stopHz[s] = hz; stopLog[s] = std::log2(hz); }
            logTarget[s] = stopLog[s];
        }
        pressure[s] = clampd(finite(c.pressure) ? c.pressure : 1., 0., 1.);
        slide[s] = std::fabs(finite(c.slide) ? c.slide : 0.);
        if (!first && (c.jump || open != isOpen[s])) {
            isOpen[s] = open;
            if (open) logTarget[s] = std::log2(cs.openHz[s]);
            logHz[s] = logTarget[s];
            beginTransition(s, clampd(finite(c.ramp) ? c.ramp : .003, .0002, .2));
        }
        if (c.impulse != 0. && finite(c.impulse) && cs.finger > 0.) {
            impulseString = s;
            impulse = clampd(c.impulse, -.1, .1) * 2. * cs.finger;
            impulseLength = impulseLeft = std::max(1., clampd(c.impulseMs, .1, 5.) * .001 * internalRate);
        }
    }
    const double nextForce = force + gestureCoef * (g.force - force), nextVelocity = velocity + gestureCoef * (g.velocity - velocity);
    if (blockCounter <= 0) { design(); blockCounter = kControlBlock; }
    --blockCounter;
    dForce = (nextForce - force) / os;
    dVelocity = (nextVelocity - velocity) / os;
    if (g.force == 0. && nextForce < 1e-7) { force = 0.; dForce = 0.; }
    for (int i = 0; i < os; ++i) tick();

    float x0 = lastForce[0], x1 = lastForce[1];
    if (tapCount) {
        V4 a = splat(0.f), b = splat(0.f);
        const float *h0 = history[0] + historyPos, *h1 = history[1] + historyPos;
        for (int i = 0; i < tapCount; i += 4) { const V4 t = loadu(taps + i); a += t * loadu(h0 + i); b += t * loadu(h1 + i); }
        x0 = hsum(a); x1 = hsum(b);
    }
    obs.bridgeForce = x0;
    double out = x0;
    if (bodyEnabled) {
        const V4 a = splat(x0), b = splat(x1);
        V4 sum = splat(0.f);
        for (int i = 0; i < kBodyGroups; ++i) {
            const V4 re = bodyRe[i] * stateRe[i] - bodyIm[i] * stateIm[i] + bodyA[i] * a + bodyB[i] * b;
            const V4 im = bodyRe[i] * stateIm[i] + bodyIm[i] * stateRe[i];
            stateRe[i] = re; stateIm[i] = im;
            sum += bodyGain[i] * im;
        }
        directHp = hpCoef * (directHp + x0 - directPrev);
        directPrev = x0;
        out = hsum(sum) + directGain * directHp;
    }
    const double dc = out - dcIn + dcCoef * dcOut;
    dcIn = out;
    dcOut = dc;
    const double volts = outputGain * dc;
    if (!finite(volts)) {
        const std::uint64_t n = obs.recoveries + 1;
        reset();
        obs.recoveries = n;
        return 0.f;
    }
    return float(volts);
}

// ---------------------------------------------------------------- observation helpers
double Instrument::stringEnergy(int s) const {
    double e = 0.;
    const float* L = left[side[s]][s];
    for (int k = 1; k <= (int)M[s]; ++k) {
        const double a = right[s][(now - k) & mask[s]], b = L[(now - k) & mask[s]];
        e += a * a + b * b;
    }
    // The allpass sections store part of the wave: v^2 - y^2 = change of q^2 / (1 - a^2), exactly.
    const double a = ap[s];
    for (const V4& q : apState) e += double(q[s]) * q[s] / (1. - a * a);
    return phys[s].impedance * e / internalRate;
}

double Instrument::bridgeEnergy() const {
    double e = 0.;
    for (int m = 0; m < 4 * kBridgeGroups; ++m) {
        const double a = ms1[m >> 2][m & 3], b = ms2[m >> 2][m & 3], w = 2. * internalRate * modeG[m];
        if (w > 0.) e += modeA[m] * modeK[m] * (a * a + b * b) / (2. * w);
    }
    return e;
}

void Instrument::shape(int s, float* out, int points) const {
    if (points < 2) return;
    const int m = std::max(2, (int)M[s]);
    const float* L = left[side[s]][s];
    double y = 0.;
    int next = 0;
    for (int k = 0; k <= m && next < points; ++k) {
        const int target = (int)((double)next * m / (points - 1) + .5);
        if (k >= target) out[next++] = float(y);
        const double a = right[s][(now - std::max(1, k)) & mask[s]], b = L[(now - std::max(1, (int)(M[s] - k))) & mask[s]];
        y += (b - a) / internalRate;
    }
    while (next < points) out[next++] = float(y);
}

void Instrument::pluck(int s, double position, double speed) {
    const int m = (int)M[s], width = std::max(4, m / 12), at = (int)clampd(position * m, width + 1., m - width - 1.);
    float* L = left[side[s]][s];
    for (int k = -width; k <= width; ++k) {
        const float v = float(.5 * speed * (.5 + .5 * std::cos(kPi * k / (width + 1.))));
        add(right[s], now - (at + k), mask[s], v);
        add(L, now - (m - at - k), mask[s], v);
    }
    quiet[s] = 0;
}

} // namespace strings
