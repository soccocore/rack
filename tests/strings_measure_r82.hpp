#pragma once
// Measurement helpers of the R8.2 Strings diagnostics: spectra, string motion, CSV and parallel sweeps.
#include "strings_analysis.hpp"
#include "strings_voice.hpp"

#include <atomic>
#include <cstdarg>
#include <functional>
#include <mutex>
#include <thread>

namespace r82 {
using namespace strings_analysis;

struct Csv {
    FILE* f = nullptr;
    std::mutex lock;
    Csv(const std::string& path, const char* header) {
        f = std::fopen(path.c_str(), "w");
        if (f) std::fprintf(f, "%s\n", header);
        else std::printf("cannot write %s\n", path.c_str());
    }
    ~Csv() { if (f) std::fclose(f); }
    void row(const char* format, ...) {
        va_list a;
        va_start(a, format);
        if (f) { std::vfprintf(f, format, a); std::fputc('\n', f); }
        va_end(a);
    }
};

// Independent measurements on all cores. Results are stored by index, so files keep their order.
inline void parallel(int count, const std::function<void(int)>& job) {
    std::atomic<int> next{0};
    std::vector<std::thread> pool;
    const int threads = std::max(1, std::min(count, (int)std::thread::hardware_concurrency() - 2));
    for (int t = 0; t < threads; ++t)
        pool.emplace_back([&]() {
            STRINGS_FTZ();
            for (int i; (i = next.fetch_add(1)) < count;) job(i);
        });
    for (std::thread& t : pool) t.join();
}

inline double semitone(double hz, double st) { return hz * std::exp2(st / 12.); }
inline double openHz(int s) { return strings::stringSpec(s).hz; }
inline const char* stringName(int s) { return strings::stringSpec(s).name; }

// Shares are fractions of the energy between 40 Hz and 16 kHz of the recorded sound. `upper` is
// everything above the eighth partial, on or off the harmonic series; `loudness` is the A-weighted RMS.
inline double aWeight(double f) {   // power weighting, IEC 61672
    const double q = f * f, r = 12194. * 12194. * q * q / ((q + 20.6 * 20.6) * std::sqrt((q + 107.7 * 107.7) * (q + 737.9 * 737.9)) * (q + 12194. * 12194.));
    return 1.5849 * r * r;
}
struct Spectrum {
    double rms = 0., loudness = 0., centroid = 0., rolloff = 0., fundamental = 0., upper = 0., harmonic = 0., aperiodicity = 1.;
    int dominant = 0;
};
inline Spectrum spectrumOf(const float* x, size_t n, double rate, double hz) {
    Spectrum s;
    s.rms = rms(x, n);
    if (s.rms < 1e-6) return s;
    size_t N = 0;
    const std::vector<double> p = powerSpectrum(x, n, N);
    const double bin = rate / N, guard = std::max(4. * rate / n, .012 * hz);   // Hann main lobe, or 20 cents of the fundamental
    double total = 0., moment = 0., harmonic = 0., weighted = 0.;
    std::vector<double> h((size_t)(16000. / hz) + 2, 0.);
    for (size_t b = (size_t)(40. / bin); b < p.size() && b * bin < 16000.; ++b) {
        const double f = b * bin, k = std::round(f / hz);
        total += p[b];
        moment += p[b] * f;
        weighted += p[b] * aWeight(f);
        if (f > 8.5 * hz) s.upper += p[b];
        if (k >= 1. && std::fabs(f - k * hz) <= guard + .003 * k * hz) { harmonic += p[b]; h[(size_t)k] += p[b]; }
    }
    double run = 0., best = 0.;
    for (size_t b = (size_t)(40. / bin); b < p.size() && b * bin < 16000.; ++b)
        if ((run += p[b]) >= .85 * total) { s.rolloff = b * bin; break; }
    for (size_t k = 1; k < h.size(); ++k) {
        if (h[k] > best) { best = h[k]; s.dominant = (int)k; }
    }
    s.centroid = moment / total;
    s.upper /= total;
    s.loudness = s.rms * std::sqrt(weighted / total);
    s.fundamental = h[1] / total;
    s.harmonic = harmonic / total;
    // Periodicity at the nominal period, from the last quarter of a second.
    const size_t yn = std::min(n, (size_t)(rate * .25));
    s.aperiodicity = yin(x + n - yn, yn, rate, hz / 1.06, hz * 1.06, 0.).aperiodicity;
    return s;
}

// What the friction model itself counted on one string between two moments.
struct Motion { double slips, irregularity, force, distance; };
struct MotionMeter {
    std::uint64_t onsets, ticks;
    double deviation;
    int s;
    template <class V> MotionMeter(V& v, int string) : s(string) {
        const auto& o = v.ins.observation();
        onsets = o.string[s].slipOnsets; ticks = o.internalTicks; deviation = o.string[s].deviation;
    }
    template <class V> Motion read(V& v) const {
        const auto& o = v.ins.observation();
        const auto& q = o.string[s];
        const double n = double(q.slipOnsets - onsets), T = double(o.internalTicks - ticks) / std::max(1., q.loopSamples);
        return {n / std::max(1e-9, T), n > 0. ? (q.deviation - deviation) / n : 1., q.force, q.distance};
    }
};

inline double median(std::vector<double> v) {
    if (v.empty()) return 0.;
    std::sort(v.begin(), v.end());
    return v.size() % 2 ? v[v.size() / 2] : .5 * (v[v.size() / 2 - 1] + v[v.size() / 2]);
}
inline double percentile(std::vector<double> v, double q) {
    if (v.empty()) return 0.;
    std::sort(v.begin(), v.end());
    const double at = q * (v.size() - 1);
    const size_t i = (size_t)at;
    return i + 1 < v.size() ? v[i] + (at - i) * (v[i + 1] - v[i]) : v.back();
}
inline double average(const std::vector<double>& v) { double s = 0.; for (double x : v) s += x; return v.empty() ? 0. : s / v.size(); }
} // namespace r82
