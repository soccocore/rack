// R8.1 diagnostic sections (left hand, intonation, vibrato, fingering, attacks, adaptation,
// analysis quality, benchmarks, listening groups A-F). Included inside the anonymous namespace
// of strings_diagnostics.cpp after strings_diagnostics_r8.inc (uses its analysis helpers).
//
// Measurement notes (see docs/Strings/R81-MATHEMATICS.md, section 6):
//  * intended pitch = the requested pitch; executed pitch = Performer::executedPitch() (exact,
//    sample by sample); sounding pitch = fundamental of the radiated output from zero crossings
//    of a zero-phase band-pass at the intended pitch, averaged over integer numbers of periods.
//  * amplitude envelopes use windows of exactly two periods of the note (no fractional-cycle
//    leakage); attack peak/trough values are therefore comparable across registers.

// A note sequence: pitch, total duration, and the silent gap at its end (0 = legato into the next).
struct SeqNote { double hz, len, gap; };
struct Sequence {
    std::vector<SeqNote> notes;
    double total() const { double s = 0.; for (auto& n : notes) s += n.len; return s; }
    // pitch and gate at time t; index of the note
    int at(double t, double& hz, bool& gate) const {
        double s = 0.;
        for (size_t i = 0; i < notes.size(); ++i) {
            if (t < s + notes[i].len) { hz = notes[i].hz; gate = t < s + notes[i].len - notes[i].gap; return (int)i; }
            s += notes[i].len;
        }
        hz = notes.empty() ? 110. : notes.back().hz;
        gate = false;
        return (int)notes.size();
    }
    double start(size_t i) const { double s = 0.; for (size_t k = 0; k < i; ++k) s += notes[k].len; return s; }
};

double noteFromMidi(double m) { return 440. * std::pow(2., (m - 69.) / 12.); }

// Two-period RMS envelope in dB at hop `hop` samples.
std::vector<double> periodEnvelope(const std::vector<float>& x, double rate, double hz, size_t from, size_t to, size_t hop) {
    std::vector<double> e;
    size_t w = std::max<size_t>(16, (size_t)(2. * rate / hz + .5));
    for (size_t a = from; a + w <= std::min(to, x.size()); a += hop) e.push_back(dbv(rms(x.data() + a, w)));
    return e;
}

// ------------------------------------------------------------------ R8.1-1 intonation
struct IntonationVariant { const char* name; int config; bool direct; double h, ih; std::uint64_t seed; };

void intonationDiagnostics() {
    const double rate = 48000.;
    struct Material { const char* name; Sequence seq; };
    std::vector<Material> mats;
    {
        Sequence s;   // static chromatic notes, each separately bowed
        for (int m = 43; m <= 69; m += 2) s.notes.push_back({noteFromMidi(m), 1.4, .3});
        mats.push_back({"chromatic_static", s});
    }
    {
        Sequence s;   // otonal collection over C3 (harmonics 8..16), legato up and down
        for (int h = 8; h <= 16; ++h) s.notes.push_back({130.813 * h / 8., .8, 0.});
        for (int h = 15; h >= 8; --h) s.notes.push_back({130.813 * h / 8., .8, h == 8 ? .3 : 0.});
        mats.push_back({"otonal_legato", s});
    }
    {
        Sequence s;   // small intervals
        const double p[] = {146.83, 155.56, 146.83, 164.81, 146.83, 138.59, 146.83, 130.81, 146.83};
        for (double hz : p) s.notes.push_back({hz, .7, 0.});
        s.notes.back().gap = .3;
        mats.push_back({"small_intervals", s});
    }
    {
        Sequence s;   // large leaps (shifts, register changes)
        const double p[] = {146.83, 293.66, 98., 220., 392., 130.81, 329.63, 82.41};
        for (double hz : p) s.notes.push_back({hz, 1.1, 0.});
        s.notes.back().gap = .3;
        mats.push_back({"large_leaps", s});
    }
    {
        Sequence s;   // ascending and descending scale (D major from D3)
        const int st[] = {0, 2, 4, 5, 7, 9, 11, 12, 11, 9, 7, 5, 4, 2, 0};
        for (int k : st) s.notes.push_back({146.83 * std::pow(2., k / 12.), .5, 0.});
        s.notes.back().gap = .3;
        mats.push_back({"scale_up_down", s});
    }
    {
        Sequence s;   // repeated pitches (re-bowed)
        for (int k = 0; k < 6; ++k) s.notes.push_back({196., .6, .12});
        mats.push_back({"repeated", s});
    }
    const IntonationVariant vs[] = {
        {"R8_reference", kR8Ref, false, .5, 0., 1},  {"R81_direct", kCombined, true, .5, .5, 1},
        {"R81_precise_ih0", kCombined, false, .5, 0., 1}, {"R81_subtle_ih25", kCombined, false, .5, .25, 1},
        {"R81_normal_seed1", kCombined, false, .5, .5, 1}, {"R81_normal_seed2", kCombined, false, .5, .5, 2},
        {"R81_normal_seed3", kCombined, false, .5, .5, 3}, {"R81_strong_ih100", kCombined, false, .5, 1., 1},
        {"R81_extreme_h100_ih100", kCombined, false, 1., 1., 1}, {"R81_mechanical_h0", kCombined, false, 0., .5, 1}};
    const int nv = sizeof vs / sizeof vs[0], nm = (int)mats.size();
    std::vector<std::string> rows(nv * nm), sums(nv * nm);
    parallelFor(nv * nm, [&](int idx) {
        const IntonationVariant& va = vs[idx / nm];
        const Material& ma = mats[idx % nm];
        Voice v(rate, 0, va.config);
        v.performer.seed(va.seed);
        v.performer.reset();
        v.input.humanization = va.h;
        v.input.intonation = va.ih;
        v.input.directPitch = va.direct;
        const double T = ma.seq.total() + .5;
        const size_t n = (size_t)(rate * T);
        std::vector<float> out(n);
        std::vector<double> exe(n), place(n);
        for (size_t i = 0; i < n; ++i) {
            double hz; bool gate;
            ma.seq.at(i / rate, hz, gate);
            v.input.pitchHz = hz;
            v.input.gate = gate;
            out[i] = v.step();
            exe[i] = v.config == kR8Ref ? hz : v.executed;
            place[i] = v.config == kR8Ref ? 0. : v.performer.hand.tr.placementCents;
        }
        std::string& r = rows[idx];
        double sumSettled = 0., sumAbsSettled = 0., sumPlace = 0., sumPlace2 = 0., sumCorr = 0., sumOver = 0., sumSd = 0.,
               sumSound = 0., sumAbsSound = 0.;
        int cnt = 0, corrN = 0;
        for (size_t k = 0; k < ma.seq.notes.size(); ++k) {
            const SeqNote& nt = ma.seq.notes[k];
            size_t a = (size_t)(rate * ma.seq.start(k)), b = (size_t)(rate * (ma.seq.start(k) + nt.len - nt.gap));
            if (b <= a + 4800) continue;
            size_t s0 = a + (size_t)(.6 * (b - a));
            std::vector<double> off;
            for (size_t i = s0; i < b; ++i) off.push_back(cents(exe[i], nt.hz));
            double settled = 0.;
            for (double c : off) settled += c / off.size();
            double initial = cents(exe[std::min(b - 1, a + (size_t)(.03 * rate))], nt.hz);
            double plc = place[std::min(b - 1, a + (size_t)(.25 * rate))];
            // arrival: first sample at which the executed pitch reaches the placed position (end of
            // the finger transition); correction and overshoot are measured from there
            size_t arr = a;
            for (size_t i = a; i < b; ++i)
                if (std::fabs(cents(exe[i], nt.hz)) < std::fabs(plc) + 3.) { arr = i; break; }
            double corr = 0.;
            for (size_t i = b - 1; i > arr; --i)
                if (std::fabs(cents(exe[i], nt.hz) - settled) > 1.) { corr = (i - arr) / rate * 1000.; break; }
            double over = 0., dir = plc - settled;
            if (std::fabs(dir) > 1.)
                for (size_t i = arr; i < b; ++i) over = std::max(over, -(cents(exe[i], nt.hz) - settled) * (dir > 0. ? 1. : -1.));
            double sound = measurePitch(out.data() + s0, b - s0, rate, nt.hz).errorCents;
            char line[320];
            std::snprintf(line, sizeof line, "%s,%s,%zu,%.3f,%.3f,%.3f,%.3f,%.1f,%.3f,%.3f,%.3f\n", va.name, ma.name, k, nt.hz, plc,
                          initial, settled, corr, over, stddev(off), sound);
            r += line;
            ++cnt;
            sumSettled += settled; sumAbsSettled += std::fabs(settled); sumPlace += std::fabs(plc); sumPlace2 += plc * plc;
            if (corr > 0.) { sumCorr += corr; ++corrN; }
            sumOver += over; sumSd += stddev(off); sumSound += sound; sumAbsSound += std::fabs(sound);
        }
        char s[400];
        std::snprintf(s, sizeof s, "%s,%s,%d,%.3f,%.3f,%.3f,%.3f,%.1f,%.3f,%.3f,%.3f,%.3f\n", va.name, ma.name, cnt,
                      sumPlace / std::max(1, cnt), std::sqrt(sumPlace2 / std::max(1, cnt)), sumSettled / std::max(1, cnt),
                      sumAbsSettled / std::max(1, cnt), corrN ? sumCorr / corrN : 0., sumOver / std::max(1, cnt),
                      sumSd / std::max(1, cnt), sumSound / std::max(1, cnt), sumAbsSound / std::max(1, cnt));
        sums[idx] = s;
    });
    FILE* f = openCsv("intonation_notes.csv",
        "variant,material,note,intended_hz,initial_placement_cents,executed_at_30ms_cents,settled_executed_cents,"
        "correction_time_after_arrival_ms,overshoot_cents,sustained_executed_sd_cents,sounding_settled_cents");
    for (auto& r : rows) std::fputs(r.c_str(), f);
    std::fclose(f);
    FILE* g = openCsv("intonation_summary.csv",
        "variant,material,notes,mean_abs_placement_cents,rms_placement_cents,phrase_bias_settled_cents,mean_abs_settled_cents,"
        "mean_correction_time_after_arrival_ms,mean_overshoot_cents,mean_sustained_sd_cents,mean_sounding_cents,mean_abs_sounding_cents");
    for (auto& s : sums) std::fputs(s.c_str(), g);
    std::fclose(g);

    // Long-term drift of a held stopped note (E3, 90 s), executed and sounding, 10 s windows.
    const double hs[] = {0., .5, 1.};
    std::vector<std::string> d(3);
    parallelFor(3, [&](int i) {
        Voice v(rate);
        v.input.humanization = hs[i];
        v.input.intonation = hs[i] > 0. ? .5 : 0.;
        v.input.pitchHz = 164.81;
        v.input.gate = true;
        size_t n = (size_t)(rate * 92.);
        std::vector<float> out(n);
        std::vector<double> exe(n);
        for (size_t k = 0; k < n; ++k) { out[k] = v.step(); exe[k] = v.executed; }
        std::vector<double> t = crossingTimes(out.data(), n, rate, 164.81, 2);
        std::vector<double> we, ws;
        for (double a = 2.; a + 10. <= 92.; a += 10.) {
            double m = 0.;
            size_t s0 = (size_t)(a * rate), s1 = (size_t)((a + 10.) * rate);
            for (size_t k = s0; k < s1; ++k) m += cents(exe[k], 164.81);
            we.push_back(m / (s1 - s0));
            ws.push_back(cents(crossingPitch(t, a, a + 10.), 164.81));
        }
        auto range = [](const std::vector<double>& x) { return *std::max_element(x.begin(), x.end()) - *std::min_element(x.begin(), x.end()); };
        char line[256];
        std::snprintf(line, sizeof line, "%.1f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f\n", hs[i], we.front(), we.back(), range(we),
                      ws.front(), ws.back(), range(ws));
        d[i] = line;
    });
    FILE* h = openCsv("intonation_drift_90s.csv",
        "humanization,executed_first10s_cents,executed_last10s_cents,executed_range_of_10s_means,sounding_first10s_cents,"
        "sounding_last10s_cents,sounding_range_of_10s_means");
    for (auto& l : d) std::fputs(l.c_str(), h);
    std::fclose(h);
    std::printf("intonation: %d variants x %d materials + drift\n", nv, nm);
}

// ------------------------------------------------------------------ R8.1-2 vibrato
void vibratoDiagnostics() {
    const double rate = 48000.;
    struct Case { const char* name; double hz, depth, rate, var, h; bool continuous, direct; double delay, dev; int kind; };
    // kind 0: single 8 s note; 1: CV modulation sweep; 2: slurred phrase; 3: large intonation errors + vibrato
    const Case cs[] = {
        {"regular_12.5c_5.2Hz", 164.81, 12.5, 5.2, 0., 0., true, true, 0., 0., 0},
        {"natural_auto_12.5c", 164.81, 12.5, 5.2, .3, .5, false, false, .25, .35, 0},
        {"wide_25c_5.5Hz", 164.81, 25., 5.5, .3, .5, false, false, .25, .35, 0},
        {"narrow_5c_6Hz", 164.81, 5., 6., .3, .5, false, false, .25, .35, 0},
        {"fast_30c_12Hz", 164.81, 30., 12., .3, .5, true, false, 0., 0., 0},
        {"slow_50c_1Hz", 164.81, 50., 1., .3, .5, true, false, 0., 0., 0},
        {"experimental_200c_3Hz", 164.81, 200., 3., .3, .5, true, true, 0., 0., 0},
        {"body_mode_174Hz", 174.61, 12.5, 5.2, .3, .5, false, false, .25, .35, 0},
        {"off_body_131Hz", 130.81, 12.5, 5.2, .3, .5, false, false, .25, .35, 0},
        {"cv_modulated_rate_depth", 164.81, 15., 5.2, .3, .5, true, false, 0., 0., 1},
        {"slurred_phrase_auto", 164.81, 12.5, 5.2, .3, .5, false, false, .25, .35, 2},
        {"with_strong_intonation_errors", 164.81, 12.5, 5.2, .3, 1., false, false, .25, .35, 3}};
    const int n = sizeof cs / sizeof cs[0];
    std::vector<std::string> rows(n);
    parallelFor(n, [&](int i) {
        const Case& c = cs[i];
        Voice v(rate);
        v.input.vibratoDepth = c.depth;
        v.input.vibratoRate = c.rate;
        v.input.vibratoVariability = c.var;
        v.input.humanization = c.h;
        v.input.vibratoContinuous = c.continuous;
        v.input.directPitch = c.direct;
        v.input.vibratoDelay = c.delay;
        v.input.vibratoDevelopment = c.dev;
        if (c.kind == 3) v.input.intonation = 1.;
        const double T = 8.;
        size_t N = (size_t)(rate * T);
        std::vector<float> out(N);
        std::vector<double> vib(N), amp(N), exe(N), intended(N);
        double maxStep = 0.;
        const double ph[] = {164.81, 174.61, 196., 220., 196., 174.61, 164.81, 146.83};
        for (size_t k = 0; k < N; ++k) {
            double t = k / rate;
            double hz = c.hz;
            if (c.kind == 1) {
                v.input.vibratoRate = 4. + 3. * .5 * (1. - std::cos(2. * kPi * t / 8.));
                v.input.vibratoDepth = 5. + 20. * .5 * (1. - std::cos(2. * kPi * t / 5.));
            }
            if (c.kind == 2) hz = ph[std::min(7, (int)(t / 1.))];
            v.input.pitchHz = hz;
            v.input.gate = t < T - .3;
            out[k] = v.step();
            vib[k] = v.performer.hand.tr.vibratoCents;
            amp[k] = v.performer.hand.tr.vibratoAmplitude;
            exe[k] = v.executed;
            intended[k] = hz;
            if (k > 0) maxStep = std::max(maxStep, std::fabs(vib[k] - vib[k - 1]));
        }
        // steady analysis window: 3..7.5 s (kind 2: whole phrase)
        size_t a = (size_t)(rate * (c.kind == 2 ? 1. : 3.)), b = (size_t)(rate * 7.5);
        double meanC = 0., meanHz = 0.;
        for (size_t k = a; k < b; ++k) { meanC += cents(exe[k], intended[k]); meanHz += exe[k] / intended[k]; }
        meanC /= (b - a);
        meanHz = 1200. * std::log2(meanHz / (b - a));
        // per cycle: upward zero crossings of the vibrato component
        std::vector<double> periods, widths;
        size_t lastUp = 0;
        double lo = 1e9, hi = -1e9;
        for (size_t k = a + 1; k < b; ++k) {
            lo = std::min(lo, vib[k]); hi = std::max(hi, vib[k]);
            if (vib[k - 1] < 0. && vib[k] >= 0.) {
                if (lastUp) { periods.push_back((k - lastUp) / rate); widths.push_back(hi - lo); }
                lastUp = k; lo = 1e9; hi = -1e9;
            }
        }
        double mp = 0., mw = 0.;
        for (double p : periods) mp += p / std::max<size_t>(1, periods.size());
        for (double w : widths) mw += w / std::max<size_t>(1, widths.size());
        // onset delay and development (note start = 0 s)
        double onset = -1., t90 = -1.;
        for (size_t k = 0; k < N; ++k) {
            if (onset < 0. && amp[k] > .1 * c.depth) onset = k / rate * 1000.;
            if (t90 < 0. && amp[k] > .9 * c.depth) { t90 = k / rate * 1000.; break; }
        }
        // sounding: per-crossing instantaneous pitch of the radiated fundamental
        std::vector<double> tc = crossingTimes(out.data() + a, b - a, rate, c.hz, 2);
        std::vector<double> sc;
        for (size_t k = 1; k < tc.size(); ++k) sc.push_back(cents(1. / (tc[k] - tc[k - 1]), c.hz));
        double sLo = percentile(sc, .05), sHi = percentile(sc, .95), sMean = 0.;
        for (double x : sc) sMean += x / std::max<size_t>(1, sc.size());
        // a fixed band-pass cannot follow a changing note or a +-200 cent excursion: not measured
        if (c.kind == 2 || c.depth > 60.) { sLo = sHi = 0.; sMean = -999.; }
        // amplitude modulation through the body: p-p dB of the period envelope within cycles
        std::vector<double> env = periodEnvelope(out, rate, c.hz, a, b, 96);
        double am = 0.;
        int amN = 0;
        size_t per = (size_t)(rate / std::max(.5, c.rate) / 96.);
        for (size_t k = 0; per > 2 && k + per < env.size(); k += per) {
            double l = 1e9, h2 = -1e9;
            for (size_t j = k; j < k + per; ++j) { l = std::min(l, env[j]); h2 = std::max(h2, env[j]); }
            am += h2 - l; ++amN;
        }
        char line[512];
        std::snprintf(line, sizeof line,
                      "%s,%.2f,%.2f,%.2f,%.2f,%.3f,%.3f,%.3f,%.2f,%.2f,%.3f,%.3f,%.0f,%.0f,%.2f,%.3f,%.2f,%.2f,%.4f\n", c.name,
                      c.hz, c.depth, 2. * c.depth, c.rate, mp > 0. ? 1. / mp : 0., mw, meanC, meanHz, sHi - sLo, sMean,
                      periods.size() > 2 ? 100. * stddev(periods) / mp : 0., onset, t90,
                      widths.size() > 2 ? 100. * stddev(widths) / mw : 0., amN ? am / amN : 0., c.var, c.h, maxStep);
        rows[i] = line;
    });
    FILE* f = openCsv("vibrato.csv",
        "case,pitch_hz,requested_one_sided_cents,requested_peak_to_peak_cents,requested_rate_hz,measured_rate_hz,"
        "measured_peak_to_peak_cents,mean_pitch_cents_log,mean_pitch_cents_from_mean_hz,sounding_p5_p95_width_cents,"
        "sounding_mean_cents,cycle_period_cv_percent,onset_delay_ms,depth_90pct_ms,cycle_width_cv_percent,"
        "amplitude_modulation_db_pp,variability,humanization,max_vibrato_step_cents_per_sample");
    for (auto& r : rows) std::fputs(r.c_str(), f);
    std::fclose(f);
    std::printf("vibrato: %d cases\n", n);
}

// ------------------------------------------------------------------ R8.1-3 fingering and transitions
void fingeringDiagnostics() {
    const double rate = 48000.;
    struct Tr { const char* name; double from, to, port; };
    const Tr trs[] = {
        {"open_D_to_E_landing", 146.83, 164.81, .15}, {"E_to_F_place_ascending", 164.81, 174.61, .15},
        {"F_to_E_release_prepared", 174.61, 164.81, .15}, {"E_to_open_D_lift", 164.81, 146.83, .15},
        {"F_to_G_place", 174.61, 196., .15}, {"semitone_up_G2_Ab2", 98., 103.83, .15},
        {"third_up_E_to_G_shift", 164.81, 207.65, .15}, {"fifth_up_E3_B3", 164.81, 246.94, .15},
        {"octave_up_F3_F4_clean", 174.61, 349.23, 0.}, {"octave_up_F3_F4_portamento", 174.61, 349.23, .8},
        {"octave_down_F4_F3_clean", 349.23, 174.61, 0.}, {"octave_down_F4_F3_portamento", 349.23, 174.61, .8},
        {"tenth_up_C3_E4", 130.81, 329.63, .15}, {"repeat_same_pitch", 164.81, 164.81, .15}};
    const int engines[] = {kR8Ref, kCombined, kCombined};   // R8, R8.1, R8.1 without hand coordination
    const char* engineName[] = {"R8_reference", "R81", "R81_no_coordination"};
    const int nt = sizeof trs / sizeof trs[0];
    std::vector<std::string> rows(nt * 3);
    parallelFor(nt * 3, [&](int idx) {
        const Tr& tr = trs[idx % nt];
        int e = idx / nt;
        Voice v(rate, 0, engines[e]);
        v.input.portamento = tr.port;
        v.performer.tuning.handCoordination = e != 2;
        size_t n = (size_t)(rate * 2.5), ev = (size_t)(rate * 1.2);
        std::vector<float> out(n);
        double minP = 1., minF = 1., maxDamp = 0., impulse = 0., shiftCm = 0.;
        int before = 0, after = 0, type = 0;
        std::uint64_t fe0 = 0;
        for (size_t k = 0; k < n; ++k) {
            v.input.pitchHz = k < ev ? tr.from : tr.to;
            v.input.gate = tr.from == tr.to ? !(k >= ev - 4800 && k < ev) : true;
            out[k] = v.step();
            if (engines[e] != kR8Ref) {
                const LeftHandTrace& h = v.performer.hand.tr;
                if (k == ev - 1) { before = h.finger; fe0 = v.fingerEvents(); }
                if (k >= ev && k < ev + (size_t)(.4 * rate)) {
                    minP = std::min(minP, h.contact > 0. ? h.pressure : 1.);
                    minF = std::min(minF, v.performer.hand.bowForceFactor);
                    double p = h.contact > 0. ? h.pressure : 1.;
                    maxDamp = std::max(maxDamp, .16 * v.construction.finger * h.contact * (1. - p) * (1. - p));
                    impulse = v.fingerEvents() > fe0 && impulse == 0. ? 1. : impulse;
                }
                if (k == ev + (size_t)(.5 * rate)) { after = h.finger; type = h.transition; }
            }
            else if (k == ev - 1) fe0 = v.fingerEvents();
        }
        (void)shiftCm;
        // audible disturbance: minimum two-period envelope within 150 ms after vs median 200 ms before
        std::vector<double> pre = periodEnvelope(out, rate, tr.from, ev - (size_t)(.2 * rate), ev, 96);
        std::vector<double> post = periodEnvelope(out, rate, tr.to, ev, ev + (size_t)(.15 * rate), 96);
        double dip = (post.empty() ? 0. : *std::min_element(post.begin(), post.end())) - percentile(pre, .5);
        // sounding arrival (within 10 cents) and settling (within 3 cents for 100 ms), per crossing
        std::vector<double> tc = crossingTimes(out.data() + ev, n - ev, rate, tr.to, 2);
        double arrive = -1., settle = -1., inside = -1.;
        for (size_t k = 2; k < tc.size(); ++k) {
            double c = cents(2. / (tc[k] - tc[k - 2]), tr.to);
            if (arrive < 0. && std::fabs(c) < 10.) arrive = tc[k] * 1000.;
            if (std::fabs(c) < 3.) { if (inside < 0.) inside = tc[k]; if (settle < 0. && tc[k] - inside > .1) settle = inside * 1000.; }
            else inside = -1.;
        }
        char line[400];
        std::snprintf(line, sizeof line, "%s,%s,%.2f,%.2f,%.2f,%d,%d,%d,%.3f,%.4f,%.3f,%d,%llu,%.2f,%.1f,%.1f\n", engineName[e],
                      tr.name, tr.from, tr.to, tr.port, type, before, after, minP, maxDamp, minF, (int)impulse,
                      (unsigned long long)(v.fingerEvents() - fe0), dip, arrive, settle);
        rows[idx] = line;
    });
    FILE* f = openCsv("fingering_transitions.csv",
        "engine,transition,from_hz,to_hz,portamento,transition_type,finger_before,finger_after,min_finger_pressure,"
        "max_extra_reflection_loss,min_bow_force_factor,finger_impulse,finger_events,disturbance_db_min_vs_before,"
        "sounding_arrival_10c_ms,sounding_settled_3c_ms");
    for (auto& r : rows) std::fputs(r.c_str(), f);
    std::fclose(f);

    // False finger events under intentional continuous pitch movement.
    struct Cont { const char* name; std::function<double(double)> hz; double vib; };
    const Cont cs[] = {
        {"slow_glissando_1oct_4s", [](double t) { return 130.81 * std::pow(2., std::min(t, 4.) / 4.); }, 0.},
        {"very_slow_sweep_100c_20s", [](double t) { return 146.83 * std::pow(2., t / 20. / 12.); }, 0.},
        {"fast_sweep_2oct_0.25s", [](double t) { return 98. * std::pow(2., 2. * std::min(1., std::fmod(t, 2.) / .25)); }, 0.},
        {"vibrato_under_gate_25c", [](double) { return 164.81; }, 25.},
        {"external_lfo_40c_6Hz", [](double t) { return 164.81 * std::pow(2., 40. * std::sin(2. * kPi * 6. * t) / 1200.); }, 0.},
        {"cv_noise_1c", [](double t) { return 164.81 * std::pow(2., (std::sin(t * 12345.678) * .5) / 1200.); }, 0.}};
    FILE* g = openCsv("fingering_false_events.csv", "scenario,seconds,left_hand_events_R81,finger_impulses_R81,finger_events_R8_reference");
    for (const Cont& c : cs) {
        long ev81 = 0;
        std::uint64_t imp81 = 0, ev8 = 0;
        for (int e = 0; e < 2; ++e) {
            Voice v(rate, 0, e ? kCombined : kR8Ref);
            v.input.vibratoDepth = c.vib;
            v.input.vibratoContinuous = true;
            v.input.gate = true;
            v.input.pitchHz = c.hz(0.);
            for (int k = 0; k < (int)(rate * .5); ++k) v.step();
            long e0 = e ? v.performer.hand.tr.events : 0;
            std::uint64_t f0 = v.fingerEvents();
            for (int k = 0; k < (int)(rate * 20.); ++k) { v.input.pitchHz = c.hz(k / rate); v.step(); }
            if (e) { ev81 = v.performer.hand.tr.events - e0; imp81 = v.fingerEvents() - f0; }
            else ev8 = v.fingerEvents() - f0;
        }
        std::fprintf(g, "%s,20,%ld,%llu,%llu\n", c.name, ev81, (unsigned long long)imp81, (unsigned long long)ev8);
    }
    std::fclose(g);
    std::printf("fingering: %d transitions x 3 engines + continuity checks\n", nt);
}

// ------------------------------------------------------------------ R8.1-4 attacks
void attackDiagnosticsR81() {
    const double rate = 48000.;
    const double hz[] = {65.406, 98., 146.83, 220., 293.66, 440.};
    const double chars[] = {.3, .6, .9};
    const int engines[] = {kR8Ref, kCombined};
    const int total = 2 * 6 * 3 * 4;
    std::vector<std::string> rows(total);
    parallelFor(total, [&](int idx) {
        int seed = idx % 4 + 1, ci = (idx / 4) % 3, pi = (idx / 12) % 6, e = idx / 72;
        Voice v(rate, 0, engines[e]);
        v.performer.seed(seed);
        v.performer.reset();
        v.performer.tuning.attackCharacter = chars[ci];
        v.input.pitchHz = hz[pi];
        v.input.gate = true;
        size_t n = (size_t)(rate * 1.2);
        std::vector<float> out(n);
        std::vector<double> slipT;
        std::uint64_t prev = 0;
        double maxF = 0., settledF = 0.;
        for (size_t k = 0; k < n; ++k) {
            out[k] = v.step();
            std::uint64_t s = v.slipOnsets();
            if (s != prev) slipT.push_back(k / rate);
            prev = s;
            maxF = std::max(maxF, v.last.force);
            if (k > (size_t)(rate * .9)) settledF += v.last.force / (n - rate * .9);
        }
        const size_t W = (size_t)(2. * rate / hz[pi] + .5);
        auto r = [&](size_t a) { return dbv(rms(out.data() + a, W)); };
        double pk = -300.; size_t pki = 0;
        for (size_t a = 0; a + W < (size_t)(rate * .15); a += 240) if (r(a) > pk) { pk = r(a); pki = a; }
        double tr = 300.; size_t tri = pki;
        for (size_t a = pki; a + W < (size_t)(rate * .5); a += 240) if (r(a) < tr) { tr = r(a); tri = a; }
        double settled = dbv(rms(out.data() + (size_t)(rate * .8), (size_t)(rate * .35)));
        double period = 1. / hz[pi], est = -1.;
        for (size_t k = 0; k + 10 < slipT.size(); ++k) {
            bool ok = true;
            for (size_t j = k; j < k + 10 && ok; ++j) ok = std::fabs(slipT[j + 1] - slipT[j] - period) < .03 * period + 1. / rate;
            if (ok) { est = slipT[k] * 1000.; break; }
        }
        size_t w50 = (size_t)(rate * .05);
        std::vector<double> a0 = harmonicAmplitudes(out.data() + (size_t)(rate * .02), w50, rate, hz[pi], 16);
        std::vector<double> a1 = harmonicAmplitudes(out.data() + (size_t)(rate * .8), w50, rate, hz[pi], 16);
        char line[300];
        std::snprintf(line, sizeof line, "%s,%.2f,%.2f,%d,%.2f,%.0f,%.2f,%.0f,%.2f,%.2f,%.0f,%.3f,%.3f,%.3f\n",
                      configName(engines[e]), hz[pi], chars[ci], seed, pk, pki / rate * 1000., tr, tri / rate * 1000., settled,
                      pk - tr, est, spectralCentroid(a0, hz[pi]) / hz[pi], spectralCentroid(a1, hz[pi]) / hz[pi],
                      settledF > 0. ? maxF / settledF : 0.);
        rows[idx] = line;
    });
    FILE* f = openCsv("attacks_r81.csv",
        "engine,pitch_hz,attack_character,seed,initial_peak_db,peak_ms,trough_db,trough_ms,settled_db,peak_minus_trough_db,"
        "helmholtz_established_ms,centroid_20_70ms_over_f0,centroid_settled_over_f0,max_force_over_settled_force");
    for (auto& r : rows) std::fputs(r.c_str(), f);
    std::fclose(f);
    std::printf("attacks: %d (R8 vs R8.1)\n", total);
}

// ------------------------------------------------------------------ R8.1-5 adaptive behaviour
void adaptiveDiagnostics() {
    const double rate = 48000.;
    const double levels[] = {0., .15, .35, .7, 1.};
    // (a) controlled disturbances (unattributed force errors) at D3, Humanization 0.5
    std::vector<std::string> rows(5 * 2);
    parallelFor(10, [&](int idx) {
        double A = levels[idx % 5];
        bool low = idx / 5 == 0;
        Voice v(rate);
        v.input.adaptation = A;
        v.input.pitchHz = 146.83;
        v.input.gate = true;
        const double on = 2., off = 5.;
        size_t n = (size_t)(rate * 7.);
        double react = -1., recover = -1., helm = 0., wins = 0., lastA = 0., lastD = 0.;
        int flips = 0;
        SlipWindow sw;
        sw.start(v.instrument.observation());
        for (size_t k = 0; k < n; ++k) {
            double t = k / rate;
            v.performer.tuning.disturbance = t >= on && t < off ? (low ? .4 : 2.5) : 1.;
            v.step();
            double a = v.performer.trace().adaptForce;
            if (t >= on && react < 0. && std::fabs(a - lastA) > 0. && std::fabs(a) > .03) react = (t - on) * 1000.;
            double d = a - lastA;
            if (d != 0.) { if (lastD != 0. && (d > 0.) != (lastD > 0.)) ++flips; lastD = d; }
            lastA = a;
            if ((k + 1) % 12000 == 0) {   // 0.25 s windows (~37 periods: slip-count quantization < 3 %)
                double s = sw.rate(v.instrument.observation());
                sw.start(v.instrument.observation());
                if (t >= on + .25 && t <= off) {
                    bool ok = std::fabs(s - 1.) < .06;
                    helm += ok; wins += 1.;
                    if (ok && recover < 0.) recover = (t - on) * 1000.;
                }
            }
        }
        char line[256];
        std::snprintf(line, sizeof line, "%s,%.2f,%.1f,%.1f,%.3f,%d,%.3f,%llu\n", low ? "force_x0.4" : "force_x2.5", A, react,
                      recover, wins > 0. ? helm / wins : 0., flips, lastA, (unsigned long long)v.recoveries());
        rows[idx] = line;
    });
    FILE* f = openCsv("adaptive_disturbance.csv",
        "disturbance,adaptation,reaction_ms,first_helmholtz_window_ms,helmholtz_fraction_during_disturbance,"
        "correction_increment_sign_changes,final_log2_force_correction,recoveries");
    for (auto& r : rows) std::fputs(r.c_str(), f);
    std::fclose(f);

    // (b) instrument transformation: execution only vs include instrument changes
    std::vector<std::string> tr(4);
    parallelFor(4, [&](int idx) {
        bool include = idx % 2 == 1;
        bool extreme = idx / 2 == 1;
        Voice v(rate);
        v.input.adaptation = extreme ? 1. : .35;
        v.input.adaptInstrument = include;
        v.input.gate = true;
        size_t n = (size_t)(rate * 24.);
        std::vector<float> out(n);
        std::string s;
        SlipWindow sw;
        sw.start(v.instrument.observation());
        const double ph[] = {146.83, 164.81, 174.61, 196.};
        for (size_t k = 0; k < n; ++k) {
            double t = k / rate;
            double u = std::min(1., t / 20.);
            v.construction.stiffness = .5 + u * (extreme ? .5 : .4);
            v.construction.damping = .5 - u * (extreme ? .48 : .35);
            v.construction.bodySize = .5 - u * (extreme ? .45 : .3);
            v.construction.coupling = .3 + u * (extreme ? .7 : .5);
            if (extreme) v.construction.rosin = .5 + .5 * u;
            v.input.pitchHz = ph[(int)(t / 1.5) % 4];
            out[k] = v.step();
            if ((k + 1) % (size_t)rate == 0) {
                double spp = sw.rate(v.instrument.observation());
                sw.start(v.instrument.observation());
                double hz = v.input.pitchHz;
                size_t a = k + 1 - (size_t)(rate * .5);
                std::vector<double> tc = crossingTimes(out.data() + a, (size_t)(rate * .5), rate, hz, 2);
                double fs = crossingPitch(tc, 0., .5);
                char line[256];
                std::snprintf(line, sizeof line, "%s,%s,%.0f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f\n", extreme ? "beyond_control" : "moderate",
                              include ? "include_instrument_changes" : "execution_only", t, u, spp,
                              fs > 0. ? cents(fs, hz) : 0., v.performer.trace().adaptForce, v.performer.hand.tr.adaptCents,
                              v.performer.trace().authority);
                s += line;
            }
        }
        tr[idx] = s;
    });
    FILE* g = openCsv("adaptive_transformation.csv",
        "scenario,mode,time_s,transformation_progress,slips_per_period_1s,sounding_pitch_cents_last_0.5s,log2_force_correction,"
        "finger_pitch_correction_cents,authority");
    for (auto& r : tr) std::fputs(r.c_str(), g);
    std::fclose(g);

    // (c) external authority and survival of intentional pitch movement
    FILE* h = openCsv("adaptive_authority.csv", "check,adaptation,value,expected,result");
    {
        Voice v(rate);
        v.input.adaptation = 1.; v.input.adaptInstrument = true; v.input.gate = true; v.input.pitchHz = 98.;
        v.input.force.replace = true; v.input.force.replacement = .3;
        double worst = 0.;
        for (int k = 0; k < (int)(rate * 4.); ++k) { v.step(); worst = std::max(worst, std::fabs(v.last.force - .3)); }
        std::fprintf(h, "replaced_force_max_deviation_N,1,%.3g,0,%s\n", worst, worst == 0. ? "pass" : "FAIL");
    }
    for (double A : {0., 1.}) {
        Voice v(rate);
        v.input.adaptation = A; v.input.adaptInstrument = true; v.input.gate = true; v.input.pitchHz = 164.81;
        v.input.vibratoDepth = 15.; v.input.vibratoContinuous = true; v.input.vibratoVariability = 0.;
        double lo = 1e9, hi = -1e9;
        for (int k = 0; k < (int)(rate * 6.); ++k) {
            v.step();
            if (k > rate * 3) { lo = std::min(lo, v.performer.hand.tr.vibratoCents); hi = std::max(hi, v.performer.hand.tr.vibratoCents); }
        }
        std::fprintf(h, "vibrato_peak_to_peak_cents,%.0f,%.2f,30,%s\n", A, hi - lo, std::fabs(hi - lo - 30.) < 1. ? "pass" : "FAIL");
        Voice g2(rate);
        g2.input.adaptation = A; g2.input.adaptInstrument = true; g2.input.gate = true; g2.input.directPitch = true;
        double worstG = 0.;
        for (int k = 0; k < (int)(rate * 4.); ++k) {
            g2.input.pitchHz = 98. * std::pow(2., k / rate / 4.);
            g2.step();
            worstG = std::max(worstG, std::fabs(cents(g2.executed, g2.input.pitchHz)));
        }
        std::fprintf(h, "direct_glissando_max_executed_deviation_cents,%.0f,%.3f,0 (+adaptive finger correction <= 60),%s\n", A,
                     worstG, worstG < 60.5 ? "pass" : "FAIL");
    }
    std::fclose(h);
    std::printf("adaptive: disturbances, transformations, authority\n");
}

// ------------------------------------------------------------------ R8.1-6 analysis quality
void analysisQualityDiagnostics() {
    const double rate = 48000.;
    const int cfgs[] = {kR7, kR8Ref, kCombined};
    FILE* f = openCsv("analysis_quality.csv",
        "engine,pitch_hz,envelope_method,rms_sd_db,modulation_peak_hz,modulation_peak_prominence_db");
    std::vector<std::string> rows(3 * 2);
    parallelFor(6, [&](int idx) {
        int cfg = cfgs[idx % 3];
        double hz = idx / 3 ? 65.406 : 146.83;
        Voice v(rate, 0, cfg);
        v.input.pitchHz = hz;
        v.input.gate = true;
        size_t n0 = (size_t)(rate * 2.), n = (size_t)(rate * 60.);
        std::vector<float> out(n0 + n);
        for (auto& x : out) x = v.step();
        const float* x = out.data() + n0;
        std::string s;
        for (int method = 0; method < 3; ++method) {
            std::vector<double> e;
            for (size_t k = 0; k + (size_t)(.2 * rate) <= n; k += (size_t)(.1 * rate)) {
                if (method == 0) e.push_back(dbv(rms(x + k, (size_t)(.1 * rate))));          // R8: rectangular 0.1 s
                else if (method == 1) {                                                       // Hann-weighted 0.2 s
                    size_t w = (size_t)(.2 * rate);
                    double num = 0., den = 0.;
                    for (size_t j = 0; j < w; ++j) {
                        double h = .5 - .5 * std::cos(2. * kPi * j / (w - 1));
                        num += h * double(x[k + j]) * x[k + j]; den += h;
                    }
                    e.push_back(dbv(std::sqrt(num / den)));
                }
                else {                                                                        // integer periods (~0.1 s)
                    size_t w = (size_t)(std::max(1., std::round(.1 * hz)) * rate / hz + .5);
                    e.push_back(dbv(rms(x + k, w)));
                }
            }
            double df = 0.;
            std::vector<double> p = modulationSpectrum(e, 10., 5., df);
            std::vector<double> sel;
            double mx = 0., fpk = 0.;
            for (size_t k = 0; k < p.size(); ++k) {
                if ((k + 1) * df < .1) continue;
                sel.push_back(p[k]);
                if (p[k] > mx) { mx = p[k]; fpk = (k + 1) * df; }
            }
            double med = percentile(sel, .5);
            const char* names[] = {"rectangular_0.1s (R8 method)", "hann_0.2s", "integer_periods_0.1s"};
            char line[256];
            std::snprintf(line, sizeof line, "%s,%.2f,%s,%.3f,%.3f,%.1f\n", configName(cfg), hz, names[method], stddev(e), fpk,
                          med > 0. ? 10. * std::log10(mx / med) : 0.);
            s += line;
        }
        rows[idx] = s;
    });
    for (auto& r : rows) std::fputs(r.c_str(), f);
    std::fclose(f);
    std::printf("analysis quality written\n");
}

// ------------------------------------------------------------------ R8.1-7 benchmarks
void benchmarkR81() {
    FILE* f = openCsv("benchmark_r81.csv",
        "engine,workload,sample_rate,instances,audio_seconds,wall_seconds,percent_of_one_core,us_per_sample_per_instance");
    const char* workloads[] = {"sustained", "modulated", "legato", "adaptive_include_vibrato"};
    for (double rate : {44100., 48000., 96000.})
        for (int count : {1, 4, 8, 16})
            for (int w = 0; w < 4; ++w)
                for (int e = 0; e < 2; ++e) {
                    int cfg = e ? kCombined : kR8Ref;
                    std::vector<std::unique_ptr<Voice>> vs;
                    for (int i = 0; i < count; ++i) {
                        vs.emplace_back(new Voice(rate, 0, cfg));
                        Voice& v = *vs.back();
                        v.input.gate = true;
                        v.input.pitchHz = 65.4 * std::pow(2., (i % 8) * .5);
                        if (w == 3) { v.input.adaptation = 1.; v.input.adaptInstrument = true; v.input.vibratoDepth = 15.; }
                    }
                    const double secs = 3.;
                    long n = (long)(rate * secs);
                    // control values precomputed per 64-sample block (driver cost excluded from the DSP figure)
                    volatile float sink = 0.f;
                    auto t0 = std::chrono::steady_clock::now();
                    for (long k = 0; k < n; ++k) {
                        if ((k & 63) == 0) {
                            double t = k / rate;
                            for (int i = 0; i < count; ++i) {
                                Voice& v = *vs[i];
                                if (w == 1) {
                                    v.input.vibratoDepth = 10. + 5. * std::sin(t + i);
                                    v.construction.bodySize = .5 + .3 * std::sin(.7 * t + i);
                                    v.input.pitchHz = 65.4 * std::pow(2., (i % 8) * .5 + .2 * std::sin(.3 * t));
                                }
                                if (w == 2) v.input.pitchHz = 98. * std::pow(2., ((int)(t * 4. + i) % 8) / 12.);
                            }
                        }
                        for (auto& v : vs) sink = sink + v->step();
                    }
                    double wall = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
                    std::fprintf(f, "%s,%s,%.0f,%d,%.1f,%.4f,%.2f,%.4f\n", configName(cfg), workloads[w], rate, count, secs, wall,
                                 100. * wall / secs, wall / (n * (double)count) * 1e6);
                    std::fflush(f);
                }
    // component costs (48 kHz, one instance)
    auto timeIt = [&](const char* label, std::function<void(Voice&)> setup) {
        Voice v(48000.);
        v.input.gate = true;
        v.input.pitchHz = 146.83;
        setup(v);
        long n = 48000L * 6;
        volatile float sink = 0.f;
        auto t0 = std::chrono::steady_clock::now();
        for (long k = 0; k < n; ++k) {
            if ((k % 12000) == 0) v.input.pitchHz = 146.83 * std::pow(2., ((k / 12000) % 5) / 12.);
            sink = sink + v.step();
        }
        double wall = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        std::fprintf(f, "component,%s,48000,1,6.0,%.4f,%.2f,%.4f\n", label, wall, 100. * wall / 6., wall / n * 1e6);
    };
    timeIt("R81_default_legato", [](Voice&) {});
    timeIt("R81_performer_model8 (no left hand; no adaptation)", [](Voice& v) { v.performer.tuning.model = 8; });
    timeIt("R81_direct_pitch (no finger-state processing)", [](Voice& v) { v.input.directPitch = true; });
    timeIt("R81_intonation_0", [](Voice& v) { v.input.intonation = 0.; });
    timeIt("R81_vibrato_on", [](Voice& v) { v.input.vibratoDepth = 12.5; });
    timeIt("R81_adaptation_0", [](Voice& v) { v.input.adaptation = 0.; });
    timeIt("R81_adaptation_1_include", [](Voice& v) { v.input.adaptation = 1.; v.input.adaptInstrument = true; });
    {
        LeftHand hand;
        hand.setSampleRate(48000.);
        hand.reset();
        PerformerInput in;
        in.vibratoDepth = 12.5;
        long n = 48000L * 6;
        volatile double sink = 0.;
        auto t0 = std::chrono::steady_clock::now();
        for (long k = 0; k < n; ++k) {
            in.pitchHz = 146.83 * std::pow(2., ((k / 12000) % 5) / 12.);
            sink = sink + hand.process(in, 1., true, k == 0, 0.);
        }
        double wall = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        std::fprintf(f, "component,left_hand_alone_with_vibrato,48000,1,6.0,%.4f,%.2f,%.4f\n", wall, 100. * wall / 6., wall / n * 1e6);
    }
    std::fclose(f);
    std::printf("R8.1 benchmark written\n");
}
