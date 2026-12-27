// Bowed Strings R8.2 offline diagnostics. Runs the module's own engine, musician and ranges, and the
// frozen R8.1.1 engine where a comparison is useful. Every section writes CSV files.
// Usage: strings-diagnostics <output-dir> [section,section,...]
//   regimes position tuning onset starts identity decay registers held sympathetic crossings inclination
//   ranges energy numerics
//   bench soak listen, or all (= everything except soak and listen)
#include "strings_measure_r82.hpp"

#include <chrono>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#ifdef _WIN32
#include <windows.h>
#include <psapi.h>
#endif

using namespace strings;
using namespace r82;

static std::string outDir;
static std::string path(const char* name) { return outDir + "/" + name; }
static double seconds() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
static double db(double ratio) { return 20. * std::log10(std::max(1e-12, ratio)); }

// Plays for a while and measures the bowed pitch from the slips themselves: the mean of the intervals
// within 4 % of the period (an occasional extra slip is not a higher pitch). NaN if there are too few.
template <class V> static double slipCents(V& v, double playSeconds, double hz, std::vector<float>* sound = nullptr) {
    const int s = v.ins.observation().bowed;
    std::uint64_t last = v.ins.observation().string[s].lastSlip;
    double sum = 0., count = 0., all = 0.;
    for (long n = (long)(playSeconds * v.rate); n > 0; --n) {
        const float y = v.step();
        if (sound) sound->push_back(y);
        const auto& q = v.ins.observation().string[s];
        if (q.lastSlip == last) continue;
        const double gap = double(q.lastSlip - last);
        last = q.lastSlip;
        all += 1.;
        if (std::fabs(gap / q.loopSamples - 1.) < .04) { sum += gap; count += 1.; }
    }
    return count >= 4. && count > .5 * all ? cents(count * v.ins.observation().internalRate / sum, hz) : NAN;
}

// ---------------------------------------------------------------- the instrument alone under a constant gesture
struct Bowed { double slips, irregularity, pitch; Spectrum sound; };
static Bowed bowConstant(int s, double hz, double beta, double force, double speed, double width, double rate = 48000., int os = 0) {
    std::unique_ptr<Instrument> ins(new Instrument);
    ins->setSampleRate(rate, os);
    StopControl stops[kStrings];
    Gesture g;
    Construction c;
    c.bowWidth = width;
    if (hz > openHz(s) * 1.0001) { stops[s].open = false; stops[s].hz = hz; }
    g.inclination = s;
    g.distance = beta * kOpenLength * openHz(s) / hz;
    g.force = force;
    const int n = (int)(rate * 1.), total = (int)(rate * 2.);
    std::vector<float> y;
    double d0 = 0.;
    std::uint64_t n0 = 0, t0 = 0, l0 = 0;
    for (int i = 0; i < total; ++i) {
        g.velocity = std::min(speed, 3. * i / rate);
        const float v = ins->process(stops, g, c);
        const StringObservation& q = ins->observation().string[s];
        if (i == n) { d0 = q.deviation; n0 = q.slipOnsets; t0 = ins->observation().internalTicks; l0 = q.lastSlip; }
        if (i >= n) y.push_back(v);
    }
    const Observation& o = ins->observation();
    const StringObservation& q = o.string[s];
    const double slips = double(q.slipOnsets - n0), periods = double(o.internalTicks - t0) / q.loopSamples;
    Bowed b;
    b.slips = slips / periods;
    b.irregularity = slips > 0. ? (q.deviation - d0) / slips : 1.;
    b.pitch = slips > 3. ? cents(slips * o.internalRate / double(q.lastSlip - l0), hz) : NAN;
    b.sound = spectrumOf(y.data(), y.size(), rate, hz);
    return b;
}
static const char* regimeName(double slips, double irregularity) {
    if (std::fabs(slips - 1.) < .03 && irregularity < .04) return "helmholtz";
    if (slips < .97) return "raucous";
    if (slips > 1.6) return "multiple";
    return irregularity > .1 ? "transitional" : "nearly regular";
}

static void regimes() {
    Csv f(path("regime_map.csv"), "string,semitones,hz,speed_m_s,beta,distance_mm,force_N,force_over_schelleng_max,regime,slips_per_period,irregularity,"
                                  "pitch_error_cents,rms_V,centroid_hz,fundamental_share,upper_share,dominant_partial,harmonic_share");
    const double betas[] = {.3, .235, .17, .13, .1, .07, .05, .035, .025, .018, .012, .009}, phis[] = {.05, .08, .12, .18, .25, .35, .45, .55, .65, .75, .85, 1., 1.3};
    const double semis[] = {0., 5., 12.}, speeds[] = {.15, .08};
    const int B = 12, P = 13, N = 2 * 4 * 3 * B * P;
    std::vector<std::string> rows(N);
    parallel(N, [&](int i) {
        const double phi = phis[i % P], beta = betas[i / P % B], st = semis[i / (P * B) % 3], v = speeds[i / (P * B * 12)];
        const int s = i / (P * B * 3) % 4;
        const double hz = semitone(openHz(s), st), Fmax = schellengMaximumForce(stringPhysics(s, Construction()).impedance, v, beta, rosinFriction(0.));
        const Bowed b = bowConstant(s, hz, beta, phi * Fmax, v, .008);
        char t[400];
        std::snprintf(t, sizeof t, "%s,%.0f,%.3f,%.2f,%.3f,%.2f,%.4f,%.2f,%s,%.3f,%.4f,%.2f,%.4f,%.0f,%.4f,%.4f,%d,%.4f", stringName(s), st, hz, v, beta, 1000. * beta * kOpenLength * openHz(s) / hz,
                      phi * Fmax, phi, regimeName(b.slips, b.irregularity), b.slips, b.irregularity, std::fabs(b.slips - 1.) < .03 ? b.pitch : NAN, b.sound.rms, b.sound.centroid, b.sound.fundamental,
                      b.sound.upper, b.sound.dominant, b.sound.harmonic);
        rows[i] = t;
    });
    for (const std::string& r : rows) f.row("%s", r.c_str());
}

// ---------------------------------------------------------------- POSITION as a technique
static void position() {
    Csv f(path("position_sweep.csv"), "condition,range,string,semitones,hz,knob,technique,slips_wanted,slips_per_period,irregularity,rms_V,level_dBA,centroid_hz,centroid_over_f0,"
                                      "rolloff85_hz,fundamental_share,upper_share,dominant_partial,harmonic_share,aperiodicity,force_N,speed_m_s,distance_mm,resolved_mm,solver_limit_mm");
    struct Condition { const char* name; int range; double adaptation, force, velocity, width; bool replace; };
    const Condition conditions[] = {
        {"automatic", 0, .35, 0, 0, .5, false}, {"automatic", 1, .35, 0, 0, .5, false}, {"automatic", 2, .35, 0, 0, .5, false},
        {"adaptation 0", 1, 0., 0, 0, .5, false}, {"adaptation 1", 1, 1., 0, 0, .5, false},
        {"force x0.6", 1, .35, -.45, 0, .5, false}, {"force x1.6", 1, .35, .45, 0, .5, false},
        {"speed x0.5", 1, .35, 0, -.5, .5, false}, {"speed x2", 1, .35, 0, .5, .5, false},
        {"hair 2 mm", 1, .35, 0, 0, .1, false}, {"hair 16 mm", 1, .35, 0, 0, 1., false},
        {"position replaced", 1, .35, 0, 0, .5, true}};
    const int C = sizeof conditions / sizeof *conditions, K = 21, S = 3;
    const double semis[] = {0., 4., 9.};
    std::vector<std::string> rows(C * 4 * S * K);
    parallel((int)rows.size(), [&](int i) {
        const int k = i % K, q = i / K % S, s = i / (K * S) % 4;
        const Condition& c = conditions[i / (K * S * 4)];
        const double knob = -1. + .1 * k, hz = semitone(openHz(s), semis[q]);
        PanelVoice v(48000., 7 + i);
        v.range = c.range;
        v.in.adaptation = c.adaptation;
        v.in.intonation = 0.;
        v.in.forcedString = s;
        v.in.pitchHz = hz;
        v.in.gate = true;
        v.knob[kForce] = c.force;
        v.knob[kVelocity] = c.velocity;
        v.knob[kBowWidth] = c.width;
        const double technique = rangedValue(kPosition, knob, c.range);
        if (c.replace) {   // the same contact points, set directly: the musician coordinates nothing
            const double y = technique >= 0. ? .1 * std::pow(v.perf.tuning.bridgeDistance / (.1 * kOpenLength), technique) : .1 * std::pow(v.perf.tuning.tastoBeta / .1, -technique);
            v.in.position.replace = true;
            v.in.position.replacement = betaToVolts(y);
        }
        else v.knob[kPosition] = knob;
        v.run(1.5);
        MotionMeter m(v, s);
        double F = 0., V = 0.;
        std::vector<float> y(72000);
        for (float& x : y) { x = v.step(); F += v.last.force / 72000.; V += std::fabs(v.last.velocity) / 72000.; }
        const Motion o = m.read(v);
        const Spectrum p = spectrumOf(y.data(), y.size(), 48000., hz);
        char t[500];
        std::snprintf(t, sizeof t, "%s,%s,%s,%.0f,%.3f,%.2f,%.4f,%.2f,%.3f,%.4f,%.4f,%.2f,%.0f,%.3f,%.0f,%.5f,%.5f,%d,%.4f,%.4f,%.3f,%.4f,%.3f,%.3f,%.3f", c.name, c.range == 0 ? "CLASS" : c.range == 1 ? "CONT" : "ELEC",
                      stringName(s), semis[q], hz, knob, technique, v.perf.trace().slipsWanted, o.slips, o.irregularity, p.rms, db(p.loudness), p.centroid, p.centroid / hz, p.rolloff, p.fundamental, p.upper, p.dominant,
                      p.harmonic, p.aperiodicity, F, V, 1000. * v.last.distance, 1000. * o.distance, 1000. * v.ins.observation().string[s].nearest);
        rows[i] = t;
    });
    for (const std::string& r : rows) f.row("%s", r.c_str());
    // R8.1.1 with its own POSITION knob, for reference
    Csv g(path("position_r811.csv"), "hz,knob,rms_V,level_dBA,centroid_hz,centroid_over_f0,fundamental_share,upper_share,dominant_partial,force_N,beta");
    const double notes[] = {65.406, 82.41, 98., 123.47, 146.83, 185., 220., 277.18, 369.99};
    std::vector<std::string> old(9 * K);
    parallel(9 * K, [&](int i) {
        const double hz = notes[i / K], knob = -1. + .1 * (i % K);
        Voice811 v(48000., 7 + i);
        v.in.pitchHz = hz; v.in.gate = true; v.in.intonation = 0.; v.in.position.intervention = knob;
        v.run(1.5);
        auto y = v.run(1.5);
        const Spectrum p = spectrumOf(y.data(), y.size(), 48000., hz);
        char t[300];
        std::snprintf(t, sizeof t, "%.3f,%.2f,%.4f,%.2f,%.0f,%.3f,%.5f,%.5f,%d,%.3f,%.4f", hz, knob, p.rms, db(p.loudness), p.centroid, p.centroid / hz, p.fundamental, p.upper, p.dominant, v.last.force, v.last.beta);
        old[i] = t;
    });
    for (const std::string& r : old) g.row("%s", r.c_str());
    // Do the upper partials belong to the string? Partials of a stiff string sit above the harmonics by
    // sqrt(1 + B k^2); aliases would not. Strongest partials of molto sul ponticello at two rates.
    Csv h(path("partials_near_bridge.csv"), "string,hz,technique,oversampling,partial,measured_hz,harmonic_hz,stiff_string_hz,cents_from_harmonic,cents_from_stiff,level_dB");
    for (int s = 0; s < 4; ++s)
        for (int os : {2, 4}) {
            Voice82 v(48000., 5, os);
            const double hz = semitone(openHz(s), 4.);
            v.in.forcedString = s; v.in.pitchHz = hz; v.in.gate = true; v.in.human = 0.; v.in.position.intervention = 1.;
            v.run(2.);
            auto y = v.run(2.);
            size_t N = 0;
            const auto p = powerSpectrum(y.data(), y.size(), N);
            const double bin = 48000. / N, B = stringPhysics(s, v.c).inharmonicity * std::pow(hz / openHz(s), 2.), f0 = hz / std::sqrt(1. + B);
            double top = 0.;
            for (double x : p) top = std::max(top, x);
            for (int k = 1; k < 60 && k * hz < 12000.; ++k) {
                const double stiff = k * f0 * std::sqrt(1. + B * k * k), lo = k * hz - .25 * hz, hi = stiff + .25 * hz;
                size_t best = (size_t)(lo / bin);
                for (size_t b = best; b < (size_t)(hi / bin) && b < p.size(); ++b) if (p[b] > p[best]) best = b;
                const double level = 10. * std::log10(p[best] / top);
                if (level > -25.) h.row("%s,%.2f,1.0,%d,%d,%.2f,%.2f,%.2f,%.1f,%.1f,%.1f", stringName(s), hz, os, k, best * bin, k * hz, stiff, cents(best * bin, k * hz), cents(best * bin, stiff), level);
            }
        }
}

// ---------------------------------------------------------------- tuning
static void tuning() {
    struct Note { std::string group, name; double hz; int string; int tuning; double human; bool direct; };
    std::vector<Note> notes;
    char b[64];
    static const char* names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    for (int m = 36; m <= 84; ++m) {
        std::snprintf(b, sizeof b, "%s%d", names[m % 12], m / 12 - 1);
        const double hz = 440. * std::exp2((m - 69) / 12.);
        notes.push_back({"equal temperament", b, hz, -1, 0, 0., false});
        notes.push_back({"equal temperament, humanized", b, hz, -1, 0, 1., false});
        notes.push_back({"equal temperament, Direct", b, hz, -1, 0, 0., true});
    }
    for (double root : {65.40639132514966, 98.0, 110.0, 130.0, 61.735})
        for (int octave = 0; octave < 2; ++octave)
            for (int h = 8; h <= 15; ++h) {
                std::snprintf(b, sizeof b, "%d/8 on %.2f Hz", h, root * (1 << octave));
                notes.push_back({"otonal", b, root * (1 << octave) * h / 8., -1, 0, 0., false});
                notes.push_back({"otonal, pure fifths", b, root * (1 << octave) * h / 8., -1, 1, 0., false});
            }
    for (int s = 0; s < 4; ++s)
        for (double c : {-50., -31.2, -13.7, -5., -2., 0., 2., 5., 13.7, 31.2, 50.}) {
            std::snprintf(b, sizeof b, "%s %+.1f c", stringName(s), c);
            notes.push_back({"near open strings", b, openHz(s) * std::exp2(c / 1200.), -1, 0, 0., false});
        }
    const double shared[] = {110., 146.8323839587038, 164.81, 220., 293.66};
    for (double hz : shared)
        for (int s = 0; s < 4; ++s) {
            const double st = 12. * std::log2(hz / openHz(s));
            if (st < -.01 || st > 24.) continue;
            std::snprintf(b, sizeof b, "%.2f Hz sul %s", hz, stringName(s));
            notes.push_back({"same pitch, every string", b, hz, s, 0, 0., false});
        }
    for (int m = 36; m <= 76; m += 5) {
        std::snprintf(b, sizeof b, "%s%d", names[m % 12], m / 12 - 1);
        notes.push_back({"scordatura B1 G2 C#3 A3", b, 440. * std::exp2((m - 69) / 12.), -1, 2, 0., false});
    }
    struct Result { double attack, early, settled, acoustic, r811; int string; bool open; double finger; };
    std::vector<Result> out(notes.size());
    const double custom[4] = {-100., 0., -100., 0.};
    parallel((int)notes.size(), [&](int i) {
        const Note& n = notes[i];
        Voice82 v(48000., 11 + i);
        v.in.human = n.human; v.in.directPitch = n.direct; v.in.forcedString = n.string; v.in.pitchHz = n.hz;
        openStrings(n.tuning, custom, v.c.openHz);
        v.run(.1);
        v.in.gate = true;
        const int s0 = v.perf.hand.string;
        Result& r = out[i];
        r.attack = cents(v.perf.executedPitch(), n.hz) - (n.human > 0. ? v.perf.hand.tr.offsetCents : 0.);
        v.run(.15);
        r.early = slipCents(v, .35, n.hz);
        v.run(2.5);
        { std::vector<float> y; r.settled = slipCents(v, 2., n.hz, &y);
          const PitchMeasurement m = measurePitch(y.data(), y.size(), 48000., n.hz); r.acoustic = m.confidence > .85 ? m.errorCents : NAN; }
        r.string = v.perf.hand.string; r.open = v.perf.hand.open; r.finger = cents(v.perf.executedPitch(), n.hz);
        (void)s0;
        Voice811 w(48000., 11 + i);
        w.in.humanization = n.human > 0. ? .5 : 0.; w.in.directPitch = n.direct; w.in.pitchHz = n.hz; w.in.gate = true;
        w.run(3.1);
        auto y = w.run(2.);
        const PitchMeasurement m = measurePitch(y.data(), y.size(), 48000., n.hz);
        r.r811 = m.confidence > .85 ? m.errorCents : NAN;
    });
    Csv f(path("tuning_audit.csv"), "group,note,hz,string,open,finger_minus_request_cents,attack_executed_error_cents,bowed_error_0.15_0.5s_cents,bowed_error_settled_cents,acoustic_error_settled_cents,r811_acoustic_error_cents");
    std::map<std::string, std::vector<int>> groups;
    std::vector<std::string> order;
    for (size_t i = 0; i < notes.size(); ++i) {
        const Note& n = notes[i];
        const Result& r = out[i];
        f.row("%s,%s,%.4f,%s,%d,%.3f,%.4f,%.3f,%.3f,%.3f,%.3f", ('"' + n.group + '"').c_str(), n.name.c_str(), n.hz, stringName(r.string), r.open, r.finger, r.attack, r.early, r.settled, r.acoustic, r.r811);
        if (!groups.count(n.group)) order.push_back(n.group);
        groups[n.group].push_back((int)i);
    }
    Csv g(path("tuning_summary.csv"), "group,notes,measured,attack_executed_max_abs,early_mean_abs,early_p95_abs,settled_mean_abs,settled_p95_abs,settled_max_abs,acoustic_mean_abs,acoustic_p95_abs,r811_mean_abs,r811_p95_abs");
    std::printf("tuning (cents): group | settled bowed mean/p95/max | acoustic mean/p95 | R8.1.1 mean/p95\n");
    for (const std::string& name : order) {
        std::vector<double> at, e, s, a, o;
        for (int i : groups[name]) {
            at.push_back(std::fabs(out[i].attack));
            if (out[i].early == out[i].early) e.push_back(std::fabs(out[i].early));
            if (out[i].settled == out[i].settled) s.push_back(std::fabs(out[i].settled));
            if (out[i].acoustic == out[i].acoustic) a.push_back(std::fabs(out[i].acoustic));
            if (out[i].r811 == out[i].r811) o.push_back(std::fabs(out[i].r811));
        }
        g.row("\"%s\",%d,%d,%.4f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f", name.c_str(), (int)groups[name].size(), (int)s.size(), percentile(at, 1.), average(e), percentile(e, .95), average(s), percentile(s, .95), percentile(s, 1.),
              average(a), percentile(a, .95), average(o), percentile(o, .95));
        std::printf("  %-32s %3d | %.2f %.2f %.2f | %.2f %.2f | %.2f %.2f\n", name.c_str(), (int)groups[name].size(), average(s), percentile(s, .95), percentile(s, 1.), average(a), percentile(a, .95), average(o), percentile(o, .95));
    }
}

// ---------------------------------------------------------------- attacks
static void onset() {
    // Separately articulated notes: executed pitch from the first sample, sounding pitch early in the
    // note, what is left of the previous note, and the time until regular motion begins (four periods
    // before it is confirmed). The sound early in a note may contain other strings that still ring, and
    // then has no single pitch; the slip rate is the pitch of the bowed string alone.
    struct Pair { double from, to; };
    std::vector<Pair> pairs;
    for (double a : {73.42, 110., 164.81, 207.65, 293.66})
        for (double st : {-12., -7., -4., -1., 1., 3., 7., 12., 19.}) { const double b = semitone(a, st); if (b > 65. && b < 800.) pairs.push_back({a, b}); }
    const double gaps[] = {.02, .1, .5};
    const int N = (int)pairs.size() * 3 * 4;
    struct R { double executed[2], sound[2], left[2], slip[2][2], regular; };
    std::vector<R> r(N);
    parallel(N, [&](int i) {
        const Pair& p = pairs[i / 12];
        const double gap = gaps[i / 4 % 3];
        auto study = [&](auto& v, int k) {
            v.in.gate = true; v.in.pitchHz = p.from; v.run(.6);
            v.in.gate = false; v.run(gap);
            v.in.gate = true; v.in.pitchHz = p.to;
            double worst = 0.;
            std::vector<float> y;
            std::uint64_t onsets = 0, first[2] = {}, last[2] = {};
            int count[2] = {};
            bool even[2] = {true, true};
            for (int n = 0; n < 17280; ++n) {
                y.push_back(v.step());
                worst = std::max(worst, std::fabs(cents(v.perf.executedPitch(), p.to)));
                const auto& w = v.bowed();
                const int j = n < 10080 ? 0 : 1;       // 60-210 ms, 210-360 ms
                if (w.slipOnsets != onsets && n >= 2880) {
                    if (count[j] && std::fabs(double(w.lastSlip - last[j]) / w.loopSamples - 1.) > .06) even[j] = false;
                    if (!count[j]++) first[j] = w.lastSlip;
                    last[j] = w.lastSlip;
                }
                onsets = w.slipOnsets;
            }
            r[i].executed[k] = worst;
            for (int j = 0; j < 2; ++j)
                r[i].slip[k][j] = even[j] && count[j] > 4 ? cents(v.ins.observation().internalRate * (count[j] - 1) / double(last[j] - first[j]), p.to) : NAN;
            const YinResult q = yin(y.data() + 2880, 7200, 48000., p.to / 1.35, p.to * 1.35);
            r[i].sound[k] = q.aperiodicity < .3 ? cents(48000. / q.period, p.to) : NAN;
            r[i].left[k] = db(std::abs(dtft(y.data() + 240, 2400, 48000., p.from)) / std::abs(dtft(y.data() + 240, 2400, 48000., p.to)));
        };
        Voice811 a(48000., 3 + i); a.in.intonation = 0.; study(a, 0);
        Voice82 b(48000., 3 + i); b.in.intonation = 0.; b.in.adaptation = .35;
        study(b, 1);
        Voice82 c(48000., 3 + i); c.in.intonation = 0.; c.in.gate = true; c.in.pitchHz = p.from; c.run(.6); c.in.gate = false; c.run(gap); c.in.gate = true; c.in.pitchHz = p.to;
        r[i].regular = 600.;
        for (int n = 0; n < 28800; ++n) { c.step(); if (n > 240 && c.ins.observation().string[c.perf.hand.string].regular >= 4 && c.ins.observation().bowed == c.perf.hand.string) { r[i].regular = std::max(0., n / 48. - 4000. / p.to); break; } }
    });
    Csv f(path("onset.csv"), "from_hz,to_hz,gap_ms,r811_executed_error_max_cents,r82_executed_error_max_cents,r811_sounding_60_210ms_cents,r82_sounding_60_210ms_cents,r811_slip_rate_60_210ms_cents,r82_slip_rate_60_210ms_cents,r811_slip_rate_210_360ms_cents,r82_slip_rate_210_360ms_cents,r811_previous_note_dB,r82_previous_note_dB,r82_time_to_regular_ms");
    std::vector<double> x[2], y[2], z[2][2], t;
    for (int i = 0; i < N; ++i) {
        const Pair& p = pairs[i / 12];
        f.row("%.2f,%.2f,%.0f,%.3f,%.3f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.1f,%.1f,%.1f", p.from, p.to, 1000. * gaps[i / 4 % 3], r[i].executed[0], r[i].executed[1], r[i].sound[0], r[i].sound[1], r[i].slip[0][0], r[i].slip[1][0], r[i].slip[0][1], r[i].slip[1][1], r[i].left[0], r[i].left[1], r[i].regular);
        for (int k = 0; k < 2; ++k) {
            x[k].push_back(r[i].executed[k]);
            if (std::isfinite(r[i].sound[k])) y[k].push_back(std::fabs(r[i].sound[k]));
            for (int j = 0; j < 2; ++j) if (std::isfinite(r[i].slip[k][j])) z[k][j].push_back(std::fabs(r[i].slip[k][j]));
        }
        t.push_back(r[i].regular);
    }
    std::printf("onsets (%d): executed pitch error max R8.1.1 %.2f c, R8.2 %.2f c; sounding at 60-210 ms median |error| %.1f c -> %.1f c, p90 %.1f -> %.1f; regular motion after %.0f ms (median), %.0f ms (p90)\n", N,
                percentile(x[0], 1.), percentile(x[1], 1.), median(y[0]), median(y[1]), percentile(y[0], .9), percentile(y[1], .9), median(t), percentile(t, .9));
    std::printf("  no single pitch in that window: R8.1.1 %d, R8.2 %d\n", N - (int)y[0].size(), N - (int)y[1].size());
    for (int j = 0; j < 2; ++j)
        std::printf("  bowed string by its slip rate at %s ms: median |error| %.1f c -> %.1f c, p90 %.1f -> %.1f; not regular throughout: %d -> %d\n", j ? "210-360" : "60-210", median(z[0][j]), median(z[1][j]),
                    percentile(z[0][j], .9), percentile(z[1][j], .9), N - (int)z[0][j].size(), N - (int)z[1][j].size());

    // Notes that settle into a wrong motion (split tone, wolf, stuck string): forty players, five speeds.
    Csv k(path("stuck_notes.csv"), "string,semitones,hz,engine,players,not_ordinary_0.35_0.75s,not_ordinary_2_2.5s");
    const int players = 40;
    double all = 0., early[2] = {}, late[2] = {};
    for (int s = 0; s < 4; ++s) for (int st = 0; st <= 12; ++st) for (int engine = 0; engine < 2; ++engine) {
        const double hz = semitone(openHz(s), st);
        std::vector<double> a(players), b(players);
        parallel(players, [&](int i) {
            auto slips = [&](auto& v, double seconds) {
                const auto o0 = v.bowed().slipOnsets, t0 = v.ins.observation().internalTicks;
                v.run(seconds);
                return double(v.bowed().slipOnsets - o0) / (double(v.ins.observation().internalTicks - t0) / v.bowed().loopSamples);
            };
            // the same speeds for both: half an octave slower to faster (one unit was two octaves in R8.1.1)
            auto play = [&](auto& v) { v.in.pitchHz = hz; v.in.velocity.intervention = (i % 5 - 2) * (engine ? .25 : .125); v.in.gate = true; v.run(.35); a[i] = slips(v, .4); v.run(1.25); b[i] = slips(v, .5); };
            if (engine) { Voice82 v(48000., 500 + i); v.in.forcedString = s; play(v); } else { Voice811 v(48000., 500 + i); play(v); }
        });
        int x = 0, y = 0;
        for (int i = 0; i < players; ++i) { x += std::fabs(a[i] - 1.) > .15; y += std::fabs(b[i] - 1.) > .15; }
        k.row("%s,%d,%.2f,%s,%d,%d,%d", stringName(s), st, hz, engine ? "R8.2" : "R8.1.1", players, x, y);
        early[engine] += x; late[engine] += y;
        if (engine) all += players;
    }
    std::printf("  notes not in ordinary motion at 0.35-0.75 s: R8.1.1 %.1f %%, R8.2 %.1f %%; still at 2-2.5 s: %.1f %%, %.1f %%\n", 100. * early[0] / all, 100. * early[1] / all, 100. * late[0] / all, 100. * late[1] / all);
}

// ---------------------------------------------------------------- how long a string at rest needs
// Time from the first contact until ordinary motion begins (four periods before it is confirmed): the
// player's own strokes in both versions, and the instrument alone over bow force and acceleration.
struct StartClock {
    std::uint64_t onsets = 0, last = 0;
    int run = 0;
    template <class Q> bool regular(const Q& q, std::uint64_t now) {
        if (q.slipOnsets == onsets) return false;
        const double gap = double(now - last) / q.loopSamples;
        run = onsets && std::fabs(gap - 1.) < .05 ? run + 1 : 0;
        onsets = q.slipOnsets; last = now;
        return run >= 4;
    }
};
static void starts() {
    const int players = 24;
    Csv f(path("note_starts.csv"), "string,semitones,hz,engine,players,regular_after_ms_median,regular_after_ms_p90,periods_median");
    std::vector<double> ms[4][2], periods[4][2];
    for (int s = 0; s < 4; ++s) for (int st = 0; st <= 11; ++st) for (int engine = 0; engine < 2; ++engine) {
        const double hz = semitone(openHz(s), st);
        std::vector<double> t(players);
        parallel(players, [&](int i) {
            auto play = [&](auto& v) {
                StartClock c;
                v.in.pitchHz = hz; v.in.gate = true;
                t[i] = 1000.;
                for (int n = 0; n < 48000; ++n) { v.step(); if (c.regular(v.bowed(), v.ins.observation().internalTicks)) { t[i] = std::max(0., n / 48. - 4000. / hz); break; } }
            };
            if (engine) { Voice82 v(48000., 700 + i); v.in.forcedString = s; play(v); } else { Voice811 v(48000., 700 + i); play(v); }
        });
        for (double x : t) { ms[s][engine].push_back(x); periods[s][engine].push_back(x * hz / 1000.); }
        f.row("%s,%d,%.2f,%s,%d,%.0f,%.0f,%.1f", stringName(s), st, hz, engine ? "R8.2" : "R8.1.1", players, median(t), percentile(t, .9), median(t) * hz / 1000.);
    }
    for (int s = 0; s < 4; ++s)
        std::printf("  first octave of the %s string from rest: ordinary motion after %.0f ms (p90 %.0f, %.0f periods); R8.1.1 at the same pitches %.0f ms (p90 %.0f, %.0f periods)\n", stringName(s), median(ms[s][1]), percentile(ms[s][1], .9), median(periods[s][1]),
                    median(ms[s][0]), percentile(ms[s][0], .9), median(periods[s][0]));
    Csv g(path("start_map.csv"), "string,semitones,hz,acceleration_m_s2,force_over_schelleng_max,periods_until_ordinary_motion_median");
    const double acc[] = {.3, .5, .8, 1.2, 1.8, 2.7, 4., 6., 9., 14.}, rel[] = {.4, .55, .7, .85, 1., 1.2, 1.4, 1.7};
    const Construction c;
    const FrictionCurve curve = rosinFriction(c.rosin);
    std::vector<double> map(8 * 80);
    parallel((int)map.size(), [&](int i) {
        const int s = i / 160, st = i / 80 % 2 * 5, a = i % 10, r = i % 80 / 10;
        const double hz = semitone(openHz(s), st), L = kOpenLength * openHz(s) / hz, Z = stringSpec(s).density * 2. * kOpenLength * openHz(s);
        std::vector<double> t;
        for (int seed = 0; seed < 7; ++seed) {
            std::unique_ptr<Instrument> body(new Instrument);
            Instrument& ins = *body;
            ins.setSampleRate(48000.); ins.seed(seed + 1);
            StopControl stops[kStrings];
            for (int k = 0; k < kStrings; ++k) { stops[k].open = true; stops[k].hz = openHz(k); }
            stops[s].open = st == 0; stops[s].hz = hz;
            Gesture b;
            b.distance = .1 * L; b.inclination = s; b.force = rel[r] * schellengMaximumForce(Z, .15, .1, curve); b.velocity = 0.;
            for (int n = 0; n < 480; ++n) ins.process(stops, b, c);
            StartClock clock;
            double when = 60.;
            for (int n = 0; n < (int)(48000. * 60. / hz); ++n) {
                b.velocity = std::min(.15, acc[a] * n / 48000.);
                ins.process(stops, b, c);
                if (clock.regular(ins.observation().string[s], ins.observation().internalTicks)) { when = std::max(0., n * hz / 48000. - 4.); break; }
            }
            t.push_back(when);
        }
        map[i] = median(t);
    });
    double least[4] = {60., 60., 60., 60.};
    for (int i = 0; i < (int)map.size(); ++i) {
        const int s = i / 160, st = i / 80 % 2 * 5;
        g.row("%s,%d,%.2f,%.1f,%.2f,%.1f", stringName(s), st, semitone(openHz(s), st), acc[i % 10], rel[i % 80 / 10], map[i]);
        least[s] = std::min(least[s], map[i]);
    }
    std::printf("  best start the instrument allows at any force and acceleration: %.0f, %.0f, %.0f, %.0f periods (C, G, D, A)\n", least[0], least[1], least[2], least[3]);
    // What a quick start depends on: the same over the useful part of the map (force 0.55 to 1.2 of the
    // maximum, acceleration 0.8 to 9 m/s^2), with one property of the model changed at a time.
    struct Variant { const char* name; double torsion, corner, width, coupling, damping, stiffness; };
    const Variant variants[] = {{"as built", 2., 5.5, .008, 0., 0., 0.}, {"no torsion", 1e6, 5.5, .008, 0., 0., 0.}, {"half the torsional impedance, active from 2 f0", 1., 2., .008, 0., 0., 0.}, {"point contact", 2., 5.5, 0., 0., 0., 0.},
                                {"rigid bridge", 2., 5.5, .008, -14., 0., 0.}, {"string losses x3", 2., 5.5, .008, 0., 1.585, 0.}, {"perfectly flexible strings", 2., 5.5, .008, 0., 0., -10.}};
    Csv k(path("start_dependence.csv"), "variant,string,periods_until_ordinary_motion_median,fastest_tenth");
    const double ratio0 = kTorsionRatio, corner0 = kTorsionCornerRatio;
    for (const Variant& q : variants) {
        kTorsionRatio = q.torsion; kTorsionCornerRatio = q.corner;
        std::printf("  %-46s", q.name);
        for (int s = 0; s < kStrings; ++s) {
            const double useful[] = {.8, 1.2, 1.8, 2.7, 4., 6., 9.}, load[] = {.55, .7, .85, 1., 1.2};
            const double hz = semitone(openHz(s), 4.), L = kOpenLength * openHz(s) / hz, Z = stringSpec(s).density * 2. * kOpenLength * openHz(s), most = schellengMaximumForce(Z, .15, .1, curve);
            Construction w;
            w.coupling = q.coupling; w.damping = q.damping; w.stiffness = q.stiffness; w.bowWidth = q.width;
            std::vector<double> t(35 * 9);
            parallel((int)t.size(), [&](int i) {
                std::unique_ptr<Instrument> body(new Instrument);
                Instrument& ins = *body;
                ins.setSampleRate(48000.); ins.seed(i % 9 + 1);
                StopControl stops[kStrings];
                for (int j = 0; j < kStrings; ++j) { stops[j].open = true; stops[j].hz = openHz(j); }
                stops[s].open = false; stops[s].hz = hz;
                Gesture b;
                b.distance = .1 * L; b.inclination = s; b.force = load[i / 9 / 7] * most * (1. + .02 * (i % 9 - 4)); b.velocity = 0.;
                for (int n = 0; n < 480; ++n) ins.process(stops, b, w);
                StartClock clock;
                t[i] = 60.;
                for (int n = 0; n < (int)(48000. * 60. / hz); ++n) {
                    b.velocity = std::min(.15, useful[i / 9 % 7] * n / 48000.);
                    ins.process(stops, b, w);
                    if (clock.regular(ins.observation().string[s], ins.observation().internalTicks)) { t[i] = std::max(0., n * hz / 48000. - 4.); break; }
                }
            });
            k.row("\"%s\",%s,%.1f,%.1f", q.name, stringName(s), median(t), percentile(t, .1));
            std::printf(" | %s %3.0f (%2.0f)", stringName(s), median(t), percentile(t, .1));
        }
        std::printf("\n");
    }
    kTorsionRatio = ratio0; kTorsionCornerRatio = corner0;
    // Loudest moments of a restless legato melody (three notes a second over three octaves, twenty
    // default players, five minutes each), before LEVEL and the output limiter.
    Csv p(path("melody_peaks.csv"), "engine,notes,peak_median_V,peak_p99_V,peak_max_V,notes_above_8V_percent");
    for (int engine = 0; engine < 2; ++engine) {
        std::vector<std::vector<double>> part(20);
        parallel(20, [&](int i) {
            auto play = [&](auto& v) {
                Random r;
                r.seed(i + 1);
                v.in.finiteBow = i % 2; v.in.gate = true;
                for (int note = 0; note < 900; ++note) {
                    v.in.pitchHz = semitone(65.40639132514966, std::floor(r.uniform() * 38.));
                    double top = 0.;
                    for (int n = 0; n < 16000; ++n) top = std::max(top, (double)std::fabs(v.step()));
                    part[i].push_back(top);
                }
            };
            if (engine) { Voice82 v(48000., 902 + i); play(v); } else { Voice811 v(48000., 902 + i); play(v); }
        });
        std::vector<double> all;
        for (auto& x : part) all.insert(all.end(), x.begin(), x.end());
        const double loud = 100. * std::count_if(all.begin(), all.end(), [](double x) { return x > 8.; }) / all.size();
        p.row("%s,%d,%.2f,%.2f,%.2f,%.2f", engine ? "R8.2" : "R8.1.1", (int)all.size(), median(all), percentile(all, .99), percentile(all, 1.), loud);
        std::printf("  restless melody, peaks of %d notes, %s: median %.2f V, 99 %% %.2f V, greatest %.2f V, %.2f %% of the notes above 8 V\n", (int)all.size(), engine ? "R8.2" : "R8.1.1", median(all), percentile(all, .99), percentile(all, 1.), loud);
    }
}

// ---------------------------------------------------------------- one pitch, several strings
static void identity() {
    Csv f(path("string_identity.csv"), "hz,string,open,length_mm,impedance_kg_s,inharmonicity,force_N,distance_mm,rms_V,centroid_hz,upper_share,t60_free_s,h1_dB,h2_dB,h3_dB,h4_dB,h5_dB,h6_dB,h7_dB,h8_dB,h9_dB,h10_dB");
    struct Case { double hz; int s; };
    std::vector<Case> cases;
    for (double hz : {146.8323839587038, 220., 293.6647679174076, 329.6275569128699})
        for (int s = 0; s < 4; ++s) { const double st = 12. * std::log2(hz / openHz(s)); if (st > -.01 && st < 25.) cases.push_back({hz, s}); }
    std::vector<std::string> rows(cases.size());
    parallel((int)cases.size(), [&](int i) {
        const Case& c = cases[i];
        Voice82 v(48000., 5);
        v.in.human = 0.; v.in.forcedString = c.s; v.in.pitchHz = c.hz; v.in.gate = true;
        v.run(2.);
        auto y = v.run(2.);
        const double F = v.last.force, d = v.last.distance;
        const Spectrum p = spectrumOf(y.data(), y.size(), 48000., c.hz);
        const auto h = harmonicAmplitudes(y.data(), y.size(), 48000., c.hz, 10);
        v.in.gate = false;
        v.run(.4);
        const double a = v.ins.stringEnergy(c.s);
        v.run(1.);
        const double b = v.ins.stringEnergy(c.s), L = kOpenLength * openHz(c.s) / c.hz;
        const StringPhysics& q = v.ins.physics(c.s);
        char t[500], *w = t;
        w += std::sprintf(w, "%.3f,%s,%d,%.1f,%.3f,%.3g,%.3f,%.1f,%.4f,%.0f,%.4f,%.2f", c.hz, stringName(c.s), v.perf.hand.open, 1000. * L, q.impedance, q.inharmonicity * std::pow(c.hz / openHz(c.s), 2.), F, 1000. * d, p.rms, p.centroid,
                          p.upper, 60. / std::max(1e-6, 10. * std::log10(a / b)));
        for (double x : h) w += std::sprintf(w, ",%.1f", db(x / h[0]));
        rows[i] = t;
    });
    for (const std::string& r : rows) f.row("%s", r.c_str());
}

// ---------------------------------------------------------------- how long an open string rings
// Each open string alone (hands on the other three), bowed, then left: the decay of its partials as Q.
// The measured column is one real cello (Mansour et al. 2016, Part 1, Fig. 8; docs/Strings/data).
static void decay() {
    static const int measured[2][12] = {{563, 810, 181, 601, 296, 334, 543, 505, 505, 563, 372, 410}, {630, 337, 477, 490, 426, 502, 490, 553, 744, 579, 579, 490}};
    const int P = 12;
    double q[8][P], at[8][P];
    parallel(8, [&](int i) {
        const int s = i / 2;
        const double hz = openHz(s);
        std::vector<float> y;
        if (i % 2) {
            Voice811 v(48000., 5);
            v.in.humanization = 0.; v.in.pitchHz = hz; v.in.gate = true;
            v.run(1.5); v.in.gate = false; v.run(.4);
            y = v.run(12.);
        }
        else {
            Voice82 v(48000., 5);
            v.in.human = 0.; v.in.forcedString = s; v.in.pitchHz = hz; v.in.gate = true;
            for (int n = 0; n < 48000 * 14; ++n) {
                if (n == 72000) v.in.gate = false;
                v.in.feedback = &v.ins.observation(); v.in.construction = &v.c;
                const Gesture g = v.perf.process(v.in);
                StopControl stops[kStrings];
                for (int k = 0; k < kStrings; ++k) {
                    stops[k] = v.perf.stops()[k];
                    if (k != s) { stops[k].open = false; stops[k].hz = 1.3 * openHz(k); stops[k].pressure = 0.; }
                }
                const float x = v.ins.process(stops, g, v.c);
                if (n >= 91200) y.push_back(x);
            }
        }
        for (int k = 0; k < P; ++k) {
            double amplitude = 0.;
            const double f = peakNear(y.data(), 48000, 48000., hz * (k + 1), .02 * hz * (k + 1), &amplitude);
            const size_t W = 9600, H = 2400;       // the partial's level every 50 ms, a line through its first 25 dB
            double n = 0., t = 0., l = 0., tt = 0., tl = 0., first = 0., ll = 0.;
            for (size_t b = 0; b + W <= y.size(); b += H) {
                const double level = db(std::abs(dtft(y.data() + b, W, 48000., f))), time = b / 48000.;
                if (b == 0) first = level;
                if (level < first - 25. || level < -160.) break;           // or down to rounding noise
                n += 1.; t += time; l += level; tt += time * time; tl += time * level; ll += level * level;
            }
            const double slope = (n * tl - t * l) / std::max(1e-12, n * tt - t * t);   // dB/s
            const double residual = std::sqrt(std::max(0., (ll - l * l / n - slope * slope * (tt - t * t / n)) / n));
            at[i][k] = f;
            q[i][k] = n < 3. || residual > 2. ? NAN : 3.14159265358979 * f * 8.685889638 / std::max(1e-9, -slope);   // not one decay: too weak to tell
        }
    });
    Csv f(path("open_string_q.csv"), "string,partial,hz,Q_measured_on_a_cello,Q_R8.2,Q_R8.1.1");
    for (int s = 0; s < kStrings; ++s) {
        std::printf("  open %s, Q of partials 1-4: R8.2 %.0f %.0f %.0f %.0f, R8.1.1 %.0f %.0f %.0f %.0f\n", stringName(s), q[2 * s][0], q[2 * s][1], q[2 * s][2], q[2 * s][3], q[2 * s + 1][0], q[2 * s + 1][1], q[2 * s + 1][2], q[2 * s + 1][3]);
        for (int k = 0; k < P; ++k)
            f.row("%s,%d,%.1f,%s,%.0f,%.0f", stringName(s), k + 1, at[2 * s][k], s == 0 || s == 2 ? std::to_string(measured[s / 2][k]).c_str() : "", q[2 * s][k], q[2 * s + 1][k]);
    }
    // The bridge the strings hang on: magnitude of its admittance, mean of the four notches and each notch.
    Csv g(path("bridge_admittance.csv"), "hz,mean,C,G,D,A");
    const BridgeMode* modes;
    const int count = bridgeModes(&modes);
    for (double hz = 50.; hz < 8000.; hz *= std::exp2(1. / 48.)) {
        std::complex<double> y[5] = {};
        for (int m = 0; m < count; ++m) {
            const std::complex<double> d(0., hz * modes[m].hz / modes[m].q), h = modes[m].mobility * d / (modes[m].hz * modes[m].hz - hz * hz + d);
            y[0] += h;
            for (int s = 0; s < kStrings; ++s) y[1 + s] += h * std::pow(notchShape(m, s), 2.);
        }
        g.row("%.2f,%.5f,%.5f,%.5f,%.5f,%.5f", hz, std::abs(y[0]), std::abs(y[1]), std::abs(y[2]), std::abs(y[3]), std::abs(y[4]));
    }
    // The same bridge with all strings damped and with all strings free, from the constants the instrument
    // uses. The free strings hang on it as Z_in = -i Z cot(kL). Measured counterpart: Fig. 9a of the paper.
    Csv h(path("bridge_free_strings.csv"), "hz,damped,free");
    Construction reference;
    for (int i = 1000; i <= 6000; ++i) {
        const double hz = .1 * i;
        std::complex<double> y = 0., z = 0.;
        for (int m = 0; m < count; ++m) {
            const std::complex<double> d(0., hz * modes[m].hz / modes[m].q);
            y += modes[m].mobility * d / (modes[m].hz * modes[m].hz - hz * hz + d);
        }
        for (int s = 0; s < kStrings; ++s) {
            const StringPhysics p = stringPhysics(s, reference);
            const double ratio = hz / p.hz, lag = kPi * ratio / std::sqrt((1. + p.inharmonicity * ratio * ratio) / (1. + p.inharmonicity));
            const std::complex<double> kL(lag, -.5 * decayRate(p, hz) / p.hz);
            z += std::complex<double>(0., -p.impedance) / std::tan(kL);
        }
        h.row("%.1f,%.5f,%.5f", hz, std::abs(y), std::abs(1. / (1. / y + z)));
    }
}

// ---------------------------------------------------------------- the register question
// What changes from low to high notes: brightness, sharpness of the travelling corner (partials of the
// bridge force against an ideal 1/n sawtooth), sound off the harmonic series (bow noise), and how much
// the first partials move over six seconds of an unvibrated, humanized note.
static void registers() {
    Csv f(path("register.csv"), "hz,engine,rms_V,centroid_hz,share_above_2k,share_above_4k,force_partial4_re_sawtooth_dB,force_partial8_re_sawtooth_dB,force_partial12_re_sawtooth_dB,off_harmonic_dB,partial_movement_sd_dB");
    std::vector<double> notes;
    for (int m = 36; m <= 88; m += 2) notes.push_back(440. * std::exp2((m - 69) / 12.));
    std::vector<std::string> rows(notes.size() * 3);
    parallel((int)rows.size(), [&](int i) {
        const double hz = notes[i / 3];
        const int e = i % 3;
        std::vector<float> y, b;
        auto play = [&](auto& v) { v.in.pitchHz = hz; v.in.gate = true; v.run(2.); for (int n = 0; n < 288000; ++n) { y.push_back(v.step()); b.push_back((float)v.ins.observation().bridgeForce); } };
        if (e == 0) { Voice811 v(48000., 4); play(v); } else { Voice82 v(48000., 4); v.c.mute = e == 2; play(v); }
        size_t N = 0;
        const auto p = powerSpectrum(y.data(), 131072, N);
        double t = 0., c = 0., a2 = 0., a4 = 0.;
        for (size_t k = 1; k < p.size(); ++k) { const double q = k * 48000. / N; t += p[k]; c += p[k] * q; if (q > 2000.) a2 += p[k]; if (q > 4000.) a4 += p[k]; }
        const double g = refinePitch(b.data(), 96000, 48000., hz);
        const auto h = harmonicAmplitudes(b.data(), 96000, 48000., g, 12);
        double noise = 0.;
        int blocks = 0;
        std::vector<std::vector<double>> level(6);
        for (size_t n = 0; n + 9600 <= y.size(); n += 9600, ++blocks) {
            const double q = refinePitch(y.data() + n, 9600, 48000., hz);
            noise += nonHarmonicEnergyDb(y.data() + n, 9600, 48000., q, 6);
            for (int k = 0; k < 6; ++k) level[k].push_back(db(std::abs(dtft(y.data() + n, 9600, 48000., (k + 1) * q))));
        }
        double sd = 0.;
        for (const auto& q : level) { const double m = average(q); double s = 0.; for (double x : q) s += (x - m) * (x - m); sd += std::sqrt(s / q.size()) / 6.; }
        auto saw = [&](int n) { return db(n * h[n - 1] / h[0]); };
        char s[300];
        std::snprintf(s, sizeof s, "%.2f,%s,%.4f,%.0f,%.4f,%.5f,%.1f,%.1f,%.1f,%.1f,%.2f", hz, e == 0 ? "R8.1.1" : e == 1 ? "R8.2" : "R8.2 unplayed strings damped", rms(y.data(), y.size()), c / t, a2 / t, a4 / t, saw(4), saw(8), saw(12), noise / blocks, sd);
        rows[i] = s;
    });
    for (const std::string& r : rows) f.row("%s", r.c_str());
}

// ---------------------------------------------------------------- held notes
// How steady the level of a held note is with the default player: spread (5 to 95 %) of 100 ms levels
// over eight seconds. Notes that share a partial with a free string swell and fade as the finger
// wanders by a cent or two through the resonance.
static void held() {
    Csv f(path("held_notes.csv"), "note,hz,string,open,spread_r811_dB,spread_r82_dB,spread_r82_light_vibrato_dB,spread_r82_unplayed_strings_damped_dB");
    const int players = 12;
    static const char* names[] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};
    std::vector<double> all[4];
    for (int m = 36; m <= 76; ++m) {
        const double hz = 440. * std::exp2((m - 69) / 12.);
        std::vector<double> r[4];
        for (auto& x : r) x.resize(players);
        int string = 0;
        bool open = false;
        parallel(players * 4, [&](int i) {
            const int k = i % 4, seed = 20 + i / 4;
            std::vector<float> y;
            auto play = [&](auto& v) { v.in.pitchHz = hz; v.in.gate = true; v.run(1.); y = v.run(8.); };
            if (k == 0) { Voice811 v(48000., seed); play(v); }
            else {
                Voice82 v(48000., seed);
                if (k == 2) v.in.vibratoDepth = 13.;
                if (k == 3) v.c.mute = 1.;
                play(v);
                if (i == 1) { string = v.perf.hand.string; open = v.perf.hand.open; }
            }
            std::vector<double> level;
            for (size_t b = 0; b + 4800 <= y.size(); b += 4800) level.push_back(db(rms(y.data() + b, 4800)));
            r[k][i / 4] = percentile(level, .95) - percentile(level, .05);
        });
        f.row("%s%d,%.2f,%s,%d,%.1f,%.1f,%.1f,%.1f", names[m % 12], m / 12 - 1, hz, stringName(string), open, median(r[0]), median(r[1]), median(r[2]), median(r[3]));
        for (int k = 0; k < 4; ++k) all[k].push_back(median(r[k]));
        if (median(r[1]) > 2.) std::printf("  %s%d: level spread %.1f dB (R8.1.1 %.1f, with light vibrato %.1f, unplayed strings damped %.1f)\n", names[m % 12], m / 12 - 1, median(r[1]), median(r[0]), median(r[2]), median(r[3]));
    }
    std::printf("  median of 41 notes: R8.1.1 %.1f dB, R8.2 %.1f, with light vibrato %.1f, damped %.1f\n", median(all[0]), median(all[1]), median(all[2]), median(all[3]));
}

// ---------------------------------------------------------------- sympathetic strings
static void sympathetic() {
    Csv f(path("sympathetic.csv"), "bowed_string,bowed_hz,setting,energy_C_J,energy_G_J,energy_D_J,energy_A_J,rms_V,ring_after_release_1s_dB,ring_after_release_3s_dB");
    struct Case { int s; double hz; const char* setting; double mute, ring; };
    std::vector<Case> cases;
    const double G2 = openHz(1);
    for (double hz : {G2, G2 * std::exp2(10. / 1200.), G2 * std::exp2(30. / 1200.), 2. * G2, 110., 130.81, 146.8323839587038 * .75, 146.8323839587038, 164.81})
        for (int k = 0; k < 3; ++k) cases.push_back({0, hz, k == 0 ? "natural" : k == 1 ? "suppressed" : "ELEC longest", k == 1 ? 1. : 0., k == 2 ? -7. : 0.});
    for (int h = 8; h <= 15; ++h)   // otonal notes on C2, bowed on the G, D or A string
        for (int k = 0; k < 2; ++k) cases.push_back({-1, openHz(0) * 2. * h / 8., k == 0 ? "natural" : "suppressed", k == 1 ? 1. : 0., 0.});
    std::vector<std::string> rows(cases.size());
    parallel((int)cases.size(), [&](int i) {
        const Case& c = cases[i];
        Voice82 v(48000., 5);
        v.in.human = 0.; v.in.forcedString = c.s; v.in.pitchHz = c.hz; v.c.mute = c.mute; v.c.ring = c.ring; v.in.gate = true;
        v.run(3.);
        double e[4] = {}, level = 0.;
        auto y = v.run(.5);
        level = rms(y.data(), y.size());
        for (int n = 0; n < 9600; ++n) { v.step(); if (n % 16 == 0) for (int s = 0; s < 4; ++s) e[s] += v.ins.stringEnergy(s) / 600.; }
        v.in.gate = false;
        v.run(.9);
        auto a = v.run(.2);
        v.run(1.8);
        auto b = v.run(.2);
        char t[300];
        std::snprintf(t, sizeof t, "%s,%.3f,%s,%.3g,%.3g,%.3g,%.3g,%.4f,%.1f,%.1f", stringName(v.perf.hand.string), c.hz, c.setting, e[0], e[1], e[2], e[3], level, db(rms(a.data(), a.size()) / level), db(rms(b.data(), b.size()) / level));
        rows[i] = t;
    });
    for (const std::string& r : rows) f.row("%s", r.c_str());
    // Through the resonance: notes near partials of the open strings, in steps of a cent or two. Exactly
    // in tune the open string takes the partial (a tuned absorber at the bridge); beside it, it can add.
    Csv h(path("sympathetic_detuning.csv"), "note,detuning_cents,setting,rms_V,partial1_dB,partial2_dB,partial3_dB,energy_of_the_resonating_string_J,ring_0.5_to_1s_after_release_dB");
    struct Tuned { const char* note; double hz; int bowed, open; };
    const Tuned tuned[] = {{"D4 on the A string; open D rings", 2. * openHz(2), 3, 2}, {"G3 on the D string; open G rings", 2. * openHz(1), 2, 1}, {"C3 on the G string; open C rings", 2. * openHz(0), 1, 0}, {"A2 on the G string; open A rings", 110., 1, 3}};
    const double detune[] = {-50, -30, -20, -14, -10, -7, -5, -3.5, -2.5, -1.5, -1, -.5, 0, .5, 1, 1.5, 2.5, 3.5, 5, 7, 10, 14, 20, 30, 50};
    std::vector<std::string> sweep(4 * 25 * 2);
    parallel((int)sweep.size(), [&](int i) {
        const Tuned& n = tuned[i / 50];
        const double cents_ = detune[i % 50 / 2], hz = n.hz * std::exp2(cents_ / 1200.);
        Voice82 v(48000., 5);
        v.in.human = 0.; v.in.adaptation = 0.; v.in.directPitch = true; v.in.forcedString = n.bowed; v.in.pitchHz = hz; v.in.gate = true; v.c.mute = i % 2;
        v.run(4.);
        auto y = v.run(2.);
        const double e = v.ins.stringEnergy(n.open), level = rms(y.data(), y.size());
        const double f = refinePitch(y.data(), y.size(), 48000., hz);
        const auto a = harmonicAmplitudes(y.data(), y.size(), 48000., f, 3);
        v.in.gate = false;
        v.run(.5);
        auto z = v.run(.5);
        char t[300];
        std::snprintf(t, sizeof t, "%s,%.1f,%s,%.4f,%.1f,%.1f,%.1f,%.3g,%.1f", n.note, cents_, i % 2 ? "suppressed" : "natural", level, db(a[0]), db(a[1]), db(a[2]), e, db(rms(z.data(), z.size()) / level));
        sweep[i] = t;
    });
    for (const std::string& r : sweep) h.row("%s", r.c_str());
    // Energy of every string over time: a bowed octave above the open G, then release.
    Csv g(path("sympathetic_trace.csv"), "time_s,setting,energy_C_J,energy_G_J,energy_D_J,energy_A_J");
    for (int k = 0; k < 2; ++k) {
        Voice82 v(48000., 5);
        v.in.human = 0.; v.in.forcedString = 0; v.in.pitchHz = 98.; v.in.pitchHz = openHz(1); v.c.mute = k; v.in.gate = true;
        double e[4] = {};
        for (int n = 0; n < 48000 * 6; ++n) {
            if (n == 48000 * 3) v.in.gate = false;
            v.step();
            for (int s = 0; s < 4; ++s) e[s] += v.ins.stringEnergy(s) / 960.;
            if (n % 960 == 959) { g.row("%.3f,%s,%.3g,%.3g,%.3g,%.3g", n / 48000., k ? "suppressed" : "natural", e[0], e[1], e[2], e[3]); for (double& x : e) x = 0.; }
        }
    }
}

// ---------------------------------------------------------------- crossings and legato
static void crossings() {
    struct Pair { const char* name; double from, to; int a, b; };
    const Pair pairs[] = {{"D-A open A", 196., 220., 2, 3}, {"A-D down", 220., 196., 3, 2}, {"G-D open", 97.999, 146.832, 1, 2}, {"D-G open", 146.832, 97.999, 2, 1}, {"C-G open", 65.406, 97.999, 0, 1},
                          {"G-C open", 97.999, 65.406, 1, 0}, {"F#3-B3 stopped", 185., 246.94, 2, 3}, {"B3-F#3 stopped", 246.94, 185., 3, 2}, {"E2-B2 stopped", 82.41, 123.47, 0, 1}, {"B2-E2 stopped", 123.47, 82.41, 1, 0},
                          {"G-A leap", 97.999, 220., 1, 3}, {"A-G leap", 220., 97.999, 3, 1}, {"C-A leap", 65.406, 220., 0, 3}, {"A-C leap", 220., 65.406, 3, 0}};
    const int P = 14, seeds = 8;
    struct R { double half, e80, regular, r100, r300, both, middle, clicks; };
    std::vector<R> r(P * seeds);
    parallel(P * seeds, [&](int i) {
        const Pair& p = pairs[i / seeds];
        Voice82 v(48000., 40 + i % seeds);
        v.in.forcedString = p.a; v.in.pitchHz = p.from; v.in.gate = true;
        auto before = v.run(1.2);
        double ref = 0.;
        for (size_t n = 24001; n < before.size(); ++n) ref = std::max(ref, (double)std::fabs(before[n] - before[n - 1]));
        v.in.forcedString = p.b; v.in.pitchHz = p.to;
        R q = {-1., -1., -1., 0., 0., 0., 0., 0.};
        std::vector<double> e;
        double last = before.back(), step = 0., after = 0.;
        for (int n = 0; n < 48000; ++n) {
            const double y = v.step();
            const Observation& o = v.ins.observation();
            if (n < 9600) step = std::max(step, std::fabs(y - last)); else if (n > 38400) after = std::max(after, std::fabs(y - last));
            last = y;
            double sum = 0.;
            for (int s = 0; s < 4; ++s) sum += o.string[s].force;
            if (q.half < 0. && sum > .1 && o.string[p.b].force > .5 * sum) q.half = n / 48.;
            if (q.half >= 0. && q.regular < 0. && o.string[p.b].regular >= 4) q.regular = std::max(q.half, n / 48. - 4000. / p.to);   // when it began
            if (o.string[p.a].force > .02 && o.string[p.b].force > .02) q.both += 1. / 48.;
            for (int s = std::min(p.a, p.b) + 1; s < std::max(p.a, p.b); ++s) q.middle = std::max(q.middle, o.string[s].force);
            if (n % 48 == 0) e.push_back(v.ins.stringEnergy(p.b));
            if (n == 4800) q.r100 = 10. * std::log10(v.ins.stringEnergy(p.a) / v.ins.stringEnergy(p.b));
            if (n == 14400) q.r300 = 10. * std::log10(v.ins.stringEnergy(p.a) / v.ins.stringEnergy(p.b));
        }
        const int w = std::max(1, (int)(1000. / p.to + .5));
        const double fin = average(std::vector<double>(e.end() - 200, e.end()));
        for (size_t k = 0; k + w < e.size() && q.e80 < 0.; ++k) { double m = 0.; for (int j = 0; j < w; ++j) m += e[k + j] / w; if (m > .8 * fin) q.e80 = (double)k; }
        q.clicks = step / std::max(ref, after);
        r[i] = q;
    });
    Csv f(path("crossings.csv"), "crossing,half_force_ms,energy80_ms,regular_ms_median,regular_ms_p90,both_strings_ms,force_on_strings_between_N,old_over_new_100ms_dB,old_over_new_300ms_dB,largest_step_over_steady");
    for (int p = 0; p < P; ++p) {
        std::vector<double> c[8];
        for (int k = 0; k < seeds; ++k) { const R& q = r[p * seeds + k]; const double x[] = {q.half, q.e80, q.regular, q.r100, q.r300, q.both, q.middle, q.clicks}; for (int j = 0; j < 8; ++j) c[j].push_back(x[j]); }
        f.row("%s,%.1f,%.1f,%.1f,%.1f,%.1f,%.3f,%.1f,%.1f,%.2f", pairs[p].name, median(c[0]), median(c[1]), median(c[2]), percentile(c[2], .9), median(c[5]), percentile(c[6], 1.), median(c[3]), median(c[4]), median(c[7]));
    }
    // One crossing in detail, for the plot.
    Csv t(path("crossing_trace.csv"), "time_ms,inclination,force_G_N,force_D_N,force_A_N,speed_m_s,energy_G_J,energy_D_J,energy_A_J,hz_D,hz_A");
    Voice82 v(48000., 41);
    v.in.human = 0.; v.in.pitchHz = 185.; v.in.gate = true;
    v.run(1.);
    for (int n = -2400; n < 14400; ++n) {
        if (n == 0) v.in.pitchHz = 246.94;
        v.step();
        const Observation& o = v.ins.observation();
        if (n % 24 == 0) t.row("%.2f,%.3f,%.3f,%.3f,%.3f,%.4f,%.3g,%.3g,%.3g,%.3f,%.3f", n / 48., v.last.inclination, o.string[1].force, o.string[2].force, o.string[3].force, v.last.velocity, v.ins.stringEnergy(1), v.ins.stringEnergy(2),
                               v.ins.stringEnergy(3), o.string[2].hz, o.string[3].hz);
    }
    // Legato on one string, R8.1.1 against R8.2, twelve default players: time until the bowed string
    // moves regularly at the new pitch (four periods before it is confirmed), dip of the level, clicks.
    Csv l(path("legato.csv"), "transition,from_hz,to_hz,engine,regular_after_ms_median,regular_after_ms_p90,level_dip_dB_median,largest_step_over_steady_worst");
    struct Leg { const char* name; double from, to; int s; };
    const Leg legs[] = {{"open to finger", 146.832, 164.81, 2}, {"finger placed", 164.81, 185., 2}, {"finger lifted", 185., 164.81, 2}, {"lift to open", 164.81, 146.832, 2}, {"shift up a fifth", 246.94, 369.99, 3}, {"shift down a fifth", 369.99, 246.94, 3},
                        {"octave shift", 164.81, 329.63, 2}, {"low semitone", 69.3, 73.42, 0}};
    struct Result { double settle, dip, step; };
    auto study = [&](auto& v, const Leg& p) -> Result {
        v.in.pitchHz = p.from; v.in.gate = true;
        auto a = v.run(1.2);
        v.in.pitchHz = p.to;
        StartClock clock;
        double settle = 600.;
        std::vector<float> y;
        for (int n = 0; n < 28800; ++n) {
            y.push_back(v.step());
            if (settle == 600. && n > 48 && clock.regular(v.bowed(), v.ins.observation().internalTicks)) settle = std::max(0., n / 48. - 4000. / p.to);
        }
        auto z = v.run(.4);
        auto biggest = [](const std::vector<float>& x, size_t i, size_t n) { double m = 0.; for (size_t k = i + 1; k < n; ++k) m = std::max(m, (double)std::fabs(x[k] - x[k - 1])); return m; };
        const double base = std::min(rms(a.data() + 48000, 9600), rms(z.data(), z.size()));
        const int w = (int)(2.5 * 48000. / std::min(p.from, p.to));
        double dip = 0.;
        for (size_t k = 0; k + w < 12000; k += 48) dip = std::min(dip, db(rms(y.data() + k, w) / base));
        return {settle, dip, biggest(y, 0, 4800) / std::max(biggest(a, 48000, a.size()), biggest(z, 0, z.size()))};
    };
    for (const Leg& p : legs) for (int engine = 0; engine < 2; ++engine) {
        std::vector<double> settle(12), dip(12), step(12);
        parallel(12, [&](int i) {
            Result r;
            if (engine) { Voice82 v(48000., 90 + i); v.in.forcedString = p.s; r = study(v, p); } else { Voice811 v(48000., 90 + i); r = study(v, p); }
            settle[i] = r.settle; dip[i] = r.dip; step[i] = r.step;
        });
        l.row("%s,%.2f,%.2f,%s,%.0f,%.0f,%.1f,%.2f", p.name, p.from, p.to, engine ? "R8.2" : "R8.1.1", median(settle), percentile(settle, .9), median(dip), percentile(step, 1.));
    }
    // Fast notes that keep changing strings: how periodic is each note, and how many slips are regular?
    // (Ringing strings make the R8.2 sound less periodic even when the bowed string is perfectly regular.)
    Csv q(path("string_alternation.csv"), "pattern,notes_per_second,engine,aperiodicity_median,aperiodicity_worst_seed,regular_slips_percent");
    auto et = [](int m) { return 440. * std::exp2((m - 69) / 12.); };
    struct Pattern { const char* name; std::vector<double> hz; double step; };
    const std::vector<Pattern> patterns = {{"F#3-B3", {et(54), et(59)}, .125}, {"F#3-B3", {et(54), et(59)}, .25}, {"open D3-B3", {openHz(2), et(59)}, .165},
                                           {"arpeggio C2 G2 E3 B3", {et(36), et(43), et(52), et(59), et(52), et(43)}, .19},
                                           {"scale E3-C4 across D and A", {et(52), et(54), et(55), et(57), et(59), et(60), et(59), et(57), et(55), et(54)}, .125}};
    auto alternate = [&](auto& v, const Pattern& p, double& aperiodicity, double& regular) {
        v.in.gate = true;
        std::vector<float> y;
        std::vector<std::uint64_t> last(4), n(4);
        double good = 0., all = 0.;
        for (int i = 0; i < 48000 * 4; ++i) {
            v.in.pitchHz = p.hz[(size_t)(i / 48000. / p.step) % p.hz.size()];
            y.push_back(v.step());
            const auto& w = v.bowed();
            const int s = v.bowedIndex();
            if (i > 48000 && w.slipOnsets != n[s] && n[s]) { const double g = double(w.lastSlip - last[s]) / w.loopSamples; if (g < 3.) { all += 1.; good += std::fabs(g - 1.) < .06; } }
            for (int j = 0; j < 4; ++j) if (v.onsets(j) != n[j]) { n[j] = v.onsets(j); last[j] = v.lastSlip(j); }
        }
        double e = 0.; int c = 0;
        for (double t = 1.; t + p.step < 4.; t += p.step, ++c) e += yin(y.data() + (size_t)((t + .3 * p.step) * 48000.), (size_t)(.65 * p.step * 48000.), 48000., 60., 700.).aperiodicity;
        aperiodicity = e / c; regular = 100. * good / std::max(1., all);
    };
    for (const Pattern& p : patterns) for (int engine = 0; engine < 2; ++engine) {
        std::vector<double> a(8), g(8);
        parallel(8, [&](int k) { if (engine) { Voice82 v(48000., 60 + k); alternate(v, p, a[k], g[k]); } else { Voice811 v(48000., 60 + k); alternate(v, p, a[k], g[k]); } });
        q.row("%s,%.1f,%s,%.3f,%.3f,%.0f", p.name, 1. / p.step, engine ? "R8.2" : "R8.1.1", median(a), percentile(a, 1.), median(g));
    }
}

// ---------------------------------------------------------------- bow inclination
static void inclination() {
    Csv f(path("inclination.csv"), "note,force_N,inclination_strings,inclination_deg,force_C_N,force_G_N,force_D_N,force_A_N,slips_C,slips_G,slips_D,slips_A,rms_V");
    const double forces[] = {1.5, 3., 6., 12.};
    const int U = 61;
    std::vector<std::string> rows(4 * U);
    parallel(4 * U, [&](int i) {
        const double F = forces[i / U], u = -.2 + 3.4 * (i % U) / (U - 1.);
        Voice82 v(48000., 5);
        v.in.human = 0.; v.in.forcedString = 2; v.in.pitchHz = 164.81; v.in.gate = true;
        v.in.force.replace = v.in.inclination.replace = true;
        v.in.force.replacement = F; v.in.inclination.replacement = u;
        v.run(.8);
        MotionMeter m[4] = {MotionMeter(v, 0), MotionMeter(v, 1), MotionMeter(v, 2), MotionMeter(v, 3)};
        auto y = v.run(.6);
        const Observation& o = v.ins.observation();
        char t[300], *w = t;
        w += std::sprintf(w, "E3 on D,%.1f,%.3f,%.2f", F, u, inclinationDegrees(u));
        for (int s = 0; s < 4; ++s) w += std::sprintf(w, ",%.3f", o.string[s].force);
        for (int s = 0; s < 4; ++s) w += std::sprintf(w, ",%.2f", o.string[s].force > 1e-3 ? m[s].read(v).slips : 0.);
        std::sprintf(w, ",%.3f", rms(y.data(), y.size()));
        rows[i] = t;
    });
    for (const std::string& r : rows) f.row("%s", r.c_str());
}

// ---------------------------------------------------------------- what the ranges reach
static void ranges() {
    Csv f(path("range_extremes.csv"), "parameter,range,knob,value,meaning,rms_V,centroid_hz,fundamental_share,upper_share,slips_per_period,irregularity,bowed_error_cents,ring_1s_after_release_dB");
    const double knobs[] = {0., .25, .5, .75, 1.};
    const int N = kRangedCount * 3 * 5;
    std::vector<std::string> rows(N);
    parallel(N, [&](int i) {
        const int p = i / 15, r = i / 5 % 3;
        const RangeSpec& s = rangeSpec(p);
        const double u = knobs[i % 5];   // position between each end and neutral, so 0.5 is always neutral
        const double k = s.neutral == s.knobLo ? s.knobLo + u * (s.knobHi - s.knobLo) : u < .5 ? s.knobLo + 2. * u * (s.neutral - s.knobLo) : s.neutral + (2. * u - 1.) * (s.knobHi - s.neutral);
        PanelVoice v(48000., 3);
        v.range = r; v.knob[p] = k; v.in.pitchHz = 164.81; v.in.gate = true; v.in.vibratoContinuous = true;
        if (p == kVibratoRate) v.knob[kVibratoDepth] = .5;
        v.run(2.);
        MotionMeter m(v, v.ins.observation().bowed);
        std::vector<float> y;
        const double e = slipCents(v, 1.5, 164.81, &y);
        const Motion o = m.read(v);
        const Spectrum x = spectrumOf(y.data(), y.size(), 48000., 164.81);
        v.in.gate = false;
        v.run(.95);
        auto z = v.run(.1);
        char t[400];
        const double value = rangedValue(p, k, r);
        std::snprintf(t, sizeof t, "%s,%s,%.4f,%.5g,\"%s\",%.4f,%.0f,%.4f,%.4f,%.3f,%.4f,%.2f,%.1f", s.name, r == 0 ? "CLASS" : r == 1 ? "CONT" : "ELEC", k, value, describe(p, value).c_str(), x.rms, x.centroid, x.fundamental, x.upper, o.slips,
                      o.irregularity, e, db(rms(z.data(), z.size()) / std::max(1e-9, x.rms)));
        rows[i] = t;
    });
    for (const std::string& r : rows) f.row("%s", r.c_str());
    Csv g(path("range_mapping.csv"), "parameter,knob,CLASS,range_0.5,CONT,range_1.5,ELEC");
    for (int p = 0; p < kRangedCount; ++p)
        for (int i = 0; i <= 40; ++i) {
            const RangeSpec& s = rangeSpec(p);
            const double k = s.knobLo + (s.knobHi - s.knobLo) * i / 40.;
            g.row("%s,%.4f,%.6g,%.6g,%.6g,%.6g,%.6g", s.name, k, rangedValue(p, k, 0.), rangedValue(p, k, .5), rangedValue(p, k, 1.), rangedValue(p, k, 1.5), rangedValue(p, k, 2.));
        }
}

// ---------------------------------------------------------------- energy
static void energy() {
    Csv f(path("passivity.csv"), "case,coupling_oct,body_Q_oct,body_size_oct,damping_oct,stiffness_oct,energy_start_J,energy_6s_J,largest_window_rise,recoveries");
    struct Case { const char* name; double coupling, q, size, damping, stiffness; };
    const Case cases[] = {{"natural", 0, 0, 0, 0, 0}, {"rigid bridge", -14, 0, 0, 0, 0}, {"mobility x16", 4, 0, 0, 0, 0}, {"body Q x32", 0, 5, 0, 0, 0}, {"mobility x16 and Q x32", 4, 5, 0, 0, 0}, {"body /8", 0, 0, -3, 0, 0}, {"body x8, mobility x16", 4, 3, 3, 0, 0},
                          {"string losses /128", 0, 0, 0, -7, 0}, {"string losses x128", 0, 0, 0, 7, 0}, {"stiffness x4096", 0, 0, 0, -4, 12}, {"everything", 4, 5, -2, -7, 12}};
    const int N = 11;
    std::vector<std::string> rows(N);
    parallel(N, [&](int i) {
        const Case& k = cases[i];
        std::unique_ptr<Instrument> ins(new Instrument);
        Construction c;
        c.coupling = k.coupling; c.bodyResonance = k.q; c.bodySize = k.size; c.damping = k.damping; c.stiffness = k.stiffness;
        StopControl stops[4];
        stops[1].open = stops[3].open = false; stops[1].hz = 130.8; stops[3].hz = 392.;
        Gesture g;
        for (int n = 0; n < 9600; ++n) ins->process(stops, g, c);
        for (int s = 0; s < 4; ++s) ins->pluck(s, .2 + .1 * s, 1.);
        double prev = 1e9, rise = -1., first = 0.;
        for (int w = 0; w < 196; ++w) {   // windows of two periods of the lowest string
            double e = 0.;
            for (int n = 0; n < 1468; ++n) { ins->process(stops, g, c); if (n % 7 == 0) { e += ins->bridgeEnergy(); for (int s = 0; s < 4; ++s) e += ins->stringEnergy(s); } }
            e /= 210.;
            if (w == 0) first = e; else rise = std::max(rise, e / prev - 1.);
            prev = e;
        }
        char t[300];
        std::snprintf(t, sizeof t, "%s,%.0f,%.0f,%.0f,%.0f,%.0f,%.4g,%.4g,%.5f,%llu", k.name, k.coupling, k.q, k.size, k.damping, k.stiffness, first, prev, rise, (unsigned long long)ins->observation().recoveries);
        rows[i] = t;
    });
    for (const std::string& r : rows) f.row("%s", r.c_str());
}

// ---------------------------------------------------------------- numerical limits
static void numerics() {
    Csv f(path("contact_limits.csv"), "sample_rate,oversampling,internal_rate,string,note,hz,vibrating_length_mm,closest_contact_mm,closest_beta");
    for (double rate : {44100., 48000., 88200., 96000., 192000.})
        for (int s = 0; s < 4; ++s)
            for (double st : {0., 7., 12., 19.}) {
                std::unique_ptr<Instrument> ins(new Instrument);
                ins->setSampleRate(rate);
                StopControl stops[4];
                Gesture g;
                const double hz = semitone(openHz(s), st), L = kOpenLength * openHz(s) / hz;
                if (st > 0.) { stops[s].open = false; stops[s].hz = hz; }
                g.inclination = s; g.distance = .0001; g.force = 1.;
                for (int i = 0; i < 4800; ++i) ins->process(stops, g, Construction());
                f.row("%.0f,%d,%.0f,%s,+%.0f,%.2f,%.1f,%.3f,%.5f", rate, ins->oversample(), ins->observation().internalRate, stringName(s), st, hz, 1000. * L, 1000. * ins->observation().string[s].distance, ins->observation().string[s].distance / L);
            }
    // The same playing at several internal rates: what still changes is the discretisation.
    Csv g(path("oversampling.csv"), "string,hz,technique,oversampling,slips_per_period,bowed_error_cents,rms_V,centroid_hz,fundamental_share,upper_share,off_partial_energy_dB");
    const double ts[] = {0., .5, 1., 1.4};
    std::vector<std::string> rows(4 * 3 * 4 * 3);
    parallel((int)rows.size(), [&](int i) {
        const int os = i % 3 == 0 ? 1 : i % 3 == 1 ? 2 : 4, s = i / 36;
        const double t = ts[i / 3 % 4], hz = semitone(openHz(s), i / 12 % 3 == 0 ? 0. : i / 12 % 3 == 1 ? 5. : 12.);
        Voice82 v(48000., 5, os);
        v.in.human = 0.; v.in.adaptation = 0.; v.in.forcedString = s; v.in.pitchHz = hz; v.in.position.intervention = t; v.in.gate = true;
        v.run(1.5);
        MotionMeter m(v, s);
        std::vector<float> y;
        const double e = slipCents(v, 1.5, hz, &y);
        const Spectrum p = spectrumOf(y.data(), y.size(), 48000., hz);
        char b[300];
        std::snprintf(b, sizeof b, "%s,%.2f,%.1f,%d,%.3f,%.2f,%.4f,%.0f,%.4f,%.4f,%.1f", stringName(s), hz, t, os, m.read(v).slips, e, p.rms, p.centroid, p.fundamental, p.upper, 10. * std::log10(std::max(1e-9, 1. - p.harmonic)));
        rows[i] = b;
    });
    for (const std::string& r : rows) g.row("%s", r.c_str());
}

#include "strings_bench_r82.inc"
#include "strings_listening_r82.inc"

int main(int argc, char** argv) {
    STRINGS_FTZ();
    if (argc < 2) { std::printf("usage: %s <output-dir> [section,...]\n", argv[0]); return 1; }
    outDir = argv[1];
    const std::string want = std::string(",") + (argc > 2 ? argv[2] : "all") + ",";
    struct Section { const char* name; void (*run)(); bool byDefault; };
    const Section sections[] = {{"regimes", regimes, true}, {"position", position, true}, {"tuning", tuning, true}, {"onset", onset, true}, {"starts", starts, true}, {"identity", identity, true}, {"decay", decay, true}, {"registers", registers, true}, {"held", held, true}, {"sympathetic", sympathetic, true},
                                {"crossings", crossings, true}, {"inclination", inclination, true}, {"ranges", ranges, true}, {"energy", energy, true}, {"numerics", numerics, true}, {"bench", bench, true},
                                {"soak", soak, false}, {"listen", listen, false}};
    for (const Section& s : sections) {
        const bool named = want.find(std::string(",") + s.name + ",") != std::string::npos;
        if (!named && !(s.byDefault && want == ",all,")) continue;
        const double t = seconds();
        s.run();
        std::printf("[%s: %.1f s]\n", s.name, seconds() - t);
        std::fflush(stdout);
    }
    return 0;
}
