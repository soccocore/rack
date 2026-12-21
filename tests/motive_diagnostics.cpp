#include "../src/motive.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <map>
#include <set>
#include <string>

using namespace motive;

namespace {

const char* trajectories[] = {"Arch", "Ascending", "Descending", "Inverted", "Double",
    "Interrupted", "Plateau", "Oscillating", "Fragmenting", "Converging"};
const char* forms[] = {"A", "AA", "AAprime", "AB", "ABA", "ABAprime", "AAprimeB",
    "ABBprime", "ABC", "AAprimeAdouble", "ABAprimeBprime", "Fragment", "Expand",
    "Sequence", "Continuous"};
const char* closures[] = {"Complete", "Partial", "Motivic", "Suspended", "Open", "Abrupt", "Liquidation"};
const char* climaxes[] = {"Unified", "Distributed", "Secondary", "Multiple", "Initial", "Terminal", "Absent"};
const char* dimensions[] = {"Register", "Harmony", "Interval", "Density", "Rhythm", "Accent",
    "Surprise", "Instability"};
const char* cells[] = {"Regular", "LongShort", "ShortLong", "Accelerate", "Decelerate",
    "Arch", "Inverted", "Additive", "Interrupted", "Palindrome", "Harmonic"};
const char* transforms[] = {"transpose", "invert", "reverse", "augment", "diminish", "fragment",
    "extend", "widen", "narrow", "redistribute", "reaccent", "substitute"};

double percent(double n, double total) {
    return total ? 100. * n / total : 0.;
}

int identity(const Score& s, int i) {
    return 8 + ((s.mode + s.events[i].degree) % 8 + 8) % 8;
}

struct Example {
    int seed = 0;
    int cost = 0;
    Settings settings;
};

template<int N>
struct Distribution {
    int counts[N] = {};
    Example examples[N];

    void add(int type, const Score& s, int seed) {
        ++counts[type];
        Example& e = examples[type];
        // Prefer readable multi-gesture examples without excluding short forms.
        int cost = std::abs(s.count - 12) + (s.plan.groups < 2 ? 8 : 0);
        if (!e.seed || cost < e.cost) {
            e.seed = seed;
            e.cost = cost;
            e.settings = s.settings;
        }
    }

    void print(const char* title, const char* (&names)[N], int total,
               std::map<int, Settings>& selected) const {
        std::cout << '\n' << title << " (count, %, example seed)\n";
        for (int i = 0; i < N; ++i) {
            std::cout << names[i] << ' ' << counts[i] << ' ' << percent(counts[i], total);
            if (examples[i].seed) {
                selected[examples[i].seed] = examples[i].settings;
                std::cout << ' ' << examples[i].seed;
            }
            std::cout << '\n';
        }
    }
};

void printExample(int seed, const Settings& settings) {
    Engine preview(seed * 2654435761u);
    preview.reset(settings);
    const Score& s = preview.base;
    const MotivePlan& p = s.plan;
    std::cout << "\nseed=" << seed << " mode=" << s.mode << " beats=" << s.length
              << " density=" << settings.density << " complexity=" << settings.complexity
              << " range=" << settings.range << '\n'
              << trajectories[int(p.primary.family)] << " peak=" << p.peak
              << " form=" << forms[int(p.form)] << " closure=" << closures[int(p.closure)]
              << " strength=" << p.strength << " climax=" << climaxes[int(p.climax)] << '\n';
    for (int d = 0; d < Dimensions; ++d)
        std::cout << dimensions[d] << '=' << trajectories[int(p.dimensions[d].family)] << ' ';
    std::cout << '\n';
    for (int g = 0; g < p.groups; ++g) {
        const GesturePlan& a = p.gestures[g];
        std::cout << "G" << g << " first=" << a.first << " size=" << a.size << ' ' << cells[int(a.cell)];
        if (a.source < 0) std::cout << " new";
        else std::cout << " from G" << a.source;
        for (int bit = 0; bit < 12; ++bit)
            if (a.transforms & (1 << bit)) std::cout << ' ' << transforms[bit];
        std::cout << '\n';
    }
    std::cout << "index group onset duration degree harmonic accent role\n";
    for (int i = 0; i < s.count; ++i) {
        const Event& e = s.events[i];
        std::cout << i << ' ' << e.group << ' ' << e.onset << ' ' << e.duration << ' '
                  << e.degree << ' ' << identity(s, i) << ' ' << e.accent
                  << (structural(s, i) ? " structural\n" : " ornamental\n");
    }
}

struct Peaks {
    double bins[10] = {};
    int flat = 0;

    void add(const Score& s, Dimension d) {
        double activity[kMaxEvents];
        double maximum = -1.;
        for (int i = 0; i < s.count; ++i) {
            activity[i] = realized(s, i, d);
            maximum = std::max(maximum, activity[i]);
        }
        int ties = 0;
        for (int i = 0; i < s.count; ++i)
            if (maximum - activity[i] < 1e-9) ++ties;
        if (ties == s.count) {
            ++flat;
            return;
        }
        for (int i = 0; i < s.count; ++i)
            if (maximum - activity[i] < 1e-9)
                bins[std::min(9, int(10 * s.events[i].onset / s.length))] += 1. / ties;
    }
};

// Compare realized intervals and proportional rhythms, not just plan references.
bool repeats(const Score& s, const GesturePlan& a, const GesturePlan& b) {
    if (a.size != b.size || a.size < 2) return false;
    const Event* x = &s.events[a.first];
    const Event* y = &s.events[b.first];
    for (int i = 1; i < a.size; ++i)
        if (x[i].degree - x[0].degree != y[i].degree - y[0].degree ||
            std::abs(x[i].duration * y[0].duration - y[i].duration * x[0].duration) > 1e-8)
            return false;
    return true;
}

struct Statistics {
    Distribution<int(Trajectory::Count)> trajectory;
    Distribution<int(Form::Count)> form;
    Distribution<int(Closure::Count)> closure;
    Distribution<int(Climax::Count)> climax;
    Peaks peaks[Dimensions];
    int eligibleClosures[int(Closure::Count)] = {}, resolved[int(Closure::Count)] = {};
    double agreement[Dimensions] = {}, counter[Dimensions] = {};
    int active[Dimensions] = {};
    int total = 0, endings = 0, both = 0, coincide = 0;
    int transitions = 0, repeated = 0, leaps = 0, eligible = 0, recovered = 0;
    int harmonics[2][8] = {}, notes[2] = {};
    int gestures = 0, derived = 0, recurring = 0, recurringScores = 0;
    std::map<int, int> ratios, variety;

    void add(const Score& s, int seed) {
        ++total;
        const MotivePlan& p = s.plan;
        trajectory.add(int(p.primary.family), s, seed);
        form.add(int(p.form), s, seed);
        closure.add(int(p.closure), s, seed);
        climax.add(int(p.climax), s, seed);
        for (int d = 0; d < Dimensions; ++d) peaks[d].add(s, Dimension(d));
        if (s.count > 1) {
            ++eligibleClosures[int(p.closure)];
            resolved[int(p.closure)] += s.events[s.count - 1].degree == 0;
            for (int d = 0; d < Dimensions; ++d) {
                const Curve& curve = p.dimensions[d];
                if (curve.intensity < .5) continue;
                ++active[d];
                for (int i = 0; i < s.count; ++i) {
                    const Event& e = s.events[i];
                    double t = e.onset / s.length;
                    double value = realized(s, i, Dimension(d));
                    agreement[d] += e.span / s.length * std::abs(value - curve.at(t));
                    counter[d] += e.span / s.length * std::abs(value - curve.at(1. - t));
                }
            }
        }
        if (s.events[s.count - 1].degree % 8 == 0) {
            ++endings;
            if (s.events[0].degree % 8 == 0) ++both;
        }
        int highest = s.events[0].degree;
        double loudest = s.events[0].accent;
        std::set<int> unique;
        for (int i = 0; i < s.count; ++i) {
            const Event& e = s.events[i];
            highest = std::max(highest, e.degree);
            loudest = std::max(loudest, e.accent);
            int role = structural(s, i);
            ++harmonics[role][identity(s, i) - 8];
            ++notes[role];
            if (!i) continue;
            const Event& prior = s.events[i - 1];
            int ratio = int(std::round(1000. * e.duration / prior.duration));
            ++ratios[ratio];
            unique.insert(ratio);
            ++transitions;
            int step = e.degree - prior.degree;
            if (!step) ++repeated;
            if (std::abs(step) >= 3) {
                ++leaps;
                if (i + 1 < s.count) {
                    ++eligible;
                    int next = s.events[i + 1].degree - e.degree;
                    if (next * step < 0 && std::abs(next) <= 2) ++recovered;
                }
            }
        }
        ++variety[int(unique.size())];
        for (int i = 0; i < s.count; ++i)
            if (s.events[i].degree == highest && s.events[i].accent == loudest) {
                ++coincide;
                break;
            }
        int before = recurring;
        for (int g = 1; g < p.groups; ++g) {
            ++gestures;
            if (p.gestures[g].source >= 0) ++derived;
            for (int j = 0; j < g; ++j)
                if (repeats(s, p.gestures[g], p.gestures[j])) {
                    ++recurring;
                    break;
                }
        }
        if (recurring != before) ++recurringScores;
    }

    void print() const {
        std::map<int, Settings> examples;
        std::cout << "\nMixed corpus: " << total << " motives\n";
        trajectory.print("Trajectory", trajectories, total, examples);
        form.print("Gesture architecture", forms, total, examples);
        closure.print("Closure", closures, total, examples);
        climax.print("Climax", climaxes, total, examples);
        std::cout << "\nRealized maxima (% by onset decile 0-10 ... 90-100, then flat; split ties)\n";
        for (int d = 0; d < Dimensions; ++d) {
            std::cout << dimensions[d];
            for (double n : peaks[d].bins) std::cout << ' ' << percent(n, total);
            std::cout << ' ' << percent(peaks[d].flat, total) << '\n';
        }
        std::cout << "\nMulti-note scores: exact degree-zero ending % by closure\n";
        for (int i = 0; i < int(Closure::Count); ++i)
            std::cout << closures[i] << ' ' << percent(resolved[i], eligibleClosures[i]) << '\n';
        std::cout << "Time-weighted absolute error: active plan vs time-reversed plan (lower is closer)\n";
        for (int d = 0; d < Dimensions; ++d)
            if (active[d]) std::cout << dimensions[d] << ' ' << agreement[d] / active[d]
                                    << ' ' << counter[d] / active[d] << '\n';
        std::cout << "\nEnd on center (including octaves): " << percent(endings, total)
                  << "%; start and end on center: " << percent(both, total)
                  << "%; pitch/accent maxima overlap: " << percent(coincide, total)
                  << "%\nAdjacent repeats: " << percent(repeated, transitions)
                  << "%; leaps (>=3 degrees): " << percent(leaps, transitions)
                  << "%; immediate contrary recovery (1-2 degrees, nonfinal leaps): "
                  << percent(recovered, eligible) << "%\nHarmonic %: all structural ornamental\n";
        for (int h = 0; h < 8; ++h)
            std::cout << h + 8 << ' ' << percent(harmonics[0][h] + harmonics[1][h], notes[0] + notes[1])
                      << ' ' << percent(harmonics[1][h], notes[1]) << ' ' << percent(harmonics[0][h], notes[0]) << '\n';
        std::cout << "\nDistinct adjacent duration ratios (rounded to .001): " << ratios.size()
                  << "; equal durations: " << percent(ratios.count(1000) ? ratios.at(1000) : 0, transitions)
                  << "%\nDistinct ratios per motive (number:%):";
        for (const auto& item : variety) std::cout << ' ' << item.first << ':' << percent(item.second, total);
        std::cout << "\nAfter first gesture: planned derivation " << percent(derived, gestures)
                  << "%; repeated interval/rhythm pattern (>=2 notes) " << percent(recurring, gestures)
                  << "%; motives with such recurrence " << percent(recurringScores, total) << "%\n";
        std::cout << std::setprecision(5);
        for (const auto& item : examples) printExample(item.first, item.second);
    }
};

struct Timing {
    int count = 0;
    double sum = 0., worst = 0.;

    template<class F>
    void measure(F operation) {
        using Clock = std::chrono::steady_clock;
        auto start = Clock::now();
        operation();
        double us = std::chrono::duration<double, std::micro>(Clock::now() - start).count();
        ++count;
        sum += us;
        worst = std::max(worst, us);
    }

    void print(const std::string& name) const {
        std::cout << name << ' ' << count << ' ' << sum / count << ' ' << worst << '\n';
    }
};

struct Variation {
    Timing generation;
    double sums[3] = {};
    int bins[3][5] = {};

    void sample(Engine& e, int volts) {
        generation.measure([&] { e.start((volts + 10.) / 20.); });
        Distance distance = perceptualDistance(e.performance, e.base);
        double values[] = {distance.note, distance.gesture, distance.motive};
        for (int i = 0; i < 3; ++i) {
            sums[i] += values[i];
            ++bins[i][std::min(4, int(5 * values[i]))];
        }
    }

    void print(int volts) const {
        const char* levels[] = {"note", "gesture", "motive"};
        for (int i = 0; i < 3; ++i) {
            double mean = sums[i] / generation.count;
            std::cout << volts << ' ' << levels[i] << ' ' << mean << ' ' << 100. * (1. - mean);
            for (int n : bins[i]) std::cout << ' ' << percent(n, generation.count);
            std::cout << '\n';
        }
    }
};

void run(bool maximum, Statistics& stats) {
    Timing regeneration, commit, advance;
    Variation variations[11];
    Rng parameters;
    const int count = maximum ? 100 : 10000;
    for (int i = 1; i <= count; ++i) {
        int seed = maximum ? 10000 + i : i;
        Settings settings;
        settings.length = maximum ? 16. : 1. + .5 * parameters.bounded(31);
        settings.density = maximum ? 10. : double(parameters.bounded(21)) - 10.;
        settings.complexity = maximum ? 10. : double(parameters.bounded(21)) - 10.;
        settings.mode = parameters.bounded(kModeCount);
        settings.range = maximum ? 32 : 1 + parameters.bounded(32);
        Engine preview(seed * 2654435761u), player((seed + 20000) * 2654435761u);
        regeneration.measure([&] { preview.reset(settings); });
        commit.measure([&] { player.commit(preview.base); });
        if (!maximum) stats.add(preview.base, seed);
        // Use the same subset of committed motives at every voltage.
        if (!maximum && i % 10) continue;
        for (int v = 0; v <= 10; ++v) {
            variations[v].sample(player, 2 * v - 10);
            if (v == 0)
                for (int sample = 0; sample < 2048; ++sample)
                    advance.measure([&] { player.advance(120., 48000.); });
        }
    }
    std::cout << "\nSeed IDs multiplied by 2654435761 modulo 2^32 before initialization.\n"
              << (maximum ? "Maximum (16 beats, 64 notes)" : "Mixed (1-16 beats, full control ranges)")
              << "\nOperation calls mean_us worst_us (clock overhead included)\n";
    regeneration.print("Preview regeneration");
    commit.print("Commit");
    advance.print("Exact playback advance (one sample)");
    for (int v = 0; v <= 10; ++v)
        variations[v].generation.print("Start " + std::to_string(2 * v - 10) + " V");
    std::cout << "V level mean_distance preservation_% (=100*(1-mean)) distance_bin_% [0,.2) ... [.8,1]\n";
    for (int v = 0; v <= 10; ++v) variations[v].print(2 * v - 10);
}

} // namespace

int main() {
    std::cout << std::fixed << std::setprecision(3);
    Statistics stats;
    run(false, stats);
    run(true, stats);
    stats.print();
}
