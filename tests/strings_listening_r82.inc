// Included by strings_diagnostics_r82.cpp: the listening package, groups A to H of the R8.2 brief.
// All material is original. Every take is recorded in volts first; each group then gets one common gain,
// chosen from the loudest peak of the group, so levels can be compared inside a group and nothing clips.
// The only editing is a 50 ms fade where an example is cut while strings still ring.

namespace listening {
constexpr double kRate = 48000.;
struct Mark { double at; std::string text; };
struct Take {
    std::string file, varies, settings, listenFor;
    std::vector<float> y;
    std::vector<Mark> marks;
    Take(const char* f, const char* v, const char* s, const char* l) : file(f), varies(v), settings(s), listenFor(l) { rest(.4); }
    // Where an example ends its strings may still ring: the recording is faded over 50 ms, then silent.
    void rest(double s) {
        const size_t n = std::min(y.size(), (size_t)(.05 * kRate));
        for (size_t i = 0; i < n; ++i) y[y.size() - 1 - i] *= float(i) / n;
        y.insert(y.end(), (size_t)(s * kRate), 0.f);
    }
    void mark(const std::string& t) { marks.push_back({y.size() / kRate, t}); }
};
struct Group { const char* folder; const char* title; std::vector<std::function<Take()>> takes; const char* note; };
struct Note { double hz, seconds, gap; };   // gap 0: legato into the next note

// Plays with a control function of time in 0..1, called at the musician's control rate.
template <class V> void play(Take& t, V& v, double seconds_, const std::function<void(double)>& move = nullptr) {
    const long n = (long)(seconds_ * kRate);
    for (long i = 0; i < n; ++i) { if (move && i % kControlStep == 0) move(double(i) / n); t.y.push_back(v.step()); }
}
template <class V> void melody(Take& t, V& v, const std::vector<Note>& line, double release, const std::function<void(double)>& move = nullptr) {
    double total = release, at = 0.;
    for (const Note& n : line) total += n.seconds;
    auto part = [&](double s) { play(t, v, s, move ? std::function<void(double)>([&](double u) { move((at + u * s) / total); }) : nullptr); at += s; };
    for (const Note& n : line) { v.in.pitchHz = n.hz; v.in.gate = true; part(n.seconds - n.gap); if (n.gap > 0.) { v.in.gate = false; part(n.gap); } }
    v.in.gate = false;
    part(release);
}
// One note with its natural release.
template <class V> void tone(Take& t, V& v, double hz, double hold_, double release, const std::function<void(double)>& move = nullptr) { melody(t, v, {{hz, hold_, 0.}}, release, move); }
inline double et(int midi) { return 440. * std::exp2((midi - 69) / 12.); }
inline double ease(double u) { u = std::max(0., std::min(1., u)); return u * u * (3. - 2. * u); }
// Piecewise path through (time, value) points, eased.
inline double along(double u, const std::vector<std::pair<double, double>>& p) {
    if (u <= p.front().first) return p.front().second;
    for (size_t i = 1; i < p.size(); ++i) if (u <= p[i].first) return p[i - 1].second + (p[i].second - p[i - 1].second) * ease((u - p[i - 1].first) / (p[i].first - p[i - 1].first));
    return p.back().second;
}
// LEVEL in the groups whose loudest attacks would reach the module's output safety (8 V): -6 and -8 dB.
constexpr double kHeadroom = .5, kPerformanceLevel = .4;
inline void technique(PanelVoice& v, double t) { v.knob[kPosition] = knobFor(kPosition, t, v.effective(kPosition)); }

// Old and new side by side: the same request to both engines with their defaults.
static Take compare(const char* file, const char* varies, const char* settings, const char* listenFor, const std::function<void(Take&, Voice811&)>& a, const std::function<void(Take&, PanelVoice&)>& b, bool damped = false) {
    Take t(file, varies, settings, listenFor);
    { Voice811 v(kRate, 21); v.in.humanization = .5; t.mark("R8.1.1"); a(t, v); t.rest(1.); }
    { PanelVoice v(kRate, 21); t.mark("R8.2"); b(t, v); }
    if (damped) { t.rest(1.); PanelVoice v(kRate, 21); v.knob[kSympathetic] = 0.; t.mark("R8.2, unplayed strings damped"); b(t, v); }
    return t;
}

// ---------------------------------------------------------------- A
static std::vector<std::function<Take()>> groupA() {
    std::vector<std::function<Take()>> g;
    auto single = [&](const char* file, double hz, double hold_, double release, const char* what, bool damped = false) {
        g.push_back([=] { return compare(file, "engine", what, "attack, body of the tone, evolution while held, release", [=](Take& t, Voice811& v) { tone(t, v, hz, hold_, release); }, [=](Take& t, PanelVoice& v) { tone(t, v, hz, hold_, release); }, damped); });
    };
    single("A01-open-low-C.wav", openHz(0), 7., 3., "C2 on the open C string, defaults, CLASS", true);
    single("A02-G2.wav", openHz(1), 5., 3., "G2, defaults", true);
    single("A03-D3.wav", openHz(2), 5., 3., "D3, defaults", true);
    single("A04-A3.wav", openHz(3), 5., 3., "A3, defaults", true);
    single("A05-A4.wav", 440., 5., 2., "A4 (stopped A string), defaults");
    g.push_back([] {
        const std::vector<Note> high = {{et(76), 2.4, .5}, {et(81), 2.4, .5}, {et(84), 2.4, 0.}};
        return compare("A06-high-register-E5-A5-C6.wav", "engine", "E5, A5, C6 separately bowed, vibrato about 12 cents", "whether high notes sound bowed and alive rather than static", [=](Take& t, Voice811& v) { v.in.vibratoDepth = 12.; melody(t, v, high, 1.5); },
                       [=](Take& t, PanelVoice& v) { v.knob[kVibratoDepth] = knobFor(kVibratoDepth, 12., 0.); melody(t, v, high, 1.5); });
    });
    single("A07-long-evolving-sustain-E3.wav", et(52), 24., 3., "E3 held for 24 s, infinite bow, defaults");
    g.push_back([] {
        const std::vector<Note> line = {{et(50), .7, 0.}, {et(53), .35, 0.}, {et(55), .35, 0.}, {et(57), 1.05, 0.}, {et(60), .35, 0.}, {et(58), .7, 0.}, {et(57), .35, 0.}, {et(53), .35, 0.}, {et(52), 1.05, .1}, {et(48), .35, 0.}, {et(50), .35, 0.}, {et(52), .35, 0.}, {et(53), .7, 0.}, {et(52), .35, 0.}, {et(50), 1.6, 0.}};
        return compare("A08-legato-phrase.wav", "engine", "original legato phrase in D minor, automatic string choice, light vibrato", "connection between notes; string changes; no slides, no re-attacks", [=](Take& t, Voice811& v) { v.in.vibratoDepth = 9.; melody(t, v, line, 2.); },
                       [=](Take& t, PanelVoice& v) { v.knob[kVibratoDepth] = knobFor(kVibratoDepth, 9., 0.); melody(t, v, line, 2.); });
    });
    g.push_back([] { return compare("A09-bow-reversals-A2.wav", "engine", "A2 held 16 s, finite bow, bow speed x1.5: the bow turns by itself", "whether bow changes are smooth and natural", [](Take& t, Voice811& v) { v.in.finiteBow = true; v.in.velocity.intervention = .29; tone(t, v, 110., 16., 2.); },
                                          [](Take& t, PanelVoice& v) { v.in.finiteBow = true; v.knob[kVelocity] = knobFor(kVelocity, .585, 0.); tone(t, v, 110., 16., 2.); }); });
    g.push_back([] {
        const std::vector<Note> hits = {{98., .6, .25}, {98., .3, .12}, {98., .3, .12}, {146.832, .6, .25}, {110., .3, .1}, {130.81, .3, .1}, {98., 1.2, 0.}};
        return compare("A10-rosin-rich-attacks.wav", "engine", "detached notes, Rosin raised by the same friction amount in both engines", "grain and bite of each attack", [=](Take& t, Voice811& v) { v.c.rosin = .8; melody(t, v, hits, 1.5); },
                       [=](Take& t, PanelVoice& v) { v.knob[kRosin] = knobFor(kRosin, .3, 0.); melody(t, v, hits, 1.5); });
    });
    return g;
}

// ---------------------------------------------------------------- B
static std::vector<std::function<Take()>> groupB() {
    std::vector<std::function<Take()>> g;
    auto same = [&](const char* file, const char* name, double hz, std::vector<int> strings_) {
        g.push_back([=] {
            Take t(file, "the string", (std::string(name) + ", same musician and dynamics, STRING forced").c_str(), "one pitch, but a different vibrating system each time: weight, colour, ring");
            for (int s : strings_) { PanelVoice v(kRate, 31, kHeadroom); v.in.forcedString = s; t.mark(std::string(name) + " on " + stringName(s) + (std::fabs(hz - openHz(s)) < .01 ? " (open)" : "")); tone(t, v, hz, 4., 2.); t.rest(.6); }
            return t;
        });
    };
    same("B01-D3-on-C-G-D.wav", "D3", openHz(2), {0, 1, 2});
    same("B02-A3-on-C-G-D-A.wav", "A3", openHz(3), {0, 1, 2, 3});
    same("B03-D4-on-D-A.wav", "D4", et(62), {2, 3});
    g.push_back([] {
        Take t("B04-open-versus-stopped.wav", "open or stopped", "G2, D3 and A3, each open and then stopped on the string below", "brilliance and length of ring of the open string");
        for (int s = 1; s < 4; ++s) for (int k = 0; k < 2; ++k) { PanelVoice v(kRate, 32, kHeadroom); v.in.forcedString = s - k; t.mark(std::string(s == 1 ? "G2" : s == 2 ? "D3" : "A3") + (k ? " stopped on " : " open ") + stringName(s - k)); tone(t, v, openHz(s), 3., 3.); t.rest(.4); }
        return t;
    });
    g.push_back([] {
        Take t("B05-phrase-sul-C-auto-damped.wav", "string choice and sympathetic strings", "original phrase between C2 and C3, light vibrato", "sul C against automatic choice; what the free strings add");
        const std::vector<Note> line = {{et(36), .8, 0.}, {et(39), .4, 0.}, {et(41), .4, 0.}, {et(43), .8, 0.}, {et(44), .4, 0.}, {et(43), .4, .06}, {et(46), .8, 0.}, {et(48), 1.2, .1}, {et(46), .4, 0.}, {et(43), .4, 0.}, {et(41), .4, 0.}, {et(39), .4, 0.}, {et(38), .8, 0.}, {et(36), 1.8, 0.}};
        for (int k = 0; k < 3; ++k) { PanelVoice v(kRate, 33, kHeadroom); v.knob[kVibratoDepth] = knobFor(kVibratoDepth, 8., 0.); v.in.forcedString = k == 0 ? 0 : -1; v.knob[kSympathetic] = k == 2 ? 0. : .5; t.mark(k == 0 ? "entirely on the C string" : k == 1 ? "automatic string choice" : "automatic, unplayed strings damped"); melody(t, v, line, 3.); t.rest(.8); }
        return t;
    });
    return g;
}

// ---------------------------------------------------------------- C
static std::vector<std::function<Take()>> groupC() {
    std::vector<std::function<Take()>> g;
    auto both = [](Take& t, const char* what, const std::function<void(PanelVoice&)>& run, int seed = 41) {
        for (int k = 0; k < 2; ++k) { PanelVoice v(kRate, seed, kHeadroom); v.knob[kSympathetic] = k ? 0. : .5; t.mark(std::string(what) + (k ? ", strings damped" : ", strings free")); run(v); t.rest(.5); }
    };
    g.push_back([=] {
        Take t("C01-harmonic-relationships.wav", "sympathetic strings free or damped", "A2, G3 and D4, which share partials with open strings; Intonation spread 0; 3 s bowed, 4 s of ring", "while bowed: the shared partial moves into the open string; after the bow: the open string goes on singing");
        for (double hz : {110., 2. * openHz(1), 2. * openHz(2)}) both(t, hz < 120. ? "A2" : hz < 200. ? "G3" : "D4", [&](PanelVoice& v) { v.knob[kIntonation] = 0.; tone(t, v, hz, 3., 4.); });
        return t;
    });
    g.push_back([] {
        Take t("C02-slightly-detuned.wav", "distance from the open A", "A2 (its second partial is the open A) at 0, +7, +14 and +30 cents, Direct pitch", "resonance fades within about ten cents: it depends on frequency, not on note names");
        for (double c : {0., 7., 14., 30.}) { PanelVoice v(kRate, 42, kHeadroom); v.in.directPitch = true; char b[40]; std::snprintf(b, sizeof b, "A2 %+.0f cents", c); t.mark(b); tone(t, v, 110. * std::exp2(c / 1200.), 3., 3.); t.rest(.4); }
        return t;
    });
    g.push_back([=] {
        Take t("C03-otonal-series.wav", "sympathetic strings free or damped", "harmonics 8 to 16 of C1 (C3 to C4), pure fifths tuning, detached", "which harmonics wake the open strings, and how they colour the rests");
        both(t, "8 9 10 11 12 13 14 15 16", [&](PanelVoice& v) { openStrings(kPureFifths, nullptr, v.c.openHz); std::vector<Note> l; for (int h = 8; h <= 16; ++h) l.push_back({openHz(0) * h / 4., 1.1, .5}); melody(t, v, l, 3.); });
        return t;
    });
    g.push_back([] {
        Take t("C04-sustain-and-release.wav", "Sympathetic strings", "G2 bowed on the stopped C string for 4 s, then 8 s of release", "length and colour of the ring");
        for (int k = 0; k < 3; ++k) { PanelVoice v(kRate, 43, kHeadroom); v.in.forcedString = 0; v.range = k == 2 ? 2. : 0.; v.knob[kSympathetic] = k == 0 ? .5 : k == 1 ? 0. : .85; t.mark(k == 0 ? "natural" : k == 1 ? "damped" : "ELEC: open strings lose energy far more slowly"); tone(t, v, openHz(1), 4., 8.); t.rest(.4); }
        return t;
    });
    g.push_back([] {
        Take t("C05-a-string-left-ringing.wav", "nothing: one natural instrument", "open G bowed 2 s, crossing to B3 on the A string for 1.2 s, bow off; then the same with open D and stopped C", "the string the bow has left goes on under the new note");
        { PanelVoice v(kRate, 44, kHeadroom); t.mark("open G, then B3"); melody(t, v, {{openHz(1), 2., 0.}, {et(59), 1.2, 0.}}, 4.); t.rest(.4); }
        { PanelVoice v(kRate, 44, kHeadroom); t.mark("open D, then E2 on C"); melody(t, v, {{openHz(2), 2., 0.}, {et(40), 1.2, 0.}}, 4.); }
        return t;
    });
    g.push_back([] {
        Take t("C06-standard-versus-pure-fifths.wav", "tuning of the open strings", "double stops C-G, G-D, D-A, then harmonics 9, 12, 13.5 and 18 of C1", "beating of equal-tempered fifths against still pure fifths; ring of the harmonics");
        for (int k = 0; k < 2; ++k) {
            PanelVoice v(kRate, 45, kHeadroom); v.range = 1.; openStrings(k ? kPureFifths : kStandard, nullptr, v.c.openHz); t.mark(k ? "pure fifths from C" : "standard");
            v.knob[kInclination] = knobFor(kInclination, .5, 1.);
            for (int s = 0; s < 3; ++s) { v.in.forcedString = s; tone(t, v, v.c.openHz[s], 3.2, 1.2); }
            v.knob[kInclination] = 0.; v.in.forcedString = -1;
            for (double h : {9., 12., 13.5, 18.}) tone(t, v, openHz(0) * h / 4., 1.2, .8);
            t.rest(1.);
        }
        return t;
    });
    g.push_back([=] {
        Take t("C07-otonal-scordatura.wav", "sympathetic strings free or damped", "custom tuning C2 G2 Bb2-31 E3-14: harmonics 4 6 7 10; melody on harmonics 8 to 20", "an instrument whose open strings are a harmonic chord");
        both(t, "4:6:7:10", [&](PanelVoice& v) {
            const double f = openHz(0) / 4.;
            const double c[4] = {0., cents(6. * f, openHz(1)), cents(7. * f, openHz(2)), cents(10. * f, openHz(3))};
            openStrings(kCustom, c, v.c.openHz);
            std::vector<Note> l; for (int h : {8, 10, 12, 14, 12, 15, 14, 20, 18, 16, 14, 12, 10, 8}) l.push_back({f * h, h == 8 || h == 20 ? 1.4 : .7, h % 4 ? 0. : .2});
            melody(t, v, l, 5.);
        }, 46);
        return t;
    });
    return g;
}

// ---------------------------------------------------------------- D
static std::vector<std::function<Take()>> groupD() {
    std::vector<std::function<Take()>> g;
    auto pair = [&](const char* file, const char* settings, const char* listenFor, std::vector<Note> line, double release) {
        g.push_back([=] { return compare(file, "engine", settings, listenFor, [=](Take& t, Voice811& v) { melody(t, v, line, release); }, [=](Take& t, PanelVoice& v) { melody(t, v, line, release); }); });
    };
    pair("D01-same-string-legato.wav", "E3 F#3 G3 A3 G3 F#3 E3 slurred, then the open D", "fingers falling and lifting on one string", {{et(52), .6, 0.}, {et(54), .6, 0.}, {et(55), .6, 0.}, {et(54), .6, 0.}, {et(52), .6, 0.}, {openHz(2), 1., 0.}, {et(52), .6, 0.}, {et(55), 1.2, 0.}}, 1.5);
    pair("D02-slow-crossings.wav", "slurred F#3 (D) and B3 (A), one second each", "the bow rolling to the next string, the old one fading", {{et(54), 1., 0.}, {et(59), 1., 0.}, {et(54), 1., 0.}, {et(59), 1., 0.}, {et(54), 1., 0.}, {et(59), 1.6, 0.}}, 1.5);
    { std::vector<Note> l; for (int i = 0; i < 24; ++i) l.push_back({i % 2 ? et(59) : et(54), .125, 0.}); l.push_back({et(54), 1.2, 0.}); pair("D03-fast-crossings.wav", "the same two notes, eight per second", "clarity without clicks or gaps", l, 1.5); }
    g.push_back([] {
        Take t("D04-crossings-with-bow-changes.wav", "nothing", "G2 D3 B3 D3 pattern, every note a new stroke in the opposite direction", "crossing and change of direction as one movement");
        PanelVoice v(kRate, 51); v.in.finiteBow = true;
        std::vector<Note> l; for (int r = 0; r < 4; ++r) for (double hz : {openHz(1), openHz(2), et(59), openHz(2)}) l.push_back({hz, .34, .012});
        l.push_back({openHz(1), 1.6, 0.});
        melody(t, v, l, 2.);
        return t;
    });
    pair("D05-leaps.wav", "C2 to A3 and back, G2 to E4 and back", "strings in between stay silent", {{openHz(0), 1.1, 0.}, {openHz(3), 1.1, 0.}, {openHz(0), 1.1, 0.}, {openHz(1), 1.1, 0.}, {et(64), 1.1, 0.}, {openHz(1), 1.6, 0.}}, 2.);
    g.push_back([] {
        Take t("D06-bariolage.wav", "nothing", "stopped notes on the A string against the open D, six per second, slurred", "two strings ringing into each other");
        PanelVoice v(kRate, 52);
        std::vector<Note> l; for (int m : {57 + 2, 57 + 4, 57 + 5, 57 + 4, 57 + 2, 57 + 7, 57 + 5, 57 + 4}) for (int k = 0; k < 2; ++k) { l.push_back({et(m), .165, 0.}); l.push_back({openHz(2), .165, 0.}); }
        l.push_back({et(59), 1.5, 0.});
        melody(t, v, l, 2.);
        return t;
    });
    g.push_back([] {
        Take t("D07-return-to-a-ringing-string.wav", "time away from the string", "open G, a short note on D or A, back to the open G; away 0.25 s, 0.5 s, 1 s", "the string is taken up again while it still vibrates: no fresh attack");
        for (double a : {.25, .5, 1.}) { PanelVoice v(kRate, 53); char b[40]; std::snprintf(b, sizeof b, "away %.2f s", a); t.mark(b); melody(t, v, {{openHz(1), 1.3, 0.}, {et(52), a, 0.}, {openHz(1), 1.6, 0.}}, 1.5); t.rest(.4); }
        return t;
    });
    g.push_back([] {
        Take t("D08-glissando.wav", "nothing", "D3 to E4 and back in 9 s through V/OCT, past the open A; Portamento 0", "one continuous pitch on one string, no steps and no string change");
        PanelVoice v(kRate, 54); v.in.gate = true;
        play(t, v, 1., [&](double) { v.in.pitchHz = et(52); });
        play(t, v, 9., [&](double u) { v.in.pitchHz = et(52) * std::exp2(14. / 12. * (.5 - .5 * std::cos(2. * kPi * u))); });
        play(t, v, 1.);
        v.in.gate = false; play(t, v, 1.5);
        return t;
    });
    g.push_back([] {
        Take t("D09-open-and-stopped.wav", "nothing", "legato line alternating open strings and fingers, no vibrato", "open strings do not stick out; fingers do not dull the line");
        PanelVoice v(kRate, 55);
        melody(t, v, {{openHz(1), .5, 0.}, {et(45), .5, 0.}, {et(47), .5, 0.}, {openHz(2), .5, 0.}, {et(52), .5, 0.}, {et(54), .5, 0.}, {openHz(3), .5, 0.}, {et(59), .5, 0.}, {openHz(3), .5, 0.}, {et(55), .5, 0.}, {openHz(2), .5, 0.}, {et(47), .5, 0.}, {openHz(1), 1.6, 0.}}, 3.);
        return t;
    });
    return g;
}

// ---------------------------------------------------------------- E
static std::vector<std::function<Take()>> groupE() {
    std::vector<std::function<Take()>> g;
    auto lean = [](PanelVoice& v, double strings_) { v.range = 1.; v.knob[kInclination] = knobFor(kInclination, strings_, 1.); };
    g.push_back([=] {
        Take t("E01-two-open-strings.wav", "the pair of strings", "INCL half a string away from the played string, CONT", "two strings, one bow: balance and breathing");
        for (int s = 0; s < 3; ++s) { PanelVoice v(kRate, 61, kHeadroom); lean(v, .5); v.in.forcedString = s; t.mark(std::string("open ") + stringName(s) + " and " + stringName(s + 1)); tone(t, v, openHz(s), 4.5, 2.); t.rest(.4); }
        return t;
    });
    g.push_back([=] {
        Take t("E02-stopped-with-open-neighbour.wav", "note and neighbour", "a fingered note with the open string above or below", "a drone that belongs to the same instrument");
        struct D { const char* n; double hz; int s; double u; };
        for (const D& d : {D{"E3 on D, open A", et(52), 2, .5}, D{"E3 on D, open G", et(52), 2, -.5}, D{"B3 on A, open D", et(59), 3, -.5}, D{"C#3 on G, open D", et(49), 1, .5}}) { PanelVoice v(kRate, 62, kHeadroom); lean(v, d.u); v.in.forcedString = d.s; t.mark(d.n); tone(t, v, d.hz, 4., 1.8); t.rest(.4); }
        return t;
    });
    g.push_back([=] {
        Take t("E03-slow-roll-through-both-strings.wav", "bow inclination", "INCL knob turned slowly from the D string to the A string and back in 16 s, open strings", "one string, both, the other: a continuous change of balance");
        PanelVoice v(kRate, 63, kHeadroom); lean(v, 0.); v.in.forcedString = 2;
        t.mark("D string, slowly over to A, and back");
        tone(t, v, openHz(2), 16., 2., [&](double u) { v.knob[kInclination] = knobFor(kInclination, along(u, {{.05, 0.}, {.45, 1.}, {.55, 1.}, {.92, 0.}}), 1.); });
        return t;
    });
    g.push_back([=] {
        Take t("E04-rocking.wav", "speed of the rocking", "INCL modulated by a sine around the middle of D and A: 0.7 Hz, then 3 Hz", "a rocking bow, not a tremolo of volume");
        for (double f : {.7, 3.}) { PanelVoice v(kRate, 64, kHeadroom); lean(v, .5); v.in.forcedString = 2; t.mark(f < 1. ? "0.7 Hz" : "3 Hz"); tone(t, v, openHz(2), 7., 2., [&](double u) { v.knob[kInclination] = knobFor(kInclination, .5 + .5 * std::sin(2. * kPi * f * u * 9.), 1.); }); t.rest(.4); }
        return t;
    });
    g.push_back([] {
        Take t("E05-inclination-replaced-by-CV.wav", "nothing", "INCL in Replace: a slow wandering voltage (0 V C, 1 V G, 2 V D, 3 V A) over four open strings", "the bow goes where the voltage says; strings left behind ring on");
        PanelVoice v(kRate, 65, kHeadroom); v.in.inclination.replace = true; v.in.pitchHz = openHz(1); v.in.gate = true;
        play(t, v, 16., [&](double u) { v.in.inclination.replacement = 1.5 + 1.1 * std::sin(2. * kPi * 1.7 * u) + .6 * std::sin(2. * kPi * 4.3 * u + 1.); });
        v.in.gate = false; play(t, v, 4.);
        return t;
    });
    g.push_back([] {
        Take t("E06-experimental-inclination.wav", "bridge curve and speed of the bow's rotation", "ELEC: bridge flattened until the bow holds four strings; then inclination at 12 Hz", "beyond the real instrument: a bowed four-note chord, and fast strumming with the bow");
        { PanelVoice v(kRate, 66, kHeadroom); v.range = 2.; v.in.inclination.replace = true; v.in.inclination.replacement = 1.5; v.in.pitchHz = openHz(1); t.mark("bridge curve from real to level"); tone(t, v, openHz(1), 9., 4., [&](double u) { v.knob[kBridgeCurve] = ease(u * 1.6); }); t.rest(.5); }
        { PanelVoice v(kRate, 67, kHeadroom); v.range = 2.; v.in.inclination.replace = true; t.mark("inclination swinging over all strings, 1 to 12 Hz"); double ph = 0.; tone(t, v, openHz(1), 8., 4., [&](double u) { ph += (1. + 11. * ease(u)) * kControlStep / kRate; v.in.inclination.replacement = 1.5 - 1.5 * std::cos(2. * kPi * ph); }); }
        return t;
    });
    return g;
}

// ---------------------------------------------------------------- F
static std::vector<std::function<Take()>> groupF() {
    std::vector<std::function<Take()>> g;
    static const char* names[] = {"sul tasto", "ordinario", "bright ordinario", "sul ponticello", "molto sul ponticello", "extreme (ELEC)"};
    static const double stations[] = {-.9, 0., .25, .6, 1., 1.35};
    for (int s = 0; s < 4; ++s)
        g.push_back([=] {
            static const char* files[] = {"F01-continuum-C-string.wav", "F02-continuum-G-string.wav", "F03-continuum-D-string.wav", "F04-continuum-A-string.wav"};
            Take t(files[s], "POSITION only, continuously", "one held note, ELEC range so that the whole path lies on one knob; force, speed and slip rate are the musician's", "a gradual path: the fundamental recedes, partials take over, and it all comes back");
            PanelVoice v(kRate, 71 + s, kHeadroom);
            v.range = v.master = 2.; v.in.forcedString = s;
            const double hz = semitone(openHz(s), s == 0 ? 2. : 4.);
            // stations are held for 4.5 s and joined by 4 s of movement
            std::vector<std::pair<double, double>> p;
            double at = 0.;
            const double total = 6 * 4.5 + 5 * 4. + 6. + 4.5;
            for (int k = 0; k < 6; ++k) { t.marks.push_back({t.y.size() / kRate + at, names[k]}); p.push_back({at / total, stations[k]}); p.push_back({(at + 4.5) / total, stations[k]}); at += 8.5; }
            at += 2.;
            t.marks.push_back({t.y.size() / kRate + at, "ordinario again"});
            p.push_back({at / total, 0.}); p.push_back({1., 0.});
            v.in.pitchHz = hz; v.in.gate = true;
            play(t, v, total, [&](double u) { technique(v, along(u, p)); });
            v.in.gate = false; play(t, v, 1.5);
            return t;
        });
    for (int s = 0; s < 4; ++s)
        g.push_back([=] {
            static const char* files[] = {"F05-held-techniques-C.wav", "F06-held-techniques-G.wav", "F07-held-techniques-D.wav", "F08-held-techniques-A.wav"};
            Take t(files[s], "technique, separately attacked", "each technique as its own note with its own attack", "whether each technique speaks and is recognisable by itself");
            for (int k = 0; k < 6; ++k) { PanelVoice v(kRate, 81 + s, kHeadroom); v.range = v.master = 2.; v.in.forcedString = s; technique(v, stations[k]); t.mark(names[k]); tone(t, v, semitone(openHz(s), s == 0 ? 2. : 4.), 3.6, 1.); t.rest(.3); }
            return t;
        });
    g.push_back([] {
        Take t("F09-registers.wav", "register", "ordinario to sul ponticello (+0.8) and back on C2, A2, E3, C4, A4 and E5, CONT", "the technique in low, middle and high registers");
        for (int m : {36, 45, 52, 60, 69, 76}) { PanelVoice v(kRate, 91, kHeadroom); v.range = v.master = 1.; static const char* n[] = {"C2", "A2", "E3", "C4", "A4", "E5"}; t.mark(n[m == 36 ? 0 : m == 45 ? 1 : m == 52 ? 2 : m == 60 ? 3 : m == 69 ? 4 : 5]); tone(t, v, et(m), 7., 1., [&](double u) { technique(v, along(u, {{.12, 0.}, {.4, .8}, {.65, .8}, {.88, 0.}})); }); t.rest(.3); }
        return t;
    });
    g.push_back([] {
        Take t("F10-adaptation.wav", "Adaptation 35 %, 100 %, 0 %", "E3, ordinario to molto sul ponticello and back, CONT", "the musician must support the technique, not correct it away");
        for (double a : {.35, 1., 0.}) { PanelVoice v(kRate, 92, kHeadroom); v.range = v.master = 1.; v.in.adaptation = a; v.in.forcedString = 2; char b[40]; std::snprintf(b, sizeof b, "Adaptation %.0f %%", 100. * a); t.mark(b); tone(t, v, et(52), 12., 1., [&](double u) { technique(v, along(u, {{.08, 0.}, {.45, 1.}, {.6, 1.}, {.9, 0.}})); }); t.rest(.4); }
        return t;
    });
    g.push_back([] {
        Take t("F11-coordinated-versus-direct.wav", "who controls the bow", "E3: POSITION as technique; POSITION in Replace over the same contact points; R8.1.1's POSITION knob", "coordination of force and speed with the contact point");
        const std::vector<std::pair<double, double>> p = {{.08, 0.}, {.45, 1.}, {.6, 1.}, {.9, 0.}};
        { PanelVoice v(kRate, 93, kHeadroom); v.range = v.master = 1.; v.in.forcedString = 2; t.mark("R8.2, coordinated technique"); tone(t, v, et(52), 12., 1., [&](double u) { technique(v, along(u, p)); }); t.rest(.4); }
        { PanelVoice v(kRate, 93, kHeadroom); v.range = v.master = 1.; v.in.forcedString = 2; v.in.position.replace = true; t.mark("R8.2, contact point set directly, nothing else changes"); tone(t, v, et(52), 12., 1., [&](double u) { v.in.position.replacement = betaToVolts(.1 * std::pow(.0065 / (.1 * kOpenLength * openHz(2) / et(52)), along(u, p))); }); t.rest(.4); }
        { Voice811 v(kRate, 93); v.in.humanization = .5; t.mark("R8.1.1, POSITION knob to its end and back"); tone(t, v, et(52), 12., 1., [&](double u) { v.in.position.intervention = along(u, p); }); }
        return t;
    });
    g.push_back([] {
        Take t("F12-force-and-velocity.wav", "FORCE and VEL at a fixed sul ponticello", "C3 at +0.7: light and fast, light and slow, heavy and fast, heavy and slow", "the Maestro's own FORCE and VEL still shape the technique");
        struct K { const char* n; double f, w; };
        for (const K& k : {K{"as the musician plays it", 0., 0.}, K{"light and fast", -1., .8}, K{"light and slow", -1., -.8}, K{"heavy and fast", 1., .8}, K{"heavy and slow", 1., -.8}}) { PanelVoice v(kRate, 94, kHeadroom); v.range = v.master = 1.; technique(v, .7); v.knob[kForce] = knobFor(kForce, k.f, 1.); v.knob[kVelocity] = knobFor(kVelocity, k.w, 1.); t.mark(k.n); tone(t, v, et(48), 3.8, 1.); t.rest(.3); }
        return t;
    });
    g.push_back([] {
        Take t("F13-from-cello-to-partials.wav", "POSITION, then range, vibrato and force together", "D3 on the G string: a cello note with vibrato becomes a cloud of partials (40 s)", "one unbroken musical gesture from recognisable cello to electronic sound");
        PanelVoice v(kRate, 95, kHeadroom); v.in.forcedString = 1;
        t.mark("vibrato cello tone"); t.marks.push_back({12., "towards the bridge, vibrato fading"}); t.marks.push_back({24., "partials"}); t.marks.push_back({32., "ELEC, lighter and faster"});
        tone(t, v, openHz(2), 40., 3., [&](double u) {
            v.range = along(u, {{.15, 0.}, {.35, 1.}, {.65, 1.}, {.82, 2.}});
            v.knob[kVibratoDepth] = along(u, {{0., .5}, {.25, .5}, {.5, 0.}});
            v.knob[kPosition] = along(u, {{.12, 0.}, {.5, .85}, {.7, 1.}, {.95, 1.}});
            v.knob[kVelocity] = along(u, {{.6, 0.}, {.85, .35}});
            v.knob[kResonance] = .5 + .2 * along(u, {{.6, 0.}, {.9, 1.}});
        });
        return t;
    });
    return g;
}

// ---------------------------------------------------------------- G
static std::vector<std::function<Take()>> groupG() {
    std::vector<std::function<Take()>> g;
    static const char* rangeNames[] = {"CLASS", "CONT", "ELEC"};
    g.push_back([] {
        Take t("G01-neutral-in-three-ranges.wav", "range at neutral settings", "all knobs at their defaults, same seed", "three times the same cello: a range never changes the sound by itself");
        for (int r = 0; r < 3; ++r) { PanelVoice v(kRate, 101); v.range = r; t.mark(rangeNames[r]); melody(t, v, {{et(45), 1.5, 0.}, {et(52), 1.5, 0.}, {et(59), 1.8, 0.}}, 1.5); t.rest(.4); }
        return t;
    });
    // The same knob gesture in every range: down to the left end, through neutral, up to the right end, home.
    // Full force and speed in ELEC are very loud: those files turn LEVEL down, so that the module's output
    // safety (8 V) is not reached and the loudness of the three ranges can be compared inside the file.
    auto sweep = [&](const char* file, const char* name, int p, double hz, bool oneSided, const char* listenFor, double levelDb = 0.) {
        g.push_back([=] {
            Take t(file, name, oneSided ? "knob from its default to the right end and back, 7 s per range" : "knob to the left end, to the right end and home, 9 s per range", listenFor);
            if (levelDb != 0.) {
                char b[160];
                std::snprintf(b, sizeof b, "; LEVEL at %.0f dB in this file, CLASS is therefore quiet and ELEC becomes MUCH louder: start with the volume low", levelDb);
                t.settings += b;
            }
            const RangeSpec& s = rangeSpec(p);
            for (int r = 0; r < 3; ++r) {
                PanelVoice v(kRate, 102, std::pow(10., .05 * levelDb)); v.range = v.master = r;
                v.in.vibratoContinuous = p == kVibratoDepth || p == kVibratoRate;
                if (p == kVibratoRate) v.knob[kVibratoDepth] = knobFor(kVibratoDepth, 20., r);
                t.mark(std::string(rangeNames[r]) + ": " + describe(p, rangeLow(p, r)) + " to " + describe(p, rangeHigh(p, r)));
                tone(t, v, hz, oneSided ? 7. : 9., 1.6, [&](double u) {
                    const double x = oneSided ? along(u, {{.08, 0.}, {.5, 1.}, {.62, 1.}, {.92, 0.}}) : along(u, {{.05, 0.}, {.25, -1.}, {.33, -1.}, {.68, 1.}, {.76, 1.}, {.95, 0.}});
                    v.knob[p] = x >= 0. ? s.neutral + x * (s.knobHi - s.neutral) : s.neutral + x * (s.neutral - s.knobLo);
                });
                t.rest(.5);
            }
            return t;
        });
    };
    sweep("G02-position.wav", "POS", kPosition, et(52), false, "tasto to ponticello: colour in CLASS, techniques in CONT, beyond in ELEC");
    sweep("G03-force.wav", "FORCE", kForce, et(48), false, "clean dynamics; air to overpressure; dust to grinding", -8.);
    sweep("G04-velocity.wav", "VEL", kVelocity, et(48), false, "ordinary strokes; very slow to very fast; almost standing still to superhuman", -20.);
    sweep("G05-vibrato-depth.wav", "VIB depth, Continuous mode", kVibratoDepth, et(57), true, "expression; wide oscillation; pitch as a gesture");
    sweep("G06-vibrato-rate.wav", "V.RATE at 20 cents", kVibratoRate, et(57), false, "human; extreme human; modulation that becomes timbre");
    sweep("G07-stiffness.wav", "STIFF", kStiffness, et(45), false, "gut to steel; unusual strings; bars and bells under a bow");
    sweep("G08-damping.wav", "DAMP", kDamping, et(50), false, "a little drier or livelier; prepared strings; endless or dead");
    sweep("G09-body-size.wav", "SIZE", kSize, et(50), false, "neighbouring cellos; viola to bass; a box to a room");
    sweep("G10-body-resonance.wav", "RESON", kResonance, et(50), false, "wood; strongly coloured resonators; ringing metal");
    sweep("G11-rosin.wav", "ROSIN", kRosin, et(43), false, "ordinary rosin; glassy to gritty; invented friction");
    sweep("G12-coupling.wav", "Body coupling", kCoupling, et(54), false, "bridge mobility on F#3, where this cello has its wolf: how much mobility until the tone begins to fight");
    auto offset = [](PanelVoice& v) { v.knob[kPosition] = .75; v.knob[kForce] = .2; v.knob[kStiffness] = .85; v.knob[kResonance] = .8; v.knob[kDamping] = .3; v.knob[kSize] = .3; v.knob[kVibratoDepth] = .35; };
    g.push_back([=] {
        Take t("G13-continuous-range-CV.wav", "the range CV only", "several knobs away from neutral, range voltage 0 to 10 V and back in 20 s", "one instrument changing, not three sounds crossfading");
        PanelVoice v(kRate, 103); offset(v); t.mark("CLASS"); t.marks.push_back({10.4, "ELEC"}); t.marks.push_back({19., "CLASS again"});
        tone(t, v, et(50), 20., 2., [&](double u) { v.range = along(u, {{.05, 0.}, {.48, 2.}, {.55, 2.}, {.95, 0.}}); });
        return t;
    });
    g.push_back([=] {
        Take t("G14-performer-and-instrument-groups.wav", "Performance range and Instrument range", "the same phrase and the same knobs (away from neutral) under four pairs of group overrides", "who becomes strange: the player, the instrument, or both");
        const std::vector<Note> line = {{et(45), .9, 0.}, {et(52), .6, 0.}, {et(51), .6, 0.}, {et(57), 1.2, .1}, {et(50), .6, 0.}, {et(46), 1.6, 0.}};
        struct P { const char* n; int p, i; };
        for (const P& q : {P{"CLASS performer, ELEC instrument", 0, 2}, P{"CONT performer, CLASS instrument", 1, 0}, P{"ELEC performer, CLASS instrument", 2, 0}, P{"ELEC performer, ELEC instrument", 2, 2}}) { PanelVoice v(kRate, 104); offset(v); v.performance = q.p; v.instrument = q.i; t.mark(q.n); melody(t, v, line, 2.5); t.rest(.5); }
        return t;
    });
    g.push_back([=] {
        Take t("G15-single-override.wav", "one parameter override", "everything inherits CLASS; then Stiffness alone fixed at ELEC", "a classical cello and player with an impossible string");
        const std::vector<Note> line = {{et(45), .9, 0.}, {et(52), .6, 0.}, {et(51), .6, 0.}, {et(57), 1.2, .1}, {et(50), .6, 0.}, {et(46), 1.6, 0.}};
        for (int k = 0; k < 2; ++k) { PanelVoice v(kRate, 105); v.knob[kStiffness] = .93; v.override_[kStiffness] = k ? 2 : -1; t.mark(k ? "Stiffness ELEC" : "all inherit CLASS"); melody(t, v, line, 2.5); t.rest(.5); }
        return t;
    });
    return g;
}

// ---------------------------------------------------------------- H
static std::vector<std::function<Take()>> groupH() {
    std::vector<std::function<Take()>> g;
    g.push_back([] {
        Take t("H1-lyrical.wav", "a performance", "CLASS, finite bow, vibrato, gentle FORCE and VEL shaping", "would you accept this as a cello in a quartet");
        PanelVoice v(kRate, 111, kPerformanceLevel); v.in.finiteBow = true; v.knob[kVibratoDepth] = knobFor(kVibratoDepth, 13., 0.); v.knob[kPortamento] = .12;
        const std::vector<Note> l = {{et(50), 1.2, 0.}, {et(57), .6, 0.}, {et(55), .3, 0.}, {et(53), .3, 0.}, {et(52), 1.2, .05}, {et(48), .6, 0.}, {et(50), .6, 0.}, {et(53), 1.2, 0.}, {et(60), .9, 0.}, {et(58), .3, 0.}, {et(57), 1.8, .12}, {et(62), 1.2, 0.}, {et(60), .4, 0.}, {et(58), .4, 0.}, {et(57), .4, 0.}, {et(55), 1.2, 0.}, {et(53), .4, 0.}, {et(52), .4, 0.}, {et(50), .4, 0.}, {et(49), 1.2, .08}, {et(45), .6, 0.}, {et(46), .6, 0.}, {et(52), .6, 0.}, {et(50), 3., 0.}};
        melody(t, v, l, 3., [&](double u) { const double a = along(u, {{0., -.4}, {.18, .1}, {.3, -.3}, {.52, .7}, {.62, .5}, {.8, -.1}, {1., -.7}}); v.knob[kForce] = .7 * a; v.knob[kVelocity] = .8 * a; v.knob[kPosition] = .25 * a; });
        return t;
    });
    g.push_back([] {
        Take t("H2-ambient.wav", "a performance", "CONT, infinite bow, long notes on harmonics of C, slow wandering of force, position and resonance", "long tones that keep moving from inside");
        PanelVoice v(kRate, 112, kPerformanceLevel); v.range = v.master = 1.; openStrings(kPureFifths, nullptr, v.c.openHz); v.knob[kSympathetic] = .7;
        std::vector<Note> l; for (double h : {4., 6., 9., 7., 10., 6.5, 4.}) l.push_back({openHz(0) * h / 4., h == 4. ? 9. : 6.5, h == 6.5 ? 1.2 : 0.});
        double time = 0.;
        melody(t, v, l, 6., [&](double) { time += kControlStep / kRate; v.knob[kForce] = .25 * std::sin(.5 * time) - .15; v.knob[kPosition] = .35 + .35 * std::sin(.31 * time + 1.); v.knob[kVelocity] = -.3 + .2 * std::sin(.23 * time); v.knob[kResonance] = .55 + .12 * std::sin(.17 * time); });
        return t;
    });
    g.push_back([] {
        Take t("H3-string-crossings.wav", "a performance", "CLASS, slurred arpeggios over four strings, finite bow", "flowing crossings and the harmony left ringing behind the bow");
        PanelVoice v(kRate, 113, kPerformanceLevel); v.in.finiteBow = true;
        std::vector<Note> l;
        const int chords[4][4] = {{36, 43, 52, 59}, {38, 45, 53, 57}, {41, 45, 50, 60}, {36, 43, 50, 59}};
        for (int r = 0; r < 2; ++r) for (const auto& c : chords) for (int i : {0, 1, 2, 3, 2, 1, 2, 1}) l.push_back({et(c[i]), .19, 0.});
        for (int i : {0, 1, 2}) l.push_back({et(chords[0][i]), .3, 0.});
        l.push_back({et(60), 2.6, 0.});
        melody(t, v, l, 4., [&](double u) { v.knob[kForce] = .3 * std::sin(kPi * u); v.knob[kVelocity] = .45 * std::sin(kPi * u) + .1; });
        return t;
    });
    g.push_back([] {
        Take t("H4-extended-techniques.wav", "a performance", "CONT: tremolo at the bridge, flautando, overpressure, glissando with moving contact point, double stops", "a contemporary player on a real instrument");
        PanelVoice v(kRate, 114, kPerformanceLevel); v.range = v.master = 1.;
        auto set = [&](double tech, double f, double w, double u) { technique(v, tech); v.knob[kForce] = knobFor(kForce, f, 1.); v.knob[kVelocity] = knobFor(kVelocity, w, 1.); v.knob[kInclination] = knobFor(kInclination, u, 1.); };
        t.mark("ponticello tremolo"); { std::vector<Note> l; for (int i = 0; i < 26; ++i) l.push_back({et(i < 14 ? 51 : 50), .115, .02}); melody(t, v, l, .3, [&](double u) { set(.45 + .5 * u, .2, .5, 0.); }); }
        t.mark("flautando"); melody(t, v, {{et(57), 2.4, 0.}, {et(56), 2., 0.}}, .5, [&](double) { set(-.8, -1., .9, 0.); });
        t.mark("overpressure"); melody(t, v, {{et(38), 3., 0.}}, .8, [&](double u) { set(.1, along(u, {{0., .3}, {.5, 2.3}, {1., 2.}}), -1.2, 0.); });
        t.mark("glissando with moving contact"); v.in.gate = true; v.in.forcedString = 1; play(t, v, 6., [&](double u) { v.in.pitchHz = et(45) * std::exp2((14. * ease(u) - 5. * ease(2. * u - 1.)) / 12.); set(along(u, {{0., 0.}, {.5, .9}, {1., -.4}}), 0., .2, 0.); }); v.in.gate = false; play(t, v, .8); v.in.forcedString = -1;
        t.mark("double stop rolled into noise"); v.in.forcedString = 2; tone(t, v, et(51), 5., 2., [&](double u) { set(along(u, {{.3, 0.}, {.8, 1.}}), along(u, {{.5, 0.}, {.9, 1.}}), 0., .5); });
        return t;
    });
    g.push_back([] {
        Take t("H5-otonal-and-sympathetic.wav", "a performance", "CLASS, pure fifths, melody on harmonics 6 to 16 of C1 with rests", "just intonation carried by the open strings");
        PanelVoice v(kRate, 115, kPerformanceLevel); v.in.finiteBow = true; openStrings(kPureFifths, nullptr, v.c.openHz); v.knob[kIntonation] = .2; v.knob[kSympathetic] = .6;
        std::vector<Note> l;
        const double h[][2] = {{8, 1.6}, {9, .8}, {10, .8}, {12, 1.6}, {11, .8}, {10, .8}, {9, 1.6}, {7, .8}, {8, 2.4}, {12, 1.6}, {14, .8}, {13, .8}, {12, 1.6}, {15, .8}, {16, 2.4}, {14, .8}, {12, .8}, {11, .8}, {9, .8}, {6, 1.6}, {8, 3.2}};
        for (const auto& n : h) l.push_back({openHz(0) * n[0] / 4., n[1], n[1] >= 1.6 ? .45 : 0.});
        melody(t, v, l, 5.);
        return t;
    });
    auto journey = [](PanelVoice& v, double x) {   // x = 0: a cello; x = 1: far from it
        v.range = 2. * ease(x);
        v.knob[kPosition] = along(x, {{.1, 0.}, {.45, .8}, {.7, .5}, {1., 1.}});
        v.knob[kStiffness] = .5 + .42 * along(x, {{.3, 0.}, {.9, 1.}});
        v.knob[kResonance] = .5 + .35 * along(x, {{.2, 0.}, {.8, 1.}});
        v.knob[kSize] = .5 - .35 * along(x, {{.4, 0.}, {1., 1.}});
        v.knob[kDamping] = .5 - .3 * along(x, {{.4, 0.}, {.9, 1.}});
        v.knob[kVibratoDepth] = .45 - .45 * along(x, {{0., 0.}, {.4, 1.}});
        v.knob[kSympathetic] = .5 + .4 * along(x, {{.3, 0.}, {.9, 1.}});
        v.knob[kVelocity] = .25 * along(x, {{.5, 0.}, {1., 1.}});
    };
    const std::vector<Note> line = {{et(48), 3., 0.}, {et(55), 2.2, 0.}, {et(54), 2.2, 0.}, {et(50), 3.4, .1}, {et(57), 2.6, 0.}, {et(52), 2.6, 0.}, {et(47), 3.4, .1}, {et(55), 2.6, 0.}, {et(50), 2.6, 0.}, {et(43), 4.2, .2}, {et(51), 3., 0.}, {et(48), 5., 0.}};
    g.push_back([=] {
        Take t("H6-cello-to-electroacoustic.wav", "range and instrument together", "a slow line while the instrument leaves the wood behind (about 40 s)", "a continuous path from acoustic realism to abstraction");
        PanelVoice v(kRate, 116, kPerformanceLevel); v.in.finiteBow = true; melody(t, v, line, 5., [&](double u) { journey(v, u * 1.05); });
        return t;
    });
    g.push_back([=] {
        Take t("H7-return-to-cello.wav", "range and instrument together", "the same line while the instrument comes home", "recognition: when does it become a cello again");
        PanelVoice v(kRate, 117, kPerformanceLevel); v.in.finiteBow = true; melody(t, v, line, 5., [&](double u) { journey(v, 1. - 1.12 * u); });
        return t;
    });
    return g;
}
} // namespace listening

static void listen() {
    using namespace listening;
    const Group groups[] = {{"A-regression", "A. Regression comparisons, R8.1.1 against R8.2", groupA(), ""}, {"B-string-identity", "B. String identity", groupB(), " LEVEL is at -6 dB throughout this group."}, {"C-sympathetic-resonance", "C. Sympathetic resonance", groupC(), " LEVEL is at -6 dB throughout this group."},
                            {"D-legato-and-crossings", "D. Legato and crossings", groupD(), ""}, {"E-double-stops-and-inclination", "E. Double stops and inclination", groupE(), " LEVEL is at -6 dB throughout this group."}, {"F-sul-ponticello", "F. Sul ponticello (priority)", groupF(), " LEVEL is at -6 dB throughout this group."},
                            {"G-ranges", "G. CLASS, CONT, ELEC", groupG(), ""}, {"H-performances", "H. Integrated musical evaluation", groupH(), " LEVEL is at -8 dB throughout this group."}};
    const std::string root = path("listening");
    auto folder = [](const std::string& p) {
#ifdef _WIN32
        CreateDirectoryA(p.c_str(), nullptr);
#else
        if (std::system(("mkdir -p '" + p + "'").c_str())) {}
#endif
    };
    folder(root);
    Csv f(root + "/files.csv", "file,seconds,peak_V,rms_V,full_scale_V");
    FILE* md = std::fopen((root + "/INDEX.md").c_str(), "w");
    double minutes = 0.;
    for (const Group& g : groups) {
        std::vector<std::unique_ptr<Take>> t(g.takes.size());
        parallel((int)g.takes.size(), [&](int i) { t[i].reset(new Take(g.takes[i]())); t[i]->rest(.3); });
        double top = 0.;
        for (const auto& x : t) top = std::max(top, peak(x->y.data(), x->y.size()));
        const double full = top * 1.122;   // the loudest moment of the group at -1 dBFS
        folder(root + "/" + g.folder);
        std::fprintf(md, "## %s\n\nFolder `%s`. Common gain: 0 dBFS = %.2f V at the AUDIO output.%s\n\n", g.title, g.folder, full, g.note);
        for (const auto& x : t) {
            writeWav(root + "/" + g.folder + "/" + x->file, x->y, kRate, full);
            f.row("%s/%s,%.1f,%.3f,%.4f,%.3f", g.folder, x->file.c_str(), x->y.size() / kRate, peak(x->y.data(), x->y.size()), rms(x->y.data(), x->y.size()), full);
            minutes += x->y.size() / kRate / 60.;
            std::fprintf(md, "**%s** (%.0f s)  \nVaries: %s. Settings: %s.  \nListen for: %s.\n\n", x->file.c_str(), x->y.size() / kRate, x->varies.c_str(), x->settings.c_str(), x->listenFor.c_str());
            for (const Mark& m : x->marks) std::fprintf(md, "- %d:%04.1f %s\n", (int)(m.at / 60.), std::fmod(m.at, 60.), m.text.c_str());
            std::fprintf(md, "\n");
        }
        std::printf("  %s: %d files, loudest peak %.2f V\n", g.folder, (int)t.size(), top);
    }
    std::fclose(md);
    std::printf("  %.1f minutes of audio\n", minutes);
}
