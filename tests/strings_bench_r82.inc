// Included by strings_diagnostics_r82.cpp: processing cost and long runs.

// One scripted instance. script(i, v) moves the controls before sample i; its own cost is measured
// separately and subtracted ("driver").
struct Scenario {
    const char* name;
    void (*setup)(PanelVoice&);
    void (*script)(long, PanelVoice&);
};
static double lfo(long i, double hz, double phase = 0.) { return std::sin(2. * kPi * (hz * i / 48000. + phase)); }
static void hold(long, PanelVoice&) {}
static void note(PanelVoice& v) { v.in.pitchHz = 164.81; v.in.gate = true; }
static void notes(long i, PanelVoice& v) {
    static const double hz[] = {98., 164.81, 329.63, 146.8323839587038, 207.65, 110., 196., 261.63};
    if (i % 24000 == 0) v.in.pitchHz = hz[(i / 24000) % 8];
    v.in.gate = i % 24000 < 21600;
}
static void alternate(long i, PanelVoice& v) { if (i % 6000 == 0) v.in.pitchHz = (i / 6000) % 2 ? 246.94 : 185.; }
static void offCentre(PanelVoice& v) {
    note(v);
    v.range = 1.;
    for (int p = 0; p < kRangedCount; ++p) { const RangeSpec& s = rangeSpec(p); v.knob[p] = s.neutral + .4 * (s.knobHi - s.neutral); }
}
static void modulate(long i, PanelVoice& v, int from, int to) {
    if (i % kControlStep) return;
    for (int p = from; p < to; ++p) {
        const RangeSpec& s = rangeSpec(p);
        const double a = lfo(i, .3 + .37 * (p % 7), p * .13);
        v.knob[p] = s.neutral + .8 * a * (a > 0. ? s.knobHi - s.neutral : s.neutral - s.knobLo);
    }
}
static const Scenario kScenarios[] = {
    {"sustained note", note, hold},
    {"notes, 2 per second", note, notes},
    {"rapid string crossings, 8 per second", note, alternate},
    {"two strings bowed", [](PanelVoice& v) { note(v); v.range = 1.; v.knob[kInclination] = .47; }, hold},
    {"molto sul ponticello", [](PanelVoice& v) { note(v); v.range = 1.; v.knob[kPosition] = 1.; }, hold},
    {"all instrument parameters modulated, CONT", [](PanelVoice& v) { note(v); v.range = 1.; }, [](long i, PanelVoice& v) { modulate(i, v, kStiffness, kRangedCount); }},
    {"all performance parameters modulated, CONT", [](PanelVoice& v) { note(v); v.range = 1.; }, [](long i, PanelVoice& v) { modulate(i, v, 0, kStiffness); }},
    {"range modulated continuously", offCentre, [](long i, PanelVoice& v) { v.range = 1. + lfo(i, .5); }},
    {"everything modulated, ELEC", [](PanelVoice& v) { note(v); v.range = 2.; }, [](long i, PanelVoice& v) { modulate(i, v, 0, kRangedCount); }},
    {"silent (no gate, strings at rest)", [](PanelVoice& v) { v.in.pitchHz = 164.81; }, hold},
};

struct Timing { double median, p99, worst; };   // microseconds per sample for all instances together
static Timing timed(int instances, double rate, const Scenario& q, double seconds_) {
    std::vector<std::unique_ptr<PanelVoice>> v;
    for (int k = 0; k < instances; ++k) { v.emplace_back(new PanelVoice(rate, 100 + k)); q.setup(*v[k]); v[k]->in.pitchHz *= std::exp2((k % 5) / 12.); }
    float sum = 0.f;
    long i = 0;
    for (; i < (long)rate; ++i) for (auto& x : v) { q.script(i, *x); sum += x->step(); }
    std::vector<double> t, d;
    for (long end = i + (long)(rate * seconds_); i < end;) {
        const auto a = std::chrono::steady_clock::now();
        for (int n = 0; n < 64; ++n) for (auto& x : v) { q.script(i + n, *x); sum += x->step(); }
        const auto b = std::chrono::steady_clock::now();
        for (int n = 0; n < 64; ++n) for (auto& x : v) { q.script(i + n, *x); sum += (float)x->knob[0]; }   // the driver alone
        const auto c = std::chrono::steady_clock::now();
        t.push_back(std::chrono::duration<double, std::micro>(b - a).count() / 64.);
        d.push_back(std::chrono::duration<double, std::micro>(c - b).count() / 64.);
        i += 64;
    }
    if (sum == 1.234f) std::printf(" ");
    const double driver = median(d);
    return {median(t) - driver, percentile(t, .99) - driver, percentile(t, 1.) - driver};
}
template <class V> static Timing timedOld(const std::function<void(long, V&)>& script, double rate, double seconds_) {
    V v(rate, 100);
    v.in.pitchHz = 164.81; v.in.gate = true;
    float sum = 0.f;
    long i = 0;
    for (; i < (long)rate; ++i) { script(i, v); sum += v.step(); }
    std::vector<double> t;
    for (long end = i + (long)(rate * seconds_); i < end; i += 64) {
        const auto a = std::chrono::steady_clock::now();
        for (int n = 0; n < 64; ++n) { script(i + n, v); sum += v.step(); }
        t.push_back(std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - a).count() / 64.);
    }
    if (sum == 1.234f) std::printf(" ");
    return {median(t), percentile(t, .99), percentile(t, 1.)};
}

// Hybrid processors have fast and slow cores, and Windows moves a thread between them. Every row is
// measured on the fastest one; one row shows what the slowest would cost.
static void stayOnCore(int core) {
#ifdef _WIN32
    SetThreadAffinityMask(GetCurrentThread(), core < 0 ? ~(DWORD_PTR)0 : (DWORD_PTR)1 << core);
#else
    (void)core;
#endif
}
static void rankCores(int& fastest, int& slowest) {
    fastest = slowest = -1;
#ifdef _WIN32
    double least = 1e9, most = 0.;
    for (int k = 0; k < std::min(64, (int)std::thread::hardware_concurrency()); ++k) {
        stayOnCore(k);
        Sleep(1);
        double best = 1e9;
        for (int again = 0; again < 9; ++again) {
            const auto a = std::chrono::steady_clock::now();
            volatile double x = 1.;
            for (int i = 0; i < 200000; ++i) x = x * .999999 + 1e-6;
            best = std::min(best, std::chrono::duration<double>(std::chrono::steady_clock::now() - a).count());
        }
        if (best < least) { least = best; fastest = k; }
        if (best > most) { most = best; slowest = k; }
    }
#endif
}

static void bench() {
#ifdef _WIN32
    SetPriorityClass(GetCurrentProcess(), HIGH_PRIORITY_CLASS);
#endif
    int fastest, slowest;
    rankCores(fastest, slowest);
    stayOnCore(fastest);
    Csv f(path("benchmark.csv"), "scenario,engine,sample_rate,instances,us_per_sample_per_instance_median,us_per_sample_per_instance_p99,share_of_one_core_percent_median,block64_deadline_us,block64_p99_us,block64_worst_us");
    std::printf("cost: scenario, rate, instances: us per sample and instance (median), share of one core, worst 64-sample block / deadline\n");
    auto report = [&](const char* name, const char* engine, double rate, int n, const Timing& t) {
        const double deadline = 64e6 / rate;
        f.row("\"%s\",%s,%.0f,%d,%.4f,%.4f,%.2f,%.0f,%.1f,%.1f", name, engine, rate, n, t.median / n, t.p99 / n, 100. * t.median * rate * 1e-6, deadline, 64. * t.p99, 64. * t.worst);
        std::printf("  %-44s %-7s %6.0f x%-2d %.4f us  %5.1f%%  %.0f / %.0f us\n", name, engine, rate, n, t.median / n, 100. * t.median * rate * 1e-6, 64. * t.worst, deadline);
    };
    const double hz[] = {98., 164.81, 329.63, 146.83, 207.65, 110., 196., 261.63};
    for (double rate : {44100., 48000., 96000.}) {
        report("sustained note", "R8.1.1", rate, 1, timedOld<Voice811>([](long, Voice811&) {}, rate, 4.));
        report("notes, 2 per second", "R8.1.1", rate, 1, timedOld<Voice811>([&](long i, Voice811& v) { v.in.pitchHz = hz[(i / 24000) % 8]; v.in.gate = i % 24000 < 21600; }, rate, 4.));
        for (const Scenario& s : kScenarios) report(s.name, "R8.2", rate, 1, timed(1, rate, s, 4.));
    }
    stayOnCore(slowest);
    report("sustained note, slowest core", "R8.1.1", 48000., 1, timedOld<Voice811>([](long, Voice811&) {}, 48000., 4.));
    report("sustained note, slowest core", "R8.2", 48000., 1, timed(1, 48000., kScenarios[0], 4.));
    report("everything modulated, ELEC, slowest core", "R8.2", 48000., 1, timed(1, 48000., kScenarios[8], 4.));
    stayOnCore(fastest);
    for (int n : {4, 8, 16})
        for (int k : {0, 1, 2, 3, 8}) report(kScenarios[k].name, "R8.2", 48000., n, timed(n, 48000., kScenarios[k], 3.));
    // Without flush-to-zero (hosts other than Rack): decaying and resting strings must not slow down.
    for (int ftz = 1; ftz >= 0; --ftz) {
#if defined(__SSE__) || defined(_M_X64)
        _mm_setcsr(ftz ? _mm_getcsr() | 0x8040 : _mm_getcsr() & ~0x8040u);
#endif
        Voice82 v(48000., 5);
        v.in.pitchHz = 164.81; v.in.gate = true;
        v.run(2.);
        v.in.gate = false;
        std::vector<double> t;
        float sum = 0.f;
        for (int b = 0; b < 60 * 750; ++b) {
            const auto a = std::chrono::steady_clock::now();
            for (int n = 0; n < 64; ++n) sum += v.step();
            t.push_back(std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - a).count() / 64.);
        }
        if (sum == 1.234f) std::printf(" ");
        report(ftz ? "60 s decay to silence" : "60 s decay to silence, denormals enabled", "R8.2", 48000., 1, {median(t), percentile(t, .99), percentile(t, 1.)});
    }
    STRINGS_FTZ();
    stayOnCore(-1);
    std::printf("  memory per instance: %.0f kB (R8.1.1 %.0f kB)\n", (sizeof(Instrument) + sizeof(Performer)) / 1024., (sizeof(strings_r811::Instrument) + sizeof(strings_r811::Performer)) / 1024.);
    f.row("memory,R8.2,,,%.0f,,,,,", (sizeof(Instrument) + sizeof(Performer)) / 1024.);
    f.row("memory,R8.1.1,,,%.0f,,,,,", (sizeof(strings_r811::Instrument) + sizeof(strings_r811::Performer)) / 1024.);
#ifdef _WIN32
    SetPriorityClass(GetCurrentProcess(), NORMAL_PRIORITY_CLASS);
#endif
}

static double privateMegabytes() {
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS_EX m;
    m.cb = sizeof m;
    if (GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS*)&m, sizeof m)) return m.PrivateUsage / 1048576.;
#endif
    return 0.;
}

// Long accelerated runs. STRINGS_SOAK_MINUTES of music per configuration (default 60), in parallel.
static void soak() {
    const char* env = std::getenv("STRINGS_SOAK_MINUTES");
    const int minutes = env ? std::max(1, std::atoi(env)) : 60;
    struct Config { const char* name; void (*setup)(PanelVoice&); void (*script)(long, PanelVoice&); double rate; };
    static const Config configs[] = {
        {"open C held, infinite bow", [](PanelVoice& v) { v.in.pitchHz = openHz(0); v.in.gate = true; }, hold, 48000.},
        {"A4 held, finite bow, vibrato", [](PanelVoice& v) { v.in.pitchHz = 440.; v.in.gate = v.in.finiteBow = true; v.knob[kVibratoDepth] = .4; }, hold, 48000.},
        {"otonal melody, crossings, rests", [](PanelVoice& v) { v.in.finiteBow = true; v.in.gate = true; }, [](long i, PanelVoice& v) {
             if (i % 16000 == 0) { const long k = i / 16000; v.in.pitchHz = 65.40639132514966 * (1 << (k * 7 % 3)) * (8 + k * 5 % 9) / 8.; }
             v.in.gate = i % 96000 < 90000; }, 48000.},
        {"molto sul ponticello, D string", [](PanelVoice& v) { v.in.pitchHz = 164.81; v.in.gate = true; v.range = 1.; v.knob[kPosition] = 1.; }, hold, 48000.},
        {"every parameter wandering, CONT", [](PanelVoice& v) { note(v); v.range = 1.; }, [](long i, PanelVoice& v) { notes(i, v); modulate(i / 16 * 16, v, 0, kRangedCount); }, 48000.},
        {"every parameter wandering, ELEC, range moving", [](PanelVoice& v) { note(v); }, [](long i, PanelVoice& v) { notes(i, v); modulate(i / 16 * 16, v, 0, kRangedCount); v.range = 1. + lfo(i, .013); }, 48000.},
        {"double stop, two open strings", [](PanelVoice& v) { v.in.pitchHz = openHz(1); v.in.gate = v.in.finiteBow = true; v.range = 1.; v.knob[kInclination] = .47; }, hold, 48000.},
        {"otonal melody at 96 kHz", [](PanelVoice& v) { v.in.gate = true; }, [](long i, PanelVoice& v) { if (i % 32000 == 0) v.in.pitchHz = 98. * (8 + i / 32000 * 3 % 9) / 8.; }, 96000.},
    };
    const int C = sizeof configs / sizeof *configs;
    struct Minute { double rms, peak, mean, us; };
    std::vector<std::vector<Minute>> log(C, std::vector<Minute>(minutes));
    struct Total { std::uint64_t recoveries, clears, transitions, nonfinite, limited; };
    std::vector<Total> totals(C);
    const double before = privateMegabytes();
    parallel(C, [&](int k) {
        const Config& c = configs[k];
        PanelVoice v(c.rate, 900 + k);
        c.setup(v);
        Total t = {};
        long i = 0;
        for (int m = 0; m < minutes; ++m) {
            double s = 0., s2 = 0., p = 0.;
            const double start = seconds();
            for (long end = i + (long)(60. * c.rate); i < end; ++i) {
                c.script(i, v);
                const float y = v.step();
                if (!std::isfinite(y)) { ++t.nonfinite; continue; }
                s += y; s2 += double(y) * y; p = std::max(p, (double)std::fabs(y));
                t.limited += std::fabs(y) > 8.f;
            }
            const double n = 60. * c.rate;
            log[k][m] = {std::sqrt(s2 / n), p, s / n, 1e6 * (seconds() - start) / n};
        }
        const Observation& o = v.ins.observation();
        t.recoveries = o.recoveries; t.clears = o.quietClears; t.transitions = o.transitions;
        totals[k] = t;
    });
    const double after = privateMegabytes();
    Csv f(path("soak.csv"), "configuration,minutes,rms_first_minute_V,rms_last_minute_V,rms_min_V,rms_max_V,peak_V,dc_max_V,us_per_sample_first,us_per_sample_last,nonfinite,numerical_recoveries,"
                            "rest_clears,samples_above_8V_share");
    Csv g(path("soak_minutes.csv"), "configuration,minute,rms_V,peak_V,us_per_sample");
    std::printf("long runs, %d minutes each: rms first/last minute, peak, recoveries, non-finite, limiter share\n", minutes);
    for (int k = 0; k < C; ++k) {
        double lo = 1e9, hi = 0., p = 0., dc = 0.;
        for (int m = 0; m < minutes; ++m) { const Minute& q = log[k][m]; lo = std::min(lo, q.rms); hi = std::max(hi, q.rms); p = std::max(p, q.peak); dc = std::max(dc, std::fabs(q.mean)); g.row("\"%s\",%d,%.4f,%.3f,%.4f", configs[k].name, m + 1, q.rms, q.peak, q.us); }
        const Minute &a = log[k].front(), &b = log[k].back();
        const Total& t = totals[k];
        const double share = double(t.limited) / (minutes * 60. * configs[k].rate);
        f.row("\"%s\",%d,%.4f,%.4f,%.4f,%.4f,%.3f,%.5f,%.4f,%.4f,%llu,%llu,%llu,%.6f", configs[k].name, minutes, a.rms, b.rms, lo, hi, p, dc, a.us, b.us, (unsigned long long)t.nonfinite, (unsigned long long)t.recoveries,
              (unsigned long long)t.clears, share);
        std::printf("  %-46s %.3f / %.3f V  peak %.2f V  recoveries %llu  non-finite %llu  above 8 V %.4f%%\n", configs[k].name, a.rms, b.rms, p, (unsigned long long)t.recoveries, (unsigned long long)t.nonfinite, 100. * share);
    }
    f.row("process memory before and after (MB),,%.1f,%.1f,,,,,,,,,,", before, after);
    std::printf("  process memory %.1f MB before, %.1f MB after\n", before, after);
}
