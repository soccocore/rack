// FROZEN R8 REFERENCE (copy of src/strings_dsp.cpp at R8 release, namespace renamed to strings_r8).
// Used only by tests and diagnostics for R8/R8.1 comparisons. Do not edit.
#include "strings_r8_dsp.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace strings_r8 {

double kDispersionFitHz = 2000.;
double kTorsionRatio = 2.0;
double kTorsionCornerRatio = 5.5;
double kMinimumInternalRate = 88200.;
double kCouplingLossShare = 0.3;

double kContactWeights[3] = {.22, .56, .22};

namespace {
const double kPi = 3.14159265358979323846;

inline double clampd(double x, double lo, double hi) { return x < lo ? lo : (x > hi ? hi : x); }
inline bool finite(double x) { return x == x && x < 1e300 && x > -1e300; }

// Phase delay (samples) of the first-order allpass (a + z^-1) / (1 + a z^-1).
inline double allpassDelay(double w, double a) {
    return 1. - 2. * std::atan2(a * std::sin(w), 1. + a * std::cos(w)) / w;
}

// Two-point magnitude match of a one-pole loop filter g (1 - a) / (1 - a z^-1) to the decay
// rates sigma(f0) and sigma(f2) (per second) for a loop of fundamental f0.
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
    double g = clampd(G1 * std::sqrt(1. - 2. * a * c1 + a * a) / (1. - a), 0., .99999);
    return {g, a};
}
inline double onePoleDelay(double w, double a) { return std::atan2(a * std::sin(w), 1. - a * std::cos(w)) / w; }

struct ModeTable {
    BodyMode modes[kMaxModes];
    double linear[kMaxModes];
    int count = 0;
    void finish() {
        for (int i = 0; i < count; ++i) linear[i] = modes[i].sign * std::pow(10., modes[i].gainDb / 20.);
    }
    ModeTable() {
        // Low modes anchored on published cello measurements: A0 air resonance near
        // 97 Hz and the main body ("wolf") resonance near 174 Hz (Woodhouse; Ailin and
        // Woodhouse, cello bridge motion), with further corpus and cavity modes in the
        // 90-400 Hz region surveyed by Bynum & Rossing. Individual frequencies other
        // than those anchors, Q values and strengths are plausible design values, not a
        // measurement of one instrument.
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
        for (int i = 0; i < generated && count < kMaxModes; ++i) {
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
        finish();
    }
};
const ModeTable& modeTable() {
    static ModeTable table;
    return table;
}

// Bridge mobility (mechanical admittance at the bridge, string direction). Frequencies and Q
// share the radiation table's low modes. Effective modal masses are design values chosen so
// that the peak mobility of the main body mode (~0.13 s/kg at Q 32) and the weaker coupling of
// the A0 air mode follow the shape of published cello bridge-admittance measurements
// (Woodhouse, euphonics 9.4; Ailin & Woodhouse). They are not a fit to one instrument.
struct MobilityTable {
    MobilityMode modes[kCoupledModes];
    int count = 0;
    MobilityTable() {
        const double mass[] = {1.2, 0.8, 0.6, 0.22, 0.9, 0.4, 0.6, 0.5, 0.7, 0.6, 0.8, 0.6};
        const ModeTable& t = modeTable();
        for (int i = 0; i < 12; ++i) modes[count++] = {t.modes[i].hz, t.modes[i].q, mass[i]};
        for (int i = 12; i < 16; ++i) modes[count++] = {t.modes[i].hz, t.modes[i].q, 0.5};
    }
};
const MobilityTable& mobilityTable() {
    static MobilityTable table;
    return table;
}
} // namespace

double Random::gaussian() {
    if (spare) { spare = false; return spareValue; }
    double u = 0., v = 0., s = 0.;
    do {
        u = 2. * uniform() - 1.;
        v = 2. * uniform() - 1.;
        s = u * u + v * v;
    } while (s >= 1. || s == 0.);
    double m = std::sqrt(-2. * std::log(s) / s);
    spareValue = v * m;
    spare = true;
    return u * m;
}

int cellobodyModes(const BodyMode** modes) {
    *modes = modeTable().modes;
    return modeTable().count;
}

int bridgeMobilityModes(const MobilityMode** modes) {
    *modes = mobilityTable().modes;
    return mobilityTable().count;
}

// ---------------------------------------------------------------- friction
FrictionResult HyperbolicFriction::solve(double y, double a) {
    FrictionResult r;
    if (!(a > 1e-12)) {
        state = 0;
        r.relative = y;
        return r;
    }
    const double muS = curve.muStatic, muD = curve.muDynamic, v0 = curve.v0;
    auto slipRoot = [&](double yy, double& u) -> bool {
        double B = v0 + a * muD - yy;
        double C = v0 * (a * muS - yy);
        double disc = B * B - 4. * C;
        if (disc < 0.) return false;
        double s = std::sqrt(disc);
        u = B > 0. ? -2. * C / (B + s) : .5 * (-B + s);
        return u > 0.;
    };
    double x = 0., u = 0.;
    bool stick = false;
    if (state == 0) {
        if (std::fabs(y) <= a * muS) stick = true;
        else {
            int dir = y > 0. ? 1 : -1;
            if (slipRoot(dir * y, u)) x = dir * u;
            else stick = true;
        }
    }
    else if (slipRoot(state * y, u)) x = state * u;
    else if (std::fabs(y) <= a * muS) stick = true;
    else {
        int dir = y > 0. ? 1 : -1;
        if (slipRoot(dir * y, u)) x = dir * u;
        else stick = true;
    }
    if (stick) {
        state = 0;
        r.delta = y;
        r.relative = 0.;
        r.sticking = true;
        return r;
    }
    state = x > 0. ? 1 : -1;
    double mu = muD + (muS - muD) * v0 / (v0 + std::fabs(x));
    r.delta = a * mu * (x > 0. ? 1. : -1.);
    r.relative = x;
    return r;
}

FrictionResult SmoothFriction::solve(double y, double a) {
    FrictionResult r;
    if (!(a > 1e-12)) {
        previous = y;
        r.relative = y;
        return r;
    }
    const double muS = curve.muStatic, muD = curve.muDynamic, v0 = curve.v0, eps = epsilon;
    auto mu = [&](double x) {
        return std::tanh(x / eps) * (muD + (muS - muD) * std::exp(-std::fabs(x) / v0));
    };
    auto h = [&](double x) { return x + a * mu(x) - y; };
    double lo = y - a * muS, hi = y + a * muS;
    double x = clampd(previous, lo, hi);
    bool converged = false;
    for (int i = 0; i < 8; ++i) {
        double hx = h(x);
        if (std::fabs(hx) < 1e-10) { converged = true; break; }
        if (hx > 0.) hi = x; else lo = x;
        double d = 1e-7;
        double slope = (h(x + d) - hx) / d;
        double next = slope > 1e-12 ? x - hx / slope : .5 * (lo + hi);
        if (!(next > lo && next < hi)) next = .5 * (lo + hi);
        x = next;
    }
    if (!converged) {
        ++fallbacks;
        for (int i = 0; i < 40 && hi - lo > 1e-10; ++i) {
            x = .5 * (lo + hi);
            if (h(x) > 0.) hi = x; else lo = x;
        }
        x = .5 * (lo + hi);
    }
    previous = x;
    r.relative = x;
    r.delta = y - x;
    r.sticking = std::fabs(x) < eps;
    return r;
}

// ---------------------------------------------------------------- mappings
ConstructionPhysics constructionPhysics(const Construction& c) {
    ConstructionPhysics p;
    double s = clampd(c.stiffness, 0., 1.), d = clampd(c.damping, 0., 1.);
    double z = clampd(c.bodySize, 0., 1.), q = clampd(c.bodyResonance, 0., 1.);
    double r = clampd(c.rosin, 0., 1.);
    p.inharmonicity = 1.2e-5 * std::pow(10., 5.2 * (s - .5));
    p.sigma0 = 2.5 * std::pow(2., 7. * (d - .5));
    p.sigma2 = 6. * std::pow(2., 5. * (d - .5));
    p.sizeScale = std::pow(2., 4. * (z - .5));
    p.qScale = std::pow(2., 6. * (q - .5));
    // Rosin: 0 smooth (low static/dynamic contrast, gentle velocity dependence), 0.5 the R7
    // curve, 1 sticky and sharp (large contrast, steep negative slope). Granularity is the
    // relative fluctuation of the friction coefficients at each contact (see tick()).
    p.friction = rosinFriction(r);
    p.grain = .03 * (r / .5) * (r / .5);
    p.bowWidthMeters = .016 * clampd(c.bowWidth, 0., 1.);
    p.fingerAmount = clampd(c.finger, 0., 1.);
    double k = 2. * clampd(c.coupling, 0., 1.);
    p.mobilityScale = k * k;
    return p;
}

FrictionCurve rosinFriction(double rosin) {
    double e = clampd(rosin, 0., 1.) - .5;
    FrictionCurve f;
    f.muDynamic = .3 - .1 * e;
    f.muStatic = f.muDynamic + .5 * std::pow(2., 1.6 * e);
    f.v0 = .1 * std::pow(2., -2.2 * e);
    return f;
}

double stringImpedance(double hz) {
    double lo = std::log2(65.406), hi = std::log2(220.);
    double t = clampd((std::log2(std::max(hz, 1.)) - lo) / (hi - lo), 0., 1.);
    t = t * t * (3. - 2. * t);
    return std::exp(std::log(1.45) * (1. - t) + std::log(.56) * t);
}

double openStringHz(double hz) { return clampd(hz, 65.406, 220.); }
double vibratingLength(double hz) { return kReferenceStringLength * openStringHz(hz) / std::max(hz, 1e-3); }

double schellengMaximumForce(double z, double speed, double beta, const FrictionCurve& c) {
    return 2. * z * std::fabs(speed) / (std::max(beta, 1e-3) * (c.muStatic - c.muDynamic));
}

double forceFromVolts(double v) { return v; }
double forceToVolts(double f) { return f; }
double velocityFromVolts(double v) { return .1 * v; }
double velocityToVolts(double v) { return 10. * v; }
double betaFromVolts(double v) { return clampd(.5 * std::pow(2., -.5 * v), kMinBeta, kMaxBeta); }
double betaToVolts(double beta) { return 2. * std::log2(.5 / clampd(beta, kMinBeta, kMaxBeta)); }
// Attack character 0..1: acceleration 0.6..12 m/s^2 (log) and attack force 0.5..2.5 x sustained.
// The R7 attacks the composer preferred (4-9 of 09_attacks: 2.5 and 12 m/s^2, factors 0.4-2.5)
// lie between characters 0.5 and 1.
double attackAccelerationFor(double c) { return .6 * std::pow(20., clampd(c, 0., 1.)); }
double attackForceFactorFor(double c) { return .5 + 2. * clampd(c, 0., 1.); }
double humanizationScale(double h) { h = clampd(h, 0., 1.); return 2. * h * (.5 + h); }

// ---------------------------------------------------------------- instrument
Instrument::Instrument() {
    setSampleRate(48000.);
}

double Instrument::minimumPitch() const { return internalRate / (2. * (kRailSize - 64)); }
double Instrument::maximumPitch() const { return internalRate / 18.; }

void Instrument::setSampleRate(double sampleRate, int forcedOversample) {
    baseRate = clampd(sampleRate, 8000., 1536000.);
    os = forcedOversample > 0 ? std::min(forcedOversample, kMaxOversample)
                              : (int)clampd(std::ceil(kMinimumInternalRate / baseRate - 1e-9), 1., kMaxOversample);
    internalRate = baseRate * os;
    decimTaps = os > 1 ? os * kDecimationTapsPerPhase : 0;
    if (decimTaps) {
        double fc = .45 / os, sum = 0.;
        double mid = .5 * (decimTaps - 1);
        for (int i = 0; i < decimTaps; ++i) {
            double t = i - mid;
            double sinc = t == 0. ? 2. * fc : std::sin(2. * kPi * fc * t) / (kPi * t);
            double w = 2. * kPi * i / (decimTaps - 1);
            double window = .35875 - .48829 * std::cos(w) + .14128 * std::cos(2. * w) - .01168 * std::cos(3. * w);
            decim[i] = sinc * window;
            sum += decim[i];
        }
        for (int i = 0; i < decimTaps; ++i) decim[i] /= sum;
    }
    gestureCoef = 1. - std::exp(-1. / (.001 * baseRate));
    constructionCoef = 1. - std::exp(-1. / (.02 * baseRate));
    pitchCoef = 1. - std::exp(-1. / (.0015 * baseRate));
    hpCoef = std::exp(-2. * kPi * 120. / baseRate);
    // rosin micro-fluctuation: correlation time 0.3 ms, unit variance from uniform kicks
    grainRho = std::exp(-1. / (.0003 * internalRate));
    grainKick = std::sqrt(3. * (1. - grainRho * grainRho));
    obs.internalRate = internalRate;
    lastBodySize = lastBodyQ = lastMobility = -1.;
    reset();
}

void Instrument::clearString() {
    std::memset(right, 0, sizeof(right));
    std::memset(left, 0, sizeof(left));
    lossState = 0.;
    fingerState = 0.;
    for (double& s : apState) s = 0.;
    hyperbolic.reset();
    smooth.reset();
    wasSticking = true;
    for (int k = 0; k < kMaxContacts; ++k) {
        contactFriction[k].reset();
        prevDelta[k] = 0.;
        torsionHistory[k] = 0.;
        prevNr[k] = prevNl[k] = -10;
        contactSticking[k] = true;
        grainState[k] = 0.;
    }
    for (int i = 0; i < kCoupledModes; ++i) mobS1[i] = mobS2[i] = 0.;
    fingerEnvelope = 1.;
    fingerImpulseLeft = 0.;
}

void Instrument::reset() {
    clearString();
    write = 0;
    std::memset(history, 0, sizeof(history));
    historyPos = 0;
    for (int i = 0; i < kMaxModes; ++i) stateRe[i] = stateIm[i] = 0.;
    directHp = directPrev = dcPrevIn = dcPrevOut = 0.;
    primed = false;
    designValid = false;
    blockCounter = 0;
    force = bowV = 0.;
    glideRate = 0.;
    fingerRefractory = 0;
    obs = Observation();
    obs.internalRate = internalRate;
}

double Instrument::lagrange(const float* rail, double delay) const {
    int n = (int)delay;
    double D = delay - n + 1.;
    const float* r = rail;
    double x0 = r[(write - n + 1) & kRailMask], x1 = r[(write - n) & kRailMask];
    double x2 = r[(write - n - 1) & kRailMask], x3 = r[(write - n - 2) & kRailMask];
    double d1 = D - 1., d2 = D - 2., d3 = D - 3.;
    return -d1 * d2 * d3 / 6. * x0 + D * d2 * d3 * .5 * x1 - D * d1 * d3 * .5 * x2 + D * d1 * d2 / 6. * x3;
}

void Instrument::designBody(double sizeScale, double qScale) {
    const ModeTable& tableData = modeTable();
    const BodyMode* table = tableData.modes;
    int count = tableData.count;
    modeCount = count;
    double nyquist = .5 * baseRate;
    const double gainScale = 2. * std::sqrt(qScale);
    for (int i = 0; i < count; ++i) {
        double hz = table[i].hz / sizeScale;
        double q = clampd(table[i].q * qScale, .5, 3000.);
        double fade = clampd((.45 * 2. * nyquist - hz) / (.1 * 2. * nyquist), 0., 1.);
        hz = std::min(hz, .45 * baseRate);
        double r = std::exp(-kPi * hz / (q * baseRate));
        double th = 2. * kPi * hz / baseRate;
        modeRe[i] = r * std::cos(th);
        modeIm[i] = r * std::sin(th);
        modeGain[i] = tableData.linear[i] * (1. - r) * gainScale * fade;
    }
    directGain = .06 / std::sqrt(qScale);
}

// Coupled bridge modes: mobility Y_k(s) = A_k * BP_k(s), A_k = Q_k / (m_k w_k) the peak
// mobility (s/kg), BP_k the unity-peak band-pass. Discretised as topology-preserving
// (bilinear, prewarped) state-variable filters, which keeps each mode positive-real and
// therefore the coupled termination passive, also while frequency and Q are modulated.
void Instrument::designMobility(double sizeScale, double qScale, double mobilityScale) {
    const MobilityTable& t = mobilityTable();
    mobilityCount = t.count;
    for (int i = 0; i < t.count; ++i) {
        double hz = std::min(t.modes[i].hz / sizeScale, .45 * internalRate);
        // Body Resonance multiplies the radiation Q by up to 8; the mechanical (bridge) Q follows
        // with the square root, so maximum resonance does not turn every mode into a wolf.
        double q = clampd(t.modes[i].q * std::sqrt(qScale), .5, 3000.);
        double mass = t.modes[i].massKg * sizeScale * sizeScale;
        mobHz[i] = hz;
        mobQ[i] = q;
        mobG[i] = std::tan(kPi * hz / internalRate);
        mobK[i] = 1. / q;
        mobDen[i] = 1. / (1. + mobG[i] * (mobG[i] + mobK[i]));
        mobAmp[i] = mobilityScale * q / (mass * 2. * kPi * hz);
    }
}

// Discrete-time bridge mobility at normalised frequency w (rad/sample): exact response of the
// state-variable filters above (bilinear map, Omega = tan(w/2)).
void Instrument::bridgeAdmittance(double w, double& re, double& im) const {
    re = im = 0.;
    double W = std::tan(.5 * std::min(w, 3.)) ;
    for (int i = 0; i < mobilityCount; ++i) {
        double g = mobG[i], k = mobK[i];
        // H = k g jW / (g^2 - W^2 + j k g W)
        double dr = g * g - W * W, di = k * g * W;
        double nr = 0., ni = k * g * W;
        double den = dr * dr + di * di;
        re += mobAmp[i] * (nr * dr + ni * di) / den;
        im += mobAmp[i] * (ni * dr - nr * di) / den;
    }
}

void Instrument::design(bool immediate) {
    if (!immediate && designValid && logPitch == lastPitch && g.beta == lastBeta &&
        cs.stiffness == lastCs.stiffness && cs.damping == lastCs.damping &&
        cs.bodySize == lastCs.bodySize && cs.bodyResonance == lastCs.bodyResonance &&
        cs.rosin == lastCs.rosin && cs.bowWidth == lastCs.bowWidth && cs.finger == lastCs.finger &&
        cs.coupling == lastCs.coupling && glideRate == 0. && fingerEnvelope >= 1.) {
        dM = dxb = dLossG = dLossA = dApA = dFingerG = dFingerA = dSpacing = 0.;
        return;
    }
    lastPitch = logPitch;
    pitchSmoothed = std::exp(logPitch);
    lastBeta = g.beta;
    lastCs = cs;
    designValid = true;
    double f0 = clampd(pitchSmoothed, minimumPitch(), maximumPitch());
    obs.pitchClamped = f0 != pitchSmoothed;
    const double P = internalRate / f0;
    ConstructionPhysics phys = constructionPhysics(cs);
    Z = stringImpedance(f0);
    torsionHp = std::exp(-2. * kPi * clampd(torsionCornerRatio * f0, 1., .2 * internalRate) / internalRate);
    const double w1 = 2. * kPi * f0 / internalRate;

    // Friction curve (rosin) and its micro-fluctuation.
    curve = features.rosinCurve ? phys.friction : FrictionCurve();
    grain = features.rosinTexture ? phys.grain : 0.;

    // Bridge coupling (body mobility seen by the string termination).
    const bool wantCoupling = features.bodyCoupling && phys.mobilityScale > 1e-6;
    if (bodyCountdown > 0) --bodyCountdown;
    const bool mobilityChanged = std::fabs(phys.sizeScale - lastBodySize) > 1e-7 * phys.sizeScale ||
                                 std::fabs(phys.qScale - lastBodyQ) > 1e-7 * phys.qScale ||
                                 std::fabs(phys.mobilityScale - lastMobility) > 1e-7;
    if (!wantCoupling && coupled) {
        coupled = false;
        for (int i = 0; i < kCoupledModes; ++i) mobS1[i] = mobS2[i] = 0.;
    }

    // Losses: the R7 decay law describes all string losses. With coupling, a share of the loss
    // is re-assigned to the explicit body admittance (frequency-dependent energy transfer)
    // instead of being counted twice; the finger takes its own share at the stopping point.
    double share = wantCoupling ? kCouplingLossShare * std::min(1., phys.mobilityScale) : 0.;
    double s0 = phys.sigma0, s2 = phys.sigma2;
    double fs0 = 0., fs2 = 0.;
    const bool finger = features.fingerModel;
    if (finger) {
        fs0 = phys.fingerAmount * .8;
        fs2 = phys.fingerAmount * 2.;
        fs0 = std::min(fs0, .5 * s0);
        fs2 = std::min(fs2, .5 * s2);
    }
    double b0 = (s0 - fs0) * (1. - share), b2 = (s2 - fs2) * (1. - share);
    double f2 = clampd(4000., 3. * f0, .3 * internalRate);
    if (f2 <= f0 * 1.01) f2 = f0 * 1.01;
    const double w2 = 2. * kPi * f2 / internalRate;
    (void)w2;
    double a, lg;
    {
        // identical arithmetic to R7 when b0, b2 equal sigma0, sigma2
        auto sigma = [&](double f) { return b0 + b2 * (f / 1000.) * (f / 1000.); };
        OnePole op = designOnePole(sigma(f0), sigma(f2), f0, f2, internalRate);
        a = op.a;
        lg = op.g;
    }
    double tauLoss = onePoleDelay(w1, a);
    double fa = 0., fg = 1., tauFinger = 0.;
    if (finger) {
        auto sigmaF = [&](double f) { return fs0 + fs2 * (f / 1000.) * (f / 1000.); };
        OnePole op = designOnePole(sigmaF(f0), sigmaF(f2), f0, f2, internalRate);
        fa = op.a;
        fg = op.g;
        tauFinger = onePoleDelay(w1, fa);
    }

    if (wantCoupling && (immediate || mobilityChanged || !coupled)) {
        if (immediate || bodyCountdown == 0 || !coupled) {
            designMobility(phys.sizeScale, phys.qScale, phys.mobilityScale);
            lastMobility = phys.mobilityScale;
            coupled = true;
        }
        else designValid = false;
    }
    // Phase delay of the coupled termination relative to a rigid one: v_out/v_in =
    // -(1 - Y Z)/(1 + Y Z). Compensated at the fundamental (like the filter delays).
    auto bridgeDelay = [&](double w) {
        if (!coupled) return 0.;
        double yr, yi;
        bridgeAdmittance(w, yr, yi);
        yr *= Z; yi *= Z;
        double nr = 1. - yr, ni = -yi, dr = 1. + yr, di = yi;
        double phase = std::atan2(ni * dr - nr * di, nr * dr + ni * di);
        return -phase / w;
    };
    // The bowed (Helmholtz) period is set by the travelling corner, a broadband feature that the
    // friction re-sharpens every period, so the coupled bridge is compensated with its phase delay
    // averaged with equal weight over the first sixteen harmonics (measured: this tracks the bowed
    // pitch; 1/k^2 weighting left +2 cents at 0.3 coupling and +15 cents at full coupling in the
    // bass). The free-decay fundamental keeps the physical pull of the body (a few cents flat).
    double tauBridge = 0.;
    if (coupled) {
        double num = 0., den = 0.;
        for (int k = 1; k <= 16 && k * w1 < 2.8; ++k) {
            double wk = 1.;
            num += wk * bridgeDelay(k * w1);
            den += wk;
        }
        tauBridge = num / den;
    }

    // Dispersion fit (stiffness; length-dependent when the finger model is active).
    const int K = kDispersionSections;
    double B = phys.inharmonicity, ad = 0.;
    if (finger) {
        double ratio = f0 / openStringHz(f0);
        B *= ratio * ratio;
    }
    double q = .5 * P / K;
    double aMin = std::max(-.97, (1. - q) / (1. + q));
    const double aMax = .9;
    if (aMin < aMax - 1e-6) {
        int n = std::max(2, (int)(std::min(kDispersionFitHz, .12 * internalRate) / f0));
        auto partialHz = [&](int k) { return k * f0 * std::sqrt((1. + B * k * k) / (1. + B)); };
        while (n > 2 && partialHz(n) > .4 * internalRate) --n;
        double fn = partialHz(n);
        if (fn < .45 * internalRate && n >= 2) {
            double wn = 2. * kPi * fn / internalRate;
            double T = P * (1. - std::sqrt((1. + B) / (1. + B * n * n)));
            double lossDispersion = tauLoss - onePoleDelay(wn, a);
            if (finger) lossDispersion += tauFinger - onePoleDelay(wn, fa);
            if (coupled) lossDispersion += tauBridge - bridgeDelay(wn);
            auto gfun = [&](double x) {
                return K * (allpassDelay(w1, x) - allpassDelay(wn, x)) + lossDispersion - T;
            };
            if (gfun(aMin) <= 0.) ad = aMin;
            else if (gfun(aMax) >= 0.) ad = aMax;
            else {
                double lo = aMin, hi = aMax;
                double x = clampd(targetApA, lo + 1e-9, hi - 1e-9);
                bool done = false;
                for (int i = 0; i < 6 && !done; ++i) {
                    double gx = gfun(x);
                    if (std::fabs(gx) < 1e-4) { done = true; break; }
                    if (gx > 0.) lo = x; else hi = x;
                    double slope = (gfun(x + 1e-6) - gx) / 1e-6;
                    double next = slope < 0. ? x - gx / slope : .5 * (lo + hi);
                    if (!(next > lo && next < hi)) next = .5 * (lo + hi);
                    x = next;
                }
                for (int i = 0; i < 30 && !done && hi - lo > 1e-9; ++i) {
                    x = .5 * (lo + hi);
                    double gx = gfun(x);
                    if (std::fabs(gx) < 1e-4) break;
                    if (gx > 0.) lo = x; else hi = x;
                }
                ad = x;
            }
        }
    }
    targetApA = ad;
    double tauDisp = K * allpassDelay(w1, ad);

    double Mt = std::max(3., .5 * (P - tauLoss - tauDisp - tauFinger - tauBridge));
    double xbt = clampd(.5 * (g.beta * P - tauLoss - tauBridge), 1., Mt - 1.);

    // Finite bow width: three contacts spaced by half the effective width (minimum 2 samples so
    // that their read/write kernels never share a cell within one sample).
    int nContacts = features.finiteWidth && phys.bowWidthMeters > 1e-5 ? 3 : 1;
    double sp = 0., spPhys = 0.;
    if (nContacts == 3) {
        double samplesPerMeter = .5 * P / vibratingLength(f0);
        spPhys = .5 * phys.bowWidthMeters * samplesPerMeter;
        sp = std::max(2., spPhys);
        sp = std::min(sp, .5 * (Mt - 2.));
        if (sp < 2.) { nContacts = 1; sp = 0.; }
    }
    if (nContacts != contacts) {
        contacts = nContacts;
        if (contacts == 3) {
            for (int k = 1; k < 3; ++k) {
                contactFriction[k].state = contactFriction[0].state;
                prevDelta[k] = 0.; prevNr[k] = prevNl[k] = -10; torsionHistory[k] = 0.;
            }
            spacing = sp;
        }
        else contactWeight[0] = 1.;
    }
    if (contacts == 3) {
        // On short bridge-side segments (high notes) the contact group would cover much of the
        // distance to the bridge; the outer contacts' share fades out smoothly (no switching).
        double room = .25 * xbt;
        double q = clampd(room - 1., 0., 1.);
        // When the physical half-width is below the 2-sample minimum spacing (short strings),
        // the outer share is reduced so the second moment of the contact distribution (the
        // effective width) matches the physical width instead of the sampling floor.
        double rel = sp > 0. ? std::min(1., spPhys / sp) : 1.;
        q *= rel * rel;
        double outer = q * kContactWeights[0], outer2 = q * kContactWeights[2];
        contactWeight[0] = outer;
        contactWeight[2] = outer2;
        contactWeight[1] = 1. - outer - outer2;
    }

    obs.loopSamples = P;
    obs.dispersionCoefficient = ad;
    obs.lossGain = lg;
    obs.lossPole = a;
    obs.impedance = Z;
    obs.bridgePhaseDelay = tauBridge;
    obs.contacts = contacts;
    obs.contactSpacing = contacts > 1 ? sp : 0.;

    if (immediate) {
        M = Mt; xb = xbt; lossG = lg; lossA = a; apA = ad; fingerG = fg; fingerA = fa; spacing = sp;
        dM = dxb = dLossG = dLossA = dApA = dFingerG = dFingerA = dSpacing = 0.;
    }
    else {
        double n = 1. / (os * kControlBlock);
        dM = (Mt - M) * n;
        dxb = (xbt - xb) * n;
        dLossG = (lg - lossG) * n;
        dLossA = (a - lossA) * n;
        dApA = (ad - apA) * n;
        dFingerG = (fg - fingerG) * n;
        dFingerA = (fa - fingerA) * n;
        dSpacing = (sp - spacing) * n;
    }

    const bool bodyChanged = std::fabs(phys.sizeScale - lastBodySize) > 1e-7 * phys.sizeScale ||
                             std::fabs(phys.qScale - lastBodyQ) > 1e-7 * phys.qScale;
    if (bodyChanged) {
        if (immediate || bodyCountdown == 0) {
            designBody(phys.sizeScale, phys.qScale);
            lastBodySize = phys.sizeScale;
            lastBodyQ = phys.qScale;
            bodyCountdown = 4;
        }
        else designValid = false;
    }
    if (fingerEnvelope < 1. || glideRate != 0.) designValid = false;
}

void Instrument::tick() {
    M += dM; xb += dxb; lossG += dLossG; lossA += dLossA; apA += dApA;
    fingerG += dFingerG; fingerA += dFingerA; spacing += dSpacing;
    force += dForce; bowV += dBowV;

    const double rNut = lagrange(right, M);
    const double lBridge = lagrange(left, M);

    // Bow junction(s). Each contact: linear read on both rails and adjoint (same-kernel)
    // injection, with its own previous injection removed from the read (self-overlap
    // correction, see R7-MATHEMATICS 3.2). With a finite bow width three contacts at least two
    // samples apart are solved in sequence; they interact only through travelling waves.
    auto overlap = [](int n, double f, int pn, double pf) {
        double s = 0.;
        const double rw[2] = {1. - f, f};
        const double iw[2] = {1. - pf, pf};
        for (int i = 0; i < 2; ++i)
            for (int j = 0; j < 2; ++j)
                if (n + i == pn + 1 + j) s += rw[i] * iw[j];
        return s;
    };
    const double yTrans = .5 / Z;
    const double yTors = torsionRatio > 0. ? torsionHp * .5 / (Z * torsionRatio) : 0.;
    const double yAll = yTrans + yTors;
    double centre = xb, sp = 0.;
    if (contacts > 1) {
        sp = spacing;
        centre = clampd(xb, 1. + sp, M - 1. - sp);
    }
    double stickWeight = 0.;
    int sticking = 0;
    double lastRelative = 0., lastVh = 0., lastD = 0., lastA = 0.;
    for (int k = 0; k < contacts; ++k) {
        const double x = contacts > 1 ? centre + (k - 1) * sp : xb;
        const double xl = M - x;
        const int nr = (int)x, nl = (int)xl;
        const double fr = x - nr, fl = xl - nl;
        const int r0 = (write - nr) & kRailMask, r1 = (write - nr - 1) & kRailMask;
        const int l0 = (write - nl) & kRailMask, l1 = (write - nl - 1) & kRailMask;
        const double vhRaw = (1. - fr) * right[r0] + fr * right[r1] + (1. - fl) * left[l0] + fl * left[l1];
        const double vh = vhRaw - prevDelta[k] * (overlap(nr, fr, prevNr[k], prevFr[k]) +
                                                  overlap(nl, fl, prevNl[k], prevFl[k]));
        const double a = force > 0. ? force * contactWeight[k] * yAll : 0.;
        if (a <= 0.) torsionHistory[k] = 0.;
        const double vContact = vh + torsionHistory[k];
        FrictionResult res;
        if (frictionModel == FrictionModel::Hyperbolic) {
            HyperbolicFriction& fr0 = contactFriction[k];
            fr0.curve = curve;
            if (grain > 0.) {
                // Rosin micro-fluctuation: a correlated (0.3 ms) relative variation of both
                // friction coefficients at this contact. It only acts through the friction
                // force, so it vanishes when the bow is off the string and scales with load.
                double& gs = grainState[k];
                gs = grainRho * gs + grainKick * (2. * rng.uniform() - 1.);
                double m = 1. + grain * clampd(gs, -3., 3.);
                fr0.curve.muDynamic = std::max(.05, curve.muDynamic * m);
                fr0.curve.muStatic = std::max(fr0.curve.muDynamic + .02, curve.muStatic * m);
            }
            res = fr0.solve(bowV - vContact, a);
        }
        else res = smooth.solve(bowV - vContact, a);
        const double f = res.delta / yAll;
        const double d = f * yTrans;
        if (torsionRatio > 0.) {
            double q = f * .5 / (Z * torsionRatio);
            double vt = torsionHp * q + torsionHistory[k];
            torsionHistory[k] = torsionHp * (vt - q);
        }
        if (d != 0.) {
            right[r0] += float((1. - fr) * d);
            right[r1] += float(fr * d);
            left[l0] += float((1. - fl) * d);
            left[l1] += float(fl * d);
        }
        prevDelta[k] = d;
        prevNr[k] = nr; prevFr[k] = fr; prevNl[k] = nl; prevFl[k] = fl;
        if (a > 0.) {
            if (contactSticking[k] && !res.sticking) ++obs.contactSlipOnsets;
            contactSticking[k] = res.sticking;
        }
        if (res.sticking) { stickWeight += contactWeight[k]; ++sticking; }
        if (k == contacts / 2) { lastRelative = res.relative; lastVh = vh; lastD = d; lastA = a; }
    }
    // Slip onsets are counted on the centre contact (one per period in Helmholtz motion).
    const bool groupSticking = contactSticking[contacts / 2];
    (void)stickWeight;
    if (force > 0.) {
        if (wasSticking && !groupSticking) ++obs.slipOnsets;
        wasSticking = groupSticking;
        ++obs.contactTicks;
        if (sticking != 0 && sticking != contacts) ++obs.differentialTicks;
    }
    obs.stringVelocityAtBow = lastVh + lastD;
    obs.historyVelocity = lastVh;
    obs.frictionLimit = lastA * curve.muStatic;
    obs.relativeVelocity = lastRelative;
    obs.sticking = groupSticking;
    obs.contactsSticking = sticking;

    // Bridge: string losses, safety loss, then either a rigid inverting reflection (R7) or the
    // coupled body admittance.
    lossState = lossG * (1. - lossA) * lBridge + lossA * lossState;
    {
        double u = lossState * (1. / kSafetyWaveVelocity);
        u *= u;
        lossState /= 1. + u * u;
    }
    double rIn;
    if (coupled) {
        // Implicit junction: v_b = sum_k A_k (h_k + c_k F), F = Z (2 v_in - v_b).
        const double vin = lossState;
        double hs = 0., aa = 0.;
        for (int i = 0; i < mobilityCount; ++i) {
            double kd = mobK[i] * mobDen[i];
            hs += mobAmp[i] * kd * (mobS1[i] - mobG[i] * mobS2[i]);
            aa += mobAmp[i] * kd * mobG[i];
        }
        double vb = (hs + 2. * aa * Z * vin) / (1. + aa * Z);
        double F = Z * (2. * vin - vb);
        for (int i = 0; i < mobilityCount; ++i) {
            double g1 = mobG[i];
            double v1 = (mobS1[i] + g1 * (F - mobS2[i])) * mobDen[i];
            double v2 = mobS2[i] + g1 * v1;
            mobS1[i] = 2. * v1 - mobS1[i];
            mobS2[i] = 2. * v2 - mobS2[i];
        }
        rIn = vb - vin;
        obs.bridgeVelocity = vb;
    }
    else rIn = -lossState;
    const double bridgeForce = Z * (lBridge - rIn);

    // Finger/nut: dispersion allpass cascade, finger loss and inverting reflection.
    double x = rNut;
    const double ap = apA;
    for (int k = 0; k < kDispersionSections; ++k) {
        double y = ap * x + apState[k];
        apState[k] = x - ap * y;
        x = y;
    }
    double lIn;
    if (features.fingerModel) {
        fingerState = fingerG * (1. - fingerA) * x + fingerA * fingerState;
        double damp = 0.;
        if (fingerEnvelope < 1.) {
            double s = std::sin(kPi * fingerEnvelope);
            damp = fingerDepth * s * s;
            fingerEnvelope += fingerEnvelopeStep;
        }
        damp += fingerTransientSigma;
        lIn = -fingerState * (1. - damp);
        if (fingerImpulseLeft > 0.) {
            double s = std::sin(kPi * (1. - fingerImpulseLeft / fingerImpulseDur));
            lIn += fingerImpulse * s * s;
            fingerImpulseLeft -= 1.;
        }
    }
    else lIn = -x;
    {
        double m = std::max(std::fabs(rIn), std::fabs(lIn));
        if (m > obs.peakWave) obs.peakWave = m;
    }
    if (!(std::fabs(rIn) < kRecoveryWaveVelocity) || !(std::fabs(lIn) < kRecoveryWaveVelocity) || !finite(bridgeForce)) {
        clearString();
        ++obs.recoveries;
        return;
    }
    right[write] = float(rIn);
    left[write] = float(lIn);
    write = (write + 1) & kRailMask;
    ++obs.internalTicks;

    if (decimTaps) {
        history[historyPos] = history[historyPos + decimTaps] = bridgeForce;
        historyPos = historyPos + 1 >= decimTaps ? 0 : historyPos + 1;
    }
    else history[0] = bridgeForce;
}

float Instrument::process(double pitchHz, const Gesture& gesture, const Construction& construction) {
    double p = finite(pitchHz) && pitchHz > 0. ? clampd(pitchHz, .01, 1e6) : pitchTarget;
    Gesture in;
    in.force = finite(gesture.force) ? clampd(gesture.force, 0., 60.) : g.force;
    in.velocity = finite(gesture.velocity) ? clampd(gesture.velocity, -5., 5.) : g.velocity;
    in.beta = finite(gesture.beta) ? clampd(gesture.beta, kMinBeta, kMaxBeta) : g.beta;
    Construction c = construction;
    double* cv[] = {&c.stiffness, &c.damping, &c.bodySize, &c.bodyResonance, &c.rosin, &c.bowWidth,
                    &c.finger, &c.coupling};
    const double* prev[] = {&cs.stiffness, &cs.damping, &cs.bodySize, &cs.bodyResonance, &cs.rosin,
                            &cs.bowWidth, &cs.finger, &cs.coupling};
    for (int i = 0; i < 8; ++i) *cv[i] = finite(*cv[i]) ? clampd(*cv[i], 0., 1.) : *prev[i];

    if (!primed) {
        pitchSmoothed = pitchTarget = p;
        logPitch = logPitchTarget = std::log(p);
        lastLogTarget = logPitchTarget;
        g = in;
        cs = c;
        design(true);
        lastBodySize = lastBodyQ = lastMobility = -1.;
        design(true);
        force = g.force;
        bowV = g.velocity;
        primed = true;
    }
    else {
        if (p != pitchTarget) {
            pitchTarget = p;
            logPitchTarget = std::log(p);
        }
        if (logPitch != logPitchTarget) {
            logPitch += pitchCoef * (logPitchTarget - logPitch);
            if (std::fabs(logPitchTarget - logPitch) < 1e-9) logPitch = logPitchTarget;
        }
        g.force += gestureCoef * (in.force - g.force);
        g.velocity += gestureCoef * (in.velocity - g.velocity);
        g.beta += gestureCoef * (in.beta - g.beta);
        double* dst[] = {&cs.stiffness, &cs.damping, &cs.bodySize, &cs.bodyResonance, &cs.rosin, &cs.bowWidth,
                         &cs.finger, &cs.coupling};
        for (int i = 0; i < 8; ++i) *dst[i] += constructionCoef * (*cv[i] - *dst[i]);
    }

    // Left hand. A jump of the requested pitch between consecutive samples is a finger change
    // (a new stopping point); a continuous trajectory is a slide. Neither alters the pitch
    // trajectory: a change only adds a brief extra loss at the stopping point (the finger
    // lands or lifts), a small impact on the string, and slides lighten the finger slightly.
    if (features.fingerModel) {
        double amount = clampd(cs.finger, 0., 1.);
        double step = (logPitchTarget - lastLogTarget) * 1.4426950408889634;   // octaves
        lastLogTarget = logPitchTarget;
        if (fingerRefractory > 0) --fingerRefractory;
        if (std::fabs(step) > .012) {
            if (fingerRefractory == 0 && amount > 0.) {
                bool up = step > 0.;
                double dur = (up ? .015 : .025) * internalRate;
                fingerEnvelope = 0.;
                fingerEnvelopeStep = 1. / dur;
                fingerDepth = amount * (up ? .03 : .045);
                fingerImpulseDur = .0006 * internalRate;
                fingerImpulseLeft = fingerImpulseDur;
                fingerImpulse = amount * (up ? .015 : -.008);
                ++obs.fingerEvents;
                designValid = false;
            }
            fingerRefractory = (int)(.01 * baseRate);
        }
        else {
            double rate = std::fabs(step) * baseRate;   // octaves per second
            glideRate += (rate - glideRate) * .002;
            if (glideRate < 1e-4) glideRate = 0.;
        }
        fingerTransientSigma = amount * .003 * std::min(1., glideRate / 2.);
    }

    if (blockCounter <= 0) {
        design(false);
        blockCounter = kControlBlock;
    }
    --blockCounter;

    dForce = (g.force - force) / os;
    dBowV = (g.velocity - bowV) / os;
    for (int i = 0; i < os; ++i) tick();

    double x;
    if (decimTaps) {
        x = 0.;
        const double* h = history + historyPos;
        for (int i = 0; i < decimTaps; ++i) x += decim[i] * h[i];
    }
    else x = history[0];
    obs.bridgeForce = x;

    double out;
    if (bodyEnabled) {
        double sum = 0.;
        for (int i = 0; i < modeCount; ++i) {
            double re = modeRe[i] * stateRe[i] - modeIm[i] * stateIm[i] + x;
            double im = modeRe[i] * stateIm[i] + modeIm[i] * stateRe[i];
            stateRe[i] = re;
            stateIm[i] = im;
            sum += modeGain[i] * im;
        }
        directHp = hpCoef * (directHp + x - directPrev);
        directPrev = x;
        out = sum + directGain * directHp;
    }
    else out = x;
    double dc = out - dcPrevIn + (1. - 2. * kPi * 5. / baseRate) * dcPrevOut;
    dcPrevIn = out;
    dcPrevOut = dc;
    double v = outputGain * dc;
    if (!finite(v)) {
        reset();
        ++obs.recoveries;
        return 0.f;
    }
    return float(v);
}

double Instrument::stringEnergy() const {
    int m = (int)M;
    double e = 0.;
    for (int k = 1; k <= m; ++k) {
        double r = right[(write - k) & kRailMask], l = left[(write - k) & kRailMask];
        e += r * r + l * l;
    }
    return Z * e / internalRate;
}

void Instrument::shape(float* out, int points) const {
    if (points < 2) return;
    const int m = std::max(2, (int)M);
    double y = 0.;
    int next = 0;
    for (int k = 0; k <= m && next < points; ++k) {
        int target = (int)((double)next * m / (points - 1) + .5);
        if (k >= target) out[next++] = float(y);
        double r = right[(write - std::max(1, k)) & kRailMask];
        double l = left[(write - std::max(1, (int)(M - k))) & kRailMask];
        y += (l - r) / internalRate;
    }
    while (next < points) out[next++] = float(y);
}

// ---------------------------------------------------------------- performer
void Performer::reset() {
    travel = .5 * tuning.bowLength;
    strokeDirection = 1;
    gateWas = sustaining = false;
    liftEnvelope = 0.;
    sinceAttack = sinceRelease = 1e9;
    autoForce = autoVelocity = 0.;
    velocityState = 0.;
    replaceSpeedEnvelope = 1.;
    replaceDirection = 1;
    replaceReversing = false;
    reversals = 0;
    reversing = false;
    strokesStarted = 0;
    controlCounter = 0;
    for (int i = 0; i < 3; ++i)
        motor[i] = motorPrev[i] = motorNext[i] = slow[i] = slowRate[i] = slowPrev[i] = slowNext[i] = 0.;
    strokeForce = strokeSpeed = 1.;
    strokePosition = 0.;
    compensationState = 0.;
    biteTimer = 1e9;
    prevVelocity = 0.;
    opF = opRosin = opWidth = -1.;
    opIntensity = -9.;
    opChanged = true;
    controlPrimed = false;
    attackDecay = biteDecay = 0.;
    decayDt = -1.;
    tr = PerformerTrace();
    rng.seed(seedValue);
}

Gesture Performer::process(const PerformerInput& in) {
    return tuning.model == 7 ? processR7(in) : processR8(in);
}

Gesture Performer::applyInterventions(const PerformerInput& in, double vMult) {
    const PerformerTuning& t = tuning;
    const double Lb = t.bowLength;
    auto mult = [](double i) { return std::pow(2., 2. * clampd(i, -2., 2.)); };
    Gesture out;
    out.force = in.force.replace ? std::max(0., forceFromVolts(in.force.replacement))
                                 : autoForce * memoForceMult.get(in.force.intervention, mult);
    if (in.velocity.replace) {
        double v = velocityFromVolts(in.velocity.replacement);
        if (in.finiteBow) {
            double speed = std::fabs(v);
            double sgn = v < 0. ? -1. : 1.;
            double current = speed * replaceSpeedEnvelope * sgn;
            int heading = current > 0. ? 1 : (current < 0. ? -1 : 0);
            double remaining = heading > 0 ? Lb - travel : travel;
            double stopping = current * current / (2. * t.reversalAcceleration) + .004;
            if (heading != 0 && !replaceReversing && remaining <= stopping &&
                (replaceSpeedEnvelope > 0.) == (replaceDirection > 0)) {
                replaceDirection = -replaceDirection;
                replaceReversing = true;
                ++reversals;
            }
            double rate = t.reversalAcceleration / std::max(speed, .02) * dt;
            double targetEnv = replaceDirection;
            if (replaceSpeedEnvelope < targetEnv) replaceSpeedEnvelope = std::min(targetEnv, replaceSpeedEnvelope + rate);
            else replaceSpeedEnvelope = std::max(targetEnv, replaceSpeedEnvelope - rate);
            if (replaceSpeedEnvelope == targetEnv) replaceReversing = false;
            out.velocity = speed * replaceSpeedEnvelope * sgn;
        }
        else out.velocity = v;
    }
    else {
        replaceSpeedEnvelope = replaceDirection = 1;
        replaceReversing = false;
        out.velocity = autoVelocity * vMult;
    }
    return out;
}

Gesture Performer::processR7(const PerformerInput& in) {
    const PerformerTuning& t = tuning;
    const double Lb = t.bowLength;
    const FrictionCurve curve;
    double z = memoZ.get(in.pitchHz, stringImpedance);
    autoBeta = t.betaLow;

    const bool rise = in.gate && !gateWas, fall = !in.gate && gateWas;
    gateWas = in.gate;
    if (rise) {
        sustaining = true;
        sinceAttack = 0.;
        int dir = strokesStarted == 0 ? 1 : -strokeDirection;
        if (in.finiteBow) {
            double remaining = dir > 0 ? Lb - travel : travel;
            double other = Lb - remaining;
            if (remaining < .25 * Lb && other > remaining) dir = -dir;
        }
        strokeDirection = dir;
        reversing = false;
        ++strokesStarted;
    }
    if (fall) sustaining = false;
    sinceAttack += dt;

    auto mult = [](double i) { return std::pow(2., 2. * clampd(i, -2., 2.)); };
    const double vMult = in.velocity.replace ? 1. : memoVelocityMult.get(in.velocity.intervention, mult);

    if (in.finiteBow && sustaining && !in.velocity.replace && !reversing) {
        double vf = velocityState * vMult;
        int heading = vf > 0. ? 1 : (vf < 0. ? -1 : strokeDirection);
        double remaining = heading > 0 ? Lb - travel : travel;
        double stopping = vf * vf / (2. * t.reversalAcceleration * vMult) + .004;
        if (heading == strokeDirection && remaining <= stopping) {
            strokeDirection = -strokeDirection;
            reversing = true;
            ++reversals;
        }
    }

    if (sustaining) liftEnvelope = std::min(1., liftEnvelope + dt / t.landingTime);
    else liftEnvelope = std::max(0., liftEnvelope - dt / t.liftTime);

    double target, accel;
    if (sustaining) {
        target = strokeDirection * t.bowSpeed;
        accel = reversing ? t.reversalAcceleration : t.attackAcceleration;
    }
    else if (liftEnvelope > 0.) {
        target = 0.;
        accel = t.releaseDeceleration;
    }
    else {
        target = 0.;
        accel = 50.;
    }
    double step = accel * dt;
    if (velocityState < target) velocityState = std::min(target, velocityState + step);
    else velocityState = std::max(target, velocityState - step);
    if (reversing && velocityState == target) reversing = false;

    double nominal = t.schellengFraction * schellengMaximumForce(z, t.bowSpeed, autoBeta, curve);
    double speedRatio = std::fabs(velocityState) / t.bowSpeed;
    double sustained = nominal * memoSpeedPow.get(std::max(.35, std::min(1.5, speedRatio)),
                                                  [](double r) { return std::pow(r, .7); });
    double attack = nominal * t.attackForceFactor;
    double w = clampd(sinceAttack / t.attackForceTime, 0., 1.);
    w = w * w * (3. - 2. * w);
    double f = sustaining || liftEnvelope > 0. ? ((1. - w) * attack + w * sustained) : 0.;
    autoForce = f * liftEnvelope;
    autoVelocity = velocityState;

    Gesture out = applyInterventions(in, vMult);
    double posVolts = in.position.replace ? in.position.replacement
                                          : memoAutoBetaVolts.get(autoBeta, betaToVolts) + 4. * clampd(in.position.intervention, -2.5, 2.5);
    out.beta = memoBeta.get(clampd(posVolts, 0., 12.), betaFromVolts);
    if (in.finiteBow) travel = clampd(travel + out.velocity * dt, 0., Lb);
    return out;
}

// ---- R8 physical performer ----------------------------------------------------------------
// Variability is generated at a control rate of 16 samples and linearly interpolated, so its
// statistics do not depend on the sample rate. Two processes act on log force, log speed and
// contact-point volts:
//  * motor deviations: an Ornstein-Uhlenbeck process (correction times 120 / 250 / 400 ms)
//    in which a force deviation partly follows the speed deviation (the player keeps the
//    force/speed ratio) and the contact point shares part of the force noise;
//  * slow drift: a critically damped second-order process (time constants 2.5 / 3.5 / 5 s)
//    with smooth trajectories, the gradual redistribution of bow effort within a stroke.
// Both are scaled by humanizationScale(h) and are exactly zero at h = 0. Per-stroke offsets
// are drawn at each new stroke or reversal. Nothing touches pitch.
void Performer::updateMotor(double h) {
    const double hs = humanizationScale(h);
    const double dtc = 16. * dt;
    // motor OU (unit-variance processes, scaled on use)
    const double tau[3] = {.12, .25, .4};
    double n0 = rng.gaussian(), n1 = rng.gaussian(), n2 = rng.gaussian();
    double noise[3] = {n0, n1, .6 * n2 + .8 * n0};
    for (int i = 0; i < 3; ++i) {
        motorPrev[i] = motorNext[i];
        double r = std::exp(-dtc / tau[i]);
        motorNext[i] = motorNext[i] * r + std::sqrt(1. - r * r) * noise[i];
    }
    // slow critically damped processes x'' = -2 w x' - w^2 x + s w^1.5 n (unit stationary var)
    const double slowTau[3] = {2.5, 3.5, 5.};
    for (int i = 0; i < 3; ++i) {
        slowPrev[i] = slowNext[i];
        double w = 1. / slowTau[i];
        double drive = 2. * std::pow(w, 1.5);
        slowRate[i] += (-2. * w * slowRate[i] - w * w * slowNext[i]) * dtc + drive * std::sqrt(dtc) * rng.gaussian();
        slowNext[i] += slowRate[i] * dtc;
        slowNext[i] = clampd(slowNext[i], -4., 4.);
    }
    (void)hs;
}

void Performer::newStrokeVariation(double h) {
    const double hs = humanizationScale(h);
    strokeForce = std::exp(.06 * hs * clampd(rng.gaussian(), -2.5, 2.5));
    strokeSpeed = std::exp(.05 * hs * clampd(rng.gaussian(), -2.5, 2.5));
    strokePosition = .15 * hs * clampd(rng.gaussian(), -2.5, 2.5);
    strokeCharacter = clampd(tuning.attackCharacter + .12 * hs * clampd(rng.gaussian(), -2.5, 2.5), 0., 1.);
    strokeAccel = attackAccelerationFor(strokeCharacter) * std::exp(.15 * hs * clampd(rng.gaussian(), -2.5, 2.5));
    strokeAttackFactor = attackForceFactorFor(strokeCharacter);
}

Gesture Performer::processR8(const PerformerInput& in) {
    const PerformerTuning& t = tuning;
    const double Lb = t.bowLength;
    // The player feels the rosin: the force is placed in the Schelleng window of the actual
    // friction curve (both limits scale with 1/(mu_s - mu_d)).
    if (std::fabs(in.rosin - cachedRosin) > 1e-3) { cachedRosin = in.rosin; cachedCurve = rosinFriction(in.rosin); }
    const FrictionCurve& curve = cachedCurve;
    const double h = clampd(in.humanization, 0., 1.);
    const double hs = humanizationScale(h);
    const double f = in.pitchHz > 0. ? in.pitchHz : 110.;
    const double intensity = clampd(in.intensity, -1., 1.);
    const double wb = clampd(in.bowWidth, 0., 1.);

    // Operating point (recomputed only when pitch, rosin, width or intensity change). More force
    // is needed to start the low strings than to sustain the upper ones (R7 Schelleng maps); a
    // wider contact raises the minimum force; the contact point is a fixed distance from the
    // bridge on long strings (capped at betaMax).
    if (std::fabs(f - opF) > 1e-3 * opF || std::fabs(in.rosin - opRosin) > 1e-3 || std::fabs(wb - opWidth) > 1e-3 ||
        std::fabs(intensity - opIntensity) > 1e-3) {
        opF = f; opRosin = in.rosin; opWidth = wb; opIntensity = intensity;
        double lo = std::log2(65.406), hiR = std::log2(220.);
        double reg = clampd((std::log2(f) - lo) / (hiR - lo), 0., 1.);
        reg = reg * reg * (3. - 2. * reg);
        opKappa = t.kappaLow + wb * t.kappaWidthLow +
                  (t.kappaHigh + wb * (t.kappaWidthHigh + wb * t.kappaWidthHigh2) - t.kappaLow - wb * t.kappaWidthLow) * reg;
        double baseBeta = std::min(t.betaMax, t.betaLow * std::sqrt(f / openStringHz(f)));
        opBaseVolts = betaToVolts(baseBeta) + .6 * intensity;
        opSpeedMul = std::pow(2., .8 * intensity);
        opNominal = opKappa * std::pow(2., .9 * intensity) *
                    schellengMaximumForce(stringImpedance(f), t.bowSpeed * opSpeedMul, baseBeta, curve);
        opChanged = true;
    }

    const bool rise = in.gate && !gateWas, fall = !in.gate && gateWas;
    gateWas = in.gate;
    if (rise) {
        sustaining = true;
        sinceAttack = 0.;
        attackDecay = 1.;
        int dir = strokesStarted == 0 ? 1 : -strokeDirection;
        if (in.finiteBow) {
            double remaining = dir > 0 ? Lb - travel : travel;
            double other = Lb - remaining;
            if (remaining < .25 * Lb && other > remaining) dir = -dir;
        }
        strokeDirection = dir;
        reversing = false;
        biteTimer = 1e9;
        ++strokesStarted;
        newStrokeVariation(h);
        // A string that is still ringing needs less bite to restart (existing vibration).
        attackScale = sinceRelease < .3 ? .6 + .4 * sinceRelease / .3 : 1.;
    }
    if (fall) { sustaining = false; sinceRelease = 0.; }
    sinceAttack += dt;
    sinceRelease += dt;
    if (dt != decayDt) {
        decayDt = dt;
        attackDecayCoef = std::exp(-dt / t.settleTime);
        biteDecayCoef = std::exp(-dt / .06);
    }
    attackDecay *= attackDecayCoef;

    // Bow mechanics (finite bow): extra weight toward the frog, mostly compensated by the
    // player with a lag, so a residual force change follows the stroke; the contact point
    // drifts slightly along the stroke (bow arc).
    double lever = 1.;
    if (in.finiteBow) {
        double s = clampd(travel / Lb, 0., 1.);
        double natural = t.frogWeight * (1. - 2. * s);
        compensationState += (t.compensation * natural - compensationState) * dt / t.compensationTime;
        lever = 1. + natural - compensationState;
    }

    // Control rate (16 samples): advance the motor and slow processes and evaluate the
    // humanized speed factor, force factor and contact point at the next control point; the
    // audio rate interpolates linearly. Deviation sizes at h = 0.5: force 4 % fast / 6 % slow,
    // speed 3 % / 4 %, contact point 0.08 V / 0.25 V (2.8 % / 9 % of beta); a force deviation
    // partly follows speed (0.5). The player follows contact-point deviations d with force
    // (closer to the bridge needs more: Fmax ~ 1/beta, Fmin ~ 1/beta^2); 2 V per halving of
    // beta, so 2^(0.6 d) is ~80 % of the beta^-1.5 law that keeps the log-centre of the window.
    if (controlCounter <= 0 || opChanged) {
        const bool advance = controlCounter <= 0;
        if (advance) updateMotor(h);
        const double mV = .03 * hs * motorNext[1], mF = .04 * hs * motorNext[0] + .5 * mV, mP = .08 * hs * motorNext[2];
        const double sV = .04 * hs * slowNext[1], sF = .06 * hs * slowNext[0] + .5 * sV, sP = .25 * hs * slowNext[2];
        double drift = in.finiteBow ? t.contactDrift * (2. * clampd(travel / Lb, 0., 1.) - 1.) : 0.;
        double d = strokePosition + mP + sP + drift;
        double nextSpeed = strokeSpeed * std::exp(mV + sV);
        double nextForce = strokeForce * std::exp(mF + sF) * std::exp2(.6 * d);
        double nextBeta = betaFromVolts(clampd(opBaseVolts + d, 0., 12.));
        if (advance) {
            speedFacPrev = speedFacNext; forceFacPrev = forceFacNext; betaPrev = betaNext;
            controlCounter = segmentLength = 16;
        }
        else {
            // operating point moved between control points: continue from the current values
            // toward the new target over the rest of the segment (the motor keeps its schedule)
            speedFacPrev = speedFacCur; forceFacPrev = forceFacCur; betaPrev = betaCur;
            segmentLength = controlCounter;
        }
        speedFacNext = nextSpeed; forceFacNext = nextForce; betaNext = nextBeta;
        if (!controlPrimed) { speedFacPrev = nextSpeed; forceFacPrev = nextForce; betaPrev = nextBeta; controlPrimed = true; }
        tr.motorForce = mF; tr.motorSpeed = mV; tr.motorPosition = mP;
        tr.slowForce = sF; tr.slowSpeed = sV; tr.slowPosition = sP;
        opChanged = false;
    }
    const double u = 1. - (controlCounter - 1) / double(segmentLength);
    --controlCounter;
    speedFacCur = speedFacPrev + (speedFacNext - speedFacPrev) * u;
    forceFacCur = forceFacPrev + (forceFacNext - forceFacPrev) * u;
    betaCur = betaPrev + (betaNext - betaPrev) * u;

    auto mult = [](double i) { return std::pow(2., 2. * clampd(i, -2., 2.)); };
    const double vMult = in.velocity.replace ? 1. : memoVelocityMult.get(in.velocity.intervention, mult);
    const double vTarget = t.bowSpeed * opSpeedMul * speedFacCur;

    // Reversal (finite bow): smooth velocity profile v = v0 (1 - 2 S(tau^p)), S the quintic
    // smootherstep, giving a single acceleration peak shortly before zero velocity (Verrel et
    // al. 2013: experts keep speed until the end and reverse with one dominant peak).
    if (in.finiteBow && sustaining && !in.velocity.replace && !reversing) {
        double vf = velocityState * vMult;
        int heading = vf > 0. ? 1 : (vf < 0. ? -1 : strokeDirection);
        double remaining = heading > 0 ? Lb - travel : travel;
        double dur = t.reversalTime;
        double stopping = .344 * std::fabs(vf) * dur + .004;
        if (heading == strokeDirection && remaining <= stopping && std::fabs(velocityState) > .01) {
            frogReversal = heading < 0;   // approaching the frog (travel -> 0)
            revDuration = dur * (frogReversal ? .9 : 1.05) * std::exp(.1 * hs * clampd(rng.gaussian(), -2.5, 2.5));
            revStart = velocityState;
            revTimer = 0.;
            strokeDirection = -strokeDirection;
            reversing = true;
            ++reversals;
            newStrokeVariation(h);
        }
    }

    if (sustaining) liftEnvelope = std::min(1., liftEnvelope + dt / t.landingTime);
    else liftEnvelope = std::max(0., liftEnvelope - dt / t.liftTime);

    if (reversing) {
        revTimer += dt;
        double tau = clampd(revTimer / revDuration, 0., 1.);
        double tp = std::pow(tau, t.reversalSkew);
        double S = tp * tp * tp * (tp * (6. * tp - 15.) + 10.);
        double v = revStart * (1. - 2. * S);
        if ((prevVelocity > 0.) != (v > 0.) && biteTimer > 1e8) {
            biteTimer = 0.;
            biteDecay = 1.;
            biteGain = t.reversalBite * (frogReversal ? 1.3 : .8) * std::exp(.2 * hs * clampd(rng.gaussian(), -2.5, 2.5));
        }
        velocityState = v;
        if (tau >= 1. || !sustaining) reversing = false;
    }
    else {
        double target, accel;
        if (sustaining) {
            target = strokeDirection * vTarget;
            accel = sinceAttack < 1. ? strokeAccel : 1.;
        }
        else if (liftEnvelope > 0.) { target = 0.; accel = t.releaseDeceleration; }
        else { target = 0.; accel = 50.; }
        double step = accel * dt;
        if (velocityState < target) velocityState = std::min(target, velocityState + step);
        else velocityState = std::max(target, velocityState - step);
    }
    tr.acceleration = (velocityState - prevVelocity) / dt;
    prevVelocity = velocityState;
    biteTimer += dt;
    biteDecay *= biteDecayCoef;

    // Force: fraction kappa of the Schelleng maximum at the nominal speed and contact point,
    // coordinated with the current speed (sqrt law, floor 0.45), shaped by attack settling,
    // reversal bite, bow mechanics and the humanized force factor.
    autoBeta = betaCur;
    double speedRatio = std::fabs(velocityState) / std::max(1e-6, vTarget);
    double coordination = memoSpeedPow.get(clampd(speedRatio, .45, 1.5), [](double r) { return std::sqrt(r); });
    double sustained = opNominal * forceFacCur * lever * coordination;
    double attackExtra = (strokeAttackFactor * attackScale - 1.) * attackDecay;
    double bite = biteTimer < 1. ? biteGain * biteDecay : 0.;
    double fval = sustaining || liftEnvelope > 0. ? sustained * (1. + std::max(-.6, attackExtra) + bite) : 0.;
    autoForce = fval * liftEnvelope;
    autoVelocity = velocityState;
    tr.lever = lever;
    tr.kappa = opKappa;

    Gesture out = applyInterventions(in, vMult);
    if (in.position.replace) out.beta = memoBeta.get(clampd(in.position.replacement, 0., 12.), betaFromVolts);
    else {
        // +4 V intervention per unit = beta x 2^-2 per unit (2 V per halving), within 0..12 V
        auto pmul = [](double i) { return std::pow(2., -2. * clampd(i, -2.5, 2.5)); };
        double b = in.position.intervention == 0. ? autoBeta : autoBeta * memoPositionMult.get(in.position.intervention, pmul);
        static const double bLo = betaFromVolts(12.), bHi = betaFromVolts(0.);
        out.beta = clampd(b, bLo, bHi);
    }
    if (in.finiteBow) travel = clampd(travel + out.velocity * dt, 0., Lb);
    return out;
}

} // namespace strings_r8
