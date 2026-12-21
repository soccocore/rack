#include "../src/motive_engraving.hpp"
#include "motive_rest_fixture.hpp"

#include <chrono>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace motive;
using namespace motive::engraving;

static std::string path(const std::string& directory, const std::string& name) {
#ifdef _WIN32
    return directory + "\\" + name;
#else
    return directory + "/" + name;
#endif
}

static std::ofstream output(const std::string& name) {
    std::ofstream file(name.c_str());
    if (!file)
        throw std::runtime_error("Cannot open diagnostic output: " + name);
    file << std::fixed << std::setprecision(5);
    return file;
}

static void svg(const std::string& name, const Layout& l, const Score& score,
                double cursor = -1., int activeEvent = -1, double scoreBeat = 0.) {
    auto f = output(name);
    f << "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"" << l.width * 4
      << "\" height=\"" << l.height * 4 << "\" viewBox=\"0 0 "
      << l.width << " " << l.height << "\">\n"
      << "<rect width=\"100%\" height=\"100%\" fill=\"#fbf8ec\"/>\n"
      << "<rect width=\"100%\" height=\"24\" fill=\"#deded3\"/>\n"
      << "<rect x=\"0\" width=\"" << l.width / 4 << "\" height=\"24\" fill=\"#284e55\"/>\n";
    const char* tabs[] = {"COMPOSE", "PLAY", "BASE", "ADV"};
    for (int i = 0; i < 4; ++i)
        f << "<text x=\"" << (i + .5f) * l.width / 4 << "\" y=\"15\" text-anchor=\"middle\""
          << " font-family=\"sans-serif\" font-size=\"10\" fill=\"" << (i ? "#191e23" : "white")
          << "\">" << tabs[i] << "</text>\n";
    f << "<text x=\"10\" y=\"39\" font-family=\"sans-serif\" font-size=\"10\">h"
      << 8 + score.mode << "   " << score.length << " beats   " << score.count << " notes</text>\n";
    if (cursor >= 0.) {
        int system = l.systemAt(cursor);
        float x = l.xAt(cursor, system);
        f << "<line x1=\"" << x << "\" x2=\"" << x << "\" y1=\""
          << l.systems[system].rowTop << "\" y2=\"" << l.systems[system].rowBottom
          << "\" stroke=\"#cd2d32\" stroke-opacity=\".65\" stroke-width=\""
          << .12f * l.metrics.spatium << "\"/>\n";
    }
    int active = l.activeGlyph(activeEvent, scoreBeat);
    for (const auto& p : l.primitives) {
        const char* color = p.noteGlyph >= 0 && p.noteGlyph == active ? "#be2d32" : "#191e23";
        if (p.shape == Shape::Line)
            f << "<line x1=\"" << p.x1 << "\" y1=\"" << p.y1 << "\" x2=\"" << p.x2
              << "\" y2=\"" << p.y2 << "\" stroke=\"" << color << "\" stroke-width=\"" << p.width << "\"/>\n";
        else if (p.shape == Shape::Curve)
            f << "<path d=\"M " << p.x1 << " " << p.y1 << " C " << p.c1x << " " << p.c1y << " "
              << p.c2x << " " << p.c2y << " " << p.x2 << " " << p.y2
              << "\" fill=\"none\" stroke=\"" << color << "\" stroke-width=\"" << p.width << "\"/>\n";
        else if (p.shape == Shape::Ellipse) {
            f << "<ellipse cx=\"" << p.x1 << "\" cy=\"" << p.y1 << "\" rx=\"" << p.x2
              << "\" ry=\"" << p.y2 << "\"";
            if (p.noteGlyph >= 0)
                f << " transform=\"rotate(-17.1887 " << p.x1 << " " << p.y1 << ")\"";
            f << " fill=\"" << (p.filled ? color : "none") << "\" stroke=\""
              << (p.filled ? "none" : color) << "\" stroke-width=\"" << p.width << "\"/>\n";
        }
        else
            f << "<text x=\"" << p.x1 << "\" y=\"" << p.y1
              << "\" dominant-baseline=\"central\" text-anchor=\"middle\" font-family=\"sans-serif\""
              << " font-size=\"" << p.width << "\" fill=\"" << color << "\">" << p.text << "</text>\n";
    }
    f << "</svg>\n";
    if (!f) throw std::runtime_error("Failed writing SVG: " + name);
}

static void details(const std::string& name, const Score& score, const Layout& l) {
    auto f = output(name);
    f << "event,onset_ticks,duration_ticks,component_ticks,pitch_index,system,x,y,stem_up,beamed,tied,"
         "resolution,proportional\n";
    for (const auto& g : l.glyphs)
        f << g.event << ',' << g.onset << ','
          << (g.event >= 0 ? std::lround(score.events[g.event].span * l.resolution) : long(g.rhythm.ticks))
          << ',' << g.rhythm.ticks << ',' << g.index << ',' << g.system + 1 << ',' << g.x << ',' << g.y
          << ',' << g.up << ',' << g.beamed << ',' << g.tied << ',' << l.resolution << ','
          << g.proportional << '\n';
}

static Score example(unsigned seed, double length, int attacks, double complexity, int range) {
    Settings settings;
    settings.length = length;
    settings.density = 20. * (attacks - 1.) / (4. * length - 1.) - 10.;
    settings.complexity = complexity;
    settings.range = range;
    settings.character.metricAttachment = 1.;
    settings.character.space = 0.;
    for (unsigned attempt = 0; attempt < 1000; ++attempt) {
        Engine engine(seed + attempt * 2654435761u);
        engine.reset(settings);
        if (engine.base.count == attacks) return engine.base;
    }
    throw std::runtime_error("Could not construct example with requested attack count");
}

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "Usage: motive-engraving-diagnostics OUTPUT_DIRECTORY\n";
        return 2;
    }
    std::string directory = argv[1];
    auto summary = output(path(directory, "layout-summary.csv"));
    summary << "id,seed,length,density,complexity,range,attacks,noteheads,ties,tuplets,up_stems,down_stems,"
               "systems,break_beats,system1_beats,system2_beats,pixels_per_beat,spatium,head_width,head_height,"
               "clef_aspect,minimum_clearance,vertical_extent,detected_major_collisions,omitted_marks,"
               "out_of_bounds_primitives,layout_microseconds,resolution,unrenderable,simplified,"
               "suppressed,redundant,continuations,crowded,overlapping_noteheads,extended_collisions,"
               "flag_slur,flag_tie,slur_mark,tuplet_beam,tuplet_nesting,ledger,hairpin_expression,"
               "rest_beam_stem\n";
    int id = 0, out = 0, collisions = 0, two = 0, crowded = 0, extended = 0, proportional = 0;
    double totalUs = 0., worstUs = 0.;
    std::vector<double> timings;
    for (double length : {4., 8., 12., 16.})
        for (double density : {-10., 0., 10.})
            for (double complexity : {-10., 0., 10.})
                for (int range : {4, 16, 32})
                    for (unsigned seed = 1; seed <= 10; ++seed) {
                        Settings settings;
                        settings.length = length; settings.density = density;
                        settings.complexity = complexity; settings.range = range;
                        settings.character.metricAttachment = 1.;
                        settings.character.space = 0.;
                        Engine engine(seed * 2654435761u);
                        engine.reset(settings);
                        auto begin = std::chrono::steady_clock::now();
                        Layout l = layout(engine.base, 284.5f, 177.6f);
                        double us = std::chrono::duration<double, std::micro>(
                            std::chrono::steady_clock::now() - begin).count();
                        totalUs += us; worstUs = std::max(worstUs, us);
                        timings.push_back(us);
                        int up = 0, down = 0;
                        for (const auto& g : l.glyphs)
                            if (!g.rhythm.whole) (g.up ? up : down)++;
                        double first = double(l.systems[0].end) / l.resolution;
                        double second = l.systemCount == 2 ? length - first : 0.;
                        summary << ++id << ',' << seed * 2654435761u << ',' << length << ',' << density << ',' << complexity
                                << ',' << range << ',' << engine.base.count << ',' << l.glyphs.size()
                                << ',' << l.ties << ',' << l.tuplets << ',' << up << ',' << down << ','
                                << l.systemCount << ',' << (l.systemCount == 2 ? first : 0.) << ','
                                << first << ',' << second << ',' << l.pixelsPerBeat << ',' << l.metrics.spatium
                                << ',' << l.metrics.headWidth() << ',' << l.metrics.headHeight() << ','
                                << (.435 / 1.5) << ',' << l.minimumClearance << ',' << l.verticalExtent << ','
                                << l.collisions << ',' << l.omittedMarks << ',' << l.outOfBounds << ',' << us;
                        const CollisionCounts& k = l.collisionKinds;
                        summary << ',' << l.resolution << ',' << l.unrenderable << ',' << l.simplified
                                << ',' << l.suppressed << ',' << l.redundant << ',' << l.continuations
                                << ',' << l.crowded << ',' << k.noteheads << ',' << k.extended()
                                << ',' << k.flagSlur << ',' << k.flagTie << ',' << k.slurMark
                                << ',' << k.tupletBeam << ',' << k.tupletNesting << ',' << k.ledger
                                << ',' << k.hairpinExpression << ',' << k.restBeamStem << '\n';
                        out += l.outOfBounds; collisions += l.collisions; two += l.systemCount == 2;
                        crowded += l.crowded; extended += k.extended(); proportional += l.unrenderable > 0;
                    }
    struct Example { const char* name; double length; int attacks; double complexity; int range; };
    const Example examples[] = {
        {"one-held-note", 4., 1, -10., 4}, {"two-notes", 4., 2, -10., 8},
        {"four-beats-four-attacks", 4., 4, -10., 8}, {"four-beats-nine-attacks", 4., 9, 0., 8},
        {"four-beats-sixteen-attacks", 4., 16, 10., 8}, {"eight-beats-24-attacks", 8., 24, 0., 8},
        {"eight-beats-32-attacks", 8., 32, 10., 8}, {"sixteen-beats-64-attacks", 16., 64, 10., 8},
        {"wide-register-dense", 16., 64, 10., 32}, {"narrow-register-dense", 16., 64, 10., 4},
        {"binary-ties", 8., 16, -10., 16}, {"mixed-rhythm", 8., 24, 10., 16}
    };
    for (const auto& e : examples) {
        Score s = example(314159, e.length, e.attacks, e.complexity, e.range);
        Layout l = layout(s, 284.5f, 177.6f);
        svg(path(directory, std::string(e.name) + ".svg"), l, s);
        details(path(directory, std::string(e.name) + "-glyphs.csv"), s, l);
    }
    Score play = example(9123, 16., 64, 10., 16);
    Layout playing = layout(play, 284.5f, 177.6f);
    svg(path(directory, "playback-cursor-and-active-note.svg"), playing, play, 8.15, 33, 8.25);
    Score registerExample = example(331, 4., 4, -10., 32);
    for (int kind = 0; kind < 4; ++kind) {
        Score s = registerExample;
        for (int i = 0; i < s.count; ++i)
            s.events[i].degree = kind == 0 ? 12 + i : kind == 1 ? -16 + i :
                                 kind == 2 ? 0 : (i % 2 ? 16 : -16);
        const char* names[] = {"high-register", "low-register", "repeated-pitches", "wide-leaps"};
        Layout l = layout(s, 284.5f, 177.6f);
        svg(path(directory, std::string(names[kind]) + ".svg"), l, s);
    }
    Score mixedStems = example(95, 4., 4, -10., 16);
    mixedStems.mode = 0;
    for (int i = 0; i < mixedStems.count; ++i)
        mixedStems.events[i].degree = i < 2 ? i : 7 + i - 2;
    Layout stemLayout = layout(mixedStems, 284.5f, 177.6f);
    bool upStem = false, downStem = false;
    for (const auto& g : stemLayout.glyphs) { upStem |= g.up; downStem |= !g.up; }
    if (!upStem || !downStem) throw std::runtime_error("Mixed stem example lacks both directions");
    svg(path(directory, "mixed-stem-directions.svg"), stemLayout, mixedStems);

    Score additive = example(108, 16., 64, -10., 8);
    additive.plan.rhythm.character = RhythmCharacter::Additive;
    additive.plan.rhythm.hierarchy = MetricHierarchy::Additive223;
    svg(path(directory, "additive-2-2-3-beaming.svg"), layout(additive, 284.5f, 177.6f), additive);
    Score marks = example(27, 4., 4, -10., 16);
    marks.interpretation.events[0].articulation = Articulation::Portato;
    marks.interpretation.events[0].gapSeconds = .04f;
    marks.interpretation.events[0].gapFraction = .25f;
    marks.interpretation.events[1].articulation = Articulation::Staccato;
    marks.interpretation.events[1].gapSeconds = 0.f;
    marks.interpretation.events[1].gapFraction = .5f;
    marks.expression.accents[1].emphasis = Emphasis::Marcato;
    if (!validPerformance(marks) || !validExpression(marks))
        throw std::runtime_error("Invalid combined articulation example");
    svg(path(directory, "portato-and-staccato-marcato.svg"), layout(marks, 284.5f, 177.6f), marks);

    Score continued = example(42, 16., 64, -10., 16);
    continued.plan.groups = 1;
    continued.plan.gestures[0].first = 0;
    continued.plan.gestures[0].size = continued.count;
    continued.plan.gestures[0].source = -1;
    continued.plan.gestures[0].target = continued.events[0].degree;
    continued.interpretation.groups = 1;
    continued.expression.groups = 1;
    for (int i = 0; i < continued.count; ++i) {
        continued.events[i].group = 0;
        continued.written.events[continued.written.attackToWritten[i]].gesture = 0;
        continued.interpretation.events[i].articulation = Articulation::Legato;
        continued.interpretation.events[i].gapSeconds = continued.interpretation.events[i].gapFraction = 0.f;
    }
    if (!buildGesturalStructure(continued, true))
        throw std::runtime_error("Invalid continuation hierarchy");
    continued.expression.motiveCount = 2;
    continued.expression.motive[0].beat = 0.f;
    continued.expression.motive[1].beat = float(continued.length);
    continued.expression.motive[0].value = continued.expression.motive[1].value = 0.f;
    continued.expression.motive[0].slope = continued.expression.motive[1].slope = 0.f;
    continued.expression.gestureCount = 2;
    continued.expression.gesture[0].beat = 0.f;
    continued.expression.gesture[1].beat = float(continued.length);
    continued.expression.gesture[0].value = -.8f;
    continued.expression.gesture[1].value = .8f;
    continued.expression.gesture[0].slope = continued.expression.gesture[1].slope = 0.f;
    continued.expression.gesture[0].detailBeats = continued.expression.gesture[1].detailBeats = 4.f;
    if (!validPerformance(continued) || !validExpression(continued))
        throw std::runtime_error("Invalid continuation example");
    Layout continuation = layout(continued, 284.5f, 177.6f);
    if (continuation.systemCount != 2 || continuation.slurs.size() != 2 || continuation.hairpins.size() < 2)
        throw std::runtime_error("Continuation example did not cross a system break");
    svg(path(directory, "slur-and-hairpin-across-system.svg"), continuation, continued);
    details(path(directory, "slur-and-hairpin-across-system-glyphs.csv"), continued, continuation);
    Score diminuendo = continued;
    diminuendo.expression.gesture[0].value = .8f;
    diminuendo.expression.gesture[1].value = -.8f;
    svg(path(directory, "diminuendo-across-system.svg"),
        layout(diminuendo, 284.5f, 177.6f), diminuendo);
    Score swell = continued;
    swell.expression.gestureCount = 3;
    swell.expression.gesture[1].beat = float(swell.length / 2.);
    swell.expression.gesture[1].value = .8f;
    swell.expression.gesture[1].slope = 0.f;
    swell.expression.gesture[1].detailBeats = 4.f;
    swell.expression.gesture[2].beat = float(swell.length);
    swell.expression.gesture[2].value = -.8f;
    swell.expression.gesture[2].slope = 0.f;
    swell.expression.gesture[2].detailBeats = 4.f;
    if (!validExpression(swell)) throw std::runtime_error("Invalid swell example");
    svg(path(directory, "swell.svg"), layout(swell, 284.5f, 177.6f), swell);

    Score tie;
    tie.length = 8.;
    tie.settings.complexity = -10.;
    double beat = 0.;
    while (beat < tie.length) {
        auto& event = tie.events[tie.count++];
        event.onset = beat;
        event.span = beat == 3.75 ? 1.25 : .0625;
        beat += event.span;
    }
    Layout tieLayout = layout(tie, 284.5f, 177.6f);
    bool foundTie = false;
    for (std::size_t i = 1; i < tieLayout.glyphs.size(); ++i)
        foundTie |= tieLayout.glyphs[i - 1].tied &&
                    tieLayout.glyphs[i - 1].system != tieLayout.glyphs[i].system;
    if (!foundTie) throw std::runtime_error("Tie example did not cross a system break");
    svg(path(directory, "tie-across-system.svg"), tieLayout, tie);
    details(path(directory, "tie-across-system-glyphs.csv"), tie, tieLayout);

    Score triplets;
    triplets.length = 1.;
    triplets.count = 3;
    triplets.settings.complexity = 0.;
    for (int i = 0; i < triplets.count; ++i) {
        triplets.events[i].onset = i / 3.;
        triplets.events[i].span = 1. / 3.;
        triplets.events[i].degree = i;
    }
    Layout tripletLayout = layout(triplets, 284.5f, 177.6f);
    if (tripletLayout.tuplets != 1) throw std::runtime_error("Invalid triplet example");
    svg(path(directory, "complete-triplet.svg"), tripletLayout, triplets);

    Score rests;
    rests.count = 3;
    rests.plan.groups = 1;
    rests.plan.gestures[0].size = 3;
    rests.events[0].degree = 0;
    rests.events[1].degree = 2;
    rests.events[2].degree = -1;
    rests.written.length = RationalBeat(4);
    rests.written.count = 5;
    const RationalBeat restOnsets[] = {RationalBeat(0), RationalBeat(1, 2), RationalBeat(1),
                                       RationalBeat(2), RationalBeat(3)};
    const RationalBeat restDurations[] = {RationalBeat(1, 2), RationalBeat(1, 2), RationalBeat(1),
                                          RationalBeat(1), RationalBeat(1)};
    for (int i = 0; i < rests.written.count; ++i) {
        auto& event = rests.written.events[i];
        event.onset = restOnsets[i];
        event.duration = restDurations[i];
        event.kind = i % 2 ? WrittenEventKind::Rest : WrittenEventKind::Note;
        event.attack = i % 2 ? -1 : i / 2;
        event.gesture = 0;
    }
    if (!compileWrittenTimeline(rests)) throw std::runtime_error("Invalid rest example");
    const Layout restLayout = layout(rests, 284.5f, 177.6f);
    if (std::count_if(restLayout.glyphs.begin(), restLayout.glyphs.end(),
                      [](const Glyph& glyph) { return glyph.rest; }) < 2)
        throw std::runtime_error("Rest example omitted written rests");
    svg(path(directory, "written-rests.svg"), restLayout, rests);

    Score crossing;
    fixtures::crossingRest(crossing);
    if (!compileWrittenTimeline(crossing))
        throw std::runtime_error("Invalid system-crossing rest example");
    const Layout crossingLayout = layout(crossing, 284.5f, 177.6f);
    if (crossingLayout.systemCount != 2 || crossingLayout.collisions || crossingLayout.outOfBounds)
        throw std::runtime_error("Invalid system-crossing rest layout");
    svg(path(directory, "rest-across-system.svg"), crossingLayout, crossing, 9.);

    bool dotted = false;
    for (unsigned seed = 1; seed <= 100 && !dotted; ++seed) {
        Score s = example(seed, 8., 20, 10., 8);
        Layout l = layout(s, 284.5f, 177.6f);
        for (const auto& glyph : l.glyphs)
            dotted |= glyph.rhythm.dots != 0;
        if (dotted) svg(path(directory, "dotted-rhythm.svg"), l, s);
    }
    if (!dotted) throw std::runtime_error("No dotted-rhythm example found");

    bool unequal = false;
    const double unequalLengths[] = {7.5, 6.5, 8., 9., 10., 11.5, 12.};
    for (double length : unequalLengths)
        for (unsigned seed = 1; seed <= 200 && !unequal; ++seed) {
            Score s = example(seed, length, std::min(30, int(4. * length)), 10., 8);
            Layout l = layout(s, 284.5f, 177.6f);
            if (l.systemCount == 2 &&
                std::abs(double(l.systems[0].end) / l.resolution - length / 2.) > .25) {
                svg(path(directory, "unequal-system-durations.svg"), l, s);
                details(path(directory, "unequal-system-durations-glyphs.csv"), s, l);
                unequal = true;
            }
        }
    if (!unequal) throw std::runtime_error("No unequal-system example found");
    const char* previewNames[] = {
        "one-held-note", "two-notes", "written-rests", "rest-across-system",
        "four-beats-four-attacks", "four-beats-nine-attacks",
        "four-beats-sixteen-attacks", "eight-beats-24-attacks", "eight-beats-32-attacks",
        "sixteen-beats-64-attacks", "narrow-register-dense", "wide-register-dense",
        "high-register", "low-register", "repeated-pitches", "wide-leaps", "mixed-stem-directions",
        "binary-ties", "mixed-rhythm", "complete-triplet", "dotted-rhythm", "additive-2-2-3-beaming",
        "portato-and-staccato-marcato", "slur-and-hairpin-across-system", "diminuendo-across-system",
        "swell", "tie-across-system", "unequal-system-durations", "playback-cursor-and-active-note"
    };
    auto index = output(path(directory, "index.html"));
    index << "<!doctype html><meta charset=\"utf-8\"><title>Motive engraving previews</title>"
             "<style>body{font-family:sans-serif;background:#e8e8e1}figure{margin:1em;padding:1em;"
             "background:white}img{width:min(100%,1138px);height:auto}</style>"
             "<h1>Motive actual-layout previews</h1>";
    for (const char* name : previewNames)
        index << "<figure><figcaption>" << name << "</figcaption><a href=\"" << name
              << ".svg\"><img loading=\"lazy\" src=\"" << name << ".svg\" alt=\"" << name
              << "\"></a></figure>\n";
    if (!index) throw std::runtime_error("Failed writing preview index");
    summary.flush();
    if (!summary) throw std::runtime_error("Failed writing layout summary");
    std::sort(timings.begin(), timings.end());
    std::cout << id << " layouts; two systems " << two << "; detected major collisions " << collisions
              << " (overlapping noteheads in " << crowded << " crowded pairs); extended collisions "
              << extended << "; layouts with proportional segments " << proportional
              << "; out-of-bounds primitives " << out << "; mean " << totalUs / id
              << " us; p50 " << timings[timings.size() / 2]
              << " us; p95 " << timings[timings.size() * 95 / 100]
              << " us; p99 " << timings[timings.size() * 99 / 100]
              << " us; worst " << worstUs << " us\n";
}
