// R8 diagnostic sections, included inside the anonymous namespace of strings_diagnostics.cpp
// (uses Voice, Config, parallelFor, openCsv, SlipWindow, regime, steady, Health).
//
// Analysis definitions shared by the sections below (documented in docs/Strings/R8-MATHEMATICS.md):
//  * fundamental track: the radiated output is band-passed at the nominal f0 (RBJ band-pass,
//    Q 1.5, run forward and backward so it has zero phase), upward zero crossings are located by
//    linear interpolation; the mean period over a window gives the pitch, consecutive periods
//    give the period-to-period variation (jitter). The band-pass smooths very fast period
//    changes, so jitter is a lower bound.
//  * short-window analysis: 0.1 s rectangular windows, hop 0.1 s (10 Hz envelope rate).
//    rms_db: 20 log10(rms / 1 V). centroid: power-weighted mean of the first 20 harmonic
//    amplitudes (Hann-windowed DTFT at k f0). hf_db: energy above 3 kHz relative to the total
//    (Hann FFT). h1..h8 dB: harmonic amplitudes (dB re 1 V).
//  * HNR: minus the off-harmonic energy fraction (more than 3 FFT bins from any harmonic) over 1 s
//    Hann windows, in dB.
//  * modulation spectrum: DFT of the detrended (mean and linear trend removed), Hann-windowed
//    10 Hz envelope (rms dB or centroid), 0.0167 Hz resolution, reported up to 5 Hz.

// Zero-phase band-pass at f0 and upward zero-crossing times (seconds).
// passes > 1 cascades the zero-phase band-pass (R8.1: 2 passes, so a strong second harmonic
// cannot double the crossings of low notes).
std::vector<double> crossingTimes(const float* x, size_t n, double rate, double f0, int passes = 1) {
    double w = 2. * kPi * f0 / rate, q = 1.5, alpha = std::sin(w) / (2. * q), a0 = 1. + alpha;
    double b0 = alpha / a0, b2 = -alpha / a0, a1 = -2. * std::cos(w) / a0, a2 = (1. - alpha) / a0;
    std::vector<double> y(x, x + n);
    auto run = [&](bool backward) {
        double x1 = 0., x2 = 0., y1 = 0., y2 = 0.;
        for (size_t k = 0; k < n; ++k) {
            size_t i = backward ? n - 1 - k : k;
            double in = y[i];
            double out = b0 * in + b2 * x2 - a1 * y1 - a2 * y2;
            x2 = x1; x1 = in; y2 = y1; y1 = out;
            y[i] = out;
        }
    };
    for (int p = 0; p < std::max(1, passes); ++p) { run(false); run(true); }
    std::vector<double> t;
    for (size_t i = 1; i < n; ++i)
        if (y[i - 1] < 0. && y[i] >= 0.) t.push_back((i - 1 + y[i - 1] / (y[i - 1] - y[i])) / rate);
    return t;
}

// Mean pitch (Hz) from crossings in [t0, t1); 0 if fewer than 3 crossings.
double crossingPitch(const std::vector<double>& t, double t0, double t1) {
    auto a = std::lower_bound(t.begin(), t.end(), t0), b = std::lower_bound(t.begin(), t.end(), t1);
    if (b - a < 3) return 0.;
    return (double)(b - a - 1) / (*(b - 1) - *a);
}

double dbv(double v) { return 20. * std::log10(std::max(v, 1e-9)); }

// Detrended Hann-windowed DFT power of an envelope sampled at `fs`, bins up to `fmax`.
std::vector<double> modulationSpectrum(std::vector<double> e, double fs, double fmax, double& df) {
    size_t n = e.size();
    double sx = 0., sy = 0., sxx = 0., sxy = 0.;
    for (size_t i = 0; i < n; ++i) { sx += i; sy += e[i]; sxx += double(i) * i; sxy += i * e[i]; }
    double slope = (n * sxy - sx * sy) / std::max(1e-12, n * sxx - sx * sx), icpt = (sy - slope * sx) / n;
    for (size_t i = 0; i < n; ++i) e[i] = (e[i] - icpt - slope * i) * (.5 - .5 * std::cos(2. * kPi * i / (n - 1)));
    df = fs / n;
    std::vector<double> p;
    for (size_t k = 1; k * df <= fmax; ++k) {
        double re = 0., im = 0.;
        for (size_t i = 0; i < n; ++i) { re += e[i] * std::cos(2. * kPi * k * i / n); im -= e[i] * std::sin(2. * kPi * k * i / n); }
        p.push_back((re * re + im * im) / n);
    }
    return p;
}

double autocorrelation(const std::vector<double>& e, size_t lag) {
    size_t n = e.size();
    if (lag >= n) return 0.;
    double m = 0.;
    for (double v : e) m += v;
    m /= n;
    double num = 0., den = 0.;
    for (size_t i = 0; i < n; ++i) den += (e[i] - m) * (e[i] - m);
    for (size_t i = 0; i + lag < n; ++i) num += (e[i] - m) * (e[i + lag] - m);
    return den > 0. ? num / den : 0.;
}

double stddev(const std::vector<double>& v) {
    if (v.size() < 2) return 0.;
    double m = 0., s = 0.;
    for (double x : v) m += x;
    m /= v.size();
    for (double x : v) s += (x - m) * (x - m);
    return std::sqrt(s / (v.size() - 1));
}

// 1.4826 x median absolute deviation: a standard deviation estimate insensitive to the few
// windows where a bow reversal interrupts the fundamental.
double robustSpread(const std::vector<double>& v);

double percentile(std::vector<double> v, double p) {
    if (v.empty()) return 0.;
    std::sort(v.begin(), v.end());
    return v[std::min(v.size() - 1, (size_t)(p * (v.size() - 1) + .5))];
}

double robustSpread(const std::vector<double>& v) {
    double med = percentile(v, .5);
    std::vector<double> d;
    for (double x : v) d.push_back(std::fabs(x - med));
    return 1.4826 * percentile(d, .5);
}

double hfDb(const float* x, size_t n, double rate, double cutoff) {
    size_t N = 0;
    std::vector<double> p = powerSpectrum(x, n, N);
    double total = 0., hi = 0., binHz = rate / N;
    for (size_t b = 1; b < p.size(); ++b) { total += p[b]; if (b * binHz >= cutoff) hi += p[b]; }
    return total > 0. ? 10. * std::log10(std::max(hi, 1e-300) / total) : -300.;
}

// ------------------------------------------------------------------ R8-1 sustained tones
void sustainDiagnostics() {
    const double rate = 48000., settle = 2., secs = 60.;
    const double pitches[] = {65.406, 146.83, 440.};
    const char* pitchName[] = {"C2", "D3", "A4"};
    const int nconf = kConfigCount, total = 3 * nconf * 2;
    struct Run { std::string windows, summary, mod; };
    std::vector<Run> runs(total);
    parallelFor(total, [&](int idx) {
        int ci = idx % nconf, pi = (idx / nconf) % 3, finite = idx / nconf / 3;
        double hz = pitches[pi];
        Voice v(rate, 0, ci);
        v.input.pitchHz = hz;
        v.input.gate = true;
        v.input.finiteBow = finite != 0;
        size_t n0 = (size_t)(rate * settle), n = (size_t)(rate * secs);
        std::vector<float> out(n0 + n);
        for (auto& s : out) s = v.step();
        const float* x = out.data() + n0;
        std::vector<double> t = crossingTimes(x, n, rate, hz);
        const size_t win = (size_t)(rate * .1), nw = n / win;
        std::vector<double> pc, rdb, cen, hf, hsd[8];
        char line[512];
        std::string& w = runs[idx].windows;
        for (size_t k = 0; k < nw; ++k) {
            const float* s = x + k * win;
            double f = crossingPitch(t, k * .1, (k + 1) * .1);
            double c = f > 0. ? cents(f, hz) : 0.;
            double r = dbv(rms(s, win));
            std::vector<double> a = harmonicAmplitudes(s, win, rate, f > 0. ? f : hz, 20);
            double ce = spectralCentroid(a, f > 0. ? f : hz);
            double h = hfDb(s, win, rate, 3000.);
            pc.push_back(c); rdb.push_back(r); cen.push_back(ce); hf.push_back(h);
            int len = std::snprintf(line, sizeof line, "%s,%s,%s,%.1f,%.3f,%.3f,%.1f,%.2f", configName(ci), pitchName[pi],
                                    finite ? "finite" : "infinite", k * .1, c, r, ce, h);
            for (int j = 0; j < 8; ++j) {
                double d = dbv(a[j]);
                hsd[j].push_back(d);
                len += std::snprintf(line + len, sizeof line - len, ",%.2f", d);
            }
            w += line;
            w += "\n";
        }
        // HNR over 1 s windows
        std::vector<double> hnr;
        for (size_t k = 0; k + (size_t)rate <= n; k += (size_t)rate) hnr.push_back(-nonHarmonicEnergyDb(x + k, (size_t)rate, rate, hz));
        // jitter: relative consecutive period differences (periods within 20 % of nominal)
        double jsum = 0.; int jn = 0;
        for (size_t i = 2; i < t.size(); ++i) {
            double p1 = t[i - 1] - t[i - 2], p2 = t[i] - t[i - 1], p0 = 1. / hz;
            if (std::fabs(p1 / p0 - 1.) < .2 && std::fabs(p2 / p0 - 1.) < .2) { jsum += std::fabs(p2 - p1) / p0; ++jn; }
        }
        double jitter = jn ? 100. * jsum / jn : 0.;
        double hs = 0.;
        for (int j = 0; j < 8; ++j) hs += stddev(hsd[j]);
        hs /= 8.;
        double first = 0., last = 0.;
        for (size_t k = 0; k < 100; ++k) { first += pc[k] / 100.; last += pc[nw - 100 + k] / 100.; }
        double cmean = 0.;
        for (double c : cen) cmean += c / cen.size();
        double pm = 0.;
        for (double c : pc) pm += c / pc.size();
        double df = 0.;
        std::vector<double> mr = modulationSpectrum(rdb, 10., 5., df), mc = modulationSpectrum(cen, 10., 5., df);
        auto band = [&](const std::vector<double>& p, double lo, double hi) {
            double s = 0., all = 0.;
            for (size_t k = 0; k < p.size(); ++k) { double f = (k + 1) * df; all += p[k]; if (f >= lo && f < hi) s += p[k]; }
            return all > 0. ? 100. * s / all : 0.;
        };
        auto prominence = [&](const std::vector<double>& p, double& fpk) {
            std::vector<double> sel;
            double mx = 0.; fpk = 0.;
            for (size_t k = 0; k < p.size(); ++k) {
                double f = (k + 1) * df;
                if (f < .1) continue;
                sel.push_back(p[k]);
                if (p[k] > mx) { mx = p[k]; fpk = f; }
            }
            double med = percentile(sel, .5);
            return med > 0. ? 10. * std::log10(mx / med) : 0.;
        };
        double fpr = 0., fpc = 0., pr = prominence(mr, fpr), pcn = prominence(mc, fpc);
        double hnrm = 0.;
        for (double h : hnr) hnrm += h / hnr.size();
        char s[1024];
        std::snprintf(s, sizeof s,
                      "%s,%s,%s,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.2f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.1f,%.1f,%.1f,%.3f,%.2f,%.3f,%.2f,%llu\n",
                      configName(ci), pitchName[pi], finite ? "finite" : "infinite", pm, stddev(pc), robustSpread(pc), last - first,
                      stddev(rdb), percentile(rdb, .95) - percentile(rdb, .05), 100. * stddev(cen) / cmean, stddev(hf), hs,
                      hnrm, jitter, autocorrelation(rdb, 5), autocorrelation(rdb, 10), autocorrelation(rdb, 20),
                      autocorrelation(rdb, 50), autocorrelation(rdb, 100), percentile(rdb, .5), band(mr, 0., .2),
                      band(mr, .2, 1.), band(mr, 1., 5.), fpr, pr, fpc, pcn, (unsigned long long)v.recoveries());
        runs[idx].summary = s;
        std::string& m = runs[idx].mod;
        for (size_t k = 0; k < mr.size(); ++k) {
            std::snprintf(line, sizeof line, "%s,%s,%s,%.4f,%.4g,%.4g\n", configName(ci), pitchName[pi],
                          finite ? "finite" : "infinite", (k + 1) * df, mr[k], mc[k]);
            m += line;
        }
    });
    FILE* f = openCsv("sustain_windows.csv",
        "config,note,bow,time_s,pitch_cents,rms_db,centroid_hz,hf_above_3k_db,h1_db,h2_db,h3_db,h4_db,h5_db,h6_db,h7_db,h8_db");
    FILE* s = openCsv("sustain_summary.csv",
        "config,note,bow,mean_pitch_cents,pitch_sd_cents_0p1s,pitch_robust_sd_cents_0p1s_1p4826mad,pitch_drift_last10_minus_first10_cents,rms_sd_db,"
        "rms_p95_minus_p5_db,centroid_cv_percent,hf_sd_db,mean_harmonic_sd_db_h1_8,hnr_db,jitter_percent,"
        "rms_autocorr_0p5s,rms_autocorr_1s,rms_autocorr_2s,rms_autocorr_5s,rms_autocorr_10s,median_rms_db,"
        "rms_mod_power_pct_below_0p2hz,rms_mod_power_pct_0p2_1hz,rms_mod_power_pct_1_5hz,rms_mod_peak_hz,"
        "rms_mod_peak_prominence_db,centroid_mod_peak_hz,centroid_mod_peak_prominence_db,recoveries");
    FILE* m = openCsv("sustain_modulation_spectrum.csv", "config,note,bow,mod_hz,rms_db_power,centroid_power");
    for (auto& r : runs) { std::fputs(r.windows.c_str(), f); std::fputs(r.summary.c_str(), s); std::fputs(r.mod.c_str(), m); }
    std::fclose(f); std::fclose(s); std::fclose(m);
    std::printf("sustain: %d sixty-second notes\n", total);
}

// ------------------------------------------------------------------ R8-2 tuning (mechanical / humanized / extreme)
void tuningDiagnostics() {
    const double rate = 48000.;
    std::vector<PitchCase> cases;
    for (int m = 36; m <= 84; ++m) cases.push_back({noteHz(m), noteName(m), "chromatic"});
    for (double b : {65.406, 130.813, 261.626, 523.251})
        for (int h = 8; h <= 15; ++h) {
            char l[32];
            std::snprintf(l, sizeof l, "%d/8 x %.2f", h, b);
            cases.push_back({b * h / 8., l, "otonal"});
        }
    struct Variant { const char* name; int config; std::uint64_t seed; bool finite; };
    const Variant variants[] = {
        {"R7_reference", kR7, 1, false},     {"current_mechanical_h0", kMechanical, 1, false},
        {"current_h50_seed1", kCombined, 1, false}, {"current_h50_seed2", kCombined, 2, false},
        {"current_h50_seed3", kCombined, 3, false}, {"current_h100", kExaggerated, 1, false},
        {"current_h50_finite_bow", kCombined, 1, true}};
    const int nv = 7, nc = (int)cases.size();
    struct Row { double err, sd, slips, conf; bool stable; };
    std::vector<Row> rows(nv * nc);
    parallelFor(nv * nc, [&](int idx) {
        const Variant& va = variants[idx / nc];
        const PitchCase& pc = cases[idx % nc];
        Voice v(rate, 0, va.config);
        // independent random draws per note (a shared seed would correlate all notes and turn one
        // slow excursion into an apparent systematic offset)
        v.performer.seed(va.seed * 7919u + (std::uint64_t)(idx % nc) + 1u);
        v.performer.reset();
        v.input.pitchHz = pc.hz;
        v.input.gate = true;
        v.input.finiteBow = va.finite;
        double pre = 1.5 + std::max(0., 1.5 * 65.4 / pc.hz), len = 3.;
        size_t n0 = (size_t)(rate * pre), n = (size_t)(rate * len);
        std::vector<float> out(n0 + n);
        SlipWindow sw;
        for (size_t i = 0; i < out.size(); ++i) {
            out[i] = v.step();
            if (i + 1 == n0) { sw.slips = v.slipOnsets(); sw.ticks = v.internalTicks(); }
        }
        double periods = (v.internalTicks() - sw.ticks) / std::max(1., v.loopSamples());
        Row& r = rows[idx];
        r.slips = periods > 0. ? (v.slipOnsets() - sw.slips) / periods : 0.;
        PitchMeasurement m = measurePitch(out.data() + n0, n, rate, pc.hz);
        r.err = m.errorCents; r.conf = m.confidence; r.stable = m.stable || (m.confidence > .8 && std::fabs(m.errorCents) < 50.);
        std::vector<double> t = crossingTimes(out.data() + n0, n, rate, pc.hz);
        std::vector<double> w;
        for (double a = 0.; a + .25 <= len; a += .25) { double f = crossingPitch(t, a, a + .25); if (f > 0.) w.push_back(cents(f, pc.hz)); }
        r.sd = stddev(w);
    });
    FILE* f = openCsv("tuning_report.csv",
        "variant,group,label,requested_hz,error_cents_3s,pitch_sd_cents_0p25s,slips_per_period,periodicity,stable");
    FILE* s = openCsv("tuning_summary.csv",
        "variant,scope,cases,stable,mean_error_cents,mean_abs_error_cents,max_abs_error_cents,mean_pitch_sd_cents,"
        "within_1_cent,within_3_cents");
    for (int vi = 0; vi < nv; ++vi) {
        for (int c = 0; c < nc; ++c) {
            const Row& r = rows[vi * nc + c];
            std::fprintf(f, "%s,%s,%s,%.4f,%.3f,%.3f,%.3f,%.3f,%d\n", variants[vi].name, cases[c].group.c_str(),
                         cases[c].label.c_str(), cases[c].hz, r.err, r.sd, r.slips, r.conf, r.stable ? 1 : 0);
        }
        int count = 0, stable = 0, w1 = 0, w3 = 0;
        double sum = 0., sa = 0., mx = 0., sd = 0.;
        for (int c = 0; c < nc; ++c) {
            const Row& r = rows[vi * nc + c];
            if (cases[c].hz < 65. || cases[c].hz > 1050.) continue;
            ++count;
            if (!r.stable) continue;
            ++stable;
            sum += r.err; sa += std::fabs(r.err); mx = std::max(mx, std::fabs(r.err)); sd += r.sd;
            if (std::fabs(r.err) < 1.) ++w1;
            if (std::fabs(r.err) < 3.) ++w3;
        }
        double n = std::max(1, stable);
        std::fprintf(s, "%s,nominal C2-C6 (chromatic+otonal),%d,%d,%.3f,%.3f,%.3f,%.3f,%d,%d\n", variants[vi].name, count,
                     stable, sum / n, sa / n, mx, sd / n, w1, w3);
    }
    std::fclose(f);
    std::fclose(s);

    // Long-term drift: 120 s infinite-bow notes, pitch per 5 s window.
    const double dp[] = {98., 146.83, 220.};
    const int dv[] = {kMechanical, kCombined, kExaggerated};
    std::vector<std::string> lines(9);
    parallelFor(9, [&](int idx) {
        double hz = dp[idx % 3];
        int cfg = dv[idx / 3];
        Voice v(rate, 0, cfg);
        v.input.pitchHz = hz;
        v.input.gate = true;
        size_t n = (size_t)(rate * 122.);
        std::vector<float> out(n);
        for (auto& x : out) x = v.step();
        std::vector<double> t = crossingTimes(out.data(), n, rate, hz);
        std::vector<double> w;
        for (double a = 2.; a + 5. <= 122.; a += 5.) w.push_back(cents(crossingPitch(t, a, a + 5.), hz));
        double sx = 0., sy = 0., sxx = 0., sxy = 0.;
        for (size_t i = 0; i < w.size(); ++i) { sx += i; sy += w[i]; sxx += double(i) * i; sxy += i * w[i]; }
        double nn = (double)w.size(), slope = (nn * sxy - sx * sy) / (nn * sxx - sx * sx);
        double lo = *std::min_element(w.begin(), w.end()), hi = *std::max_element(w.begin(), w.end());
        char b[256];
        std::snprintf(b, sizeof b, "%s,%.2f,%.3f,%.3f,%.3f,%.4f\n", configName(cfg), hz, sy / nn, stddev(w), hi - lo,
                      slope / 5. * 60.);
        lines[idx] = b;
    });
    FILE* d = openCsv("tuning_drift.csv",
        "config,pitch_hz,mean_cents,sd_of_5s_means_cents,range_of_5s_means_cents,trend_cents_per_minute");
    for (auto& l : lines) std::fputs(l.c_str(), d);
    std::fclose(d);
    std::printf("tuning: %d notes x %d variants + drift\n", nc, nv);
}

// ------------------------------------------------------------------ R8-3 gestures and reversals
void gestureDiagnostics() {
    const double rate = 48000.;
    struct Scenario { const char* name; double seconds; bool finite; std::function<void(double, Voice&)> control; };
    std::vector<Scenario> sc;
    sc.push_back({"finite_bow_A2_h50", 30., true, [](double t, Voice& v) { v.input.pitchHz = 110.; v.input.gate = t < 29.; }});
    sc.push_back({"finite_bow_A2_h0", 30., true, [](double t, Voice& v) { v.input.humanization = 0.; v.input.pitchHz = 110.; v.input.gate = t < 29.; }});
    sc.push_back({"legato_phrase_D3", 12., true, [](double t, Voice& v) {
        const int h[] = {8, 9, 10, 12, 11, 10, 9, 8};
        v.input.pitchHz = 146.83 * h[(int)(t / .5) % 8] / 8.; v.input.gate = t < 11.; }});
    sc.push_back({"attacks_D3", 9., false, [](double t, Voice& v) { v.input.pitchHz = 146.83; v.input.gate = std::fmod(t, 1.5) < 1.1; }});
    std::vector<std::string> text(sc.size());
    parallelFor((int)sc.size(), [&](int i) {
        Voice v(rate);
        v.input.finiteBow = sc[i].finite;
        size_t n = (size_t)(rate * sc[i].seconds);
        std::vector<float> out(n);
        std::uint64_t slips0 = 0;
        std::string& s = text[i];
        char line[640];
        for (size_t k = 0; k < n; ++k) {
            double t = k / rate;
            sc[i].control(t, v);
            out[k] = v.step();
            if ((k + 1) % 240 == 0) {   // 5 ms rows
                const Observation& o = v.instrument.observation();
                const PerformerTrace& tr = v.performer.trace();
                size_t w = 2880;
                double r = k + 1 >= w ? rms(out.data() + k + 1 - w, w) : 0.;
                double pitch = 0.;
                if (k + 1 >= w && (k + 1) % 960 == 0 && r > .01) {
                    double f = refinePitch(out.data() + k + 1 - w, w, rate, v.input.pitchHz, 4);
                    pitch = cents(f, v.input.pitchHz);
                }
                std::snprintf(line, sizeof line,
                              "%s,%.3f,%d,%.3f,%.4f,%.4f,%.4f,%.4f,%.5f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.3f,%.2f,%d,%d,%llu,%.4f,%.2f\n",
                              sc[i].name, t, v.input.gate ? 1 : 0, v.input.pitchHz, v.performer.automaticForce(), v.last.force,
                              v.performer.automaticVelocity(), v.last.velocity, v.last.beta, v.performer.travel, tr.motorForce,
                              tr.motorSpeed, tr.motorPosition, tr.slowForce, tr.slowSpeed, tr.slowPosition, tr.lever, tr.kappa,
                              tr.acceleration, v.performer.reversing ? 1 : 0, o.contactsSticking,
                              (unsigned long long)(o.slipOnsets - slips0), r, pitch);
                slips0 = o.slipOnsets;
                s += line;
            }
        }
    });
    FILE* f = openCsv("gesture_trace.csv",
        "scenario,time_s,gate,pitch_hz,auto_force_n,final_force_n,auto_velocity_mps,final_velocity_mps,beta,"
        "bow_travel_m,motor_force_log,motor_speed_log,motor_position_v,slow_force_log,slow_speed_log,slow_position_v,"
        "lever_factor,kappa,auto_acceleration_mps2,reversing,contacts_sticking,slips_in_5ms,rms_60ms_v,"
        "pitch_cents_60ms_every_20ms");
    for (auto& s : text) std::fputs(s.c_str(), f);
    std::fclose(f);

    // Reversal anatomy: R7 vs R8 (finite bow), A2 and D3, 40 s each.
    const int cfgs[] = {kR7, kMechanical, kCombined, kExaggerated};
    const double rp[] = {110., 146.83};
    std::vector<std::string> rev(8);
    parallelFor(8, [&](int idx) {
        int cfg = cfgs[idx % 4];
        double hz = rp[idx / 4];
        Voice v(rate, 0, cfg);
        v.input.pitchHz = hz;
        v.input.gate = true;
        v.input.finiteBow = true;
        size_t n = (size_t)(rate * 40.);
        std::vector<float> out(n);
        std::vector<double> vel(n);
        std::vector<double> slipT;
        std::uint64_t prev = 0;
        for (size_t k = 0; k < n; ++k) {
            out[k] = v.step();
            vel[k] = v.last.velocity;
            std::uint64_t s = v.slipOnsets();
            if (s != prev) slipT.push_back(k / rate);
            prev = s;
        }
        const double period = 1. / hz;
        std::string& s = rev[idx];
        int count = 0;
        for (size_t k = (size_t)(rate * 1.); k + (size_t)(rate * .5) < n; ++k) {
            if (!((vel[k - 1] > 0.) != (vel[k] > 0.))) continue;
            size_t a = k - (size_t)(rate * .3), b = k + (size_t)(rate * .3);
            // acceleration smoothed over 2 ms
            const int sm = 96;
            std::vector<double> acc;
            for (size_t j = a; j + sm < b; j += 24) acc.push_back(std::fabs(vel[j + sm] - vel[j]) * rate / sm);
            double amax = 0.; size_t imax = 0;
            for (size_t j = 0; j < acc.size(); ++j) if (acc[j] > amax) { amax = acc[j]; imax = j; }
            int peaks = 0;
            for (size_t j = 1; j + 1 < acc.size(); ++j)
                if (acc[j] > .5 * amax && acc[j] >= acc[j - 1] && acc[j] > acc[j + 1]) {
                    ++peaks;
                    while (j + 1 < acc.size() && acc[j + 1] > .5 * amax) ++j;   // one peak per excursion above 50 %
                }
            double tPeak = (a + imax * 24 + sm / 2. - k) / rate * 1000.;
            double v0 = std::fabs(vel[a]);
            size_t lo = k, hi = k;
            while (lo > a && std::fabs(vel[lo]) < .5 * v0) --lo;
            while (hi < b && std::fabs(vel[hi]) < .5 * v0) ++hi;
            double before = rms(out.data() + k - (size_t)(rate * .5), (size_t)(rate * .2));
            double dip = 1e9;
            for (size_t j = k - (size_t)(rate * .15); j < k + (size_t)(rate * .15); j += 240) dip = std::min(dip, rms(out.data() + j, 480));
            // time after the velocity zero crossing until 10 consecutive slip intervals within 3 % of the period
            double tz = k / rate, regular = -1.;
            auto it = std::lower_bound(slipT.begin(), slipT.end(), tz);
            for (; it + 10 < slipT.end() && *it < tz + .5; ++it) {
                bool ok = true;
                for (int j = 0; j < 10 && ok; ++j) ok = std::fabs(*(it + j + 1) - *(it + j) - period) < .03 * period + 1. / rate;
                if (ok) { regular = (*it - tz) * 1000.; break; }
            }
            char line[256];
            std::snprintf(line, sizeof line, "%s,%.2f,%d,%.3f,%.3f,%.2f,%d,%.1f,%.2f,%.1f\n", configName(cfg), hz, count, tz,
                          amax, tPeak, peaks, (hi - lo) / rate * 1000., dbv(dip) - dbv(before), regular);
            s += line;
            ++count;
            k += (size_t)(rate * .3);
        }
    });
    FILE* r = openCsv("reversals.csv",
        "config,pitch_hz,index,time_s,peak_acceleration_mps2,peak_time_re_zero_ms,acceleration_peaks_over_50pct,"
        "below_half_speed_ms,rms_dip_db,helmholtz_regained_after_ms");
    for (auto& s : rev) std::fputs(s.c_str(), r);
    std::fclose(r);
    std::printf("gesture traces and reversal anatomy written\n");
}

// ------------------------------------------------------------------ R8-4 rosin and bow width
void rosinDiagnostics() {
    const double rate = 48000.;
    const double rosins[] = {0., .25, .5, .75, 1.};
    const double widths[] = {0., .25, .5, .75, 1.};
    const double pitches[] = {65.406, 146.83, 440.};
    // (a) steady tones at the automatic operating point (Humanization 0)
    const int na = 5 * 5 * 3;
    std::vector<std::string> la(na);
    parallelFor(na, [&](int i) {
        double ro = rosins[i % 5], wi = widths[(i / 5) % 5], hz = pitches[i / 25];
        Voice v(rate, 0, kMechanical);
        v.construction.rosin = ro;
        v.construction.bowWidth = wi;
        v.input.pitchHz = hz;
        v.input.gate = true;
        size_t n0 = (size_t)(rate * 1.5), n = (size_t)(rate * 1.);
        std::vector<float> out(n0 + n);
        SlipWindow sw;
        std::uint64_t d0 = 0, c0 = 0;
        for (size_t k = 0; k < out.size(); ++k) {
            out[k] = v.step();
            if (k + 1 == n0) { sw.start(v.instrument.observation()); d0 = v.instrument.observation().differentialTicks; c0 = v.instrument.observation().contactTicks; }
        }
        const Observation& o = v.instrument.observation();
        const float* x = out.data() + n0;
        PitchMeasurement m = measurePitch(x, n, rate, hz);
        double f0 = m.measured > 0. && std::fabs(m.errorCents) < 100. ? m.measured : hz;
        std::vector<double> a = harmonicAmplitudes(x, n, rate, f0, 20);
        double diff = o.contactTicks > c0 ? double(o.differentialTicks - d0) / (o.contactTicks - c0) : 0.;
        char line[320];
        std::snprintf(line, sizeof line, "%.2f,%.2f,%.1f,%.2f,%.4f,%.4f,%.3f,%.3f,%.3f,%.2f,%.2f,%s\n", ro, wi,
                      16. * wi, hz, m.rmsV, sw.rate(o), 100. * diff, m.errorCents, spectralCentroid(a, f0) / f0,
                      -nonHarmonicEnergyDb(x, n, rate, f0), hfDb(x, n, rate, 3000.),
                      regime(sw.rate(o), m.confidence, m.rmsV, m.drift));
        la[i] = line;
    });
    FILE* f = openCsv("rosin_width_steady.csv",
        "rosin,width,width_mm,pitch_hz,rms_v,slips_per_period,differential_slip_percent_of_contact_time,pitch_error_cents,"
        "centroid_over_f0,hnr_db,hf_above_3k_db,regime");
    for (auto& l : la) std::fputs(l.c_str(), f);
    std::fclose(f);

    // (b) force window: Helmholtz range of the force intervention around the automatic point
    const int nf = 25;
    const double ws[] = {0., .5, 1.};
    const double fp[] = {98., 220., 440.};
    const int nb = 5 * 3 * 3 * nf;
    std::vector<double> regimeOk(nb);
    parallelFor(nb, [&](int i) {
        int fi = i % nf, ri = (i / nf) % 5, wi = (i / nf / 5) % 3, pi = i / nf / 15;
        Voice v(rate, 0, kMechanical);
        v.construction.rosin = rosins[ri];
        v.construction.bowWidth = ws[wi];
        v.input.pitchHz = fp[pi];
        v.input.gate = true;
        v.input.force.intervention = -1.5 + 3. * fi / (nf - 1);
        size_t n0 = (size_t)(rate * 1.2), n = (size_t)(rate * .6);
        std::vector<float> out(n0 + n);
        SlipWindow sw;
        for (size_t k = 0; k < out.size(); ++k) { out[k] = v.step(); if (k + 1 == n0) sw.start(v.instrument.observation()); }
        PitchMeasurement m = measurePitch(out.data() + n0, n, rate, fp[pi]);
        regimeOk[i] = std::string(regime(sw.rate(v.instrument.observation()), m.confidence, m.rmsV, m.drift)) == "helmholtz" ? 1. : 0.;
    });
    FILE* g = openCsv("rosin_width_force_window.csv",
        "rosin,width,pitch_hz,helmholtz_min_force_multiplier,helmholtz_max_force_multiplier,window_octaves,default_inside");
    for (int pi = 0; pi < 3; ++pi)
        for (int wi = 0; wi < 3; ++wi)
            for (int ri = 0; ri < 5; ++ri) {
                int base = ((pi * 3 + wi) * 5 + ri) * nf, mid = nf / 2;
                int lo = mid, hi = mid;
                bool inside = regimeOk[base + mid] > 0.;
                if (inside) {
                    while (lo > 0 && regimeOk[base + lo - 1] > 0.) --lo;
                    while (hi < nf - 1 && regimeOk[base + hi + 1] > 0.) ++hi;
                }
                auto mult = [&](int k) { return std::pow(2., 2. * (-1.5 + 3. * k / (nf - 1))); };
                std::fprintf(g, "%.2f,%.2f,%.1f,%.3f,%.3f,%.2f,%d\n", rosins[ri], ws[wi], fp[pi], inside ? mult(lo) : 0.,
                             inside ? mult(hi) : 0., inside ? std::log2(mult(hi) / mult(lo)) : 0., inside ? 1 : 0);
            }
    std::fclose(g);

    // (c) Guettler attack reliability vs rosin and width (D3, beta 0.1)
    const int gf = 8, ga = 8, ng = 5 * 3 * gf * ga;
    std::vector<int> perfect(ng), failed(ng);
    parallelFor(ng, [&](int i) {
        int ai = i % ga, fi = (i / ga) % gf, wi = (i / ga / gf) % 3, ri = i / ga / gf / 3;
        double F = .05 * std::pow(6. / .05, fi / double(gf - 1)), A = .2 * std::pow(100., ai / double(ga - 1));
        Instrument ins;
        ins.setSampleRate(rate);
        Construction c;
        c.rosin = rosins[ri];
        c.bowWidth = ws[wi];
        std::vector<double> slipT;
        std::uint64_t prev = 0;
        for (int k = 0; k < (int)(rate * .6); ++k) {
            double t = k / rate;
            Gesture gs;
            gs.force = F; gs.velocity = std::min(.15, A * t); gs.beta = .1;
            ins.process(146.83, gs, c);
            std::uint64_t s = ins.observation().slipOnsets;
            for (std::uint64_t j = prev; j < s; ++j) slipT.push_back(t);
            prev = s;
        }
        double period = 1. / 146.83;
        failed[i] = 1; perfect[i] = 0;
        for (size_t k = 0; k + 10 < slipT.size(); ++k) {
            bool ok = true;
            for (size_t j = k; j < k + 10 && ok; ++j) ok = std::fabs(slipT[j + 1] - slipT[j] - period) < .03 * period + 1. / rate;
            if (ok) { failed[i] = 0; perfect[i] = std::round((slipT[k] - slipT[0]) / period) == 0. ? 1 : 0; break; }
        }
    });
    FILE* h = openCsv("rosin_width_guettler.csv", "rosin,width,attacks,perfect_attacks,failed_attacks,perfect_percent");
    for (int ri = 0; ri < 5; ++ri)
        for (int wi = 0; wi < 3; ++wi) {
            int p = 0, fl = 0;
            for (int k = 0; k < gf * ga; ++k) { p += perfect[(ri * 3 + wi) * gf * ga + k]; fl += failed[(ri * 3 + wi) * gf * ga + k]; }
            std::fprintf(h, "%.2f,%.2f,%d,%d,%d,%.1f\n", rosins[ri], ws[wi], gf * ga, p, fl, 100. * p / (gf * ga));
        }
    std::fclose(h);

    // (d) automatic (performer) attacks: time until 10 regular slip intervals, Rosin x Attack
    // character x pitch, Humanization 0; plus the frozen R7 performer at each pitch.
    const double ch[] = {0., .25, .5, .75, 1.};
    const double ap[] = {65.406, 146.83, 440.};
    const int nd = 5 * 5 * 3 + 3;
    std::vector<std::string> ld(nd);
    parallelFor(nd, [&](int i) {
        bool r7 = i >= 75;
        double hz = r7 ? ap[i - 75] : ap[i / 25], ro = r7 ? .5 : rosins[i % 5], c = r7 ? -1. : ch[(i / 5) % 5];
        double settleSum = 0., worst = 0.;
        int ok = 0, fails = 0;
        // four consecutive strokes (1 s on, 0.3 s off; alternating bow direction)
        Voice v(rate, 0, r7 ? kR7 : kMechanical);
        v.construction.rosin = ro;
        if (!r7) v.performer.tuning.attackCharacter = c;
        v.input.pitchHz = hz;
        std::vector<double> slipT;
        std::uint64_t prev = 0;
        size_t n = (size_t)(rate * 1.3 * 4);
        for (size_t k = 0; k < n; ++k) {
            double t = k / rate;
            v.input.gate = std::fmod(t, 1.3) < 1.;
            v.step();
            std::uint64_t s = v.slipOnsets();
            if (s != prev) slipT.push_back(t);
            prev = s;
        }
        const double period = 1. / hz;
        for (int rep = 0; rep < 4; ++rep) {
            double start = 1.3 * rep, settle = -1.;
            auto it = std::lower_bound(slipT.begin(), slipT.end(), start);
            for (; it + 10 < slipT.end() && *it < start + 1.; ++it) {
                bool good = true;
                for (int j = 0; j < 10 && good; ++j) good = std::fabs(*(it + j + 1) - *(it + j) - period) < .03 * period + 1. / rate;
                if (good) { settle = (*it - start) * 1000.; break; }
            }
            if (settle >= 0. && settle < 250.) { ++ok; settleSum += settle; worst = std::max(worst, settle); }
            else ++fails;
        }
        char line[200];
        std::snprintf(line, sizeof line, "%s,%.2f,%.2f,%.2f,%d,%d,%.1f,%.1f\n", r7 ? "R7_performer" : "R8_performer", ro,
                      c, hz, ok, fails, ok ? settleSum / ok : -1., ok ? worst : -1.);
        ld[i] = line;
    });
    FILE* d = openCsv("automatic_attacks.csv",
        "performer,rosin,attack_character,pitch_hz,helmholtz_within_250ms,not_within_250ms,mean_settle_ms,worst_settle_ms");
    for (auto& l : ld) std::fputs(l.c_str(), d);
    std::fclose(d);
    std::printf("rosin and width maps written\n");
}

// ------------------------------------------------------------------ R8-5 body coupling
void couplingDiagnostics() {
    const double rate = 48000.;
    // Static tables: radiation modes and bridge mobility modes (size 0.5).
    {
        FILE* f = openCsv("body_modes.csv", "kind,index,hz_at_size_1,q,gain_db_or_mass_kg,peak_mobility_m_per_ns_at_coupling_0p3");
        const BodyMode* bm = nullptr;
        int nb = cellobodyModes(&bm);
        for (int i = 0; i < nb; ++i) std::fprintf(f, "radiation,%d,%.1f,%.1f,%.1f,\n", i, bm[i].hz, bm[i].q, bm[i].gainDb);
        const MobilityMode* mm = nullptr;
        int nm = bridgeMobilityModes(&mm);
        Construction c;
        double scale = constructionPhysics(c).mobilityScale;
        for (int i = 0; i < nm; ++i)
            std::fprintf(f, "mobility,%d,%.1f,%.1f,%.2f,%.4f\n", i, mm[i].hz, mm[i].q, mm[i].massKg,
                         scale * mm[i].q / (mm[i].massKg * 2. * kPi * mm[i].hz));
        std::fclose(f);
    }
    // (a) decay and free pitch across pitch, (d) bridge power during sustain
    const double couplings[] = {-1., .3, .6, 1.};   // -1: R7 one-way body (coupling feature off)
    const int nc = 25, na = nc * 4;
    std::vector<std::string> la(na);
    parallelFor(na, [&](int i) {
        int pi = i % nc, ci = i / nc;
        double hz = 65.406 * std::pow(2., pi / 12.);
        Voice v(rate, 0, kMechanical);
        if (couplings[ci] < 0.) v.instrument.features.bodyCoupling = false;
        else v.construction.coupling = couplings[ci];
        v.input.pitchHz = hz;
        size_t on = (size_t)(rate * 1.5), n = on + (size_t)(rate * 4.);
        std::vector<float> out(n);
        double power = 0.;
        size_t pc = 0;
        for (size_t k = 0; k < n; ++k) {
            v.input.gate = k < on;
            out[k] = v.step();
            if (k > on / 2 && k < on) { power += v.instrument.observation().bridgeForce * v.instrument.observation().bridgeVelocity; ++pc; }
        }
        // decay: slope of the 50 ms rms envelope (dB) between 0.1 s after release and -40 dB or 3 s
        std::vector<double> tt, dd;
        double ref = 0.;
        for (size_t k = on + (size_t)(rate * .1); k + 2400 < n; k += 2400) {
            double d = dbv(rms(out.data() + k, 2400));
            if (tt.empty()) ref = d;
            if (d < ref - 40.) break;
            tt.push_back((k - on) / rate); dd.push_back(d);
        }
        double sx = 0., sy = 0., sxx = 0., sxy = 0., nn = (double)tt.size();
        for (size_t j = 0; j < tt.size(); ++j) { sx += tt[j]; sy += dd[j]; sxx += tt[j] * tt[j]; sxy += tt[j] * dd[j]; }
        double slope = nn > 2 ? (nn * sxy - sx * sy) / (nn * sxx - sx * sx) : 0.;
        size_t ds = on + (size_t)(rate * .15), dn = (size_t)(rate * std::min(1., std::max(.4, 40. / hz)));
        double fd = refinePitch(out.data() + ds, dn, rate, hz, 1);
        PitchMeasurement bowed = measurePitch(out.data() + on - (size_t)(rate * .6), (size_t)(rate * .6), rate, hz);
        char line[256];
        std::snprintf(line, sizeof line, "%s,%.2f,%s,%.3f,%.3f,%.3f,%.4g\n",
                      couplings[ci] < 0. ? "R7_one_way" : (couplings[ci] == .3 ? "coupled_0.3_default" : (couplings[ci] == .6 ? "coupled_0.6" : "coupled_1.0")),
                      hz, noteName(36 + pi), slope < 0. ? -60. / slope : -1., cents(fd, hz), bowed.errorCents, pc ? power / pc : 0.);
        la[i] = line;
    });
    FILE* f = openCsv("coupling_decay.csv",
        "body,pitch_hz,note,t60_s_after_release,free_decay_pitch_cents,bowed_pitch_cents,mean_bridge_power_w");
    for (auto& l : la) std::fputs(l.c_str(), f);
    std::fclose(f);

    // (b) pitch pulling and wolf search between 150 and 240 Hz (quarter tones)
    const double pc[] = {0., .3, .6, 1.};
    const double res[] = {.5, 1.};
    const int nq = 33, nb = nq * 4 * 2;
    std::vector<std::string> lb(nb);
    parallelFor(nb, [&](int i) {
        int qi = i % nq, ci = (i / nq) % 4, ri = i / nq / 4;
        double hz = 150. * std::pow(2., qi / 24.);
        Voice v(rate, 0, kMechanical);
        v.construction.coupling = pc[ci];
        v.construction.bodyResonance = res[ri];
        v.input.pitchHz = hz;
        v.input.gate = true;
        size_t n0 = (size_t)(rate * 1.5), n = (size_t)(rate * 1.);
        std::vector<float> out(n0 + n);
        SlipWindow sw;
        for (size_t k = 0; k < out.size(); ++k) { out[k] = v.step(); if (k + 1 == n0) sw.start(v.instrument.observation()); }
        PitchMeasurement m = measurePitch(out.data() + n0, n, rate, hz);
        double sl = sw.rate(v.instrument.observation());
        // envelope beating: sd of 20 ms rms in dB (wolf tones beat)
        std::vector<double> e;
        for (size_t k = n0; k + 960 <= out.size(); k += 960) e.push_back(dbv(rms(out.data() + k, 960)));
        char line[256];
        std::snprintf(line, sizeof line, "%.2f,%.2f,%.3f,%.4f,%.3f,%.3f,%.4f,%.3f,%s\n", pc[ci], res[ri], hz, m.rmsV, sl,
                      m.errorCents, m.confidence, stddev(e), regime(sl, m.confidence, m.rmsV, m.drift));
        lb[i] = line;
    });
    FILE* g = openCsv("coupling_pulling.csv",
        "coupling,body_resonance,pitch_hz,rms_v,slips_per_period,pitch_error_cents,periodicity,envelope_sd_db_20ms,regime");
    for (auto& l : lb) std::fputs(l.c_str(), g);
    std::fclose(g);

    // (c) self-excitation after release
    FILE* h = openCsv("coupling_self_excitation.csv",
        "coupling,body_resonance,body_size,pitch_hz,peak_rms_v,final_rms_v,max_rise_db_between_0p5s_blocks,result");
    std::vector<std::string> lc(2 * 2 * 3 * 2);
    parallelFor((int)lc.size(), [&](int i) {
        double cp = i % 2 ? 1. : .3, rs = (i / 2) % 2 ? 1. : .5, sz = ((i / 4) % 3) * .5, hz = (i / 12) ? 174. : 110.;
        Voice v(rate, 0, kMechanical);
        v.construction.coupling = cp;
        v.construction.bodyResonance = rs;
        v.construction.bodySize = sz;
        v.input.pitchHz = hz;
        size_t on = (size_t)(rate * 1.), n = on + (size_t)(rate * 15.);
        std::vector<float> out(n);
        for (size_t k = 0; k < n; ++k) { v.input.gate = k < on; out[k] = v.step(); }
        double peakR = rms(out.data() + on - 24000, 24000), last = rms(out.data() + n - 24000, 24000), rise = -1e9, prev = 1e9;
        for (size_t k = on + 24000; k + 24000 <= n; k += 24000) {
            double d = dbv(rms(out.data() + k, 24000));
            if (d > -150.) rise = std::max(rise, d - prev);
            prev = d;
        }
        bool pass = last < 1e-3 * peakR && rise < 1.;
        char line[200];
        std::snprintf(line, sizeof line, "%.1f,%.1f,%.1f,%.0f,%.4f,%.3g,%.2f,%s\n", cp, rs, sz, hz, peakR, last, rise,
                      pass ? "pass" : "FAIL");
        lc[i] = line;
    });
    for (auto& l : lc) std::fputs(l.c_str(), h);
    std::fclose(h);
    std::printf("coupling: decay, pulling, self-excitation written\n");
}

// ------------------------------------------------------------------ R8-6 transitions
void transitionDiagnostics() {
    const double rate = 48000., D3 = 146.83;
    struct Tr { std::string name; double from, to, glide; bool gateGap; bool finite; double at; };
    std::vector<Tr> trs;
    for (int st : {1, 4, 7, 12}) {
        trs.push_back({"up_" + std::to_string(st), D3, D3 * std::pow(2., st / 12.), 0., false, false, 1.5});
        trs.push_back({"down_" + std::to_string(st), D3, D3 * std::pow(2., -st / 12.), 0., false, false, 1.5});
    }
    trs.push_back({"repeated_note_60ms_gap", D3, D3, 0., true, false, 1.5});
    trs.push_back({"slow_glide_octave_4s", D3, 2. * D3, 4., false, false, 1.5});
    trs.push_back({"fast_glide_octave_100ms", D3, 2. * D3, .1, false, false, 1.5});
    trs.push_back({"microtonal_drift_50c_3s", D3, D3 * std::pow(2., 50. / 1200.), 3., false, false, 1.5});
    trs.push_back({"glide_across_reversal", D3, D3 * 1.5, 1.5, false, true, 1.4});   // first reversal near 2 s
    const int cfgs[] = {kR7, kFingers, kCombined, kMechanical};
    const int nt = (int)trs.size(), total = nt * 4;
    std::vector<std::string> lines(total);
    parallelFor(total, [&](int i) {
        const Tr& tr = trs[i % nt];
        int cfg = cfgs[i / nt];
        Voice v(rate, 0, cfg);
        v.input.finiteBow = tr.finite;
        double end = tr.at + std::max(tr.glide, 0.) + 1.5;
        size_t n = (size_t)(rate * end);
        std::vector<float> out(n);
        std::vector<double> slipT, req(n);
        std::uint64_t prev = 0;
        for (size_t k = 0; k < n; ++k) {
            double t = k / rate;
            double hz = tr.from;
            if (t >= tr.at) {
                if (tr.glide > 0.) hz = tr.from * std::pow(tr.to / tr.from, std::min(1., (t - tr.at) / tr.glide));
                else hz = tr.to;
            }
            v.input.pitchHz = hz;
            v.input.gate = !(tr.gateGap && t >= tr.at - .06 && t < tr.at);
            req[k] = hz;
            out[k] = v.step();
            std::uint64_t s = v.slipOnsets();
            if (s != prev) slipT.push_back(t);
            prev = s;
        }
        double tEnd = tr.at + tr.glide;   // target reached
        double period = 1. / tr.to;
        // Helmholtz regained: 10 consecutive slip intervals within 3 % of the target period
        double helm = -1.;
        auto it = std::lower_bound(slipT.begin(), slipT.end(), tEnd);
        for (; it + 10 < slipT.end(); ++it) {
            bool ok = true;
            for (int j = 0; j < 10 && ok; ++j) ok = std::fabs(*(it + j + 1) - *(it + j) - period) < .03 * period + 1. / rate;
            if (ok) { helm = (*it - tEnd) * 1000.; break; }
        }
        // pitch track: 40 ms windows, 10 ms hop, refined near the requested pitch
        const size_t w = 1920, hop = 480;
        double settle = -1., inside = 0., trackSum = 0., trackMax = 0.;
        int trackN = 0;
        for (size_t k = (size_t)(rate * (tr.at - .1)); k + w < n; k += hop) {
            double tc = (k + w / 2.) / rate, target = req[k + w / 2];
            if (rms(out.data() + k, w) < .01) continue;
            double f = refinePitch(out.data() + k, w, rate, target, 4);
            double e = cents(f, target);
            if (tr.glide > 0. && tc > tr.at + .05 && tc < tEnd - .02) { trackSum += std::fabs(e); trackMax = std::max(trackMax, std::fabs(e)); ++trackN; }
            if (tc >= tEnd) {
                if (std::fabs(e) < 5.) { if (inside == 0.) inside = tc; if (settle < 0. && tc - inside >= .1) settle = (inside - tEnd) * 1000.; }
                else inside = 0.;
            }
        }
        double steadyPeak = peak(out.data() + n - (size_t)(rate * .5), (size_t)(rate * .5));
        double trPeak = peak(out.data() + (size_t)(rate * tEnd), (size_t)(rate * .05));
        PitchMeasurement fin = measurePitch(out.data() + n - (size_t)(rate * .8), (size_t)(rate * .8), rate, tr.to);
        std::uint64_t fingers = v.ref ? 0 : v.instrument.observation().fingerEvents;
        char line[320];
        std::snprintf(line, sizeof line, "%s,%s,%.2f,%.2f,%.3f,%.1f,%.1f,%.3f,%.2f,%.2f,%.3f,%llu\n", configName(cfg),
                      tr.name.c_str(), tr.from, tr.to, tr.glide, settle, helm, steadyPeak > 0. ? trPeak / steadyPeak : 0.,
                      trackN ? trackSum / trackN : 0., trackMax, fin.errorCents, (unsigned long long)fingers);
        lines[i] = line;
    });
    FILE* f = openCsv("transitions.csv",
        "config,transition,from_hz,to_hz,glide_s,pitch_settled_within_5c_for_100ms_after_ms,helmholtz_regained_after_ms,"
        "transient_peak_over_steady_peak,glide_mean_abs_tracking_cents,glide_max_abs_tracking_cents,final_pitch_cents,"
        "finger_events");
    for (auto& l : lines) std::fputs(l.c_str(), f);
    std::fclose(f);
    std::printf("transitions: %d runs\n", total);
}

// ------------------------------------------------------------------ R8-7 cost of each addition
void featureBenchmark() {
    FILE* f = openCsv("benchmark_features.csv",
        "config,instances,sample_rate,audio_seconds,wall_seconds,percent_of_one_core,us_per_sample_per_instance");
    auto run = [&](const std::string& label, int count, std::function<void(Voice&)> setup, int cfg) {
        std::vector<std::unique_ptr<Voice>> voices;
        for (int i = 0; i < count; ++i) {
            voices.emplace_back(new Voice(48000., 0, cfg));
            voices.back()->input.gate = true;
            voices.back()->input.pitchHz = 65.4 * std::pow(2., (i % 8) * .5);
            setup(*voices.back());
        }
        const double secs = 6.;
        long total = (long)(48000. * secs);
        volatile float sink = 0.f;
        auto t0 = std::chrono::steady_clock::now();
        for (long n = 0; n < total; ++n)
            for (auto& v : voices) sink = sink + v->step();
        double wall = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        std::fprintf(f, "%s,%d,48000,%.1f,%.4f,%.2f,%.4f\n", label.c_str(), count, secs, wall, 100. * wall / secs,
                     wall / (total * (double)count) * 1e6);
        std::fflush(f);
    };
    for (int count : {1, 8, 16})
        for (int c = 0; c < kConfigCount; ++c) run(configName(c), count, [](Voice&) {}, c);
    for (int count : {1, 8}) {
        run("F_combined_width_0", count, [](Voice& v) { v.construction.bowWidth = 0.; }, kCombined);
        run("F_combined_width_1", count, [](Voice& v) { v.construction.bowWidth = 1.; }, kCombined);
        run("F_combined_no_rosin_texture", count, [](Voice& v) { v.instrument.features.rosinTexture = false; }, kCombined);
        run("F_combined_no_coupling", count, [](Voice& v) { v.instrument.features.bodyCoupling = false; }, kCombined);
        run("F_combined_finite_bow", count, [](Voice& v) { v.input.finiteBow = true; }, kCombined);
    }
    std::fclose(f);
    std::printf("feature benchmark written\n");
}
