#pragma once
// Measurement helpers for the Strings diagnostics (offline only).

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace strings_analysis {

const double kPi = 3.14159265358979323846;

inline bool writeWav(const std::string& path, const std::vector<float>& volts, double rate,
                     double fullScaleVolts = 10.) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    auto u32 = [&](std::uint32_t v) { std::fwrite(&v, 4, 1, f); };
    auto u16 = [&](std::uint16_t v) { std::fwrite(&v, 2, 1, f); };
    std::uint32_t frames = (std::uint32_t)volts.size();
    std::uint32_t dataBytes = frames * 3;
    std::fwrite("RIFF", 1, 4, f); u32(36 + dataBytes); std::fwrite("WAVE", 1, 4, f);
    std::fwrite("fmt ", 1, 4, f); u32(16); u16(1); u16(1); u32((std::uint32_t)rate);
    u32((std::uint32_t)rate * 3); u16(3); u16(24);
    std::fwrite("data", 1, 4, f); u32(dataBytes);
    std::vector<unsigned char> buf(dataBytes);
    for (std::uint32_t i = 0; i < frames; ++i) {
        double x = volts[i] / fullScaleVolts;
        x = std::max(-1., std::min(1., x));
        std::int32_t s = (std::int32_t)std::lround(x * 8388607.);
        buf[3 * i] = s & 0xff; buf[3 * i + 1] = (s >> 8) & 0xff; buf[3 * i + 2] = (s >> 16) & 0xff;
    }
    std::fwrite(buf.data(), 1, buf.size(), f);
    std::fclose(f);
    return true;
}

inline double rms(const float* x, size_t n) {
    double s = 0.;
    for (size_t i = 0; i < n; ++i) s += double(x[i]) * x[i];
    return n ? std::sqrt(s / n) : 0.;
}

inline double peak(const float* x, size_t n) {
    double p = 0.;
    for (size_t i = 0; i < n; ++i) p = std::max(p, (double)std::fabs(x[i]));
    return p;
}

inline double mean(const float* x, size_t n) {
    double s = 0.;
    for (size_t i = 0; i < n; ++i) s += x[i];
    return n ? s / n : 0.;
}

// YIN cumulative-mean-normalised difference. Returns period in samples (0 if none) and
// the aperiodicity (CMNDF minimum; 0 = perfectly periodic).
struct YinResult { double period = 0.; double aperiodicity = 1.; };
inline YinResult yin(const float* x, size_t n, double rate, double fmin, double fmax, double threshold = .15) {
    YinResult r;
    int tauMin = std::max(2, (int)(rate / fmax));
    int tauMax = std::min((int)(rate / fmin), (int)n / 2 - 2);
    if (tauMax <= tauMin + 2) return r;
    int W = (int)n - tauMax - 1;
    std::vector<double> d(tauMax + 2, 0.);
    for (int tau = 1; tau <= tauMax + 1; ++tau) {
        double s = 0.;
        for (int i = 0; i < W; ++i) { double e = x[i] - x[i + tau]; s += e * e; }
        d[tau] = s;
    }
    std::vector<double> cm(tauMax + 2, 1.);
    double run = 0.;
    for (int tau = 1; tau <= tauMax + 1; ++tau) {
        run += d[tau];
        cm[tau] = run > 0. ? d[tau] * tau / run : 1.;
    }
    int best = -1;
    for (int tau = tauMin; tau <= tauMax; ++tau) {
        if (cm[tau] < threshold) {
            while (tau + 1 <= tauMax && cm[tau + 1] < cm[tau]) ++tau;
            best = tau;
            break;
        }
    }
    if (best < 0) {
        double m = 1e9;
        for (int tau = tauMin; tau <= tauMax; ++tau) if (cm[tau] < m) { m = cm[tau]; best = tau; }
    }
    double a = cm[best - 1], b = cm[best], c = cm[best + 1];
    double den = a - 2. * b + c;
    double shift = std::fabs(den) > 1e-12 ? .5 * (a - c) / den : 0.;
    r.period = best + std::max(-1., std::min(1., shift));
    r.aperiodicity = b;
    return r;
}

// Hann-windowed DTFT at arbitrary frequency.
inline std::complex<double> dtft(const float* x, size_t n, double rate, double hz) {
    double w = 2. * kPi * hz / rate;
    std::complex<double> rot(std::cos(w), -std::sin(w)), ph(1., 0.), acc(0., 0.);
    double wn = 2. * kPi / (n - 1);
    std::complex<double> wrot(std::cos(wn), std::sin(wn)), wph(1., 0.);
    for (size_t i = 0; i < n; ++i) {
        double win = .5 - .5 * wph.real();
        acc += ph * (double(x[i]) * win);
        ph *= rot;
        wph *= wrot;
        if ((i & 1023) == 1023) { ph /= std::abs(ph); wph /= std::abs(wph); }
    }
    return acc * (2. / (n * .5));
}

inline double harmonicSum(const float* x, size_t n, double rate, double f, int harmonics) {
    double s = 0.;
    for (int h = 1; h <= harmonics; ++h) {
        if (h * f > .45 * rate) break;
        s += std::norm(dtft(x, n, rate, h * f));
    }
    return s;
}

// Refines a fundamental estimate by maximising the harmonic power sum over a narrow range.
inline double refinePitch(const float* x, size_t n, double rate, double coarse, int harmonics = 8) {
    double span = coarse * .03;
    double lo = coarse - span, hi = coarse + span;
    // coarse grid first to avoid a side lobe
    double best = coarse, bestV = -1.;
    for (int i = 0; i <= 24; ++i) {
        double f = lo + (hi - lo) * i / 24.;
        double v = harmonicSum(x, n, rate, f, harmonics);
        if (v > bestV) { bestV = v; best = f; }
    }
    lo = best - (hi - lo) / 24.; hi = best + (hi - lo) / 24.;
    const double gr = .6180339887498949;
    double a = hi - gr * (hi - lo), b = lo + gr * (hi - lo);
    double fa = harmonicSum(x, n, rate, a, harmonics), fb = harmonicSum(x, n, rate, b, harmonics);
    for (int i = 0; i < 40; ++i) {
        if (fa > fb) { hi = b; b = a; fb = fa; a = hi - gr * (hi - lo); fa = harmonicSum(x, n, rate, a, harmonics); }
        else { lo = a; a = b; fa = fb; b = lo + gr * (hi - lo); fb = harmonicSum(x, n, rate, b, harmonics); }
    }
    return .5 * (lo + hi);
}

inline double cents(double measured, double reference) { return 1200. * std::log2(measured / reference); }

struct PitchMeasurement {
    double measured = 0.;      // Hz (refined)
    double errorCents = 0.;
    double confidence = 0.;    // 1 - YIN aperiodicity, clamped
    double drift = 0.;         // cents std across sub-windows
    double rmsV = 0.;
    bool stable = false;
};

inline PitchMeasurement measurePitch(const float* x, size_t n, double rate, double nominal) {
    PitchMeasurement m;
    m.rmsV = rms(x, n);
    if (m.rmsV < 1e-4) return m;
    size_t yn = std::min(n, (size_t)(rate * .25));
    YinResult y = yin(x + n - yn, yn, rate, nominal / 2.2, nominal * 2.2);
    m.confidence = std::max(0., 1. - y.aperiodicity);
    double coarse = y.period > 0. ? rate / y.period : nominal;
    // If YIN locked on an octave error, prefer the nominal neighbourhood when it is a near
    // harmonic multiple; the refined estimate still measures the actual sounding period.
    double ratio = coarse / nominal;
    if (ratio > 1.8 && ratio < 2.2) coarse /= 2.;
    if (ratio > .45 && ratio < .55) coarse *= 2.;
    m.measured = refinePitch(x, n, rate, coarse);
    m.errorCents = cents(m.measured, nominal);
    const int parts = 4;
    size_t seg = n / parts;
    double s = 0., s2 = 0.;
    for (int i = 0; i < parts; ++i) {
        double f = refinePitch(x + i * seg, seg, rate, m.measured);
        double c = cents(f, m.measured);
        s += c; s2 += c * c;
    }
    m.drift = std::sqrt(std::max(0., s2 / parts - (s / parts) * (s / parts)));
    m.stable = m.confidence > .8 && m.drift < 3. && std::fabs(m.errorCents) < 50.;
    return m;
}

// Amplitudes (linear) of the first `count` harmonics of f0.
inline std::vector<double> harmonicAmplitudes(const float* x, size_t n, double rate, double f0, int count) {
    std::vector<double> a(count, 0.);
    for (int h = 1; h <= count; ++h)
        if (h * f0 < .45 * rate) a[h - 1] = std::abs(dtft(x, n, rate, h * f0));
    return a;
}

// Locates a spectral peak near `guess` (within +-span Hz) by golden search on |X|.
inline double peakNear(const float* x, size_t n, double rate, double guess, double span, double* amplitude) {
    double lo = guess - span, hi = guess + span, best = guess, bestV = -1.;
    for (int i = 0; i <= 40; ++i) {
        double f = lo + (hi - lo) * i / 40.;
        double v = std::abs(dtft(x, n, rate, f));
        if (v > bestV) { bestV = v; best = f; }
    }
    double step = (hi - lo) / 40.;
    lo = best - step; hi = best + step;
    for (int i = 0; i < 30; ++i) {
        double a = lo + (hi - lo) / 3., b = hi - (hi - lo) / 3.;
        if (std::abs(dtft(x, n, rate, a)) > std::abs(dtft(x, n, rate, b))) hi = b; else lo = a;
    }
    best = .5 * (lo + hi);
    if (amplitude) *amplitude = std::abs(dtft(x, n, rate, best));
    return best;
}

inline double spectralCentroid(const std::vector<double>& amps, double f0) {
    double num = 0., den = 0.;
    for (size_t i = 0; i < amps.size(); ++i) { num += (i + 1) * f0 * amps[i] * amps[i]; den += amps[i] * amps[i]; }
    return den > 0. ? num / den : 0.;
}

// Hann-windowed power spectrum via an in-place radix-2 FFT (zero padded to a power of two).
inline std::vector<double> powerSpectrum(const float* x, size_t n, size_t& fftSize) {
    fftSize = 1;
    while (fftSize < n) fftSize <<= 1;
    std::vector<std::complex<double>> a(fftSize);
    for (size_t i = 0; i < n; ++i) a[i] = x[i] * (.5 - .5 * std::cos(2. * kPi * i / (n - 1)));
    for (size_t i = 1, j = 0; i < fftSize; ++i) {
        size_t bit = fftSize >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (size_t len = 2; len <= fftSize; len <<= 1) {
        std::complex<double> w(std::cos(-2. * kPi / len), std::sin(-2. * kPi / len));
        for (size_t i = 0; i < fftSize; i += len) {
            std::complex<double> wk(1., 0.);
            for (size_t k = 0; k < len / 2; ++k) {
                std::complex<double> u = a[i + k], v = a[i + k + len / 2] * wk;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
                wk *= w;
            }
        }
    }
    std::vector<double> p(fftSize / 2);
    for (size_t i = 0; i < p.size(); ++i) p[i] = std::norm(a[i]);
    return p;
}

// Fraction of spectral energy (above 40 Hz) lying more than `guard` bins from any harmonic of
// f0, in dB relative to the total. Aliased products of the nonlinear friction land off the
// harmonic grid, so this is an upper bound on aliasing (it also counts noise and modulation).
inline double nonHarmonicEnergyDb(const float* x, size_t n, double rate, double f0, int guard = 3) {
    size_t N = 0;
    std::vector<double> p = powerSpectrum(x, n, N);
    double binHz = rate / N, total = 0., off = 0.;
    for (size_t b = (size_t)(40. / binHz); b < p.size(); ++b) {
        double hz = b * binHz;
        double k = std::round(hz / f0);
        bool nearHarmonic = k >= 1. && std::fabs(hz - k * f0) <= guard * binHz;
        total += p[b];
        if (!nearHarmonic) off += p[b];
    }
    return total > 0. ? 10. * std::log10(std::max(off, 1e-300) / total) : 0.;
}

} // namespace strings_analysis
