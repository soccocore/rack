// FROZEN R7 REFERENCE (soccocore Strings R7, 2026-12-25). Identical to src/strings_dsp.* at R7 except
// for the namespace (strings_r7) and include name. Used only by diagnostics for A/B comparison.
#include "strings_r7_dsp.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace strings_r7 {

double kDispersionFitHz = 2000.;
double kTorsionRatio = 2.0;
double kTorsionCornerRatio = 5.5;
double kMinimumInternalRate = 88200.;

namespace {
const double kPi = 3.14159265358979323846;

inline double clampd(double x, double lo, double hi) { return x < lo ? lo : (x > hi ? hi : x); }
inline bool finite(double x) { return x == x && x < 1e300 && x > -1e300; }

// Phase delay (samples) of the first-order allpass (a + z^-1) / (1 + a z^-1).
inline double allpassDelay(double w, double a) {
    return 1. - 2. * std::atan2(a * std::sin(w), 1. + a * std::cos(w)) / w;
}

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
        // Higher modes: deterministic quasi-random spacing with rising modal density,
        // falling Q, a broad bridge-hill maximum near 1.35 kHz (the in-situ cello bridge
        // resonance lies around 1.2-1.5 kHz) and a radiation roll-off above 3 kHz.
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
} // namespace

int cellobodyModes(const BodyMode** modes) {
    *modes = modeTable().modes;
    return modeTable().count;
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
    // Positive slip root u > 0 of u + a(muD + (muS - muD) v0 / (v0 + u)) = yy.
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
    p.inharmonicity = 1.2e-5 * std::pow(10., 5.2 * (s - .5));
    p.sigma0 = 2.5 * std::pow(2., 7. * (d - .5));
    p.sigma2 = 6. * std::pow(2., 5. * (d - .5));
    p.sizeScale = std::pow(2., 4. * (z - .5));
    p.qScale = std::pow(2., 6. * (q - .5));
    return p;
}

double stringImpedance(double hz) {
    double lo = std::log2(65.406), hi = std::log2(220.);
    double t = clampd((std::log2(std::max(hz, 1.)) - lo) / (hi - lo), 0., 1.);
    t = t * t * (3. - 2. * t);
    return std::exp(std::log(1.45) * (1. - t) + std::log(.56) * t);
}

double schellengMaximumForce(double z, double speed, double beta, const FrictionCurve& c) {
    return 2. * z * std::fabs(speed) / (std::max(beta, 1e-3) * (c.muStatic - c.muDynamic));
}

double forceFromVolts(double v) { return v; }
double forceToVolts(double f) { return f; }
double velocityFromVolts(double v) { return .1 * v; }
double velocityToVolts(double v) { return 10. * v; }
double betaFromVolts(double v) { return clampd(.5 * std::pow(2., -.5 * v), kMinBeta, kMaxBeta); }
double betaToVolts(double beta) { return 2. * std::log2(.5 / clampd(beta, kMinBeta, kMaxBeta)); }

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
    obs.internalRate = internalRate;
    lastBodySize = lastBodyQ = -1.;
    reset();
}

void Instrument::clearString() {
    std::memset(right, 0, sizeof(right));
    std::memset(left, 0, sizeof(left));
    lossState = 0.;
    for (double& s : apState) s = 0.;
    hyperbolic.reset();
    smooth.reset();
    wasSticking = true;
    prevDelta = 0.;
    torsionHistory = 0.;
    prevNr = prevNl = -10;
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

void Instrument::design(bool immediate) {
    // Nothing to redesign when every input is unchanged (steady notes): the ramps have
    // reached their targets, so hold the coefficients.
    if (!immediate && designValid && logPitch == lastPitch && g.beta == lastBeta &&
        cs.stiffness == lastCs.stiffness && cs.damping == lastCs.damping &&
        cs.bodySize == lastCs.bodySize && cs.bodyResonance == lastCs.bodyResonance) {
        dM = dxb = dLossG = dLossA = dApA = 0.;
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

    // Frequency-dependent loss: match the decay rate sigma(f) = s0 + s2 (f/1k)^2 at the
    // fundamental and at f2 with a one-pole loop filter (two-point magnitude match).
    double f2 = clampd(4000., 3. * f0, .3 * internalRate);
    if (f2 <= f0 * 1.01) f2 = f0 * 1.01;
    auto sigma = [&](double f) { return phys.sigma0 + phys.sigma2 * (f / 1000.) * (f / 1000.); };
    double G1 = std::exp(-sigma(f0) / f0), G2 = std::exp(-sigma(f2) / f0);
    double w2 = 2. * kPi * f2 / internalRate;
    double c1 = std::cos(w1), c2 = std::cos(w2);
    double ratio = G2 / G1, a = 0.;
    if (ratio < .999999) {
        double r2 = ratio * ratio;
        double p = (c1 - r2 * c2) / (r2 - 1.);
        a = p <= -1. ? -p - std::sqrt(p * p - 1.) : .9;
    }
    a = clampd(a, 0., .95);
    double lg = clampd(G1 * std::sqrt(1. - 2. * a * c1 + a * a) / (1. - a), 0., .99999);
    double tauLoss = std::atan2(a * std::sin(w1), 1. - a * std::cos(w1)) / w1;

    // Dispersion: K identical first-order allpass sections at the finger/nut. Solve for
    // the coefficient that makes the whole loop (rails + loss filter + allpass) reproduce
    // the stiff-string phase delay at one fit partial. Including the loss filter's own
    // phase dispersion cancels it: a one-pole lowpass shortens the delay of upper partials,
    // which would otherwise make the travelling Helmholtz corner, and hence the bowed
    // pitch, sharp. With negligible stiffness the solution is a positive coefficient.
    const int K = kDispersionSections;
    double B = phys.inharmonicity, ad = 0.;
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
            double tauLossN = std::atan2(a * std::sin(wn), 1. - a * std::cos(wn)) / wn;
            double lossDispersion = tauLoss - tauLossN;
            auto gfun = [&](double x) {
                return K * (allpassDelay(w1, x) - allpassDelay(wn, x)) + lossDispersion - T;
            };
            if (gfun(aMin) <= 0.) ad = aMin;
            else if (gfun(aMax) >= 0.) ad = aMax;
            else {
                double lo = aMin, hi = aMax;     // gfun(lo) > 0 > gfun(hi)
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

    double Mt = std::max(3., .5 * (P - tauLoss - tauDisp));
    double xbt = clampd(.5 * (g.beta * P - tauLoss), 1., Mt - 1.);
    obs.loopSamples = P;
    obs.dispersionCoefficient = ad;
    obs.lossGain = lg;
    obs.lossPole = a;
    obs.impedance = Z;

    if (immediate) {
        M = Mt; xb = xbt; lossG = lg; lossA = a; apA = ad;
        dM = dxb = dLossG = dLossA = dApA = 0.;
    }
    else {
        double n = 1. / (os * kControlBlock);
        dM = (Mt - M) * n;
        dxb = (xbt - xb) * n;
        dLossG = (lg - lossG) * n;
        dLossA = (a - lossA) * n;
        dApA = (ad - apA) * n;
    }

    // The body changes slowly (construction controls are smoothed over 20 ms), so during
    // modulation its 52 modes are redesigned at most every fourth control block (~1.3 ms).
    if (bodyCountdown > 0) --bodyCountdown;
    const bool bodyChanged = std::fabs(phys.sizeScale - lastBodySize) > 1e-7 * phys.sizeScale ||
                             std::fabs(phys.qScale - lastBodyQ) > 1e-7 * phys.qScale;
    if (bodyChanged) {
        if (immediate || bodyCountdown == 0) {
            designBody(phys.sizeScale, phys.qScale);
            lastBodySize = phys.sizeScale;
            lastBodyQ = phys.qScale;
            bodyCountdown = 4;
        }
        else designValid = false;   // a body update is pending: do not hold coefficients yet
    }
}

void Instrument::tick() {
    M += dM; xb += dxb; lossG += dLossG; lossA += dLossA; apA += dApA;
    force += dForce; bowV += dBowV;

    const double rNut = lagrange(right, M);
    const double lBridge = lagrange(left, M);

    // Bow junction: linear read on both rails and adjoint (same-kernel) injection, so a
    // moving contact point neither removes nor duplicates travelling waves.
    const double xl = M - xb;
    const int nr = (int)xb, nl = (int)xl;
    const double fr = xb - nr, fl = xl - nl;
    const int r0 = (write - nr) & kRailMask, r1 = (write - nr - 1) & kRailMask;
    const int l0 = (write - nl) & kRailMask, l1 = (write - nl - 1) & kRailMask;
    const double vhRaw = (1. - fr) * right[r0] + fr * right[r1] + (1. - fl) * left[l0] + fl * left[l1];
    // The 2-tap kernel overlaps the cells written by the previous injection, which have
    // advanced by one sample. Remove that known contribution so that the friction law sees
    // only incoming waves; otherwise the bow partially reads its own output and a spurious
    // stationary sticking state appears.
    auto overlap = [](int n, double f, int pn, double pf) {
        // read weights at delays n, n+1; previous injection now at pn+1, pn+2
        double s = 0.;
        const double rw[2] = {1. - f, f};
        const double iw[2] = {1. - pf, pf};
        for (int i = 0; i < 2; ++i)
            for (int j = 0; j < 2; ++j)
                if (n + i == pn + 1 + j) s += rw[i] * iw[j];
        return s;
    };
    const double vh = vhRaw - prevDelta * (overlap(nr, fr, prevNr, prevFr) + overlap(nl, fl, prevNl, prevFl));
    // Torsional motion: the bow also drives rotation of the string. Torsional waves are fast
    // and strongly damped; they are approximated as an admittance 1/(2 Zt), Zt = r Z, seen
    // through a first-order high-pass at a few times f0 (torsion is stiff at low frequency,
    // so it cannot absorb a steady displacement). It acts in parallel with the transverse
    // string at the contact. The friction law sees the combined admittance and history; only
    // the transverse share of the friction force is injected into the waveguide.
    const double yTrans = .5 / Z;
    const double yTors = torsionRatio > 0. ? torsionHp * .5 / (Z * torsionRatio) : 0.;
    const double yAll = yTrans + yTors;
    const double a = force > 0. ? force * yAll : 0.;
    if (a <= 0.) torsionHistory = 0.;
    const double vContact = vh + torsionHistory;
    FrictionResult res = frictionModel == FrictionModel::Hyperbolic ? hyperbolic.solve(bowV - vContact, a)
                                                                     : smooth.solve(bowV - vContact, a);
    const double f = res.delta / yAll;           // friction force on the string (N)
    const double d = f * yTrans;
    if (torsionRatio > 0.) {
        double q = f * .5 / (Z * torsionRatio);
        double vt = torsionHp * q + torsionHistory;
        torsionHistory = torsionHp * (vt - q);
    }
    if (d != 0.) {
        right[r0] += float((1. - fr) * d);
        right[r1] += float(fr * d);
        left[l0] += float((1. - fl) * d);
        left[l1] += float(fl * d);
    }
    prevDelta = d;
    prevNr = nr; prevFr = fr; prevNl = nl; prevFl = fl;
    if (a > 0.) {
        if (wasSticking && !res.sticking) ++obs.slipOnsets;
        wasSticking = res.sticking;
    }
    obs.stringVelocityAtBow = vh + d;
    obs.historyVelocity = vh;
    obs.frictionLimit = a * hyperbolic.curve.muStatic;
    obs.relativeVelocity = res.relative;
    obs.sticking = res.sticking;

    // Bridge: frequency-dependent loss and inverting reflection; reaction force drives body.
    lossState = lossG * (1. - lossA) * lBridge + lossA * lossState;
    // Amplitude-dependent safety loss on the reflected wave: g = 1 / (1 + (|v| / 40 m/s)^4).
    // Passive (|g| <= 1), below 0.1 % at the <= 7 m/s wave velocities of ordinary and strongly
    // pushed bowing, and only engaged by extreme gestures (high pitch, bow at the bridge, large
    // force and speed) whose energy would otherwise grow far beyond the Helmholtz amplitude
    // because the linear loss model is light. A numerical safeguard, not calibrated physics.
    {
        double u = lossState * (1. / kSafetyWaveVelocity);
        u *= u;
        lossState /= 1. + u * u;
    }
    const double rIn = -lossState;
    const double bridgeForce = Z * (lBridge - rIn);

    // Finger/nut: dispersion allpass cascade and inverting reflection.
    double x = rNut;
    const double ap = apA;
    for (int k = 0; k < kDispersionSections; ++k) {
        double y = ap * x + apState[k];
        apState[k] = x - ap * y;
        x = y;
    }
    const double lIn = -x;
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
    double* cv[] = {&c.stiffness, &c.damping, &c.bodySize, &c.bodyResonance};
    const double* prev[] = {&cs.stiffness, &cs.damping, &cs.bodySize, &cs.bodyResonance};
    for (int i = 0; i < 4; ++i) *cv[i] = finite(*cv[i]) ? clampd(*cv[i], 0., 1.) : *prev[i];

    if (!primed) {
        pitchSmoothed = pitchTarget = p;
        logPitch = logPitchTarget = std::log(p);
        g = in;
        cs = c;
        design(true);
        lastBodySize = lastBodyQ = -1.;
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
        cs.stiffness += constructionCoef * (c.stiffness - cs.stiffness);
        cs.damping += constructionCoef * (c.damping - cs.damping);
        cs.bodySize += constructionCoef * (c.bodySize - cs.bodySize);
        cs.bodyResonance += constructionCoef * (c.bodyResonance - cs.bodyResonance);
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
    // DC blocker (about 5 Hz) on the radiated output.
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
    // kinetic + potential energy of travelling waves: Z * sum(v^2) * dt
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
    sinceAttack = 1e9;
    autoForce = autoVelocity = 0.;
    velocityState = 0.;
    replaceSpeedEnvelope = 1.;
    replaceDirection = 1;
    replaceReversing = false;
    reversals = 0;
    reversing = false;
    strokesStarted = 0;
}

Gesture Performer::process(const PerformerInput& in) {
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

    // Interventions (Modulate) applied after the automatic decision.
    auto mult = [](double i) { return std::pow(2., 2. * clampd(i, -2., 2.)); };
    const double vMult = in.velocity.replace ? 1. : memoVelocityMult.get(in.velocity.intervention, mult);

    // Finite bow: begin a coordinated reversal when the remaining hair equals the
    // stopping distance at the reversal deceleration.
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

    // Lift envelope: the bow lands quickly and lifts while still moving on release.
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

    // Force coordination. Sustained force is a fixed fraction of the Schelleng maximum for
    // the nominal speed, scaled with the current speed so that a slowing bow (reversal,
    // release) stays inside the playable region. Attack force follows Guettler: an
    // initial force chosen relative to the acceleration, blending into the sustained force.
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

    double posVolts = in.position.replace ? in.position.replacement
                                          : memoAutoBetaVolts.get(autoBeta, betaToVolts) + 4. * clampd(in.position.intervention, -2.5, 2.5);
    out.beta = memoBeta.get(clampd(posVolts, 0., 12.), betaFromVolts);

    if (in.finiteBow) travel = clampd(travel + out.velocity * dt, 0., Lb);
    return out;
}

} // namespace strings_r7
