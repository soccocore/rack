// R5c musical diagnostics (sections 60-68): variation sweep, structural identity, independence,
// silence, complexity, notation, performance, event-level exports and example families.
// Usage: motive-r5c-diagnostics OUTPUT_DIRECTORY
#include "../src/motive.hpp"
#include "../src/motive_variation.hpp"
#include "../src/motive_performance.hpp"
#include "../src/motive_expression.hpp"
#include "../src/motive_r5b.hpp"
#include "../src/motive_rhythm.hpp"
#include "../src/motive_engraving.hpp"
#include "motive_hierarchy_export.hpp"
#include "motive_play_benchmark.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <memory>
#include <numeric>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>
#ifdef _WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#endif

using namespace motive;
using namespace motive::engraving;

namespace {

// ---------------------------------------------------------------------------------------------
// Output helpers

std::string root;

std::string join(const std::string& directory, const std::string& name) {
#ifdef _WIN32
    return directory + "\\" + name;
#else
    return directory + "/" + name;
#endif
}

void makeDirectory(const std::string& directory) {
#ifdef _WIN32
    _mkdir(directory.c_str());
#else
    mkdir(directory.c_str(), 0755);
#endif
}

std::ofstream output(const std::string& name) {
    std::ofstream file(name.c_str());
    if (!file) throw std::runtime_error("Cannot open diagnostic output: " + name);
    file << std::fixed << std::setprecision(5);
    return file;
}

double microseconds(std::chrono::steady_clock::time_point begin) {
    return std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - begin).count();
}

std::string rational(const RationalBeat& beat) {
    std::ostringstream s;
    s << beat.numerator();
    if (beat.denominator() != 1) s << '/' << beat.denominator();
    return s.str();
}

const char* functionName(int function) {
    static const char* names[] = {"anchor", "gesture-beginning", "gesture-landmark",
        "principal-arrival", "characteristic-interval", "local-climax", "resolution", "destination"};
    return function >= 0 && function < int(StructuralFunction::Count) ? names[function] : "ornamental";
}
const char* articulationName(Articulation a) {
    static const char* names[] = {"legato", "rearticulated", "portato", "staccato"};
    return names[int(a)];
}
const char* emphasisName(Emphasis e) {
    static const char* names[] = {"none", "light", "accent", "strong", "marcato", "withdrawal"};
    return names[int(e)];
}
const char* hierarchyName(MetricHierarchy h) {
    static const char* names[] = {"binary", "ternary", "mixed", "additive-2+2+3", "additive-2+3+2",
        "additive-3+2+2", "additive-3+4", "additive-4+3"};
    return names[int(h)];
}
const char* constructionName(TemporalConstruction c) {
    static const char* names[] = {"divisive", "additive", "proportional", "well-formed", "balanced", "mixed"};
    return names[int(c)];
}
const char* relationshipName(MetricRelationship r) {
    static const char* names[] = {"reinforcing", "syncopating", "displacing", "cross-grouping", "independent"};
    return names[int(r)];
}
const char* developmentName(RhythmicDevelopment d) {
    static const char* names[] = {"stable", "elaborating", "simplifying", "accelerating", "decelerating",
        "alternating", "fragmenting", "accumulating", "departing-returning", "symmetrical"};
    return names[int(d)];
}
const char* strategyName(int s) { return variationStrategyName(VariationStrategy(s)); }
constexpr int kStrategies = int(VariationStrategy::Count);

// ---------------------------------------------------------------------------------------------
// Statistics

struct Stat {
    std::vector<double> x;
    void add(double v) { if (std::isfinite(v)) x.push_back(v); }
    std::size_t n() const { return x.size(); }
    double mean() const { return x.empty() ? NAN : std::accumulate(x.begin(), x.end(), 0.) / x.size(); }
    double quantile(double q) const {
        if (x.empty()) return NAN;
        std::vector<double> y(x);
        std::sort(y.begin(), y.end());
        return y[std::min(y.size() - 1, std::size_t(q * y.size()))];
    }
    double median() const { return quantile(.5); }
    double sd() const {
        if (x.size() < 2) return 0.;
        double m = mean(), s = 0.;
        for (double v : x) s += (v - m) * (v - m);
        return std::sqrt(s / (x.size() - 1));
    }
};

struct Ratio {
    double hit = 0., total = 0.;
    void add(double h, double t) { hit += h; total += t; }
    double rate() const { return total > 0. ? hit / total : NAN; }
};

// ---------------------------------------------------------------------------------------------
// SVG output using the actual engraving geometry

void primitives(std::ostream& f, const Layout& l, int active) {
    for (const auto& p : l.primitives) {
        const char* color = p.noteGlyph >= 0 && p.noteGlyph == active ? "#be2d32" : "#191e23";
        if (p.shape == Shape::Line)
            f << "<line x1=\"" << p.x1 << "\" y1=\"" << p.y1 << "\" x2=\"" << p.x2 << "\" y2=\"" << p.y2
              << "\" stroke=\"" << color << "\" stroke-width=\"" << p.width << "\"/>\n";
        else if (p.shape == Shape::Curve)
            f << "<path d=\"M " << p.x1 << " " << p.y1 << " C " << p.c1x << " " << p.c1y << " "
              << p.c2x << " " << p.c2y << " " << p.x2 << " " << p.y2
              << "\" fill=\"none\" stroke=\"" << color << "\" stroke-width=\"" << p.width << "\"/>\n";
        else if (p.shape == Shape::Ellipse) {
            f << "<ellipse cx=\"" << p.x1 << "\" cy=\"" << p.y1 << "\" rx=\"" << p.x2 << "\" ry=\"" << p.y2 << "\"";
            if (p.noteGlyph >= 0) f << " transform=\"rotate(-17.1887 " << p.x1 << " " << p.y1 << ")\"";
            f << " fill=\"" << (p.filled ? color : "none") << "\" stroke=\"" << (p.filled ? "none" : color)
              << "\" stroke-width=\"" << p.width << "\"/>\n";
        }
        else
            f << "<text x=\"" << p.x1 << "\" y=\"" << p.y1 << "\" dominant-baseline=\"central\""
              << " text-anchor=\"middle\" font-family=\"sans-serif\" font-size=\"" << p.width
              << "\" fill=\"" << color << "\">" << p.text << "</text>\n";
    }
}

std::string escape(const std::string& text) {
    std::string out;
    for (char c : text) {
        if (c == '<') out += "&lt;";
        else if (c == '>') out += "&gt;";
        else if (c == '&') out += "&amp;";
        else out += c;
    }
    return out;
}

const float kWidth = 284.5f, kHeight = 177.6f;

struct Panel {
    Layout layout;
    std::string title;
};

// Panels are stacked vertically, each with its own caption above the display geometry.
void svgSheet(const std::string& name, const std::vector<Panel>& panels) {
    const float caption = 14.f, panelHeight = kHeight + caption;
    auto f = output(name);
    f << "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"" << kWidth * 3 << "\" height=\""
      << panelHeight * panels.size() * 3 << "\" viewBox=\"0 0 " << kWidth << " "
      << panelHeight * panels.size() << "\">\n<rect width=\"100%\" height=\"100%\" fill=\"white\"/>\n";
    for (std::size_t k = 0; k < panels.size(); ++k) {
        const float top = k * panelHeight;
        f << "<text x=\"4\" y=\"" << top + 10.f << "\" font-family=\"sans-serif\" font-size=\"7\" fill=\"#284e55\">"
          << escape(panels[k].title) << "</text>\n<g transform=\"translate(0 " << top + caption << ")\">\n"
          << "<rect width=\"" << kWidth << "\" height=\"" << kHeight << "\" fill=\"#fbf8ec\" stroke=\"#c9c4b0\""
          << " stroke-width=\".4\"/>\n";
        primitives(f, panels[k].layout, -1);
        f << "</g>\n";
    }
    f << "</svg>\n";
    if (!f) throw std::runtime_error("Failed writing SVG: " + name);
}

// ---------------------------------------------------------------------------------------------
// Non-asserting layout verification (R5c section 65), ported from tests/test_motive_engraving.cpp

struct LayoutCheck {
    int durations = 0, tuplets = 0, coverage = 0, positions = 0, systems = 0;
    int highlighting = 0, heads = 0, bounds = 0, proportional = 0;
    int failures() const {
        return durations + tuplets + coverage + positions + systems + highlighting + heads + bounds +
               proportional;
    }
};

long long ticksOf(const RationalBeat& beat, int resolution) {
    return (long long)beat.numerator() * resolution / beat.denominator();
}

bool writtenValueValid(const Layout& l, const Glyph& g) {
    if (g.proportional) return !g.rhythm.flags && !g.rhythm.dots && !g.beamed;
    double scale = 1.;
    for (int t = g.tuplet; t >= 0; t = l.tupletGroups[t].parent) {
        const auto& tuplet = l.tupletGroups[t];
        if (g.onset < tuplet.begin || g.onset + g.rhythm.ticks > tuplet.end) return false;
        scale *= double(tuplet.actual) / tuplet.normal;
    }
    const double written = double(g.rhythm.ticks) / l.resolution * scale;
    if (g.rhythm.dots < 0 || g.rhythm.dots > 2) return false;
    const double dotted = g.rhythm.dots == 2 ? 1.75 : g.rhythm.dots == 1 ? 1.5 : 1.;
    const double power = std::log2(4. / (written / dotted));
    return std::abs(power - std::round(power)) < 1e-9 && power > -1e-9 && power < 7. + 1e-9 &&
           g.rhythm.flags == std::max(0, int(std::lround(power)) - 2);
}

LayoutCheck verify(const Score& score, const Layout& l) {
    LayoutCheck c;
    std::vector<long long> sums(score.count, 0);
    int proportional = 0;
    for (std::size_t i = 0; i < l.glyphs.size(); ++i) {
        const auto& g = l.glyphs[i];
        const auto& system = l.systems[g.system];
        proportional += g.proportional;
        if (std::abs(g.x - l.xAt(double(g.onset) / l.resolution, g.system)) > 1e-3f ||
            std::abs(g.y - notation::staffY(g.index, system.bottom, system.height)) > 1e-3f)
            ++c.positions;
        if (g.rhythm.ticks <= 0 || g.onset < system.start || g.onset + g.rhythm.ticks > system.end)
            ++c.systems;
        if (i + 1 < l.glyphs.size() && l.glyphs[i + 1].onset != g.onset + g.rhythm.ticks)
            ++c.coverage;
        if (!writtenValueValid(l, g)) ++c.durations;
        if (g.rhythm.tuplet != (g.tuplet >= 0 ? l.tupletGroups[g.tuplet].actual : 0)) ++c.tuplets;
        if (g.rest) {
            if (g.event != -1 || g.tied || g.beamed) ++c.durations;
            continue;
        }
        if (g.event < 0 || g.event >= score.count) { ++c.durations; continue; }
        sums[g.event] += g.rhythm.ticks;
        // Highlighting: the active glyph half-way through this glyph must be this glyph, and
        // it must own exactly one notehead drawn at the glyph position.
        if (l.activeGlyph(g.event, (g.onset + .5 * g.rhythm.ticks) / l.resolution) != int(i))
            ++c.highlighting;
        int heads = 0;
        for (const auto& p : l.primitives)
            if (p.noteGlyph == int(i)) {
                ++heads;
                if (std::abs(p.x1 - g.x) > 1e-3f || std::abs(p.y1 - g.y) > 1e-3f ||
                    std::abs(2.f * p.x2 - l.metrics.headWidth()) > 1e-4f ||
                    std::abs(2.f * p.y2 - l.metrics.headHeight()) > 1e-4f)
                    ++c.heads;
            }
        if (heads != 1) ++c.highlighting;
    }
    for (int i = 0; i < score.count; ++i) {
        long long expected = std::lround(score.events[i].span * l.resolution);
        if (score.written.count) {
            const auto& w = score.written.events[score.written.attackToWritten[i]];
            expected = ticksOf(w.onset + w.duration, l.resolution) - ticksOf(w.onset, l.resolution);
        }
        if (sums[i] != expected) ++c.durations;
    }
    if (!l.glyphs.empty() && score.written.count) {
        const auto& last = l.glyphs.back();
        if (last.onset + last.rhythm.ticks != ticksOf(score.written.length, l.resolution)) ++c.coverage;
        if (l.glyphs.front().onset != 0) ++c.coverage;
    }
    for (const auto& tuplet : l.tupletGroups) {
        long long covered = 0;
        if (!(tuplet.normal < tuplet.actual && tuplet.actual < 2 * tuplet.normal) ||
            (tuplet.normal & (tuplet.normal - 1)))
            ++c.tuplets;
        for (const auto& g : l.glyphs) {
            if (!(g.onset + g.rhythm.ticks <= tuplet.begin || g.onset >= tuplet.end ||
                  (g.onset >= tuplet.begin && g.onset + g.rhythm.ticks <= tuplet.end)))
                ++c.tuplets;
            if (g.onset >= tuplet.begin && g.onset < tuplet.end) covered += g.rhythm.ticks;
        }
        if (score.written.count && covered != tuplet.end - tuplet.begin) ++c.coverage;
        if (tuplet.parent >= 0) {
            const auto& parent = l.tupletGroups[tuplet.parent];
            if (tuplet.begin < parent.begin || tuplet.end > parent.end) ++c.tuplets;
        }
    }
    if (l.systemCount == 2) {
        if (l.systems[0].end != l.systems[1].start ||
            l.systemAt(double(l.systems[1].start) / l.resolution) != 1)
            ++c.systems;
        for (int s = 0; s < 2; ++s) {
            const double duration = double(l.systems[s].end - l.systems[s].start) / l.resolution;
            if (std::abs((l.systems[s].right - l.musicStart) - duration * l.pixelsPerBeat) > 1e-2f)
                ++c.systems;
        }
    }
    if (l.outOfBounds) c.bounds += l.outOfBounds;
    if (proportional != l.unrenderable) ++c.proportional;
    return c;
}

// ---------------------------------------------------------------------------------------------
// Balanced bounded corpus (section 60): each factor level appears equally often, assigned by an
// independently seeded permutation per block so that factors are not confounded.

const double kLengths[] = {1., 2.5, 3., 3.5, 4., 5., 6., 7.5, 8., 12., 16.};
const double kDensities[] = {-10., -6., -2., 2., 6., 10.};
const double kComplexities[] = {-10., -5., 0., 5., 10.};
const double kAttachments[] = {0., .3, .6, 1.};
const double kSpaces[] = {0., .25, .5, .9};
const int kRanges[] = {4, 8, 16, 32};
constexpr int kBases = 264, kRepeats = 3, kVoltages = 21;

struct BaseSpec {
    int id = 0;
    unsigned seed = 1;
    Settings settings;
};

int balanced(int id, int levels, unsigned factor) {
    const int block = id / levels;
    std::vector<int> order(levels);
    std::iota(order.begin(), order.end(), 0);
    Rng rng;
    rng.state = 2654435761u * (factor + 1u) ^ (40503u * unsigned(block + 1));
    if (!rng.state) rng.state = 1;
    for (int i = levels - 1; i > 0; --i) std::swap(order[i], order[rng.bounded(unsigned(i + 1))]);
    return order[id % levels];
}

std::vector<BaseSpec> corpus() {
    std::vector<BaseSpec> bases(kBases);
    for (int id = 0; id < kBases; ++id) {
        auto& b = bases[id];
        b.id = id;
        b.seed = 1000003u * unsigned(id + 1) + 12345u;
        b.settings.length = kLengths[balanced(id, 11, 1)];
        b.settings.density = kDensities[balanced(id, 6, 2)];
        b.settings.complexity = kComplexities[balanced(id, 5, 3)];
        b.settings.character.metricAttachment = kAttachments[balanced(id, 4, 4)];
        b.settings.character.space = kSpaces[balanced(id, 4, 5)];
        b.settings.mode = balanced(id, 8, 6);
        b.settings.range = kRanges[balanced(id, 4, 7)];
    }
    return bases;
}

// ---------------------------------------------------------------------------------------------
// Musical measurements shared by base and varied scores

double dynamicsAt(const Score& s, double beat) {
    const auto v = evaluateExpression(s.expression, beat, 120.);
    const double value = kDynamicsCenter + kMotiveDepth * v.motive + kGestureDepth * v.gesture +
                         s.expression.accentDepth * v.accent;
    return std::max(kDynamicsMinimum, std::min(s.expression.accentDepth > kExpressiveAccentDepth ?
                                               kR3DynamicsMaximum : kDynamicsMaximum, value));
}

struct Profile {
    double mathematical = 0., compositional = 0., overall = 0., coherence = 0., alignment = 0.;
    double occupancy = 0., silenceFraction = 0., silenceBeats = 0., localComplexity = 0.,
           localTarget = 0.;
    double density = 0., pulse = 0., staccato = 0., legato = 0., dyn = 0., vel = 0., range = 0.;
    int count = 0, restRegions = 0;
};

struct Interval {
    double begin = 0., end = 0.;
    RestFunction function = RestFunction::None;
};

std::vector<Interval> restsOf(const Score& s) {
    std::vector<Interval> r;
    for (int w = 0; w < s.written.count; ++w) {
        const auto& e = s.written.events[w];
        if (e.kind != WrittenEventKind::Rest) continue;
        Interval i;
        i.begin = e.onset.beats();
        i.end = i.begin + e.duration.beats();
        i.function = classifyRest(s, w);
        r.push_back(i);
    }
    return r;
}

// Contiguous written rests form one region of silence.
std::vector<Interval> regionsOf(const std::vector<Interval>& rests) {
    std::vector<Interval> r;
    for (const auto& i : rests) {
        if (!r.empty() && std::abs(r.back().end - i.begin) < 1e-9) r.back().end = i.end;
        else r.push_back(i);
    }
    return r;
}

double overlap(const Interval& a, const std::vector<Interval>& list) {
    double total = 0.;
    for (const auto& b : list) total += std::max(0., std::min(a.end, b.end) - std::max(a.begin, b.begin));
    return total;
}

Profile profile(const Score& s) {
    Profile p;
    const auto m = r5b::measure(s);
    p.mathematical = m.mathematical;
    p.compositional = m.compositional;
    p.overall = m.overall;
    p.coherence = m.coherence;
    p.alignment = m.alignment;
    p.occupancy = m.occupancy;
    p.silenceFraction = m.silence;
    p.silenceBeats = writtenSilence(s);
    p.localComplexity = m.localComplexity;
    p.localTarget = m.localComplexityTarget;
    p.count = s.count;
    p.density = s.count / std::max(1e-9, s.length);
    p.pulse = rhythm::measure(s, true).pulseClarity;
    int low = 1000, high = -1000;
    for (int i = 0; i < s.count; ++i) {
        const auto a = s.interpretation.events[i].articulation;
        p.staccato += a == Articulation::Staccato;
        p.legato += a == Articulation::Legato;
        p.dyn += dynamicsAt(s, s.events[i].onset);
        p.vel += velocityForNote(s, i, 120., RenderingSettings());
        low = std::min(low, s.events[i].degree);
        high = std::max(high, s.events[i].degree);
    }
    if (s.count) {
        p.staccato /= s.count;
        p.legato /= s.count;
        p.dyn /= s.count;
        p.vel /= s.count;
        p.range = high - low;
    }
    p.restRegions = int(regionsOf(restsOf(s)).size());
    return p;
}

// ---------------------------------------------------------------------------------------------
// Structural identity (section 61)

enum Retain {
    ExactPitch, StructuralPitch, PrincipalPitch, FunctionRetained, PrincipalFunction, Destination,
    CharacteristicInterval, GestureBoundary, GestureIdentity, RhythmicCell, Subtree,
    ArticulationPhrase, ArticulationAttack, StructuralRest, LocalRest, TerminalRest,
    OrnamentalPitchChange, RetainCount
};
const char* kRetainNames[] = {"exact-pitch", "structural-pitch", "principal-pitch", "structural-function",
    "principal-function", "principal-destination", "characteristic-interval", "gesture-boundary",
    "gesture-identity", "rhythmic-cell", "hierarchy-subtree", "articulation-phrase", "articulation-attack",
    "structural-rest", "local-rest", "terminal-rest", "ornamental-pitch-change"};
typedef std::array<Ratio, RetainCount> Retention;

bool principal(StructuralFunction f) {
    return f == StructuralFunction::Anchor || f == StructuralFunction::PrincipalArrival ||
           f == StructuralFunction::Destination;
}

bool samePitch(const Score& a, int i, const Score& b, int j) {
    return std::abs(modePitch(a.mode, a.events[i].degree) - modePitch(b.mode, b.events[j].degree)) < 1e-9;
}

std::vector<int> functionsByAttack(const Score& s) {
    std::vector<int> f(s.count, -1);
    for (int k = 0; k < s.plan.skeletonCount; ++k)
        if (s.plan.skeleton[k].attack < s.count) f[s.plan.skeleton[k].attack] = int(s.plan.skeleton[k].function);
    return f;
}

int gestureOf(const Score& s, int attack) {
    for (int g = 0; g < s.plan.groups; ++g)
        if (attack >= s.plan.gestures[g].first && attack < s.plan.gestures[g].first + s.plan.gestures[g].size)
            return g;
    return -1;
}

std::string contour(const Score& s, int first, int size) {
    std::string c;
    for (int i = first + 1; i < first + size; ++i) {
        const int d = s.events[i].degree - s.events[i - 1].degree;
        c += d > 0 ? '+' : d < 0 ? '-' : '=';
    }
    return c;
}

bool sameCell(const Score& a, int fa, const Score& b, int fb, int size) {
    for (int i = 0; i < size; ++i)
        if (std::abs(a.events[fa + i].span - b.events[fb + i].span) > 1e-9) return false;
    return true;
}

struct SubtreeSignature {
    RationalBeat onset, end;
    int actual = 0, normal = 0;
    bool operator<(const SubtreeSignature& o) const {
        if (onset != o.onset) return onset < o.onset;
        if (end != o.end) return end < o.end;
        if (actual != o.actual) return actual < o.actual;
        return normal < o.normal;
    }
    bool operator==(const SubtreeSignature& o) const { return !(*this < o) && !(o < *this); }
    bool operator!=(const SubtreeSignature& o) const { return !(*this == o); }
};

std::set<SubtreeSignature> subtrees(const Score& s) {
    std::set<SubtreeSignature> r;
    for (int n = 0; n < s.gestural.count; ++n) {
        const auto& node = s.gestural.nodes[n];
        if (node.kind != GesturalNodeKind::Subdivision || node.endWritten <= node.firstWritten) continue;
        SubtreeSignature sig;
        const auto& last = s.written.events[node.endWritten - 1];
        sig.onset = s.written.events[node.firstWritten].onset;
        sig.end = last.onset + last.duration;
        sig.actual = node.actual;
        sig.normal = node.normal;
        r.insert(sig);
    }
    return r;
}

Retention retention(const Score& base, const Score& perf, const VariationCorrespondence& c) {
    Retention r;
    const auto baseFunction = functionsByAttack(base), variedFunction = functionsByAttack(perf);
    auto target = [&](int b) { return b < c.baseCount ? int(c.baseTarget[b]) : -1; };
    for (int b = 0; b < base.count; ++b) {
        const int t = target(b);
        const bool pitch = t >= 0 && t < perf.count && samePitch(base, b, perf, t);
        r[ExactPitch].add(pitch, 1.);
        const int f = baseFunction[b];
        if (f < 0) {
            r[OrnamentalPitchChange].add(!pitch, 1.);
            continue;
        }
        const bool isPrincipal = principal(StructuralFunction(f));
        const bool function = t >= 0 && t < perf.count && variedFunction[t] == f;
        r[StructuralPitch].add(pitch, 1.);
        r[FunctionRetained].add(function, 1.);
        if (isPrincipal) {
            r[PrincipalPitch].add(pitch, 1.);
            r[PrincipalFunction].add(function, 1.);
        }
        if (StructuralFunction(f) == StructuralFunction::Destination ||
            StructuralFunction(f) == StructuralFunction::PrincipalArrival)
            r[Destination].add(function && pitch, 1.);
        if (StructuralFunction(f) == StructuralFunction::CharacteristicInterval && b > 0)
            r[CharacteristicInterval].add(t > 0 && t < perf.count &&
                base.events[b].degree - base.events[b - 1].degree ==
                perf.events[t].degree - perf.events[t - 1].degree, 1.);
    }
    for (int g = 0; g < base.plan.groups; ++g) {
        const auto& gesture = base.plan.gestures[g];
        if (!gesture.size || gesture.first >= base.count) continue;
        const int t = target(gesture.first);
        const int h = t >= 0 && t < perf.count ? gestureOf(perf, t) : -1;
        if (g > 0) r[GestureBoundary].add(h >= 0 && perf.plan.gestures[h].first == t, 1.);
        const bool sameSize = h >= 0 && perf.plan.gestures[h].size == gesture.size &&
                              perf.plan.gestures[h].first == t;
        r[GestureIdentity].add(sameSize && contour(base, gesture.first, gesture.size) ==
                                           contour(perf, t, gesture.size), 1.);
        r[RhythmicCell].add(sameSize && sameCell(base, gesture.first, perf, t, gesture.size), 1.);
        r[ArticulationPhrase].add(h >= 0 && base.interpretation.gestures[g] == perf.interpretation.gestures[h], 1.);
    }
    for (int b = 0; b < base.count; ++b) {
        const int t = target(b);
        r[ArticulationAttack].add(t >= 0 && t < perf.count && base.interpretation.events[b].articulation ==
                                  perf.interpretation.events[t].articulation, 1.);
    }
    const auto baseTrees = subtrees(base), variedTrees = subtrees(perf);
    for (const auto& sig : baseTrees) r[Subtree].add(variedTrees.count(sig) ? 1. : 0., 1.);
    const auto baseRests = restsOf(base), variedRests = restsOf(perf);
    for (const auto& rest : baseRests) {
        const bool kept = overlap(rest, variedRests) >= .5 * (rest.end - rest.begin);
        const Retain kind = rest.function == RestFunction::Structural ? StructuralRest :
                            rest.function == RestFunction::Terminal ? TerminalRest : LocalRest;
        r[kind].add(kept, 1.);
    }
    return r;
}

// ---------------------------------------------------------------------------------------------
// Playback simulation: gate must stay closed inside every written rest (section 63).

struct Playback {
    int checked = 0, violations = 0, notes = 0;
    std::vector<double> gate, velocity;
};

Playback simulate(Engine& engine) {
    Playback p;
    const Score& s = engine.performance;
    const auto rests = regionsOf(restsOf(s));
    std::vector<bool> violated(rests.size(), false);
    p.gate.assign(s.count, NAN);
    p.velocity.assign(s.count, NAN);
    const double step = 120. / (60. * 2000.);
    int current = -1;
    double gateOn = 0.;
    bool wasGate = false;
    const int limit = int(s.length / step) + 4000;
    for (int k = 0; k < limit && engine.playing; ++k) {
        // start() already rendered the first attack at beat zero.
        if (k) engine.advance(120., 2000.);
        const double now = k * step;
        if (engine.noteOn) {
            if (wasGate && current >= 0) p.gate[current] = now - gateOn;
            current = engine.currentEvent();
            if (current >= 0 && current < s.count) {
                p.velocity[current] = engine.velocity;
                ++p.notes;
            }
            gateOn = now;
        }
        else if (wasGate && !engine.gate && current >= 0)
            p.gate[current] = now - gateOn;
        wasGate = engine.gate;
        if (engine.gate) {
            const double position = engine.scorePosition();
            for (std::size_t r = 0; r < rests.size(); ++r)
                if (position > rests[r].begin + 2e-3 && position < rests[r].end - 2e-3) violated[r] = true;
        }
    }
    if (p.notes != s.count || std::any_of(p.gate.begin(), p.gate.end(), [](double g) { return !(g > 0.); }))
        throw std::runtime_error("Playback missed an attack or gate duration");
    p.checked = int(rests.size());
    p.violations = int(std::count(violated.begin(), violated.end(), true));
    return p;
}

// ---------------------------------------------------------------------------------------------
// Notation tags (section 65)

enum Tag {
    Triplet, Quintuplet, Septuplet, Nested, UnequalTuplet, TupletRest, NoteRest, TerminalSilence,
    CrossGrouping, AdditiveMeter, Abbreviated, ProportionalConstruction, Acceleration,
    StructuralSilence, ChangedCount, GesturalArrangement, SubdivisionChange, ProportionalFallback,
    TwoSystems, TagCount
};
const char* kTagNames[] = {"triplet", "quintuplet", "septuplet", "nested-subdivision", "unequal-tuplet",
    "tuplet-rest", "note-rest", "terminal-silence", "cross-grouping", "additive-meter", "abbreviated-group",
    "proportional-construction", "acceleration", "structural-silence", "changed-attack-count",
    "gestural-arrangement", "subdivision-change-meter-retained", "proportional-fallback", "two-systems"};

std::uint32_t tagsOf(const Score& s, const Layout& l, const Score* base) {
    std::uint32_t t = 0;
    auto set = [&t](Tag tag) { t |= 1u << tag; };
    for (const auto& tuplet : l.tupletGroups) {
        if (tuplet.actual == 3) set(Triplet);
        if (tuplet.actual == 5) set(Quintuplet);
        if (tuplet.actual == 7) set(Septuplet);
        if (tuplet.parent >= 0) set(Nested);
        int ticks = -1;
        for (const auto& g : l.glyphs)
            if (g.onset >= tuplet.begin && g.onset < tuplet.end) {
                if (ticks >= 0 && g.rhythm.ticks != ticks) set(UnequalTuplet);
                ticks = g.rhythm.ticks;
                if (g.rest) set(TupletRest);
            }
    }
    for (const auto& g : l.glyphs)
        if (g.rest) set(NoteRest);
    if (s.written.count && s.written.events[s.written.count - 1].kind == WrittenEventKind::Rest)
        set(TerminalSilence);
    const auto& rhythm = s.plan.rhythm;
    if (rhythm.relationship == MetricRelationship::CrossGrouping) set(CrossGrouping);
    if (rhythm.hierarchy >= MetricHierarchy::Additive223 || rhythm.construction == TemporalConstruction::Additive ||
        rhythm.character == RhythmCharacter::Additive)
        set(AdditiveMeter);
    for (int n = 0; n < s.metric.count; ++n)
        if (s.metric.nodes[n].abbreviated) set(Abbreviated);
    if (rhythm.construction == TemporalConstruction::Proportional || rhythm.character == RhythmCharacter::Proportional)
        set(ProportionalConstruction);
    bool accelerating = rhythm.development == RhythmicDevelopment::Accelerating;
    for (int g = 0; g < s.plan.groups; ++g) accelerating |= s.plan.gestures[g].cell == Cell::Accelerate;
    if (accelerating) set(Acceleration);
    for (int w = 0; w < s.written.count; ++w)
        if (s.written.events[w].kind == WrittenEventKind::Rest && classifyRest(s, w) == RestFunction::Structural)
            set(StructuralSilence);
    if (base) {
        if (s.count != base->count) set(ChangedCount);
        if (s.metric == base->metric && !(s.gestural == base->gestural)) set(GesturalArrangement);
        if (s.metric == base->metric && subtrees(s) != subtrees(*base)) set(SubdivisionChange);
    }
    if (l.unrenderable > 0) set(ProportionalFallback);
    if (l.systemCount == 2) set(TwoSystems);
    return t;
}

std::string tagList(std::uint32_t tags) {
    std::string r;
    for (int k = 0; k < TagCount; ++k)
        if (tags & (1u << k)) r += (r.empty() ? "" : "|") + std::string(kTagNames[k]);
    return r;
}

std::string operationList(std::uint32_t operations) {
    std::string r;
    for (int k = 1; k < int(VariationOperation::Count); ++k)
        if (operations & (1u << k)) r += (r.empty() ? "" : "|") + std::string(variationOperationName(VariationOperation(k)));
    return r.empty() ? "none" : r;
}

// ---------------------------------------------------------------------------------------------
// Hierarchy identity and event-level exports (section 67)

std::uint64_t metricHash(const MetricStructure& m) {
    std::uint64_t h = 1469598103934665603ull;
    auto mix = [&h](long long v) { h ^= std::uint64_t(v); h *= 1099511628211ull; };
    mix(m.count);
    for (int i = 0; i < m.count; ++i) {
        const auto& n = m.nodes[i];
        mix(n.onset.numerator()); mix(n.onset.denominator());
        mix(n.duration.numerator()); mix(n.duration.denominator());
        mix(n.parent); mix(n.depth); mix(n.abbreviated); mix(n.repeatOf);
    }
    return h;
}

std::uint64_t gesturalHash(const GesturalStructure& g) {
    std::uint64_t h = 1469598103934665603ull;
    auto mix = [&h](long long v) { h ^= std::uint64_t(v); h *= 1099511628211ull; };
    mix(g.count);
    for (int i = 0; i < g.count; ++i) {
        const auto& n = g.nodes[i];
        mix(n.parent); mix(n.firstWritten); mix(n.endWritten); mix(int(n.kind)); mix(n.actual); mix(n.normal);
    }
    return h;
}

int subdivisionNode(const Score& s, int written) {
    int n = s.written.events[written].hierarchy;
    for (int guard = 0; n >= 0 && n < s.gestural.count && guard < kMaxHierarchyDepth + 2; ++guard) {
        if (s.gestural.nodes[n].kind == GesturalNodeKind::Subdivision) return n;
        n = s.gestural.nodes[n].parent;
    }
    return -1;
}

const char* kEventsHeader = "base_id,variation_id,written_id,kind,attack,base_attack,link,operation,structural_function,"
    "onset,duration,onset_beats,duration_beats,degree,pitch_v,gesture,subdivision_node,subdivision_actual,"
    "subdivision_normal,articulation,emphasis,performed_onset_beats,gate_beats,velocity_v,rest_function,node_id\n";

void exportEvents(std::ostream& f, const std::string& baseId, const std::string& variationId, const Score& s,
                  const VariationCorrespondence* c, const Playback& play) {
    const auto functions = functionsByAttack(s);
    for (int w = 0; w < s.written.count; ++w) {
        const auto& e = s.written.events[w];
        const int a = e.attack;
        const bool note = e.kind == WrittenEventKind::Note && a >= 0 && a < s.count;
        const int node = subdivisionNode(s, w);
        f << baseId << ',' << variationId << ',' << w << ',' << (note ? "note" : "rest") << ',' << (note ? a : -1) << ',';
        if (note && c) f << c->variedSource[a] << ',' << attackLinkName(c->variedLink[a]) << ','
                         << variationOperationName(c->variedOperation[a]) << ',';
        else f << (note ? a : -1) << ',' << (note ? "base" : "") << ",,";
        f << (note ? functionName(functions[a]) : "") << ',' << rational(e.onset) << ',' << rational(e.duration) << ','
          << e.onset.beats() << ',' << e.duration.beats() << ',';
        if (note) f << s.events[a].degree << ',' << modePitch(s.mode, s.events[a].degree) << ',';
        else f << ",,";
        f << e.gesture << ',' << node << ',' << (node >= 0 ? int(s.gestural.nodes[node].actual) : 0) << ','
          << (node >= 0 ? int(s.gestural.nodes[node].normal) : 0) << ',';
        if (note) {
            f << articulationName(s.interpretation.events[a].articulation) << ','
              << emphasisName(s.expression.accents[a].emphasis) << ',' << s.interpretation.events[a].onset << ',';
            f << play.gate[a] << ',' << play.velocity[a] << ',';
        }
        else
            f << ",,,,," << restFunctionName(classifyRest(s, w));
        f << ',' << e.hierarchy << '\n';
    }
}

const char* kCorrespondenceHeader = "base_id,variation_id,base_event,varied_event,mapping,structural_importance,"
    "base_function,varied_function,function_retained,pitch_retained,relative_displacement,transformation\n";

void exportCorrespondence(std::ostream& f, const std::string& baseId, const std::string& variationId,
                          const Score& base, const Score& perf, const VariationCorrespondence& c) {
    const auto baseFunction = functionsByAttack(base), variedFunction = functionsByAttack(perf);
    for (int b = 0; b < base.count; ++b) {
        const int t = c.baseTarget[b];
        const bool mapped = t >= 0 && t < perf.count;
        f << baseId << ',' << variationId << ',' << b << ',' << t << ',' << attackLinkName(c.baseLink[b]) << ','
          << structuralContext(base, b).importance << ',' << functionName(baseFunction[b]) << ','
          << (mapped ? functionName(variedFunction[t]) : "") << ','
          << (mapped && baseFunction[b] >= 0 ? (variedFunction[t] == baseFunction[b] ? "1" : "0") : "") << ','
          << (mapped && samePitch(base, b, perf, t)) << ',';
        if (mapped) f << perf.events[t].onset / perf.length - base.events[b].onset / base.length;
        f << ',' << (mapped ? variationOperationName(c.variedOperation[t]) : "removed") << '\n';
    }
    for (int a = 0; a < perf.count; ++a)
        if (c.variedSource[a] < 0)
            f << baseId << ',' << variationId << ",-1," << a << ',' << attackLinkName(c.variedLink[a])
              << ",,," << functionName(variedFunction[a]) << ",,,," << variationOperationName(c.variedOperation[a]) << '\n';
}

const char* kSkeletonHeader = "base_id,variation_id,side,index,attack,gesture,degree,pitch_v,function,position,importance\n";

void exportSkeleton(std::ostream& f, const std::string& baseId, const std::string& variationId,
                    const char* side, const Score& s) {
    for (int k = 0; k < s.plan.skeletonCount; ++k) {
        const auto& n = s.plan.skeleton[k];
        f << baseId << ',' << variationId << ',' << side << ',' << k << ',' << n.attack << ',' << n.gesture << ','
          << int(n.degree) << ',' << modePitch(s.mode, n.degree) << ',' << functionName(int(n.function)) << ','
          << n.position << ',' << n.importance << '\n';
    }
}

const char* kHierarchyHeader = "base_id,variation_id,voltage,metric_hash,metric_nodes,metric_equal,abbreviated_nodes,"
    "base_gestural_hash,varied_gestural_hash,gestural_equal,gestural_nodes,subdivisions,max_depth,"
    "subdivision_families,subtrees_retained,subtrees_base,hierarchy,construction,relationship,development\n";

void exportHierarchy(std::ostream& f, const std::string& baseId, const std::string& variationId, double voltage,
                     const Score& base, const Score& s) {
    int subdivisions = 0, depth = 0, abbreviated = 0;
    std::set<std::string> families;
    for (int n = 0; n < s.gestural.count; ++n) {
        const auto& node = s.gestural.nodes[n];
        depth = std::max(depth, int(node.depth));
        if (node.kind == GesturalNodeKind::Subdivision) {
            ++subdivisions;
            families.insert(std::to_string(node.actual) + ":" + std::to_string(node.normal));
        }
    }
    for (int n = 0; n < s.metric.count; ++n) abbreviated += s.metric.nodes[n].abbreviated;
    std::string list;
    for (const auto& x : families) list += (list.empty() ? "" : "|") + x;
    const auto baseTrees = subtrees(base), trees = subtrees(s);
    int kept = 0;
    for (const auto& t : baseTrees) kept += trees.count(t) ? 1 : 0;
    char hash[3][20];
    std::snprintf(hash[0], 20, "%016llx", (unsigned long long)metricHash(s.metric));
    std::snprintf(hash[1], 20, "%016llx", (unsigned long long)gesturalHash(base.gestural));
    std::snprintf(hash[2], 20, "%016llx", (unsigned long long)gesturalHash(s.gestural));
    f << baseId << ',' << variationId << ',' << voltage << ',' << hash[0] << ',' << s.metric.count << ','
      << (s.metric == base.metric) << ',' << abbreviated << ',' << hash[1] << ',' << hash[2] << ','
      << (s.gestural == base.gestural) << ',' << s.gestural.count << ',' << subdivisions << ',' << depth << ','
      << list << ',' << kept << ',' << baseTrees.size() << ',' << hierarchyName(s.plan.rhythm.hierarchy) << ','
      << constructionName(s.plan.rhythm.construction) << ',' << relationshipName(s.plan.rhythm.relationship) << ','
      << developmentName(s.plan.rhythm.development) << '\n';
}

// ---------------------------------------------------------------------------------------------
// Main sweep (sections 60-65, 67)

struct Record {
    int base = 0, rep = 0, vi = 0;
    double voltage = 0., v = 0.;
    Settings settings;
    int selected = 0, realized = 0, candidates = 0;
    bool fallback = false;
    double cost = 0.;
    std::uint32_t operations = 0;
    VariationDistance d;
    Profile b, p;
    bool metricEqual = true, identity = true, correspondence = true, initialRest = false, valid = true;
    bool modeChanged = false, attacksPreserved = false, gesturalEqual = false;
    int exactRecall = -1;
    double startUs = 0., iou = 1.;
    int playbackChecked = -1, playbackViolations = -1;
    Retention retention;
    MetricRelationship baseRelationship = MetricRelationship::Reinforcing, relationship = MetricRelationship::Reinforcing;
    RhythmicDevelopment development = RhythmicDevelopment::Stable;
};

struct Outputs {
    std::ofstream summary, events, correspondence, skeleton, hierarchy, nodes, engraving, silence;
};

struct EngravingStats {
    int layouts = 0, failing = 0, collisions = 0, extended = 0, unrenderable = 0, proportionalLayouts = 0;
    int crowded = 0, suppressed = 0, simplified = 0, omitted = 0, outOfBounds = 0, twoSystems = 0;
    LayoutCheck totals;
    std::array<int, TagCount> tagLayouts{}, tagFailures{}, tagCollisions{};
    std::array<std::string, TagCount> example;
    std::set<std::string> exampleBases;
    Stat us;
};

std::string baseName(int id) {
    char s[16];
    std::snprintf(s, sizeof(s), "B%03d", id);
    return s;
}

std::string variationName(int id, int rep, double voltage) {
    char s[32];
    std::snprintf(s, sizeof(s), "B%03d-r%d-v%+05.1f", id, rep, voltage);
    return s;
}

std::string caption(const Score& s, const std::string& label) {
    std::ostringstream c;
    c << label << "  |  h" << 8 + s.mode << ", " << s.written.length.beats() << " beats, " << s.count
      << (s.count == 1 ? " attack" : " attacks") << ", silence " << std::setprecision(3) << writtenSilence(s) << " beats, "
      << hierarchyName(s.plan.rhythm.hierarchy) << ", " << relationshipName(s.plan.rhythm.relationship);
    return c.str();
}

Layout engrave(Outputs& out, EngravingStats& es, const std::string& id, const std::string& baseId, int rep,
               double voltage, const Score& s, const Score* base, const Layout* baseLayout) {
    const auto begin = std::chrono::steady_clock::now();
    Layout l = layout(s, kWidth, kHeight);
    const double us = microseconds(begin);
    const LayoutCheck c = verify(s, l);
    const std::uint32_t tags = tagsOf(s, l, base);
    ++es.layouts;
    es.us.add(us);
    es.failing += c.failures() > 0;
    es.collisions += l.collisions;
    es.extended += l.collisionKinds.extended();
    es.unrenderable += l.unrenderable;
    es.proportionalLayouts += l.unrenderable > 0;
    es.crowded += l.crowded;
    es.suppressed += l.suppressed;
    es.simplified += l.simplified;
    es.omitted += l.omittedMarks;
    es.outOfBounds += l.outOfBounds;
    es.twoSystems += l.systemCount == 2;
    es.totals.durations += c.durations; es.totals.tuplets += c.tuplets; es.totals.coverage += c.coverage;
    es.totals.positions += c.positions; es.totals.systems += c.systems; es.totals.highlighting += c.highlighting;
    es.totals.heads += c.heads; es.totals.bounds += c.bounds; es.totals.proportional += c.proportional;
    for (int k = 0; k < TagCount; ++k) {
        if (!(tags & (1u << k))) continue;
        ++es.tagLayouts[k];
        es.tagFailures[k] += c.failures() > 0;
        es.tagCollisions[k] += l.collisions;
        if (es.example[k].empty() && !c.failures() && !l.collisions && !l.collisionKinds.extended() &&
            s.count >= 4 && es.exampleBases.insert(baseId).second) {
            std::vector<Panel> panels;
            if (base && baseLayout) panels.push_back({*baseLayout, caption(*base, baseId + " committed base")});
            panels.push_back({l, caption(s, id + (base ? "" : " committed base"))});
            svgSheet(join(join(root, "notation"), std::string(kTagNames[k]) + ".svg"), panels);
            es.example[k] = id;
        }
    }
    out.engraving << id << ',' << baseId << ',' << rep << ',' << voltage << ',' << (base ? "variation" : "base") << ','
                  << s.count << ',' << l.glyphs.size() << ',' << l.systemCount << ',' << l.tupletGroups.size() << ','
                  << l.ties << ',' << l.resolution << ',' << l.unrenderable << ',' << l.simplified << ','
                  << l.suppressed << ',' << l.redundant << ',' << l.continuations << ',' << l.crowded << ','
                  << l.collisions << ',' << l.collisionKinds.extended() << ',' << l.outOfBounds << ','
                  << l.omittedMarks << ',' << c.durations << ',' << c.tuplets << ',' << c.coverage << ','
                  << c.positions << ',' << c.systems << ',' << c.highlighting << ',' << c.heads << ','
                  << c.bounds << ',' << c.proportional << ',' << tagList(tags) << ',' << us << '\n';
    return l;
}

std::vector<Record> sweep(const std::vector<BaseSpec>& bases, Outputs& out, EngravingStats& es) {
    std::vector<Record> records;
    records.reserve(bases.size() * kRepeats * kVoltages);
    std::unique_ptr<Engine> engine;
    for (const auto& spec : bases) {
        engine.reset(new Engine(spec.seed));
        engine->reset(spec.settings);
        const Score& base = engine->base;
        const Score& perf = engine->performance;
        const std::string baseId = baseName(spec.id);
        const Profile baseProfile = profile(base);
        const Layout baseLayout = engrave(out, es, baseId, baseId, -1, NAN, base, nullptr, nullptr);
        const bool exportSubset = spec.id % 11 == 0;
        if (exportSubset) {
            engine->start(0., 120.);
            exportEvents(out.events, baseId, baseId + "-base", base, nullptr, simulate(*engine));
            diagnostics::exportNodes(out.nodes, baseId, baseId + "-base", base);
            exportSkeleton(out.skeleton, baseId, baseId + "-base", "base", base);
        }
        const auto baseRegions = regionsOf(restsOf(base));
        double baseRest = 0.;
        for (const auto& r : baseRegions) baseRest += r.end - r.begin;
        for (int rep = 0; rep < kRepeats; ++rep)
            for (int vi = 0; vi < kVoltages; ++vi) {
                Record r;
                r.base = spec.id; r.rep = rep; r.vi = vi;
                r.voltage = vi - 10.;
                r.v = (r.voltage + 10.) / 20.;
                r.settings = spec.settings;
                const auto begin = std::chrono::steady_clock::now();
                engine->start(r.v, 120.);
                r.startUs = microseconds(begin);
                const auto& report = engine->variationReport;
                r.selected = int(report.selected);
                r.realized = int(report.realized);
                r.fallback = report.fallback;
                r.candidates = report.candidates;
                r.cost = report.cost;
                r.operations = report.operations;
                r.d = report.distance;
                r.b = baseProfile;
                r.p = profile(perf);
                r.metricEqual = perf.metric == base.metric;
                r.identity = preservesCommittedIdentity(base, perf);
                r.correspondence = validCorrespondence(base, perf, report.correspondence);
                r.initialRest = perf.written.count && perf.written.events[0].kind == WrittenEventKind::Rest;
                r.valid = validScore(perf);
                r.modeChanged = perf.mode != base.mode;
                r.gesturalEqual = perf.gestural == base.gestural;
                if (vi == 0) r.exactRecall = perf == base;
                r.attacksPreserved = perf.count == base.count;
                for (int i = 0; r.attacksPreserved && i < base.count; ++i)
                    r.attacksPreserved = std::abs(perf.events[i].onset - base.events[i].onset) < 1e-9;
                r.retention = retention(base, perf, report.correspondence);
                r.baseRelationship = base.plan.rhythm.relationship;
                r.relationship = perf.plan.rhythm.relationship;
                r.development = perf.plan.rhythm.development;
                const auto regions = regionsOf(restsOf(perf));
                double variedRest = 0., intersection = 0.;
                for (const auto& x : regions) {
                    variedRest += x.end - x.begin;
                    intersection += overlap(x, baseRegions);
                }
                const double unionRest = baseRest + variedRest - intersection;
                r.iou = unionRest > 1e-12 ? intersection / unionRest : 1.;
                const std::string id = variationName(spec.id, rep, r.voltage);
                if (exportSubset && rep == 0) {
                    diagnostics::exportNodes(out.nodes, baseId, id, perf);
                    exportCorrespondence(out.correspondence, baseId, id, base, perf, report.correspondence);
                    exportSkeleton(out.skeleton, baseId, id, "varied", perf);
                }
                engrave(out, es, id, baseId, rep, r.voltage, perf, &base, &baseLayout);
                exportHierarchy(out.hierarchy, baseId, id, r.voltage, base, perf);
                Playback play;
                if (rep == 0) {
                    play = simulate(*engine);
                    r.playbackChecked = play.checked;
                    r.playbackViolations = play.violations;
                }
                if (exportSubset && rep == 0) exportEvents(out.events, baseId, id, perf, &report.correspondence, play);
                const Retention& rt = r.retention;
                out.summary << id << ',' << baseId << ',' << rep << ',' << r.voltage << ',' << r.v << ','
                    << spec.settings.length << ',' << spec.settings.density << ',' << spec.settings.complexity << ','
                    << spec.settings.character.metricAttachment << ',' << spec.settings.character.space << ','
                    << spec.settings.mode << ',' << spec.settings.range << ','
                    << hierarchyName(base.plan.rhythm.hierarchy) << ',' << constructionName(base.plan.rhythm.construction) << ','
                    << relationshipName(r.baseRelationship) << ',' << relationshipName(r.relationship) << ','
                    << developmentName(r.development) << ',' << strategyName(r.selected) << ',' << strategyName(r.realized) << ','
                    << r.fallback << ',' << r.candidates << ',' << r.cost << ',' << operationList(r.operations) << ','
                    << r.d.pitch << ',' << r.d.function << ',' << r.d.displacement << ',' << r.d.insertion << ','
                    << r.d.inserted << ',' << r.d.removed << ',' << r.d.duration << ',' << r.d.subdivision << ','
                    << r.d.gesture << ',' << r.d.silence << ',' << r.d.articulation << ',' << r.d.expression << ','
                    << r.d.skeletonPitch << ',' << r.d.surface << ',' << r.d.gestural << ',' << r.d.structural << ','
                    << r.d.overall << ',' << base.count << ',' << perf.count << ',' << r.b.silenceBeats << ','
                    << r.p.silenceBeats << ',' << r.b.mathematical << ',' << r.p.mathematical << ','
                    << r.b.compositional << ',' << r.p.compositional << ',' << r.b.coherence << ','
                    << r.p.coherence << ',' << r.b.legato << ',' << r.p.legato << ',' << r.b.staccato << ','
                    << r.p.staccato << ',' << r.metricEqual << ',' << r.identity << ',' << r.correspondence << ','
                    << r.initialRest << ',' << r.valid << ',' << r.exactRecall << ',' << r.modeChanged << ','
                    << r.startUs << ',' << r.b.dyn << ',' << r.p.dyn << ',' << r.b.vel << ',' << r.p.vel << '\n';
                out.silence << id << ',' << baseId << ',' << r.voltage << ',' << spec.settings.character.space << ','
                    << spec.settings.density << ',' << spec.settings.complexity << ',' << strategyName(r.realized) << ','
                    << r.b.silenceBeats << ',' << r.p.silenceBeats << ',' << r.p.silenceBeats - r.b.silenceBeats << ','
                    << r.b.occupancy << ',' << r.p.occupancy << ',' << r.iou << ',' << r.b.restRegions << ','
                    << r.p.restRegions << ',' << r.p.restRegions - r.b.restRegions << ','
                    << rt[StructuralRest].hit << ',' << rt[StructuralRest].total << ',' << rt[LocalRest].hit << ','
                    << rt[LocalRest].total << ',' << rt[TerminalRest].hit << ',' << rt[TerminalRest].total << ','
                    << (r.realized == int(VariationStrategy::SilenceCentered)) << ',' << r.attacksPreserved << ','
                    << r.initialRest << ',' << r.playbackChecked << ',' << r.playbackViolations << '\n';
                records.push_back(r);
            }
        if ((spec.id + 1) % 24 == 0)
            std::cout << "  swept " << spec.id + 1 << "/" << bases.size() << " bases" << std::endl;
    }
    return records;
}

// ---------------------------------------------------------------------------------------------
// Population summaries

const char* regionOf(double v) {
    return v <= 0. ? "exact" : v <= .35 ? "low" : v <= .7 ? "medium" : v < 1. ? "high" : "independent";
}
const char* kRegions[] = {"exact", "low", "medium", "high", "independent"};

struct Verification {
    std::ofstream file;
    int failed = 0;
    void check(const std::string& name, const std::string& scope, double value, const std::string& expected, bool pass) {
        file << name << ",\"" << scope << "\"," << value << ",\"" << expected << "\","
             << (pass ? "pass" : "FAIL") << '\n';
        std::cout << "  [" << (pass ? "pass" : "FAIL") << "] " << name << " (" << scope << "): " << value
                  << " expected " << expected << '\n';
        failed += !pass;
    }
};

double rankCorrelation(const std::vector<double>& x, const std::vector<double>& y) {
    auto ranks = [](const std::vector<double>& v) {
        std::vector<int> order(v.size());
        std::iota(order.begin(), order.end(), 0);
        std::sort(order.begin(), order.end(), [&v](int a, int b) { return v[a] < v[b]; });
        std::vector<double> r(v.size());
        for (std::size_t i = 0; i < order.size();) {
            std::size_t j = i;
            while (j + 1 < order.size() && v[order[j + 1]] == v[order[i]]) ++j;
            for (std::size_t k = i; k <= j; ++k) r[order[k]] = .5 * (i + j);
            i = j + 1;
        }
        return r;
    };
    const auto a = ranks(x), b = ranks(y);
    const double ma = std::accumulate(a.begin(), a.end(), 0.) / a.size(), mb = std::accumulate(b.begin(), b.end(), 0.) / b.size();
    double sab = 0., saa = 0., sbb = 0.;
    for (std::size_t i = 0; i < a.size(); ++i) {
        sab += (a[i] - ma) * (b[i] - mb);
        saa += (a[i] - ma) * (a[i] - ma);
        sbb += (b[i] - mb) * (b[i] - mb);
    }
    return sab / std::sqrt(saa * sbb);
}

void sweepMeans(const std::vector<Record>& records, Verification& verify) {
    auto f = output(join(root, "sweep-means.csv"));
    f << "voltage,variation,performances,mean_overall,median_overall,p10_overall,p90_overall,mean_surface,"
         "mean_gestural,mean_structural,mean_pitch,mean_function,mean_displacement,mean_duration,mean_subdivision,"
         "mean_gesture,mean_silence,mean_articulation,mean_expression,mean_inserted,mean_removed,mean_cost,"
         "fallback_rate,mode_changed_rate,mean_start_us,p99_start_us,worst_start_us";
    for (int s = 0; s < kStrategies; ++s) f << ",realized_" << strategyName(s);
    for (int s = 0; s < kStrategies; ++s) f << ",selected_" << strategyName(s);
    f << ",metric_violations,identity_violations,invalid_correspondence,initial_rests,invalid_scores,"
         "exact_recall_failures,progressive\n";
    std::vector<double> voltages, distances;
    double previous = -1., worstDrop = 0.;
    int drops = 0, metric = 0, identity = 0, correspondence = 0, initial = 0, invalid = 0, recall = 0;
    for (int vi = 0; vi < kVoltages; ++vi) {
        Stat overall, surface, gestural, structural, pitch, function, displacement, duration, subdivision, gesture,
             silence, articulation, expression, inserted, removed, cost, start;
        int n = 0, fallback = 0, mode = 0, m = 0, id = 0, c = 0, ir = 0, iv = 0, er = 0;
        int realized[kStrategies] = {}, selected[kStrategies] = {};
        for (const auto& r : records) {
            if (r.vi != vi) continue;
            ++n;
            overall.add(r.d.overall); surface.add(r.d.surface); gestural.add(r.d.gestural);
            structural.add(r.d.structural); pitch.add(r.d.pitch); function.add(r.d.function);
            displacement.add(r.d.displacement); duration.add(r.d.duration); subdivision.add(r.d.subdivision);
            gesture.add(r.d.gesture); silence.add(r.d.silence); articulation.add(r.d.articulation);
            expression.add(r.d.expression); inserted.add(r.d.inserted); removed.add(r.d.removed);
            cost.add(r.cost); start.add(r.startUs);
            fallback += r.fallback; mode += r.modeChanged;
            ++realized[r.realized]; ++selected[r.selected];
            m += !r.metricEqual; id += !r.identity; c += !r.correspondence; ir += r.initialRest;
            iv += !r.valid; er += r.exactRecall == 0;
            voltages.push_back(r.voltage);
            distances.push_back(r.d.overall);
        }
        const double mean = overall.mean();
        const bool progressive = previous < 0. || mean >= previous - .02;
        if (previous >= 0. && mean < previous) {
            ++drops;
            worstDrop = std::max(worstDrop, previous - mean);
        }
        previous = mean;
        metric += m; identity += id; correspondence += c; initial += ir; invalid += iv; recall += er;
        f << vi - 10 << ',' << vi / 20. << ',' << n << ',' << mean << ',' << overall.median() << ','
          << overall.quantile(.1) << ',' << overall.quantile(.9) << ',' << surface.mean() << ',' << gestural.mean() << ','
          << structural.mean() << ',' << pitch.mean() << ',' << function.mean() << ',' << displacement.mean() << ','
          << duration.mean() << ',' << subdivision.mean() << ',' << gesture.mean() << ',' << silence.mean() << ','
          << articulation.mean() << ',' << expression.mean() << ',' << inserted.mean() << ',' << removed.mean() << ','
          << cost.mean() << ',' << double(fallback) / n << ',' << double(mode) / n << ',' << start.mean() << ','
          << start.quantile(.99) << ',' << start.quantile(1.);
        for (int s = 0; s < kStrategies; ++s) f << ',' << realized[s];
        for (int s = 0; s < kStrategies; ++s) f << ',' << selected[s];
        f << ',' << m << ',' << id << ',' << c << ',' << ir << ',' << iv << ',' << er << ',' << progressive << '\n';
    }
    const double rho = rankCorrelation(voltages, distances);
    verify.check("variation-distance-rank-correlation", "all performances", rho, "> 0.75", rho > .75);
    verify.check("mean-distance-decreases", "between successive voltages", drops, "small; largest drop <= 0.02",
                 worstDrop <= .02);
    verify.check("metric-hierarchy-violations", "all performances", metric, "0", metric == 0);
    verify.check("committed-identity-violations", "all performances", identity, "0", identity == 0);
    verify.check("invalid-correspondences", "all performances", correspondence, "0", correspondence == 0);
    verify.check("illegal-initial-rests", "all performances", initial, "0", initial == 0);
    verify.check("invalid-scores", "all performances", invalid, "0", invalid == 0);
    verify.check("exact-recall-failures", "-10 V", recall, "0", recall == 0);
}

void retentionSummary(const std::vector<Record>& records, Verification& verify) {
    auto f = output(join(root, "retention-summary.csv"));
    f << "voltage,variation,measure,retained,opportunities,rate\n";
    Retention intermediate;
    int functionAbovePitch = 0, functionComparisons = 0;
    for (int vi = 0; vi < kVoltages; ++vi) {
        Retention pooled;
        for (const auto& r : records)
            if (r.vi == vi)
                for (int k = 0; k < RetainCount; ++k) pooled[k].add(r.retention[k].hit, r.retention[k].total);
        for (int k = 0; k < RetainCount; ++k)
            f << vi - 10 << ',' << vi / 20. << ',' << kRetainNames[k] << ',' << pooled[k].hit << ','
              << pooled[k].total << ',' << pooled[k].rate() << '\n';
        if (vi >= 5 && vi <= 15) {
            for (int k = 0; k < RetainCount; ++k) intermediate[k].add(pooled[k].hit, pooled[k].total);
            ++functionComparisons;
            functionAbovePitch += pooled[FunctionRetained].rate() >= pooled[StructuralPitch].rate();
        }
    }
    verify.check("function-retention-minus-structural-pitch-retention", "-5..+5 V pooled",
                 intermediate[FunctionRetained].rate() - intermediate[StructuralPitch].rate(), "> 0",
                 intermediate[FunctionRetained].rate() > intermediate[StructuralPitch].rate());
    verify.check("voltages-with-function-retention-at-least-pitch-retention", "-5..+5 V", functionAbovePitch,
                 "majority of 11", functionAbovePitch * 2 > functionComparisons);
    const double ornamental = intermediate[OrnamentalPitchChange].rate();
    const double principalChange = 1. - intermediate[PrincipalFunction].rate();
    verify.check("ornamental-pitch-change-minus-principal-function-change", "-5..+5 V pooled",
                 ornamental - principalChange, "> 0", ornamental > principalChange);
}

// Variation should not systematically shift these measures (section 62).
const char* kIndependenceNames[] = {"mathematical-complexity", "compositional-complexity", "attack-density",
    "written-occupancy", "pulse-clarity", "metric-alignment", "staccato-fraction", "legato-fraction", "mean-dyn",
    "mean-vel", "pitch-range"};
constexpr int kIndependence = 11;

double measureOf(const Profile& p, int k) {
    const double values[] = {p.mathematical, p.compositional, p.density, p.occupancy, p.pulse, p.alignment,
                             p.staccato, p.legato, p.dyn, p.vel, p.range};
    return values[k];
}

int controlLevel(const Settings& s, int control) {
    switch (control) {
    case 0: return s.complexity <= -5. ? 0 : s.complexity >= 5. ? 2 : 1;
    case 1: return s.density <= -6. ? 0 : s.density >= 6. ? 2 : 1;
    case 2: return s.character.metricAttachment <= 0. ? 0 : s.character.metricAttachment >= 1. ? 2 : 1;
    case 3: return s.character.space <= 0. ? 0 : s.character.space >= .9 ? 2 : 1;
    default: return s.range <= 4 ? 0 : s.range >= 32 ? 2 : 1;
    }
}

void independenceSummary(const std::vector<Record>& records, Verification& verify) {
    const char* controls[] = {"complexity", "density", "metric-attachment", "space", "range", "all"};
    const char* levels[] = {"low", "medium", "high"};
    auto f = output(join(root, "independence-summary.csv"));
    f << "control,level,region,measure,performances,base_mean,varied_mean,mean_difference,sd_difference,"
         "standard_error,mean_absolute_difference,systematic\n";
    double scale[kIndependence] = {};
    for (int k = 0; k < kIndependence; ++k) {
        Stat base;
        for (const auto& r : records)
            if (r.rep == 0 && r.vi == 0) base.add(measureOf(r.b, k));
        scale[k] = base.sd();
    }
    int systematic = 0, systematicMedium = 0;
    std::string flagged;
    for (int control = 0; control < 6; ++control)
        for (int level = 0; level < (control == 5 ? 1 : 3); ++level)
            for (int region = 1; region < 5; ++region)
                for (int k = 0; k < kIndependence; ++k) {
                    Stat diff, absolute, b, p;
                    for (const auto& r : records) {
                        if (std::string(regionOf(r.v)) != kRegions[region]) continue;
                        if (control < 5 && controlLevel(r.settings, control) != level) continue;
                        const double x = measureOf(r.b, k), y = measureOf(r.p, k);
                        diff.add(y - x); absolute.add(std::abs(y - x)); b.add(x); p.add(y);
                    }
                    if (!diff.n()) continue;
                    const double se = diff.sd() / std::sqrt(double(diff.n()));
                    const bool flag = std::abs(diff.mean()) > 3. * se && std::abs(diff.mean()) > .1 * scale[k];
                    if (flag && control == 5) {
                        ++systematic;
                        systematicMedium += region <= 2;
                        flagged += std::string(flagged.empty() ? "" : "; ") + kIndependenceNames[k] + "@" + kRegions[region];
                    }
                    f << controls[control] << ',' << (control == 5 ? "all" : levels[level]) << ',' << kRegions[region]
                      << ',' << kIndependenceNames[k] << ',' << diff.n() << ',' << b.mean() << ',' << p.mean() << ','
                      << diff.mean() << ',' << diff.sd() << ',' << se << ',' << absolute.mean() << ',' << flag << '\n';
                }
    std::cout << "  systematic shifts (all bases): " << (flagged.empty() ? "none" : flagged) << '\n';
    verify.check("systematic-shifts-at-low-or-medium-variation", "all bases, 11 measures", systematicMedium,
                 "0 (shifts above 0.1 SD and 3 SE)", systematicMedium == 0);
    verify.check("systematic-shifts-at-high-or-independent-variation", "all bases, 11 measures (informational)",
                 systematic - systematicMedium, "reported", true);
}

void silenceSummary(const std::vector<Record>& records, Verification& verify) {
    const char* categories[] = {"all", "space-0", "space-moderate", "space-high", "density-minimum",
                                "density-maximum", "complexity-low", "complexity-high"};
    auto in = [](const Record& r, int c) {
        const auto& s = r.settings;
        switch (c) {
        case 1: return s.character.space <= 0.;
        case 2: return s.character.space > 0. && s.character.space < .9;
        case 3: return s.character.space >= .9;
        case 4: return s.density <= -10.;
        case 5: return s.density >= 10.;
        case 6: return s.complexity <= -5.;
        case 7: return s.complexity >= 5.;
        default: return true;
        }
    };
    auto f = output(join(root, "silence-summary.csv"));
    f << "category,region,performances,mean_base_silence_beats,mean_varied_silence_beats,mean_silence_difference,"
         "mean_absolute_silence_difference,mean_rest_overlap_iou,mean_base_occupancy,mean_varied_occupancy,"
         "structural_rest_retention,local_rest_retention,terminal_rest_retention,fragmented,consolidated,"
         "mean_region_change,silence_centered,silence_centered_preserving_attacks,illegal_initial_rests,"
         "playback_rests_checked,playback_violations\n";
    int violations = 0, checked = 0;
    for (int c = 0; c < 8; ++c)
        for (int region = 0; region < 5; ++region) {
            Stat bs, vs, diff, absolute, iou, bo, vo, change;
            Ratio structural, local, terminal;
            int n = 0, fragmented = 0, consolidated = 0, centered = 0, preserving = 0, ir = 0, pc = 0, pv = 0;
            for (const auto& r : records) {
                if (!in(r, c) || std::string(regionOf(r.v)) != kRegions[region]) continue;
                ++n;
                bs.add(r.b.silenceBeats); vs.add(r.p.silenceBeats);
                diff.add(r.p.silenceBeats - r.b.silenceBeats); absolute.add(std::abs(r.p.silenceBeats - r.b.silenceBeats));
                iou.add(r.iou); bo.add(r.b.occupancy); vo.add(r.p.occupancy);
                change.add(r.p.restRegions - r.b.restRegions);
                fragmented += r.p.restRegions > r.b.restRegions;
                consolidated += r.p.restRegions < r.b.restRegions;
                structural.add(r.retention[StructuralRest].hit, r.retention[StructuralRest].total);
                local.add(r.retention[LocalRest].hit, r.retention[LocalRest].total);
                terminal.add(r.retention[TerminalRest].hit, r.retention[TerminalRest].total);
                const bool isCentered = r.realized == int(VariationStrategy::SilenceCentered);
                centered += isCentered;
                preserving += isCentered && r.attacksPreserved;
                ir += r.initialRest;
                if (r.playbackChecked >= 0) { pc += r.playbackChecked; pv += r.playbackViolations; }
            }
            if (!n) continue;
            if (c == 0) { violations += pv; checked += pc; }
            f << categories[c] << ',' << kRegions[region] << ',' << n << ',' << bs.mean() << ',' << vs.mean() << ','
              << diff.mean() << ',' << absolute.mean() << ',' << iou.mean() << ',' << bo.mean() << ',' << vo.mean() << ','
              << structural.rate() << ',' << local.rate() << ',' << terminal.rate() << ',' << fragmented << ','
              << consolidated << ',' << change.mean() << ',' << centered << ',' << preserving << ',' << ir << ','
              << pc << ',' << pv << '\n';
        }
    verify.check("written-silence-playback-violations", std::to_string(checked) + " rest regions played", violations,
                 "0", violations == 0);
}

void complexitySummary(const std::vector<Record>& records) {
    auto f = output(join(root, "complexity-summary.csv"));
    f << "requested_complexity,region,focus,performances,base_mathematical,varied_mathematical,mathematical_difference,"
         "base_compositional,varied_compositional,base_local,varied_local,local_target,base_local_error,"
         "varied_local_error,base_coherence,varied_coherence,base_alignment,varied_alignment,relationship_changed";
    for (int k = 0; k < int(MetricRelationship::Count); ++k) f << ",relationship_" << relationshipName(MetricRelationship(k));
    f << ",intentional_contradiction,independent_gestural";
    for (int k = 0; k < int(RhythmicDevelopment::Count); ++k) f << ",development_" << developmentName(RhythmicDevelopment(k));
    f << '\n';
    for (double requested : kComplexities)
        for (int region = 0; region < 5; ++region) {
            Stat bm, vm, dm, bc, vc, bl, vl, lt, be, ve, bh, vh, ba, va;
            int n = 0, changed = 0, relationships[int(MetricRelationship::Count)] = {},
                developments[int(RhythmicDevelopment::Count)] = {};
            for (const auto& r : records) {
                if (r.settings.complexity != requested || std::string(regionOf(r.v)) != kRegions[region]) continue;
                ++n;
                bm.add(r.b.mathematical); vm.add(r.p.mathematical); dm.add(r.p.mathematical - r.b.mathematical);
                bc.add(r.b.compositional); vc.add(r.p.compositional);
                bl.add(r.b.localComplexity); vl.add(r.p.localComplexity); lt.add(r.p.localTarget);
                be.add(std::abs(r.b.localComplexity - r.b.localTarget));
                ve.add(std::abs(r.p.localComplexity - r.p.localTarget));
                bh.add(r.b.coherence); vh.add(r.p.coherence); ba.add(r.b.alignment); va.add(r.p.alignment);
                changed += r.relationship != r.baseRelationship;
                ++relationships[int(r.relationship)];
                ++developments[int(r.development)];
            }
            if (!n) continue;
            const char* focus = requested <= -10. && region >= 3 ? "low-complexity-high-variation" :
                                requested >= 10. && region <= 1 ? "high-complexity-low-variation" : "";
            f << requested << ',' << kRegions[region] << ',' << focus << ',' << n << ',' << bm.mean() << ','
              << vm.mean() << ',' << dm.mean() << ',' << bc.mean() << ',' << vc.mean() << ',' << bl.mean() << ','
              << vl.mean() << ',' << lt.mean() << ',' << be.mean() << ',' << ve.mean() << ',' << bh.mean() << ','
              << vh.mean() << ',' << ba.mean() << ',' << va.mean() << ',' << double(changed) / n;
            for (int k = 0; k < int(MetricRelationship::Count); ++k) f << ',' << double(relationships[k]) / n;
            f << ',' << double(relationships[1] + relationships[2] + relationships[3]) / n << ','
              << double(relationships[4]) / n;
            for (int k = 0; k < int(RhythmicDevelopment::Count); ++k) f << ',' << double(developments[k]) / n;
            f << '\n';
        }
}

void engravingTags(const EngravingStats& es, Verification& verify) {
    auto f = output(join(root, "engraving-tags.csv"));
    f << "tag,layouts,failing_layouts,major_collisions,svg,example_id\n";
    for (int k = 0; k < TagCount; ++k)
        f << kTagNames[k] << ',' << es.tagLayouts[k] << ',' << es.tagFailures[k] << ',' << es.tagCollisions[k] << ','
          << (es.example[k].empty() ? "" : "notation/" + std::string(kTagNames[k]) + ".svg")
          << ',' << es.example[k] << '\n';
    const auto& t = es.totals;
    std::cout << "  engraving: " << es.layouts << " layouts, failing " << es.failing << " (durations " << t.durations
              << ", tuplets " << t.tuplets << ", coverage " << t.coverage << ", positions " << t.positions
              << ", systems " << t.systems << ", highlighting " << t.highlighting << ", heads " << t.heads
              << ", bounds " << t.bounds << ", proportional " << t.proportional << "); major collisions "
              << es.collisions << ", extended " << es.extended << ", crowded pairs " << es.crowded
              << ", proportional layouts " << es.proportionalLayouts << ", suppressed " << es.suppressed
              << ", omitted marks " << es.omitted << ", two systems " << es.twoSystems << "; layout mean "
              << es.us.mean() << " us, p99 " << es.us.quantile(.99) << " us, worst " << es.us.quantile(1.) << " us\n";
    verify.check("engraving-verification-failures", std::to_string(es.layouts) + " layouts", es.failing, "0",
                 es.failing == 0);
    verify.check("glyphs-outside-display", std::to_string(es.layouts) + " layouts", es.outOfBounds, "0",
                 es.outOfBounds == 0);
    int missing = 0;
    for (int k = 0; k < TagCount; ++k) missing += es.example[k].empty();
    verify.check("notation-categories-without-examples", "19 categories", missing, "0", missing == 0);
}

// ---------------------------------------------------------------------------------------------
// Performance (section 66)

std::vector<std::vector<std::string>> parseCsv(const std::string& text) {
    std::vector<std::vector<std::string>> rows;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::vector<std::string> cells;
        std::istringstream l(line);
        std::string cell;
        while (std::getline(l, cell, ',')) cells.push_back(cell);
        if (!cells.empty()) rows.push_back(cells);
    }
    return rows;
}

void stages(std::ostream& f) {
    std::vector<double> transform[kStrategies], align, distance, baseline, cost, measure, perform, express;
    std::vector<double> independent, balance, constrain, validate, copy;
    std::unique_ptr<Engine> engine;
    std::unique_ptr<Score> varied(new Score);
    const double lengths[] = {2.5, 4., 8., 16.};
    for (int b = 0; b < 48; ++b) {
        engine.reset(new Engine(unsigned(b) * 7777u + 1u));
        engine->reset(motive_benchmark::settings(lengths[b % 4], -6. + 4. * (b % 5), -10. + 5. * (b % 5), unsigned(b)));
        const Score& base = engine->base;
        VariationBaseline bl;
        auto begin = std::chrono::steady_clock::now();
        measureVariationBaseline(base, bl);
        baseline.push_back(microseconds(begin));
        for (int k = 0; k < 4; ++k) {
            begin = std::chrono::steady_clock::now();
            engine->start(1., 120.);
            independent.push_back(microseconds(begin));
        }
        for (double v : {.3, .6, .9})
            for (int s = 1; s < kStrategies; ++s) {
                Rng rng;
                rng.state = unsigned(b * 131 + s * 17) + unsigned(v * 1000.) + 1u;
                begin = std::chrono::steady_clock::now();
                *varied = base;
                copy.push_back(microseconds(begin));
                VariationCorrespondence c, a;
                std::uint32_t operations = 0;
                begin = std::chrono::steady_clock::now();
                const bool ok = transformComposition(base, *varied, VariationStrategy(s), v, rng, c, operations);
                const double t = microseconds(begin);
                if (!ok) continue;
                transform[s].push_back(t);
                begin = std::chrono::steady_clock::now();
                alignAttacks(base, *varied, a);
                align.push_back(microseconds(begin));
                begin = std::chrono::steady_clock::now();
                const auto d = variationDistance(base, *varied, c);
                distance.push_back(microseconds(begin));
                begin = std::chrono::steady_clock::now();
                variationCost(*varied, VariationStrategy(s), v, d, bl);
                cost.push_back(microseconds(begin));
                begin = std::chrono::steady_clock::now();
                r5b::measure(*varied);
                measure.push_back(microseconds(begin));
                begin = std::chrono::steady_clock::now();
                varyPerformance(*varied, base, rng, v, &c);
                perform.push_back(microseconds(begin));
                begin = std::chrono::steady_clock::now();
                varyExpression(*varied, base, rng, v, &c);
                express.push_back(microseconds(begin));
                begin = std::chrono::steady_clock::now();
                balanceArticulation(*varied, base, c, rng, v);
                balance.push_back(microseconds(begin));
                begin = std::chrono::steady_clock::now();
                constrainPerformanceToWrittenPassages(*varied);
                constrain.push_back(microseconds(begin));
                begin = std::chrono::steady_clock::now();
                const volatile bool valid = validPerformance(*varied) && validExpression(*varied);
                (void)valid;
                validate.push_back(microseconds(begin));
            }
    }
    for (int s = 1; s < kStrategies; ++s)
        motive_benchmark::report(f, "R5c", std::string("stage-transform-") + strategyName(s), transform[s]);
    motive_benchmark::report(f, "R5c", "stage-attack-alignment", align);
    motive_benchmark::report(f, "R5c", "stage-variation-distance", distance);
    motive_benchmark::report(f, "R5c", "stage-variation-baseline", baseline);
    motive_benchmark::report(f, "R5c", "stage-variation-cost", cost);
    motive_benchmark::report(f, "R5c", "stage-r5b-measure", measure);
    motive_benchmark::report(f, "R5c", "stage-vary-performance", perform);
    motive_benchmark::report(f, "R5c", "stage-vary-expression", express);
    motive_benchmark::report(f, "R5c", "stage-balance-articulation", balance);
    motive_benchmark::report(f, "R5c", "stage-written-rest-constraint", constrain);
    motive_benchmark::report(f, "R5c", "stage-candidate-validation", validate);
    motive_benchmark::report(f, "R5c", "stage-score-copy", copy);
    motive_benchmark::report(f, "R5c", "stage-independent-start", independent);
}

void performanceSummary(const std::vector<Record>& records, Verification& verify) {
    std::ostringstream text;
    text << std::fixed << std::setprecision(3);
    motive_benchmark::header(text);
    std::cout << "  benchmarking PLAY cohorts..." << std::endl;
    motive_benchmark::run(text, "R5c");
    for (int s = 0; s < kStrategies; ++s) {
        std::vector<double> us;
        for (const auto& r : records)
            if (r.realized == s) us.push_back(r.startUs);
        motive_benchmark::report(text, "R5c", std::string("sweep-play-realized-") + strategyName(s), us);
    }
    std::vector<double> all;
    for (const auto& r : records) all.push_back(r.startUs);
    motive_benchmark::report(text, "R5c", "sweep-play-all", all);
    std::cout << "  timing variation stages..." << std::endl;
    stages(text);
    auto f = output(join(root, "performance-summary.csv"));
    f << text.str();
    double worst = 0., p99 = 0., burst = 0., burstWorst = 0.;
    for (const auto& row : parseCsv(text.str())) {
        if (row.size() != 8 || row[0] != "R5c" || !row[1].compare(0, 5, "stage") ||
            !row[1].compare(0, 11, "audio-rate-") || row[1] == "composition-reset") continue;
        if (row[1] == "rapid-play-burst-8") {
            burst = std::atof(row[6].c_str());
            burstWorst = std::atof(row[7].c_str());
            continue;
        }
        worst = std::max(worst, std::atof(row[7].c_str()));
        p99 = std::max(p99, std::atof(row[6].c_str()));
    }
    const double blockUs = 64. * 1e6 / 48000.;
    verify.check("p99-play-start-us", "slowest individual PLAY cohort", p99,
                 "< 64 frames at 48 kHz (audio thread)", p99 > 0. && p99 < blockUs);
    verify.check("worst-play-start-us", "individual PLAY including simultaneous COMMIT", worst,
                 "observed audio-thread maximum (us)", worst >= p99);
    verify.check("p99-burst-8-us", "eight consecutive PLAYs combined", burst,
                 "< 128 frames at 48 kHz", burst > 0. && burst < 2. * blockUs);
    verify.check("worst-burst-8-us", "eight consecutive PLAYs combined", burstWorst,
                 "observed aggregate maximum (us)", burstWorst >= burst);

    std::ifstream r5b(join(root, "performance-r5b.csv").c_str());
    if (!r5b) {
        std::cout << "  performance-r5b.csv not found; R5b comparison skipped\n";
        return;
    }
    std::stringstream previous;
    previous << r5b.rdbuf();
    std::map<std::string, std::vector<std::string>> old;
    for (const auto& row : parseCsv(previous.str()))
        if (row.size() == 8) old[row[1]] = row;
    auto c = output(join(root, "performance-comparison.csv"));
    c << "cohort,r5b_mean_us,r5c_mean_us,mean_ratio,r5b_p50_us,r5c_p50_us,r5b_p95_us,r5c_p95_us,r5b_p99_us,"
         "r5c_p99_us,r5b_worst_us,r5c_worst_us\n";
    for (const auto& row : parseCsv(text.str())) {
        if (row.size() != 8 || row[0] != "R5c" || !old.count(row[1])) continue;
        const auto& o = old[row[1]];
        c << row[1] << ',' << o[3] << ',' << row[3] << ',' << std::atof(row[3].c_str()) / std::atof(o[3].c_str())
          << ',' << o[4] << ',' << row[4] << ',' << o[5] << ',' << row[5] << ',' << o[6] << ',' << row[6] << ','
          << o[7] << ',' << row[7] << '\n';
    }
}

// ---------------------------------------------------------------------------------------------
// Example families (section 68)

struct Family {
    const char* name;
    const char* description;
    double length, density, complexity, attachment, space;
    int seeds;
};

bool nestedSubdivision(const Score& s) {
    for (int n = 0; n < s.gestural.count; ++n) {
        const auto& node = s.gestural.nodes[n];
        if (node.kind != GesturalNodeKind::Subdivision) continue;
        for (int p = node.parent, guard = 0; p >= 0 && guard < kMaxHierarchyDepth; p = s.gestural.nodes[p].parent, ++guard)
            if (s.gestural.nodes[p].kind == GesturalNodeKind::Subdivision) return true;
    }
    return false;
}

// Returns a match score, or -1 when the base does not demonstrate the family.
double familyScore(int family, const Score& s) {
    const auto m = r5b::measure(s);
    const auto& rhythm = s.plan.rhythm;
    switch (family) {
    case 0: return rhythm.relationship == MetricRelationship::Reinforcing ? m.alignment - m.mathematical : -1.;
    case 1: return rhythm.relationship <= MetricRelationship::Syncopating ? m.mathematical + .5 * m.alignment : -1.;
    case 2: return rhythm.relationship == MetricRelationship::Independent ? 1. - m.mathematical : -1.;
    case 3: return rhythm.relationship == MetricRelationship::Independent ? m.mathematical : -1.;
    case 4: return rhythm.hierarchy >= MetricHierarchy::Additive223 ? 1. + m.coherence : -1.;
    case 5: {
        bool structural = false;
        for (int w = 0; w < s.written.count; ++w)
            structural |= s.written.events[w].kind == WrittenEventKind::Rest && classifyRest(s, w) == RestFunction::Structural;
        return structural ? m.silence : -1.;
    }
    case 6: return s.count;
    case 7: return nestedSubdivision(s) ? 1. + m.coherence : -1.;
    case 8: {
        if (s.plan.groups < 2) return -1.;
        std::set<int> kinds;
        int changes = 0;
        for (int i = 0; i < s.count; ++i) {
            kinds.insert(int(s.interpretation.events[i].articulation));
            changes += i && s.interpretation.events[i].articulation != s.interpretation.events[i - 1].articulation;
        }
        return kinds.size() >= 3 ? kinds.size() + double(changes) / s.count : -1.;
    }
    default: {
        if (s.count < 4 || s.events[s.count - 1].degree != s.events[0].degree) return -1.;
        double arrival = -1.;
        for (int k = 0; k < s.plan.skeletonCount; ++k)
            if (s.plan.skeleton[k].function == StructuralFunction::PrincipalArrival &&
                s.events[s.plan.skeleton[k].attack].degree != s.events[0].degree)
                arrival = std::max(arrival, double(s.plan.skeleton[k].importance));
        return arrival;
    }
    }
}

const Family kFamilies[] = {
    {"simple-metrical", "A simple strongly metrical motive", 4., -2., -10., 1., .25, 200},
    {"complex-metrical", "A complex strongly metrical motive", 4., 4., 8., 1., .25, 200},
    {"simple-gestural", "A simple independent gestural motive", 6., -2., -5., 0., .25, 300},
    {"complex-gestural", "A complex independent gestural motive", 6., 4., 10., 0., .25, 300},
    {"fractional-additive", "A fractional additive motive", 3.5, 0., 3., .6, .25, 300},
    {"structural-silence", "A motive containing substantial structural silence", 8., -4., 0., .6, .9, 200},
    {"high-density", "A high-density motive", 8., 10., 0., .6, 0., 120},
    {"nested-tuplets", "A motive containing nested tuplets", 4., 6., 10., .3, .25, 800},
    {"articulation-phrase", "A motive featuring a distinctive articulation phrase", 6., 2., 0., .6, .25, 200},
    {"arrival-return", "A motive with a recognizable melodic arrival and return", 6., 0., -2., .6, .25, 300},
};

void families(Verification& verify, std::ostream& html) {
    const std::string directory = join(root, "families");
    auto summary = output(join(directory, "families.csv"));
    summary << "family,base_id,name,seed,length,density,complexity,metric_attachment,space,mode,range,voltage,"
               "selected,realized,overall_distance,attacks,written_silence_beats,hierarchy,relationship,sheet\n";
    int found = 0;
    html << "<h2>Example families (section 68)</h2>\n";
    for (int fi = 0; fi < 10; ++fi) {
        const auto& family = kFamilies[fi];
        double best = -1.;
        unsigned bestSeed = 0;
        Settings bestSettings;
        for (int k = 0; k < family.seeds; ++k) {
            Settings s;
            s.length = family.length;
            s.density = family.density + (fi == 7 ? 4. * (k % 3) - 4. : 0.);
            s.complexity = family.complexity;
            s.character.metricAttachment = family.attachment;
            s.character.space = family.space;
            s.mode = k % 8;
            s.range = k % 2 ? 16 : 8;
            const unsigned seed = 9176u + 104729u * unsigned(fi * 1000 + k);
            std::unique_ptr<Engine> engine(new Engine(seed));
            engine->reset(s);
            const double score = familyScore(fi, engine->base);
            if (score > best) { best = score; bestSeed = seed; bestSettings = s; }
        }
        char id[8];
        std::snprintf(id, sizeof(id), "F%02d", fi + 1);
        if (best < 0.) {
            std::cout << "  family " << id << " " << family.name << ": no matching base found\n";
            html << "<p><b>" << id << " " << family.description << "</b>: no matching base found in "
                 << family.seeds << " seeds.</p>\n";
            continue;
        }
        ++found;
        const std::string folder = std::string(id) + "-" + family.name;
        const std::string path = join(directory, folder);
        makeDirectory(path);
        auto events = output(join(path, "events.csv"));
        auto hierarchy = output(join(path, "hierarchy.csv"));
        auto nodes = output(join(path, "nodes.csv"));
        nodes << "base_id,variation_id," << diagnostics::nodeColumns;
        auto correspondence = output(join(path, "correspondence.csv"));
        auto skeleton = output(join(path, "skeleton.csv"));
        events << kEventsHeader; hierarchy << kHierarchyHeader; correspondence << kCorrespondenceHeader;
        skeleton << kSkeletonHeader;
        std::unique_ptr<Engine> engine(new Engine(bestSeed));
        engine->reset(bestSettings);
        const Score& base = engine->base;
        std::vector<Panel> panels;
        panels.push_back({layout(base, kWidth, kHeight), caption(base, std::string(id) + " committed base")});
        engine->start(0., 120.);
        exportEvents(events, id, std::string(id) + "-base", base, nullptr, simulate(*engine));
        diagnostics::exportNodes(nodes, id, std::string(id) + "-base", base);
        exportSkeleton(skeleton, id, std::string(id) + "-base", "base", base);
        for (int k = 0; k < 9; ++k) {
            const double voltage = -10. + 2.5 * k;
            engine->start((voltage + 10.) / 20., 120.);
            const Score& perf = engine->performance;
            const auto& report = engine->variationReport;
            char vid[32];
            std::snprintf(vid, sizeof(vid), "%s-v%+05.1f", id, voltage);
            std::ostringstream label;
            label << vid << " " << variationStrategyName(report.realized) << ", distance "
                  << std::setprecision(3) << report.distance.overall;
            panels.push_back({layout(perf, kWidth, kHeight), caption(perf, label.str())});
            exportEvents(events, id, vid, perf, &report.correspondence, simulate(*engine));
            diagnostics::exportNodes(nodes, id, vid, perf);
            exportCorrespondence(correspondence, id, vid, base, perf, report.correspondence);
            exportSkeleton(skeleton, id, vid, "varied", perf);
            exportHierarchy(hierarchy, id, vid, voltage, base, perf);
            summary << id << ',' << id << ',' << family.name << ',' << bestSeed << ',' << bestSettings.length << ','
                    << bestSettings.density << ',' << bestSettings.complexity << ','
                    << bestSettings.character.metricAttachment << ',' << bestSettings.character.space << ','
                    << bestSettings.mode << ',' << bestSettings.range << ',' << voltage << ','
                    << variationStrategyName(report.selected) << ',' << variationStrategyName(report.realized) << ','
                    << report.distance.overall << ',' << perf.count << ',' << writtenSilence(perf) << ','
                    << hierarchyName(perf.plan.rhythm.hierarchy) << ',' << relationshipName(perf.plan.rhythm.relationship)
                    << ',' << folder << "/sheet.svg\n";
        }
        svgSheet(join(path, "sheet.svg"), panels);
        html << "<h3>" << id << " " << family.description << "</h3>\n<p>Seed " << bestSeed << ", length "
             << bestSettings.length << " beats, density " << bestSettings.density << ", complexity "
             << bestSettings.complexity << ", metric attachment " << bestSettings.character.metricAttachment
             << ", space " << bestSettings.character.space << ". Data: <a href=\"families/" << folder
             << "/events.csv\">events</a>, <a href=\"families/" << folder << "/hierarchy.csv\">hierarchy</a>, "
             << "<a href=\"families/" << folder << "/nodes.csv\">nodes</a>, "
             << "<a href=\"families/" << folder << "/correspondence.csv\">correspondence</a>, <a href=\"families/"
             << folder << "/skeleton.csv\">skeleton</a>.</p>\n<img src=\"families/" << folder
             << "/sheet.svg\" width=\"760\">\n";
    }
    verify.check("example-families-found", "10 required families", found, "10", found == 10);
}

// One deliberately chosen example per strategy, nearest the median distance of that strategy, each
// from a different base, replayed from the sweep (section 68).
void strategyExamples(const std::vector<BaseSpec>& bases, const std::vector<Record>& records,
                      Verification& verify, std::ostream& html) {
    const std::string directory = join(root, "strategies");
    auto summary = output(join(directory, "strategy-examples.csv"));
    auto events = output(join(directory, "strategy-events.csv"));
    auto correspondence = output(join(directory, "strategy-correspondence.csv"));
    summary << "strategy,variation_id,base_id,voltage,overall_distance,median_strategy_distance,operations,"
               "base_attacks,varied_attacks,replayed_identically,differs_from_base,svg\n";
    events << kEventsHeader;
    correspondence << kCorrespondenceHeader;
    html << "<h2>Strategy examples</h2>\n";
    std::set<int> used;
    int missing = 0, mismatched = 0;
    for (int s = 0; s < kStrategies; ++s) {
        std::vector<const Record*> candidates;
        for (const auto& r : records)
            if (r.realized == s) candidates.push_back(&r);
        if (candidates.empty()) { ++missing; continue; }
        Stat distances;
        for (const auto* r : candidates) distances.add(r->d.overall);
        const double median = distances.median();
        std::stable_sort(candidates.begin(), candidates.end(), [median](const Record* a, const Record* b) {
            return std::abs(a->d.overall - median) < std::abs(b->d.overall - median);
        });
        const Record* chosen = candidates.front();
        for (const auto* r : candidates)
            if (!used.count(r->base)) { chosen = r; break; }
        used.insert(chosen->base);
        const auto& spec = bases[chosen->base];
        std::unique_ptr<Engine> engine(new Engine(spec.seed));
        engine->reset(spec.settings);
        for (int rep = 0; rep <= chosen->rep; ++rep)
            for (int vi = 0; vi < kVoltages && (rep < chosen->rep || vi <= chosen->vi); ++vi)
                engine->start(vi / 20., 120.);
        const Score& base = engine->base;
        const Score& perf = engine->performance;
        const auto& report = engine->variationReport;
        const bool same = std::abs(report.distance.overall - chosen->d.overall) < 1e-12 && int(report.realized) == s;
        mismatched += !same;
        const std::string id = variationName(chosen->base, chosen->rep, chosen->voltage);
        char file[64];
        std::snprintf(file, sizeof(file), "%02d-%s.svg", s, strategyName(s));
        std::ostringstream label;
        label << id << " " << strategyName(s) << ", distance " << std::setprecision(3) << report.distance.overall
              << " (strategy median " << median << ")";
        std::vector<Panel> panels;
        panels.push_back({layout(base, kWidth, kHeight), caption(base, baseName(chosen->base) + " committed base")});
        panels.push_back({layout(perf, kWidth, kHeight), caption(perf, label.str())});
        svgSheet(join(directory, file), panels);
        exportEvents(events, baseName(chosen->base), id, perf, &report.correspondence, simulate(*engine));
        exportCorrespondence(correspondence, baseName(chosen->base), id, base, perf, report.correspondence);
        summary << strategyName(s) << ',' << id << ',' << baseName(chosen->base) << ',' << chosen->voltage << ','
                << report.distance.overall << ',' << median << ',' << operationList(report.operations) << ','
                << base.count << ',' << perf.count << ',' << same << ',' << !(perf == base) << ",strategies/" << file << '\n';
        html << "<h3>" << strategyName(s) << "</h3>\n<p>" << escape(label.str()) << "; operations "
             << operationList(report.operations) << ".</p>\n<img src=\"strategies/" << file << "\" width=\"760\">\n";
    }
    verify.check("strategies-without-realized-examples", "10 strategies", missing, "0", missing == 0);
    verify.check("strategy-examples-not-replayed-identically", "10 strategies", mismatched, "0", mismatched == 0);
}

}

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "Usage: motive-r5c-diagnostics OUTPUT_DIRECTORY\n";
        return 2;
    }
    root = argv[1];
    try {
        makeDirectory(root);
        for (const char* sub : {"notation", "families", "strategies"}) makeDirectory(join(root, sub));
        const auto begin = std::chrono::steady_clock::now();
        Verification verify;
        verify.file = output(join(root, "verification.csv"));
        verify.file << "check,scope,value,expected,result\n";
        Outputs out;
        out.summary = output(join(root, "variation-summary.csv"));
        out.summary << "variation_id,base_id,rep,voltage,variation,length,density,complexity,metric_attachment,space,"
            "mode,range,base_hierarchy,base_construction,base_relationship,varied_relationship,varied_development,"
            "selected_strategy,realized_strategy,fallback,candidates,cost,operations,pitch_distance,function_distance,"
            "attack_displacement,insertion_distance,inserted_attacks,removed_attacks,duration_distance,"
            "subdivision_distance,gesture_distance,silence_distance,articulation_distance,expression_distance,"
            "skeleton_pitch_distance,surface_distance,gestural_distance,structural_distance,overall_distance,"
            "base_attacks,varied_attacks,base_silence_beats,varied_silence_beats,base_mathematical,"
            "varied_mathematical,base_compositional,varied_compositional,base_coherence,varied_coherence,"
            "base_legato_fraction,varied_legato_fraction,base_staccato_fraction,varied_staccato_fraction,"
            "metric_equal,identity_preserved,correspondence_valid,initial_rest,valid_score,exact_recall,"
            "mode_changed,start_us,base_mean_dyn,varied_mean_dyn,base_mean_vel,varied_mean_vel\n";
        out.events = output(join(root, "variation-events.csv"));
        out.events << kEventsHeader;
        out.correspondence = output(join(root, "variation-correspondence.csv"));
        out.correspondence << kCorrespondenceHeader;
        out.skeleton = output(join(root, "skeleton-summary.csv"));
        out.skeleton << kSkeletonHeader;
        out.hierarchy = output(join(root, "hierarchy-summary.csv"));
        out.hierarchy << kHierarchyHeader;
        out.nodes = output(join(root, "hierarchy-nodes.csv"));
        out.nodes << "base_id,variation_id," << diagnostics::nodeColumns;
        out.engraving = output(join(root, "engraving-summary.csv"));
        out.engraving << "id,base_id,rep,voltage,kind,attacks,glyphs,systems,tuplets,ties,resolution,unrenderable,"
            "simplified,suppressed,redundant,continuations,crowded,major_collisions,extended_collisions,"
            "out_of_bounds,omitted_marks,check_durations,check_tuplets,check_coverage,check_positions,check_systems,"
            "check_highlighting,check_heads,check_bounds,check_proportional,tags,layout_us\n";
        out.silence = output(join(root, "silence-detail.csv"));
        out.silence << "variation_id,base_id,voltage,space,density,complexity,realized_strategy,base_silence_beats,"
            "varied_silence_beats,silence_difference,base_occupancy,varied_occupancy,rest_overlap_iou,"
            "base_rest_regions,varied_rest_regions,region_change,structural_rests_retained,structural_rests,"
            "local_rests_retained,local_rests,terminal_rests_retained,terminal_rests,silence_centered,"
            "attack_positions_preserved,initial_rest,playback_rests_checked,playback_violations\n";

        const auto bases = corpus();
        std::cout << "R5c diagnostics: " << bases.size() << " bases x " << kVoltages << " voltages x " << kRepeats
                  << " repeats" << std::endl;
        EngravingStats es;
        const auto records = sweep(bases, out, es);
        std::cout << "Sweep complete: " << records.size() << " performances\n";
        sweepMeans(records, verify);
        retentionSummary(records, verify);
        independenceSummary(records, verify);
        silenceSummary(records, verify);
        complexitySummary(records);
        engravingTags(es, verify);
        performanceSummary(records, verify);
        auto html = output(join(root, "index.html"));
        html << "<!doctype html><html><head><meta charset=\"utf-8\"><title>Otonal Motive R5c diagnostics</title>"
                "<style>body{font-family:sans-serif;max-width:800px;margin:2em auto}img{border:1px solid #ccc}</style>"
                "</head><body><h1>Otonal Motive R5c diagnostics</h1>\n<p>Generated by tests/motive_r5c_diagnostics.cpp. "
                "Population summaries: variation-summary.csv, sweep-means.csv, retention-summary.csv, "
                "independence-summary.csv, silence-summary.csv, complexity-summary.csv, engraving-summary.csv, "
                "performance-summary.csv, verification.csv.</p>\n";
        families(verify, html);
        strategyExamples(bases, records, verify, html);
        html << "</body></html>\n";
        std::cout << "R5c diagnostics written to " << root << " in " << microseconds(begin) / 1e6 << " s; "
                  << verify.failed << " check(s) failed\n";
        if (verify.failed) return 1;
    }
    catch (const std::exception& e) {
        std::cerr << "R5c diagnostics failed: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
