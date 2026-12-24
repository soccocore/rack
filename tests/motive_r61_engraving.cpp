// R6.1 engraving comparison. Built once against the archived R6 sources and once against the
// current sources (see `make r61-engraving`); both builds compose the same grid with identical
// engine seeds, lay every motive out at the module's display size and write one CSV row per
// layout plus SVG examples. tests/motive_r61_compare.py pairs the rows by fingerprint so that
// only identical compositions are compared for engraving.
#include "motive_engraving.hpp"

#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

using namespace motive;
using namespace motive::engraving;

namespace {

const float kWidth = 284.5f, kHeight = 177.6f;

std::uint64_t fingerprint(const Score& s) {
    std::uint64_t h = 1469598103934665603ull;
    auto mix = [&h](std::int64_t value) {
        for (int i = 0; i < 8; ++i) {
            h ^= std::uint64_t(value >> (8 * i)) & 0xffu;
            h *= 1099511628211ull;
        }
    };
    mix(s.mode);
    mix(s.count);
    for (int i = 0; i < s.written.count; ++i) {
        const auto& e = s.written.events[i];
        mix(e.onset.numerator()); mix(e.onset.denominator());
        mix(e.duration.numerator()); mix(e.duration.denominator());
        mix(int(e.kind));
    }
    for (int i = 0; i < s.count; ++i) mix(s.events[i].degree);
    return h;
}

// A duration one conventional symbol can show: plain, dotted or double-dotted, whole to 128th.
bool singleValue(const RationalBeat& d) {
    for (int power = 0; power <= 7; ++power) {
        const RationalBeat plain(4, std::int64_t(1) << power);
        if (d == plain || d == plain * RationalBeat(3, 2) || d == plain * RationalBeat(7, 4))
            return true;
    }
    return false;
}

struct Row {
    int attacks = 0, writtenRests = 0, noteGlyphs = 0, restGlyphs = 0, ties = 0, dotted = 0,
        doubleDotted = 0, proportional = 0, crowded = 0, major = 0, extended = 0, systems = 1,
        tuplets = 0, unnecessaryTies = 0, splitAttacks = 0, splitRests = 0, outOfBounds = 0;
    double micros = 0.;
};

Row measure(const Score& s, Layout& l) {
    Row r;
    const auto start = std::chrono::steady_clock::now();
    l = layout(s, kWidth, kHeight);
    r.micros = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start).count();
    r.attacks = s.count;
    for (int i = 0; i < s.written.count; ++i) r.writtenRests += s.written.events[i].kind == WrittenEventKind::Rest;
    std::vector<int> pieces(s.written.count ? s.written.count : s.count, 0);
    std::vector<bool> tuplet(pieces.size(), false);
    for (const auto& g : l.glyphs) {
        (g.rest ? r.restGlyphs : r.noteGlyphs) += 1;
        r.dotted += g.rhythm.dots == 1;
        r.doubleDotted += g.rhythm.dots == 2;
        const int index = g.written >= 0 ? g.written : g.event;
        if (index >= 0 && index < int(pieces.size())) {
            ++pieces[index];
            tuplet[index] = tuplet[index] || g.tuplet >= 0;
        }
    }
    for (int i = 0; i < int(pieces.size()); ++i) {
        if (pieces[i] <= 1) continue;
        const bool rest = s.written.count && s.written.events[i].kind == WrittenEventKind::Rest;
        (rest ? r.splitRests : r.splitAttacks) += 1;
        if (!rest && s.written.count && !tuplet[i] && singleValue(s.written.events[i].duration))
            ++r.unnecessaryTies;
    }
    r.ties = l.ties;
    r.proportional = l.unrenderable;
    r.crowded = l.crowded;
    r.major = l.collisionKinds.major();
    r.extended = l.collisionKinds.extended();
    r.systems = l.systemCount;
    r.tuplets = l.tuplets;
    r.outOfBounds = l.outOfBounds;
    return r;
}

void svg(const std::string& name, const Layout& l, const std::string& caption) {
    FILE* f = std::fopen(name.c_str(), "w");
    if (!f) throw std::runtime_error("Cannot write " + name);
    std::fprintf(f, "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"%.1f\" height=\"%.1f\" "
                    "viewBox=\"0 0 %.3f %.3f\">\n<rect width=\"100%%\" height=\"100%%\" fill=\"#fbf8ec\"/>\n"
                    "<text x=\"6\" y=\"14\" font-family=\"sans-serif\" font-size=\"9\">%s</text>\n",
                 l.width * 3, l.height * 3, l.width, l.height, caption.c_str());
    for (const auto& p : l.primitives) {
        if (p.shape == Shape::Line)
            std::fprintf(f, "<line x1=\"%.3f\" y1=\"%.3f\" x2=\"%.3f\" y2=\"%.3f\" stroke=\"#191e23\" "
                            "stroke-width=\"%.3f\"/>\n", p.x1, p.y1, p.x2, p.y2, p.width);
        else if (p.shape == Shape::Curve)
            std::fprintf(f, "<path d=\"M %.3f %.3f C %.3f %.3f %.3f %.3f %.3f %.3f\" fill=\"none\" "
                            "stroke=\"#191e23\" stroke-width=\"%.3f\"/>\n",
                         p.x1, p.y1, p.c1x, p.c1y, p.c2x, p.c2y, p.x2, p.y2, p.width);
        else if (p.shape == Shape::Ellipse) {
            std::fprintf(f, "<ellipse cx=\"%.3f\" cy=\"%.3f\" rx=\"%.3f\" ry=\"%.3f\"", p.x1, p.y1, p.x2, p.y2);
            if (p.noteGlyph >= 0) std::fprintf(f, " transform=\"rotate(-17.1887 %.3f %.3f)\"", p.x1, p.y1);
            std::fprintf(f, " fill=\"%s\" stroke=\"%s\" stroke-width=\"%.3f\"/>\n",
                         p.filled ? "#191e23" : "none", p.filled ? "none" : "#191e23", p.width);
        }
        else
            std::fprintf(f, "<text x=\"%.3f\" y=\"%.3f\" dominant-baseline=\"central\" text-anchor=\"middle\" "
                            "font-family=\"sans-serif\" font-size=\"%.3f\" fill=\"#191e23\">%s</text>\n",
                         p.x1, p.y1, p.width, p.text.c_str());
    }
    std::fprintf(f, "</svg>\n");
    std::fclose(f);
}

// A written motive of whole half-beats, as the composer writes them.
bool written(Score& s, const std::vector<std::pair<RationalBeat, bool>>& parts, double complexity) {
    s = Score();
    s.settings.complexity = complexity;
    RationalBeat cursor;
    int attack = 0;
    for (const auto& part : parts) {
        auto& e = s.written.events[s.written.count++];
        e.onset = cursor;
        e.duration = part.first;
        e.kind = part.second ? WrittenEventKind::Rest : WrittenEventKind::Note;
        e.attack = part.second ? -1 : attack++;
        cursor = cursor + part.first;
    }
    s.written.length = cursor;
    s.length = cursor.beats();
    s.count = attack;
    for (int i = 0; i < attack; ++i) s.events[i].degree = (i * 3) % 9 - 2;
    return compileWrittenTimeline(s);
}

void header(FILE* csv) {
    std::fprintf(csv, "kind,case,length,density,complexity,attachment,space,seed,fingerprint,attacks,"
                      "written_rests,note_glyphs,rest_glyphs,ties,dotted,double_dotted,proportional,"
                      "crowded,major,extended,systems,tuplets,unnecessary_ties,split_attacks,split_rests,"
                      "out_of_bounds,micros\n");
}

void row(FILE* csv, const char* kind, const std::string& name, double length, double density,
         double complexity, double attachment, double space, unsigned seed, std::uint64_t print,
         const Row& r) {
    std::fprintf(csv, "%s,%s,%g,%g,%g,%g,%g,%u,%016llx,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%.2f\n",
                 kind, name.c_str(), length, density, complexity, attachment, space, seed,
                 (unsigned long long)print, r.attacks, r.writtenRests, r.noteGlyphs, r.restGlyphs, r.ties,
                 r.dotted, r.doubleDotted, r.proportional, r.crowded, r.major, r.extended, r.systems,
                 r.tuplets, r.unnecessaryTies, r.splitAttacks, r.splitRests, r.outOfBounds, r.micros);
}

}

int main(int argc, char** argv) {
    if (argc != 3) {
        std::fprintf(stderr, "Usage: motive-r61-engraving OUTPUT.csv SVG_DIRECTORY\n");
        return 2;
    }
    FILE* csv = std::fopen(argv[1], "w");
    if (!csv) return 1;
    const std::string directory = argv[2];
    header(csv);
    Layout l;
    int index = 0;
    std::unique_ptr<Engine> engine;
    for (double length : {2., 4., 8., 16.})
    for (double density : {-10., -6., -2., 2., 6., 10.})
    for (double complexity : {-10., -6., -2., 0., 2., 6., 10.})
    for (double attachment : {0., .6, 1.})
    for (double space : {0., .4})
    for (unsigned seed = 1; seed <= 3; ++seed) {
        Settings s;
        s.length = length; s.density = density; s.complexity = complexity;
        s.range = 10; s.mode = int(seed % 8);
        s.character.metricAttachment = attachment;
        s.character.space = space;
        engine.reset(new Engine(seed * 2654435761u + unsigned(index) * 977u));
        engine->reset(s);
        const Row r = measure(engine->base, l);
        char name[64];
        std::snprintf(name, sizeof(name), "grid-%04d", index);
        row(csv, "grid", name, length, density, complexity, attachment, space, seed,
            fingerprint(engine->base), r);
        // A spread of composed examples for visual review.
        if (index % 97 == 0) {
            char caption[160];
            std::snprintf(caption, sizeof(caption), "%s: %g beats, Density %+g, Complexity %+g, Space %g",
                          name, length, density, complexity, space);
            svg(directory + "/" + name + ".svg", l, caption);
        }
        ++index;
    }

    // Constructed cases: each duration from the specification, on and off the beat, as a note
    // and as a rest, followed by a closing note.
    const RationalBeat durations[] = {RationalBeat(3, 8), RationalBeat(3, 4), RationalBeat(3, 2),
                                      RationalBeat(7, 4), RationalBeat(3), RationalBeat(7, 2),
                                      RationalBeat(6), RationalBeat(7)};
    const char* names[] = {"0.375", "0.75", "1.5", "1.75", "3", "3.5", "6", "7"};
    const RationalBeat leads[] = {RationalBeat(1), RationalBeat(1, 2), RationalBeat(1, 4), RationalBeat(3, 4)};
    const char* leadNames[] = {"on-beat", "half-off", "quarter-off", "three-quarter-off"};
    Score score;
    for (int d = 0; d < 8; ++d)
        for (int k = 0; k < 4; ++k)
            for (int rest = 0; rest < 2; ++rest) {
                const RationalBeat used = leads[k] + durations[d];
                const std::int64_t whole = used.numerator() / used.denominator() + 1;
                if (!written(score, {{leads[k], false}, {durations[d], rest != 0},
                                     {RationalBeat(whole) - used, false}}, 0.))
                    throw std::logic_error("invalid constructed case");
                const Row r = measure(score, l);
                const std::string name = std::string(rest ? "rest-" : "note-") + names[d] + "-" + leadNames[k];
                row(csv, "constructed", name, score.length, 0., 0., 0., 0., 0, fingerprint(score), r);
                if (k == 1 || k == 3)
                    svg(directory + "/" + name + ".svg", l, name + " beats (" + leadNames[k] + ")");
            }
    // Dense off-beat passage and a tuplet passage crossing a display row.
    {
        std::vector<std::pair<RationalBeat, bool>> parts;
        const RationalBeat cells[] = {RationalBeat(1, 4), RationalBeat(3, 8), RationalBeat(3, 16),
                                      RationalBeat(7, 16), RationalBeat(3, 4), RationalBeat(1, 8)};
        RationalBeat total;
        for (int i = 0; total < RationalBeat(15); ++i) {
            parts.push_back({cells[i % 6], i % 7 == 5});
            total = total + cells[i % 6];
        }
        parts.push_back({RationalBeat(16) - total, false});
        if (!written(score, parts, 4.)) throw std::logic_error("invalid dense case");
        const Row r = measure(score, l);
        row(csv, "constructed", "dense-off-beat-16", 16., 0., 4., 0., 0., 0, fingerprint(score), r);
        svg(directory + "/dense-off-beat-16.svg", l, "dense off-beat passage, 16 beats");
    }
    {
        std::vector<std::pair<RationalBeat, bool>> parts;
        for (int i = 0; i < 3; ++i) parts.push_back({RationalBeat(1, 3), false});
        parts.push_back({RationalBeat(3, 2), false});
        for (int i = 0; i < 5; ++i) parts.push_back({RationalBeat(1, 5), i == 2});
        parts.push_back({RationalBeat(7, 2), false});
        parts.push_back({RationalBeat(1, 2), false});
        for (int i = 0; i < 6; ++i) parts.push_back({RationalBeat(1, 6), false});
        parts.push_back({RationalBeat(1), false});
        if (!written(score, parts, 6.)) throw std::logic_error("invalid tuplet case");
        const Row r = measure(score, l);
        row(csv, "constructed", "tuplets-and-long-values", score.length, 0., 6., 0., 0., 0, fingerprint(score), r);
        svg(directory + "/tuplets-and-long-values.svg", l, "tuplets with dotted and double-dotted values");
    }
    std::fclose(csv);
    return 0;
}
