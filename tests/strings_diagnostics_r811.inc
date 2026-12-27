// R8.1.1 pitch-onset diagnostics: frozen R8.1 (tests/reference/strings_r81_dsp.*) against the
// corrected engine, with matched notes, gate timing, settings and seeds. Included after
// strings_listening_r81.inc.

template <class Ins, class Perf, class In, class Con>
struct OnsetVoice {
    Ins ins;
    Perf perf;
    In input;
    Con c;
    double executed = 0.;
    explicit OnsetVoice(double rate) { ins.setSampleRate(rate); perf.setSampleRate(rate); perf.reset(); }
    float step() {
        input.feedback = &ins.observation();
        input.construction = &c;
        input.fingerTechnique = c.finger;
        auto g = perf.process(input);
        ins.finger = perf.fingerControl();
        executed = perf.executedPitch();
        return ins.process(executed, g, c);
    }
};
using Onset81 = OnsetVoice<strings_r81::Instrument, strings_r81::Performer, strings_r81::PerformerInput, strings_r81::Construction>;
using Onset811 = OnsetVoice<Instrument, Performer, PerformerInput, Construction>;

struct OnsetSetting { const char* name; double human, intonation, port; bool direct, versionDefaultPort; };
// "intonation_off" is also the Portamento 0 case; "module_default" uses each version's own default
// Portamento (R8.1 15 %, R8.1.1 0 %).
const OnsetSetting kOnsetSettings[] = {
    {"humanization_off", 0., .5, 0., false, false}, {"intonation_off", .5, 0., 0., false, false},
    {"module_default", .5, .5, 0., false, true},     {"exaggerated", 1., 1., 0., false, false},
    {"portamento_15", .5, 0., .15, false, false},     {"portamento_100", .5, 0., 1., false, false},
    {"direct", .5, .5, 0., true, false}};
const int kOnsetSettingCount = 7;
const double kOnsetMarks[10] = {.001, .005, .010, .020, .030, .050, .080, .100, .150, .250};
const double kSoundWin[5] = {.020, .050, .100, .150, .250};

struct OnsetCase {
    std::string group;
    double from, to;
    long gap, offset;   // samples: gate-low duration; pitch change relative to the gate rise
    int setting, seed;
};
struct OnsetResult {
    double exec[10], maxExec, sound[4], conf[4], placement;
    double prevDb;   // 5-45 ms: level at the previous fundamental relative to the new one (dB)
};

template <class V>
void applySetting(V& v, const OnsetSetting& s, bool r81) {
    v.input.humanization = s.human;
    v.input.intonation = s.intonation;
    v.input.portamento = s.versionDefaultPort ? (r81 ? .15 : 0.) : s.port;
    v.input.directPitch = s.direct;
}

template <class V>
OnsetResult runOnset(const OnsetCase& k, bool r81) {
    const double rate = 48000.;
    V v(rate);
    v.perf.seed(k.seed);
    applySetting(v, kOnsetSettings[k.setting], r81);
    v.input.gate = true;
    v.input.pitchHz = k.from;
    for (int i = 0; i < 28800; ++i) v.step();   // 0.6 s on the previous note
    const long rise = k.gap, change = rise + k.offset, avail = std::max(rise, change);
    const long end = avail + (long)(.26 * rate);
    std::vector<float> audio;
    OnsetResult r;
    r.maxExec = 0.;
    int m = 0;
    for (long i = std::min(0L, change); i < end; ++i) {
        v.input.gate = i < 0 || i >= rise;
        v.input.pitchHz = i >= change ? k.to : k.from;
        float y = v.step();
        if (i >= avail) {
            audio.push_back(y);
            double e = cents(v.executed, k.to);
            r.maxExec = std::max(r.maxExec, std::fabs(e));
            while (m < 10 && i - avail + 1 >= (long)std::lround(kOnsetMarks[m] * rate)) r.exec[m++] = e;
        }
    }
    for (int w = 0; w < 4; ++w) {
        size_t a = (size_t)(kSoundWin[w] * rate), b = std::min(audio.size(), (size_t)(kSoundWin[w + 1] * rate));
        PitchMeasurement pm = measurePitch(audio.data() + a, b - a, rate, k.to);
        r.sound[w] = pm.errorCents;
        r.conf[w] = pm.confidence;
    }
    r.placement = v.perf.hand.tr.placementCents;
    {
        const size_t a = (size_t)(.005 * rate), n = (size_t)(.04 * rate);
        std::vector<float> w(audio.begin() + a, audio.begin() + a + n);
        for (size_t i = 0; i < n; ++i) w[i] *= (float)(.5 - .5 * std::cos(2. * kPi * i / (n - 1)));
        double p = std::abs(dtft(w.data(), n, rate, k.from)), q = std::abs(dtft(w.data(), n, rate, k.to));
        r.prevDb = 20. * std::log10(std::max(1e-9, p) / std::max(1e-9, q));
    }
    return r;
}

void onsetMatrixR811() {
    std::vector<OnsetCase> cases;
    const double ratios[] = {std::pow(2., 1. / 12), std::pow(2., 2. / 12), std::pow(2., 3. / 12), std::pow(2., 4. / 12),
                             std::pow(2., 5. / 12), std::pow(2., 7. / 12), 2., 4., 7. / 4, 11. / 8, 13. / 8, 9. / 8};
    const double starts[] = {65.41, 98., 164.81, 220., 293.66, 440.};
    int seed = 1;
    for (int s : {1, 2})
        for (double st : starts)
            for (double r : ratios)
                for (int dir = -1; dir <= 1; dir += 2) {
                    double to = dir > 0 ? st * r : st / r;
                    if (to < 65.4 || to > 1050.) continue;
                    cases.push_back({"intervals", st, to, 24000, 0, s, seed++});
                }
    const long gaps[] = {1, 48, 240, 480, 1200, 2400, 4800, 24000, 96000};
    for (int s = 0; s < kOnsetSettingCount; ++s)
        for (long g : gaps)
            for (double to : {207.65, 329.63, 110.}) cases.push_back({"gaps", 164.81, to, g, 0, s, seed++});
    const long offsets[] = {-480, -48, -1, 0, 1, 48, 240};
    for (int s : {1, 2})
        for (long o : offsets)
            for (double to : {207.65, 329.63}) cases.push_back({"timing", 164.81, to, 24000, o, s, seed++});

    std::vector<OnsetResult> res81(cases.size()), res811(cases.size());
    parallelFor((int)cases.size() * 2, [&](int i) {
        int c = i / 2;
        if (i % 2 == 0) res81[c] = runOnset<Onset81>(cases[c], true);
        else res811[c] = runOnset<Onset811>(cases[c], false);
    });

    FILE* f = openCsv("onset_matrix_r811.csv",
                      "version,group,setting,from_hz,to_hz,interval_cents,gap_ms,pitch_offset_ms,seed,"
                      "exec_1ms,exec_5ms,exec_10ms,exec_20ms,exec_30ms,exec_50ms,exec_80ms,exec_100ms,exec_150ms,exec_250ms,"
                      "max_abs_exec_0_250ms,placement_cents,prev_fundamental_db_5_45ms,sound_20_50ms,conf_20_50ms,sound_50_100ms,conf_50_100ms,"
                      "sound_100_150ms,conf_100_150ms,sound_150_250ms,conf_150_250ms");
    for (int v = 0; v < 2; ++v)
        for (size_t c = 0; c < cases.size(); ++c) {
            const OnsetCase& k = cases[c];
            const OnsetResult& r = v == 0 ? res81[c] : res811[c];
            std::fprintf(f, "%s,%s,%s,%.3f,%.3f,%.1f,%.3f,%.3f,%d", v == 0 ? "R8.1" : "R8.1.1", k.group.c_str(),
                         kOnsetSettings[k.setting].name, k.from, k.to, cents(k.to, k.from), k.gap / 48., k.offset / 48., k.seed);
            for (double e : r.exec) std::fprintf(f, ",%.3f", e);
            std::fprintf(f, ",%.3f,%.3f,%.2f", r.maxExec, r.placement, r.prevDb);
            for (int w = 0; w < 4; ++w) std::fprintf(f, ",%.2f,%.3f", r.sound[w], r.conf[w]);
            std::fprintf(f, "\n");
        }
    std::fclose(f);

    // R8.1 vs R8.1.1 summary per group and setting: mean |executed - intended| at each mark.
    FILE* s = openCsv("onset_r81_vs_r811.csv",
                      "group,setting,cases,version,mean_abs_1ms,mean_abs_5ms,mean_abs_10ms,mean_abs_20ms,mean_abs_30ms,"
                      "mean_abs_50ms,mean_abs_80ms,mean_abs_100ms,mean_abs_150ms,mean_abs_250ms,worst_abs_0_250ms,"
                      "mean_abs_sound_50_100ms_confident,confident_windows,mean_prev_fundamental_db_5_45ms");
    for (const char* g : {"intervals", "gaps", "timing"})
        for (int st = 0; st < kOnsetSettingCount; ++st)
            for (int v = 0; v < 2; ++v) {
                double sum[10] = {0}, worst = 0., snd = 0., prev = 0.;
                int n = 0, ns = 0;
                for (size_t c = 0; c < cases.size(); ++c) {
                    if (cases[c].group != g || cases[c].setting != st) continue;
                    const OnsetResult& r = v == 0 ? res81[c] : res811[c];
                    for (int m = 0; m < 10; ++m) sum[m] += std::fabs(r.exec[m]);
                    worst = std::max(worst, r.maxExec);
                    if (r.conf[1] > .8) { snd += std::fabs(r.sound[1]); ++ns; }
                    prev += r.prevDb;
                    ++n;
                }
                if (!n) continue;
                std::fprintf(s, "%s,%s,%d,%s", g, kOnsetSettings[st].name, n, v == 0 ? "R8.1" : "R8.1.1");
                for (int m = 0; m < 10; ++m) std::fprintf(s, ",%.3f", sum[m] / n);
                std::fprintf(s, ",%.3f,%.3f,%d,%.2f\n", worst, ns ? snd / ns : 0., ns, prev / n);
            }
    std::fclose(s);
    std::printf("onset R8.1.1: %d cases x 2 engines\n", (int)cases.size());
}

// Placement-error statistics (articulated and legato), and sustained involuntary motion.
template <class V>
void placementStats(bool r81, bool articulated, std::vector<double>& small, std::vector<double>& shift) {
    const double rate = 48000.;
    for (int seed = 1; seed <= 6; ++seed) {
        V v(rate);
        v.perf.seed(seed);
        v.input.portamento = r81 ? .15 : 0.;
        std::uint32_t lcg = 77u * seed;
        auto next = [&]() { lcg = lcg * 1664525u + 1013904223u; return (lcg >> 8) / double(1u << 24); };
        v.input.gate = true;
        v.input.pitchHz = 146.83;
        for (int i = 0; i < 24000; ++i) v.step();
        for (int k = 0; k < 60; ++k) {
            double semis = std::floor(next() * 31.);   // C2 .. G4 region from D3: -14 .. +16
            v.input.pitchHz = 146.83 * std::pow(2., (semis - 14.) / 12.);
            long ev = v.perf.hand.tr.events;
            if (articulated) { v.input.gate = false; for (int i = 0; i < 2400; ++i) v.step(); v.input.gate = true; }
            for (int i = 0; i < 14400; ++i) v.step();
            if (v.perf.hand.tr.events == ev || v.perf.hand.tr.finger == 0) continue;
            double c = v.perf.hand.tr.placementCents;
            (v.perf.hand.tr.transition == (int)strings::Transition::Shift ? shift : small).push_back(c);
        }
    }
}

template <class V>
void holdInvoluntary(FILE* g, V& v, const char* ver, double hz) {
    v.input.gate = true;
    v.input.pitchHz = hz;
    double s1 = 0., s2 = 0.;
    long n = 0;
    for (long i = 0; i < 48000L * 10; ++i) {
        v.step();
        if (i >= 96000) {
            double a = v.perf.hand.tr.involuntaryCents, b = v.perf.hand.tr.offsetCents;
            s1 += a * a; s2 += b * b; ++n;
        }
    }
    std::fprintf(g, "%s,%.2f,%.3f,%.3f\n", ver, hz, std::sqrt(s1 / n), std::sqrt(s2 / n));
}

void placementDiagnosticsR811() {
    FILE* f = openCsv("placement_r811.csv", "version,articulation,class,notes,rms_cents,p95_abs_cents,max_abs_cents");
    auto stats = [&](const char* ver, const char* art, const char* cls, std::vector<double> x) {
        if (x.empty()) return;
        double sq = 0.;
        for (double& c : x) { sq += c * c; c = std::fabs(c); }
        std::sort(x.begin(), x.end());
        std::fprintf(f, "%s,%s,%s,%d,%.3f,%.3f,%.3f\n", ver, art, cls, (int)x.size(), std::sqrt(sq / x.size()),
                     x[(size_t)(.95 * (x.size() - 1))], x.back());
    };
    for (int a = 0; a < 2; ++a) {
        std::vector<double> s1, h1, s2, h2;
        placementStats<Onset81>(true, a == 0, s1, h1);
        placementStats<Onset811>(false, a == 0, s2, h2);
        const char* art = a == 0 ? "articulated" : "legato";
        stats("R8.1", art, "within_hand", s1); stats("R8.1", art, "shift", h1);
        stats("R8.1.1", art, "within_hand", s2); stats("R8.1.1", art, "shift", h2);
    }
    std::fclose(f);

    FILE* g = openCsv("involuntary_r811.csv", "version,note_hz,involuntary_rms_cents,offset_rms_cents_last_8s");
    for (double hz : {98., 164.81, 220., 293.66, 440.}) {
        Onset81 a(48000.); holdInvoluntary(g, a, "R8.1", hz);
        Onset811 b(48000.); holdInvoluntary(g, b, "R8.1.1", hz);
    }
    std::fclose(g);
    std::printf("placement R8.1.1 done\n");
}

// Legato transitions under a continuous gate, external glissando, bow reversals.
template <class V>
void legatoCase(FILE* f, const char* ver, double from, double to, double port) {
    V v(48000.);
    v.input.intonation = 0.;
    v.input.portamento = port;
    v.input.gate = true;
    v.input.pitchHz = from;
    for (int i = 0; i < 24000; ++i) v.step();
    v.input.pitchHz = to;
    long inter = 0, first = -1, last = -1;
    for (long i = 0; i < 24000; ++i) {
        v.step();
        double a = cents(v.executed, from), b = cents(v.executed, to);
        if (std::fabs(a) > 20. && std::fabs(b) > 20.) { ++inter; if (first < 0) first = i; last = i; }
    }
    std::fprintf(f, "%s,%.2f,%.2f,%.2f,%.3f,%.3f\n", ver, from, to, port, inter / 48., first < 0 ? 0. : (last - first + 1) / 48.);
}

template <class V>
double glissandoError(double port) {
    V v(48000.);
    v.input.intonation = 0.;
    v.input.portamento = port;
    v.input.gate = true;
    v.input.pitchHz = 146.83;
    for (int i = 0; i < 24000; ++i) v.step();
    double worst = 0.;
    for (int i = 0; i < 96000; ++i) {
        v.input.pitchHz = 146.83 * std::pow(2., i / 96000.);
        v.step();
        worst = std::max(worst, std::fabs(cents(v.executed, v.input.pitchHz)));
    }
    return worst;
}

template <class V>
void reversalEvents(FILE* f, const char* ver) {
    V v(48000.);
    v.input.finiteBow = true;
    v.input.gate = true;
    v.input.pitchHz = 196.;
    for (int i = 0; i < 24000; ++i) v.step();
    long ev = v.perf.hand.tr.events;
    for (long i = 0; i < 48000L * 15; ++i) v.step();
    std::fprintf(f, "%s,%d,%ld\n", ver, v.perf.reversals, v.perf.hand.tr.events - ev);
}

void legatoDiagnosticsR811() {
    FILE* f = openCsv("legato_r811.csv", "version,from_hz,to_hz,portamento,intermediate_ms,glide_span_ms");
    for (double port : {0., .05, .15, .5, 1.})
        for (auto pr : {std::make_pair(164.81, 207.65), std::make_pair(164.81, 329.63), std::make_pair(146.83, 164.81),
                        std::make_pair(329.63, 164.81)}) {
            legatoCase<Onset81>(f, "R8.1", pr.first, pr.second, port);
            legatoCase<Onset811>(f, "R8.1.1", pr.first, pr.second, port);
        }
    std::fclose(f);
    FILE* g = openCsv("glissando_r811.csv", "version,portamento,max_abs_error_cents");
    for (double port : {0., .15, 1.}) {
        std::fprintf(g, "R8.1,%.2f,%.4f\n", port, glissandoError<Onset81>(port));
        std::fprintf(g, "R8.1.1,%.2f,%.4f\n", port, glissandoError<Onset811>(port));
    }
    std::fclose(g);
    FILE* h = openCsv("reversals_r811.csv", "version,reversals,finger_events_during_note");
    reversalEvents<Onset81>(h, "R8.1");
    reversalEvents<Onset811>(h, "R8.1.1");
    std::fclose(h);
    std::printf("legato R8.1.1 done\n");
}

// Adaptation across articulated notes (Include instrument changes on a stiffened instrument).
template <class V>
void adaptiveOnset(FILE* f, const char* ver) {
    V v(48000.);
    v.input.intonation = 0.;
    v.input.adaptation = 1.;
    v.input.adaptInstrument = true;
    v.input.portamento = 0.;
    v.c.stiffness = .9;
    const double seq[] = {98., 329.63, 110., 440., 146.83, 261.63, 65.41, 196., 523.25, 98.};
    for (int k = 0; k < 10; ++k) {
        v.input.pitchHz = seq[k];
        v.input.gate = true;
        double at5 = 0., adapt5 = 0.;
        for (int i = 0; i < 48000; ++i) {
            v.step();
            if (i == 240) { at5 = cents(v.executed, seq[k]); adapt5 = v.perf.hand.tr.adaptCents; }
        }
        std::fprintf(f, "%s,%d,%.2f,%.3f,%.3f,%.3f\n", ver, k, seq[k], at5, adapt5, v.perf.hand.tr.adaptCents);
        v.input.gate = false;
        for (int i = 0; i < 4800; ++i) v.step();
    }
}

// Release tails: pitch constant vs. pitch changed 100 ms into the gap.
template <class V>
void releaseTail(FILE* f, const char* ver, bool change) {
    V v(48000.);
    v.input.gate = true;
    v.input.pitchHz = 220.;
    for (int i = 0; i < 48000; ++i) v.step();
    v.input.gate = false;
    std::vector<float> t(48000L * 6 / 10);
    double jump = 0., prev = 0.;
    for (size_t i = 0; i < t.size(); ++i) {
        if (change && i == 4800) v.input.pitchHz = 293.66;
        t[i] = v.step();
        if (i > 0) jump = std::max(jump, (double)std::fabs(t[i] - prev));
        prev = t[i];
    }
    auto win = [&](double a, double b) { return rms(t.data() + (size_t)(a * 48000.), (size_t)((b - a) * 48000.)); };
    std::fprintf(f, "%s,%s,%.4f,%.4f,%.4f,%.4f,%.4f\n", ver, change ? "pitch_change_at_100ms" : "constant", win(0., .05),
                 win(.05, .15), win(.15, .3), win(.3, .6), jump);
}

// Repeated articulations of one pitch: no cumulative drift.
template <class V>
void repeatedNotes(FILE* f, const char* ver) {
    V v(48000.);
    v.input.pitchHz = 196.;
    std::vector<double> off;
    for (int k = 0; k < 60; ++k) {
        v.input.gate = true;
        for (int i = 0; i < 14400; ++i) v.step();
        off.push_back(v.perf.hand.tr.offsetCents);
        v.input.gate = false;
        for (int i = 0; i < 3840; ++i) v.step();
    }
    double a = 0., b = 0., w = 0.;
    for (int k = 0; k < 10; ++k) { a += off[k]; b += off[50 + k]; }
    for (double o : off) w = std::max(w, std::fabs(o));
    std::fprintf(f, "%s,%.3f,%.3f,%.3f,%ld\n", ver, a / 10., b / 10., w, v.perf.hand.tr.events);
}

void preservationDiagnosticsR811() {
    FILE* f = openCsv("adaptive_onset_r811.csv", "version,note,intended_hz,exec_minus_intended_5ms_cents,adapt_cents_5ms,adapt_cents_end");
    adaptiveOnset<Onset81>(f, "R8.1");
    adaptiveOnset<Onset811>(f, "R8.1.1");
    std::fclose(f);
    FILE* g = openCsv("release_r811.csv", "version,case,rms_0_50ms,rms_50_150ms,rms_150_300ms,rms_300_600ms,max_sample_step_v");
    for (bool ch : {false, true}) { releaseTail<Onset81>(g, "R8.1", ch); releaseTail<Onset811>(g, "R8.1.1", ch); }
    std::fclose(g);
    FILE* h = openCsv("repeated_r811.csv", "version,mean_offset_first10_cents,mean_offset_last10_cents,max_abs_offset_cents,finger_events");
    repeatedNotes<Onset81>(h, "R8.1");
    repeatedNotes<Onset811>(h, "R8.1.1");
    std::fclose(h);
    std::printf("preservation R8.1.1 done\n");
}

// ---- cost: frozen R8.1 and R8.1.1 interleaved in one process (same machine load), default settings
template <class V>
double costOnce(const Sequence& s, double seconds) {
    V v(48000.);
    long n = (long)(48000. * seconds);
    float sink = 0.f;
    auto t0 = std::chrono::steady_clock::now();
    for (long k = 0; k < n; ++k) {
        double hz; bool g; s.at(k / 48000., hz, g);
        v.input.pitchHz = hz; v.input.gate = g;
        sink += v.step();
    }
    double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
    if (sink == 12345.f) std::printf(" ");
    return us / n;
}

void costR811() {
    Sequence s;
    const double ph[] = {98., 164.81, 329.63, 146.83, 207.65, 110., 196., 261.63};
    for (int r = 0; r < 4; ++r)
        for (double hz : ph) { s.notes.push_back({hz, .45, .08}); s.notes.push_back({hz * 1.122, .3, 0.}); }
    FILE* f = openCsv("cost_r811.csv", "round,r81_us_per_sample,r811_us_per_sample");
    double a = 0., b = 0.;
    for (int round = 0; round < 6; ++round) {
        double x = costOnce<Onset81>(s, s.total()), y = costOnce<Onset811>(s, s.total());
        std::fprintf(f, "%d,%.4f,%.4f\n", round, x, y);
        if (round > 0) { a += x; b += y; }
    }
    std::fprintf(f, "mean_rounds_1_5,%.4f,%.4f\n", a / 5., b / 5.);
    std::fclose(f);
    std::printf("cost R8.1 %.3f us, R8.1.1 %.3f us per sample\n", a / 5., b / 5.);
}

// ---- R8.1.1 listening comparisons
template <class V>
std::vector<float> renderSeq(const Sequence& s, double seconds, const std::function<void(V&)>& setup,
                             const std::function<void(double, V&)>& control = nullptr) {
    V v(48000.);
    setup(v);
    std::vector<float> out((size_t)(48000. * seconds));
    for (size_t k = 0; k < out.size(); ++k) {
        double t = k / 48000.;
        if (control) control(t, v);
        else { double hz; bool g; s.at(t, hz, g); v.input.pitchHz = hz; v.input.gate = g; }
        out[k] = v.step();
    }
    return out;
}

void listeningR811() {
    const double C2 = 65.406, G2 = 98., A2 = 110., C3 = 130.813, D3 = 146.83, E3 = 164.81, F3 = 174.61, Fs3 = 185.,
                 G3 = 196., Gs3 = 207.65, A3 = 220., B3 = 246.94, C4 = 261.63, D4 = 293.66, E4 = 329.63, G4 = 392., A4 = 440.;
    struct Item { std::string file, description; std::vector<float> audio; };
    std::vector<Item> items(10);
    // 01/02: separately articulated phrase (gates 0.12 s low), Humanization and Intonation 50 %, no vibrato.
    Sequence sa = seqOf({{E3, .8, .12}, {Gs3, .8, .12}, {E3, .8, .12}, {E4, .8, .12}, {E3, .8, .12}, {B3, .8, .12},
                         {G2, .8, .12}, {G3, .8, .12}, {D3, .8, .12}, {A3, .8, .12}, {D4, .8, .12}, {A2, .8, .12},
                         {E3, 1.6, .4}});
    const char* saText = "E3-G#3-E3-E4-E3-B3-G2-G3-D3-A3-D4-A2-E3, 0.8 s notes, gate low 120 ms before each new note (pitch "
                         "and gate change together), Humanization 50 %, Intonation 50 %, no vibrato";
    items[0] = {"01_R81_original_problem.wav", std::string(saText) + ". Frozen R8.1, Portamento 15 % (its default).",
                renderSeq<Onset81>(sa, sa.total() + 2., [](Onset81& v) { v.input.portamento = .15; })};
    items[1] = {"02_R811_corrected.wav", std::string(saText) + ". R8.1.1 defaults (Portamento 0 %).",
                renderSeq<Onset811>(sa, sa.total() + 2., [](Onset811&) {})};
    Sequence sl = seqOf({{D3, .6, .1}, {Fs3, .6, .1}, {D3, .6, .1}, {A3, .6, .1}, {D3, .6, .1}, {D4, .6, .1}, {A3, .6, .1},
                         {Fs3, .6, .1}, {A3, .6, .1}, {E4, .6, .1}, {A3, .6, .1}, {A4, .6, .1}, {A3, .6, .1}, {A2, .6, .1},
                         {C2, .6, .1}, {G2, .6, .1}, {C2, .6, .1}, {C3, .6, .1}, {C4, .6, .1}, {C3, 1.4, .4}});
    items[2] = {"03_repeated_large_leaps.wav", "Ascending and descending thirds, fifths and octaves (D3-F#3-D3-A3-D3-D4-A3-F#3-"
                "A3-E4-A3-A4-A3-A2-C2-G2-C2-C3-C4-C3), 0.6 s notes, 100 ms gate gaps. R8.1.1 defaults.",
                renderSeq<Onset811>(sl, sl.total() + 2., [](Onset811&) {})};
    Sequence sg;
    const double gs[] = {.001, .005, .01, .02, .04};
    const double ph[] = {G2, D3, A3, E4, A3, D3, G2, B3, G3, D4, C4, A3, F3, D3, E3, A2};
    for (int r = 0; r < 5; ++r)
        for (int i = 0; i < 16; ++i) sg.notes.push_back({ph[i], .18, gs[r]});
    sg.notes.push_back({G2, 1.2, .4});
    items[3] = {"04_short_gate_gaps.wav", "16-note figure G2-D3-A3-E4-A3-D3-G2-B3-G3-D4-C4-A3-F3-D3-E3-A2, 180 ms per note, played "
                "five times with gate-low gaps of 1, 5, 10, 20, 40 ms. R8.1.1 defaults.",
                renderSeq<Onset811>(sg, sg.total() + 2., [](Onset811&) {})};
    Sequence sh = seqOf({{G2, 1.5, .25}, {D3, 1.5, .25}, {A3, 1.5, .25}, {E4, 1.5, .25}, {C3, 1.5, .25}, {G3, 1.5, .25},
                         {D4, 1.5, .25}, {A2, 1.5, .25}, {E3, 2., .5}});
    items[4] = {"05_humanized_attacks.wav", "Fifths and leaps, 1.5 s separately bowed notes, Humanization 50 %, Intonation 50 % "
                "(ordinary placement error and correction), vibrato off. R8.1.1 defaults.",
                renderSeq<Onset811>(sh, sh.total() + 2., [](Onset811&) {})};
    Sequence sm = seqOf({{D3, .5, 0}, {E3, .5, 0}, {Fs3, .5, 0}, {G3, .5, 0}, {A3, .5, 0}, {D4, .7, 0}, {A3, .5, 0},
                         {E4, .7, 0}, {A3, .5, 0}, {Fs3, .5, 0}, {D3, .5, 0}, {A2, .7, 0}, {D3, 1.6, .4}});
    const char* smText = "Legato under one continuous gate: D3-E3-F#3-G3-A3-D4-A3-E4-A3-F#3-D3-A2-D3 (shifts on the leaps)";
    items[5] = {"06_clean_legato.wav", std::string(smText) + ", Portamento 0 %.",
                renderSeq<Onset811>(sm, sm.total() + 2., [](Onset811&) {})};
    items[6] = {"07_expressive_portamento.wav", std::string(smText) + ", Portamento 60 %.",
                renderSeq<Onset811>(sm, sm.total() + 2., [](Onset811& v) { v.input.portamento = .6; })};
    items[7] = {"08_external_glissando.wav", "External V/OCT trajectory, Portamento 0 %: D3 held 1 s, glissando up an octave over "
                "3 s, held 1 s, slow sine +-1 semitone at 0.5 Hz for 4 s, glissando down to G2 over 2 s, held 1.5 s.",
                renderSeq<Onset811>(Sequence(), 14.5, [](Onset811&) {}, [=](double t, Onset811& v) {
                    double s = t < 1. ? 0. : t < 4. ? 12. * (t - 1.) / 3. : t < 5. ? 12. : t < 9. ? 12. + std::sin(2. * kPi * .5 * (t - 5.))
                             : t < 11. ? 12. - 19. * (t - 9.) / 2. : -7.;
                    v.input.pitchHz = D3 * std::pow(2., s / 12.);
                    v.input.gate = t < 12.5;
                })};
    Sequence so;
    const double ot[] = {8, 9, 10, 11, 12, 13, 14, 15, 16, 14, 11, 9, 7, 6, 5, 4};
    for (int i = 0; i < 16; ++i) so.notes.push_back({C2 * ot[i] / 4., .55, .1});
    for (int i = 0; i < 8; ++i) so.notes.push_back({C3 * ot[i * 2] / 4., .55, .1});
    so.notes.push_back({C2 * 2., 1.6, .4});
    items[8] = {"09_otonal_articulation.wav", "Separately articulated otonal series: harmonics 8 9 10 11 12 13 14 15 16 14 11 9 7 6 5 4 "
                "of C0 (C3 up to C5 and down to C2), then harmonics 8 10 12 14 16 11 7 5 of C1 (C4 up to C5 and down to E3), "
                "0.55 s notes, 100 ms gaps. R8.1.1 defaults.",
                renderSeq<Onset811>(so, so.total() + 2., [](Onset811&) {})};
    Sequence sf = seqOf({{G2, 3.2, .4}, {E3, .5, 0}, {Fs3, .5, 0}, {G3, .5, 0}, {A3, .5, 0}, {B3, 2.6, .3},
                         {D3, .35, .1}, {D3, .35, .1}, {D3, .35, .1}, {D3, .6, .2}, {D3, .8, 0}, {D4, 1.3, 0}, {G2, 1.6, .3},
                         {C3, .55, 0}, {C3 * 9 / 8., .55, 0}, {C3 * 10 / 8., .55, 0}, {C3 * 11 / 8., .55, 0},
                         {C3 * 12 / 8., .55, 0}, {C3 * 14 / 8., .55, 0}, {C3 * 2., .9, 0}, {C3 * 14 / 8., .5, 0},
                         {C3 * 12 / 8., .5, 0}, {C3 * 10 / 8., 1.2, .3}, {E3, 5., 0},
                         {F3, .4, 0}, {E3, .4, 0}, {164.81 * std::pow(2., -1. / 12.), .4, 0}, {E3, .9, .3},
                         {A2, 1.2, 0}, {Fs3 * 2., 1.6, .3}, {C3, 4., 0}});
    items[9] = {"10_cello_study.wav", "The R8.1 F3 naturalistic study (soft G2 entrance, legato, repeated D3, leaps, otonal "
                "collection, exposed E3, small intervals, A2-F#4, final C3) rendered with R8.1.1: automatic vibrato +-12.5 c, "
                "5.2 Hz, variability 30 %, Portamento 0 %.",
                renderSeq<Onset811>(sf, sf.total() + 3., [](Onset811& v) { v.input.vibratoDepth = 12.5; })};
    (void)G4; (void)A4;

    const std::string dir = outDir + "/listening811";
    double fs = 20.;
    for (auto& it : items) fs = std::max(fs, 5. * std::ceil(peak(it.audio.data(), it.audio.size()) / 19. * 20. / 5.));
    FILE* f = openCsv("listening811_files.csv", "file,engine,seconds,peak_v,rms_v,full_scale_v,description");
    FILE* md = std::fopen((dir + "/LISTENING-GUIDE.md").c_str(), "w");
    std::fprintf(md, "# Strings R8.1.1 listening comparisons\n\nMono, 48 kHz, 24-bit PCM, rendered offline with the module DSP "
                     "(01 uses the frozen R8.1 engine in tests/reference). One common full scale for all files: %.0f V, so "
                     "levels compare directly. Unless stated: construction defaults, Humanization 50 %%, Intonation 50 %%, "
                     "Adaptation 35 %% (Execution only), Automatic pitch interpretation, vibrato off, fixed default seeds. "
                     "Reproduce with `make strings-audit STRINGS_SECTIONS=listening811`.\n\n", fs);
    std::fprintf(md, "## What to listen for\n\n"
                     "- **01 vs 02**: the same separately bowed phrase. In 01 (R8.1) each new note after a gap starts on the "
                     "previous pitch and slides into tune (up to an octave on E3-E4). In 02 every note should begin on its own "
                     "pitch, with at most a few cents of placement error that the player corrects within ~0.2 s.\n"
                     "- **03, 04**: large leaps and very short gaps (down to 1 ms) must also start on pitch.\n"
                     "- **05**: ordinary human placement: listen for subtle, not out-of-tune, intonation.\n"
                     "- **06 vs 07**: identical legato passage; 06 (Portamento 0) changes notes cleanly with finger and bow "
                     "articulation only; 07 (60 %%) slides audibly on the shifts.\n"
                     "- **08**: a V/OCT glissando at Portamento 0 is followed exactly.\n"
                     "- **09**: articulated otonal intervals across registers, each starting on pitch.\n"
                     "- **10**: the R8.1 naturalistic study with the correction; compare with F3 in the R8.1 listening package.\n\n"
                     "| File | Engine | Peak V | RMS V | Settings and trajectory |\n|---|---|---|---|---|\n");
    for (size_t i = 0; i < items.size(); ++i) {
        writeWav(dir + "/" + items[i].file, items[i].audio, 48000., fs);
        double p = peak(items[i].audio.data(), items[i].audio.size()), r = rms(items[i].audio.data(), items[i].audio.size());
        const char* eng = i == 0 ? "R8.1" : "R8.1.1";
        std::fprintf(f, "%s,%s,%.1f,%.3f,%.3f,%.0f,\"%s\"\n", items[i].file.c_str(), eng, items[i].audio.size() / 48000., p, r, fs,
                     items[i].description.c_str());
        std::fprintf(md, "| `%s` | %s | %.2f | %.2f | %s |\n", items[i].file.c_str(), eng, p, r, items[i].description.c_str());
    }
    std::fclose(f);
    std::fclose(md);
    std::printf("listening R8.1.1: %d files\n", (int)items.size());
}
