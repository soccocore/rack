#include "../src/motive_engraving.hpp"
#include "motive_rest_fixture.hpp"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

using namespace motive;
using namespace motive::engraving;

static Score regular(int count, double length) {
    Score score;
    score.length = length;
    score.count = count;
    score.settings.complexity = -10.;
    for (int i = 0; i < count; ++i) {
        score.events[i].onset = i * length / count;
        score.events[i].span = length / count;
        score.events[i].degree = i % 9 - 2;
    }
    return score;
}

static int ticksOf(const RationalBeat& beat, int resolution) {
    const long long value = (long long)beat.numerator() * resolution;
    assert(value % beat.denominator() == 0);
    return int(value / beat.denominator());
}

// Conventional glyphs are plain, dotted or double-dotted values once tuplet ratios are applied.
static void checkWrittenValue(const Layout& l, const Glyph& g) {
    if (g.proportional) {
        assert(!g.rhythm.flags && !g.rhythm.dots && !g.beamed);
        return;
    }
    double scale = 1.;
    for (int t = g.tuplet; t >= 0; t = l.tupletGroups[t].parent) {
        const auto& tuplet = l.tupletGroups[t];
        assert(g.onset >= tuplet.begin && g.onset + g.rhythm.ticks <= tuplet.end);
        scale *= double(tuplet.actual) / tuplet.normal;
    }
    assert(g.rhythm.dots >= 0 && g.rhythm.dots <= 2);
    const double written = double(g.rhythm.ticks) / l.resolution * scale;
    const double dotted = g.rhythm.dots == 2 ? 1.75 : g.rhythm.dots == 1 ? 1.5 : 1.;
    const double power = std::log2(4. / (written / dotted));
    assert(std::abs(power - std::round(power)) < 1e-9 && power > -1e-9 && power < 7. + 1e-9);
    assert(g.rhythm.flags == std::max(0, int(std::lround(power)) - 2));
    assert(g.rhythm.tuplet == (g.tuplet >= 0 ? l.tupletGroups[g.tuplet].actual : 0));
}

static void checkLayout(const Score& score, const Layout& l) {
    std::vector<int> sums(score.count);
    for (std::size_t i = 0; i < l.glyphs.size(); ++i) {
        const auto& g = l.glyphs[i];
        const auto& system = l.systems[g.system];
        assert(std::abs(g.x - l.xAt(double(g.onset) / l.resolution, g.system)) < 1e-4);
        assert(g.rhythm.ticks > 0 && g.onset + g.rhythm.ticks <= system.end);
        if (score.written.count && i + 1 < l.glyphs.size())
            assert(l.glyphs[i + 1].onset == g.onset + g.rhythm.ticks);
        checkWrittenValue(l, g);
        assert(std::abs(g.y - notation::staffY(g.index, system.bottom, system.height)) < 1e-4);
        assert(g.onset >= system.start && g.onset < system.end);
        if (g.rest) {
            assert(g.event == -1 && !g.tied && !g.beamed);
            continue;
        }
        sums[g.event] += g.rhythm.ticks;
        if (g.tied) {
            assert(i + 1 < l.glyphs.size());
            assert(l.glyphs[i + 1].event == g.event);
            assert(l.glyphs[i + 1].onset == g.onset + g.rhythm.ticks);
        }
        if (!g.beamed && !g.rhythm.whole) {
            float middle = float(notation::staffY(4, system.bottom, system.height));
            assert(g.up == (g.y > middle));
        }
        if (!g.rhythm.whole) {
            float stemX = g.x + (g.up ? .5f : -.5f) * l.metrics.headWidth();
            bool foundStem = false;
            for (const auto& p : l.primitives)
                foundStem |= p.shape == Shape::Line && std::abs(p.x1 - stemX) < 1e-4 &&
                             std::abs(p.x2 - stemX) < 1e-4 && std::abs(p.y1 - g.y) < 1e-4 &&
                             std::abs(p.y2 - g.stemEnd) < 1e-4 &&
                             std::abs(p.width - l.metrics.stemWidth()) < 1e-4;
            assert(foundStem);
        }
    }
    for (int i = 0; i < score.count; ++i) {
        int duration = 0;
        if (score.written.count)
            duration = ticksOf(score.written.events[score.written.attackToWritten[i]].duration, l.resolution);
        else
            duration = int(std::lround(score.events[i].span * notation::ticksPerBeat)) * (l.resolution / notation::ticksPerBeat);
        assert(sums[i] == duration);
    }
    for (const auto& beam : l.beams) {
        const auto& first = l.glyphs[beam.first];
        const auto& last = l.glyphs[beam.last];
        assert(first.system == last.system && last.x > first.x);
        assert(std::abs((beam.y2 - beam.y1) / (last.x - first.x)) <= .18001f);
        for (int i = beam.first; i <= beam.last; ++i) {
            const auto& g = l.glyphs[i];
            assert(g.beamed && g.up == beam.up);
            assert(g.up ? g.stemEnd < g.y : g.stemEnd > g.y);
        }
    }
    for (const auto& mark : l.marks) {
        const auto& g = l.glyphs[mark.glyph];
        assert(g.up ? mark.y > g.y : mark.y < g.y);
        assert(!g.rest && g.onset == int(std::lround(score.events[g.event].onset * l.resolution)));
    }
    if (l.systemCount == 2) {
        assert(l.systems[0].end == l.systems[1].start);
        assert(l.systemAt(double(l.systems[1].start) / l.resolution) == 1);
        for (int i = 0; i < 2; ++i) {
            double duration = double(l.systems[i].end - l.systems[i].start) / l.resolution;
            assert(std::abs((l.systems[i].right - l.musicStart) - duration * l.pixelsPerBeat) < 1e-3);
            assert(std::abs(l.systems[i].height - 4.f * l.metrics.spatium) < 1e-5);
        }
    }
    for (const auto& p : l.primitives)
        if (p.noteGlyph >= 0) {
            assert(std::abs(2.f * p.x2 - l.metrics.headWidth()) < 1e-5);
            assert(std::abs(2.f * p.y2 - l.metrics.headHeight()) < 1e-5);
        }
    for (const auto& tuplet : l.tupletGroups) {
        int covered = 0;
        assert(tuplet.normal < tuplet.actual && tuplet.actual < 2 * tuplet.normal);
        assert(!(tuplet.normal & (tuplet.normal - 1)));
        for (const auto& g : l.glyphs) {
            assert(g.onset + g.rhythm.ticks <= tuplet.begin || g.onset >= tuplet.end ||
                   (g.onset >= tuplet.begin && g.onset + g.rhythm.ticks <= tuplet.end));
            if (g.onset >= tuplet.begin && g.onset < tuplet.end) covered += g.rhythm.ticks;
        }
        if (score.written.count) assert(covered == tuplet.end - tuplet.begin);
    }
    int proportional = 0;
    for (const auto& g : l.glyphs) proportional += g.proportional;
    assert(proportional == l.unrenderable);
    assert(l.collisions == l.collisionKinds.major());
}

typedef std::vector<std::pair<RationalBeat, bool>> Parts;

static Score writtenScore(const Parts& parts, double complexity) {
    Score score;
    score.settings.complexity = complexity;
    RationalBeat cursor;
    int attack = 0;
    for (const auto& part : parts) {
        auto& written = score.written.events[score.written.count++];
        written.onset = cursor;
        written.duration = part.first;
        written.kind = part.second ? WrittenEventKind::Rest : WrittenEventKind::Note;
        written.attack = part.second ? -1 : attack++;
        cursor = cursor + part.first;
    }
    score.written.length = cursor;
    score.length = cursor.beats();
    score.count = attack;
    for (int i = 0; i < attack; ++i) score.events[i].degree = i % 9 - 2;
    assert(compileWrittenTimeline(score));
    return score;
}

static Parts equalParts(int count, const RationalBeat& span) {
    Parts parts(count, std::make_pair(span / RationalBeat(count), false));
    return parts;
}

static bool hasText(const Layout& l, const std::string& value) {
    for (const auto& p : l.primitives)
        if (p.shape == Shape::Text && p.text == value) return true;
    return false;
}

static int beamSegments(const Layout& l) {
    int count = 0;
    for (const auto& b : l.boxes) count += b.kind == BoxKind::Beam;
    return count;
}

static void addGestural(Score& score, const std::vector<std::pair<int, int>>& spans) {
    score.gestural.count = 1;
    score.gestural.nodes[0].firstWritten = 0;
    score.gestural.nodes[0].endWritten = std::int16_t(score.written.count);
    for (const auto& span : spans) {
        auto& node = score.gestural.nodes[score.gestural.count++];
        node.parent = 0;
        node.depth = 1;
        node.kind = GesturalNodeKind::Subdivision;
        node.firstWritten = std::int16_t(span.first);
        node.endWritten = std::int16_t(span.second);
    }
}

// R6.1: each attack or rest takes the single simplest value available, wherever it begins.
static void checkSimpleSpelling() {
    struct Case { RationalBeat duration; int dots; };
    const Case cases[] = {
        {RationalBeat(3, 8), 1}, {RationalBeat(3, 4), 1}, {RationalBeat(3, 2), 1},
        {RationalBeat(7, 4), 2}, {RationalBeat(3), 1}, {RationalBeat(7, 2), 2},
        {RationalBeat(6), 1}, {RationalBeat(7), 2}, {RationalBeat(7, 8), 2}};
    // Lead-ins place each value on the beat, off the beat, and across beats and groupings.
    const RationalBeat leads[] = {RationalBeat(1), RationalBeat(1, 2), RationalBeat(1, 4),
                                  RationalBeat(3, 4), RationalBeat(5, 4)};
    for (const auto& c : cases)
        for (const auto& lead : leads)
            for (bool rest : {false, true}) {
                // Pad to a whole beat; written lengths are whole half beats.
                const RationalBeat used = lead + c.duration;
                const std::int64_t whole = used.numerator() / used.denominator() + 1;
                Parts parts = {{lead, false}, {c.duration, rest}, {RationalBeat(whole) - used, false}};
                Score score = writtenScore(parts, -10.);
                Layout l = layout(score, 284.5f, 177.6f);
                checkLayout(score, l);
                int glyphs = 0, dots = -1;
                for (const auto& g : l.glyphs)
                    if (g.written == 1) {
                        ++glyphs;
                        dots = g.rhythm.dots;
                        assert(!g.tied && !g.proportional);
                    }
                assert(glyphs == 1 && dots == c.dots);
            }
    // A value that no single symbol represents still ties, with the fewest symbols.
    Score five = writtenScore({{RationalBeat(1, 2), false}, {RationalBeat(5, 4), false},
                               {RationalBeat(1, 4), false}}, -10.);
    Layout tie = layout(five, 284.5f, 177.6f);
    checkLayout(five, tie);
    int pieces = 0;
    for (const auto& g : tie.glyphs) pieces += g.event == 1;
    assert(pieces == 2 && tie.ties == 1);
    // Two attacks of the same pitch are never merged.
    Score repeated = writtenScore({{RationalBeat(1, 2), false}, {RationalBeat(1, 2), false},
                                   {RationalBeat(1), false}}, -10.);
    repeated.events[1].degree = repeated.events[0].degree;
    Layout separate = layout(repeated, 284.5f, 177.6f);
    checkLayout(repeated, separate);
    assert(separate.ties == 0 && separate.glyphs.size() == 3);
    // Both augmentation dots are drawn beside the notehead, scaled with the staff.
    Score doubled = writtenScore({{RationalBeat(7, 4), false}, {RationalBeat(1, 4), false}}, -10.);
    Layout dotsLayout = layout(doubled, 284.5f, 177.6f);
    const auto& g = dotsLayout.glyphs[0];
    const float sp = dotsLayout.metrics.spatium;
    int drawn = 0;
    for (const auto& p : dotsLayout.primitives)
        if (p.shape == Shape::Ellipse && p.noteGlyph < 0 && std::abs(p.x2 - .15f * sp) < 1e-5f &&
            std::abs(p.y1 - (g.y - .15f * sp)) < 1e-4f && p.x1 > g.x)
            ++drawn;
    assert(g.rhythm.dots == 2 && drawn == 2);
}

static void checkTuplets() {
    const int counts[] = {3, 5, 6, 7, 9, 11, 13};
    for (int n : counts) {
        Parts parts = equalParts(n, RationalBeat(1));
        parts.push_back(std::make_pair(RationalBeat(3), false));
        Score score = writtenScore(parts, 0.);
        Layout l = layout(score, 284.5f, 177.6f);
        checkLayout(score, l);
        assert(l.unrenderable == 0 && supportsWritten(score));
        assert(l.tupletGroups.size() == 1 && l.tuplets == 1);
        const auto& t = l.tupletGroups[0];
        assert(t.actual == n && t.begin == 0 && t.end == l.resolution && t.firstGlyph == 0);
        assert(t.normal == (n < 6 ? (n == 3 ? 2 : 4) : n < 8 ? 4 : 8));
        const std::string label = n >= 9 ? std::to_string(n) + ":" + std::to_string(t.normal) : std::to_string(n);
        assert(hasText(l, label) && !t.bracket);
    }

    // Six equal attacks: no grouping evidence, two triplets, or three duplets.
    Parts six = equalParts(6, RationalBeat(1));
    six.push_back(std::make_pair(RationalBeat(3), false));
    Score sextuplet = writtenScore(six, 0.);
    Layout plain = layout(sextuplet, 284.5f, 177.6f);
    assert(plain.tupletGroups.size() == 1 && plain.tupletGroups[0].actual == 6 &&
           plain.tupletGroups[0].normal == 4);
    Score halves = sextuplet;
    addGestural(halves, {{0, 3}, {3, 6}});
    Layout two = layout(halves, 284.5f, 177.6f);
    checkLayout(halves, two);
    assert(two.tupletGroups.size() == 2 && two.tupletGroups[0].actual == 3 &&
           two.tupletGroups[1].actual == 3 && two.tupletGroups[1].begin == two.resolution / 2);
    Score thirds = sextuplet;
    addGestural(thirds, {{0, 2}, {2, 4}, {4, 6}});
    Layout three = layout(thirds, 284.5f, 177.6f);
    checkLayout(thirds, three);
    assert(three.tupletGroups.size() == 1 && three.tupletGroups[0].actual == 3);
    assert(beamSegments(plain) == 10 && beamSegments(three) == 8);

    // Fifteen equal parts are a quintuplet nested inside a triplet, never a 15-tuplet.
    Parts fifteen = equalParts(15, RationalBeat(2));
    fifteen.push_back(std::make_pair(RationalBeat(2), false));
    Score nestedScore = writtenScore(fifteen, 0.);
    Layout nested = layout(nestedScore, 284.5f, 177.6f);
    checkLayout(nestedScore, nested);
    assert(nested.unrenderable == 0 && nested.tupletGroups.size() == 4);
    assert(nested.tupletGroups[0].actual == 3 && nested.tupletGroups[0].parent == -1);
    for (int i = 1; i < 4; ++i)
        assert(nested.tupletGroups[i].actual == 5 && nested.tupletGroups[i].parent == 0 &&
               nested.tupletGroups[i].depth == 1);
    assert(hasText(nested, "3:2") && hasText(nested, "5:4") && !hasText(nested, "15"));

    // A quintuplet containing a rest: a dotted value is preferred to a tie at every Complexity.
    Score restScore = writtenScore({{RationalBeat(3, 5), false}, {RationalBeat(1, 5), true},
                                    {RationalBeat(1, 5), false}, {RationalBeat(3), false}}, -10.);
    Layout rest = layout(restScore, 284.5f, 177.6f);
    checkLayout(restScore, rest);
    assert(rest.tupletGroups.size() == 1 && rest.tupletGroups[0].actual == 5 && rest.tupletGroups[0].bracket);
    int tied = 0, rests = 0;
    for (const auto& g : rest.glyphs)
        if (g.tuplet == 0) {
            tied += g.tied;
            rests += g.rest;
        }
    assert(tied == 0 && rests == 1);
    assert(rest.glyphs[0].rhythm.dots == 1 && !rest.glyphs[0].tied);
    Score dotted = restScore;
    dotted.settings.complexity = 0.;
    Layout dottedLayout = layout(dotted, 284.5f, 177.6f);
    checkLayout(dotted, dottedLayout);
    assert(dottedLayout.glyphs[0].rhythm.dots == 1 && !dottedLayout.glyphs[0].tied);
}

static void checkProportionalFallback() {
    Score score = writtenScore({{RationalBeat(253, 480), false}, {RationalBeat(227, 480), true},
                                {RationalBeat(3), false}}, 0.);
    Layout l = layout(score, 284.5f, 177.6f);
    checkLayout(score, l);
    assert(!supportsWritten(score) && l.unrenderable == 2 && l.tupletGroups.empty());
    assert(l.resolution % 480 == 0);
    assert(l.glyphs[0].proportional && !l.glyphs[0].rest);
    assert(l.glyphs[1].proportional && l.glyphs[1].rest && !l.glyphs[1].tied);
    assert(l.glyphs[1].onset == 253 * (l.resolution / 480));
    assert(std::abs(l.glyphs[1].x - l.xAt(253. / 480., 0)) < 1e-4);
    assert(!l.glyphs[2].proportional);
    assert(l.activeGlyph(0, .5) == 0 && l.activeGlyph(1, 2.) == 2);
}

static void checkSpacingRobustness() {
    Score even = regular(8, 4.);
    Score shortNote = even;
    shortNote.count = 9;
    for (int i = 8; i > 0; --i) shortNote.events[i] = shortNote.events[i - 1];
    shortNote.events[0].span = .0625;
    shortNote.events[1].onset = .0625;
    shortNote.events[1].span = .4375;
    Layout a = layout(even, 284.5f, 177.6f);
    Layout b = layout(shortNote, 284.5f, 177.6f);
    checkLayout(shortNote, b);
    std::printf("spatium even %.3f, with one 1/16 note %.3f, crowded %d\n",
                a.metrics.spatium, b.metrics.spatium, b.crowded);
    // R6.1: 7/16 from a sixteenth position is one double-dotted eighth, not three tied values.
    assert(b.glyphs[1].event == 1 && b.glyphs[1].rhythm.dots == 2 && !b.glyphs[1].tied &&
           b.glyphs[2].event == 2);
    assert(b.metrics.spatium >= .8f * a.metrics.spatium);
    assert(b.crowded <= 3 && b.collisionKinds.marks == 0 && b.collisionKinds.beams == 0);
}

static void checkHeading() {
    Score score = regular(9, 4.);
    assert(heading(score) == "h8 \xC2\xB7 4 beats \xC2\xB7 9 notes");
    Score one = writtenScore({{RationalBeat(9, 2), false}}, 0.);
    one.mode = 3;
    assert(heading(one) == "h11 \xC2\xB7 4.5 beats \xC2\xB7 1 note");
}

static void checkRestAcrossSystemBreak() {
        Score score;
        fixtures::crossingRest(score);
        assert(compileWrittenTimeline(score));

        Layout result = layout(score, 284.5f, 177.6f);
        assert(result.systemCount == 2);
        const int split = result.systems[0].end;
        int restStart = 0, restEnd = 0;
        assert(RationalBeat(4).legacyTicks(restStart));
        assert(RationalBeat(13).legacyTicks(restEnd));
        assert(split > restStart && split < restEnd);
        int nextRestTick = restStart;
        bool restOnFirstSystem = false, restOnSecondSystem = false;
        for (const auto& glyph : result.glyphs) {
            if (!glyph.rest || glyph.written != 16)
                continue;
            assert(glyph.onset == nextRestTick);
            nextRestTick += glyph.rhythm.ticks;
            assert(nextRestTick <= result.systems[glyph.system].end);
            restOnFirstSystem |= glyph.system == 0;
            restOnSecondSystem |= glyph.system == 1;
            assert(glyph.system == (glyph.onset >= split ? 1 : 0));
            if (glyph.rhythm.whole) {
                const auto& system = result.systems[glyph.system];
                const float y = float(notation::staffY(6, system.bottom, system.height));
                bool suspended = false;
                for (const auto& p : result.primitives)
                    suspended |= p.shape == Shape::Line && p.x1 < glyph.x && glyph.x < p.x2 &&
                        std::abs(p.width - .45f * result.metrics.spatium) < 1e-4 &&
                        std::abs(p.y1 - p.width / 2.f - y) < 1e-4 && p.y2 == p.y1;
                assert(suspended);
            }
        }
        assert(nextRestTick == restEnd);
        assert(restOnFirstSystem && restOnSecondSystem);
        checkLayout(score, result);
        assert(result.collisions == 0 && result.outOfBounds == 0);
}

static void checkExpressionAndContinuations() {
    Settings settings;
    settings.length = 16.;
    settings.density = 10.;
    settings.complexity = -10.;
    settings.range = 16;
    settings.character.metricAttachment = 1.;
    settings.character.space = 0.;
    Engine engine(42);
    engine.reset(settings);
    Score score = engine.base;
    score.plan.groups = 1;
    score.plan.gestures[0].first = 0;
    score.plan.gestures[0].size = score.count;
    score.interpretation.groups = 1;
    score.expression.groups = 1;
    for (int i = 0; i < score.written.count; ++i)
        score.written.events[i].gesture = 0;
    for (int i = 0; i < score.count; ++i) {
        score.events[i].group = 0;
        score.interpretation.events[i].articulation = Articulation::Legato;
        score.interpretation.events[i].gapSeconds = 0.f;
        score.interpretation.events[i].gapFraction = 0.f;
    }
    score.expression.motiveCount = 2;
    score.expression.motive[0].beat = 0.f;
    score.expression.motive[1].beat = float(score.length);
    score.expression.motive[0].value = score.expression.motive[1].value = 0.f;
    score.expression.motive[0].slope = score.expression.motive[1].slope = 0.f;
    score.expression.gestureCount = 2;
    score.expression.gesture[0].beat = 0.f;
    score.expression.gesture[1].beat = float(score.length);
    score.expression.gesture[0].value = -.8f;
    score.expression.gesture[1].value = .8f;
    score.expression.gesture[0].slope = score.expression.gesture[1].slope = 0.f;
    score.expression.gesture[0].detailBeats = score.expression.gesture[1].detailBeats = 4.f;
    assert(validPerformance(score) && validExpression(score));
    Layout l = layout(score, 284.5f, 177.6f);
    assert(l.systemCount == 2 && l.slurs.size() == 2 && l.hairpins.size() >= 2);
    assert(l.slurs[0].system == 0 && l.slurs[1].system == 1);
    assert(l.slurs[0].firstEvent == l.slurs[1].firstEvent);
    assert(l.slurs[0].lastEvent == l.slurs[1].lastEvent);
    assert(l.hairpins[0].system == 0 && l.hairpins[1].system == 1);
    assert(std::abs(l.hairpins[0].opening2 - l.hairpins[1].opening1) < 1e-5);

    Score low = score;
    for (int i = 0; i < low.count; ++i)
        low.events[i].degree = -12;
    Layout lowLayout = layout(low, 284.5f, 177.6f);
    assert(lowLayout.shift < 0 && !lowLayout.hairpins.empty());
    for (const auto& p : lowLayout.primitives)
        if (p.shape == Shape::Text && p.text == "15mb")
            for (const auto& h : lowLayout.hairpins)
                if (p.y1 >= lowLayout.systems[h.system].rowTop &&
                    p.y1 <= lowLayout.systems[h.system].rowBottom)
                    assert(std::abs(p.y1 - h.y) >= 1.1f * lowLayout.metrics.spatium);

    score.interpretation.events[0].articulation = Articulation::Staccato;
    score.interpretation.events[0].gapFraction = .5f;
    score.expression.accents[0].emphasis = Emphasis::Marcato;
    assert(validPerformance(score) && validExpression(score));
    l = layout(score, 284.5f, 177.6f);
    bool staccato = false, marcato = false;
    for (const auto& mark : l.marks) {
        if (l.glyphs[mark.glyph].event != 0) continue;
        staccato |= mark.kind == MarkKind::Staccato;
        marcato |= mark.kind == MarkKind::Marcato;
    }
    assert(staccato && marcato);
    checkLayout(score, l);
}

int main() {
    checkRestAcrossSystemBreak();
    {
    Score sparse = regular(4, 4.);
    Score rested = regular(2, 4.);
    rested.written.length = RationalBeat(4);
    rested.written.count = 3;
    rested.written.events[0].duration = RationalBeat(1, 2);
    rested.written.events[0].attack = 0;
    rested.written.events[1].kind = WrittenEventKind::Rest;
    rested.written.events[1].onset = RationalBeat(1, 2);
    rested.written.events[1].duration = RationalBeat(1, 2);
    rested.written.events[2].onset = RationalBeat(1);
    rested.written.events[2].duration = RationalBeat(3);
    rested.written.events[2].attack = 1;
    assert(compileWrittenTimeline(rested));
    Layout restLayout = layout(rested, 284.5f, 177.6f);
    assert(restLayout.glyphs.size() >= 3 && !restLayout.glyphs[0].rest &&
           restLayout.glyphs[1].rest && restLayout.glyphs[1].event == -1);
    assert(restLayout.glyphs[1].onset == restLayout.resolution / 2 &&
           std::abs(restLayout.glyphs[1].x - restLayout.xAt(.5, 0)) < 1e-4);
    assert(restLayout.activeGlyph(-1, .5) == -1);
    Score quintuplet = rested;
    quintuplet.written.events[0].duration = RationalBeat(1, 5);
    quintuplet.written.events[1].onset = RationalBeat(1, 5);
    quintuplet.written.events[1].duration = RationalBeat(4, 5);
    assert(compileWrittenTimeline(quintuplet));
    Layout fifths = layout(quintuplet, 284.5f, 177.6f);
    checkLayout(quintuplet, fifths);
    assert(supportsWritten(quintuplet) && fifths.unrenderable == 0 && fifths.tuplets == 1);
    assert(fifths.tupletGroups[0].actual == 5 && fifths.tupletGroups[0].bracket);
    sparse.events[2].degree = 4;
    sparse.events[3].degree = 7;
    Layout one = layout(sparse, 284.5f, 177.6f);
    assert(one.systemCount == 1);
    const auto& clefCurve = one.primitives[7];
    assert(clefCurve.shape == Shape::Curve);
    assert(std::abs((clefCurve.x1 - clefCurve.c1x) / one.systems[0].height - .29f) < 1e-5);
    assert(std::abs((clefCurve.y2 - clefCurve.y1) / one.systems[0].height - .5f) < 1e-5);
    checkLayout(sparse, one);
    bool up = false, down = false;
    for (const auto& g : one.glyphs) { up |= g.up; down |= !g.up; }
    assert(up && down);
    }

    {
    Score dense = regular(64, 16.);
    Layout two = layout(dense, 284.5f, 177.6f);
    assert(two.systemCount == 2);
    assert(!two.beams.empty());
    checkLayout(dense, two);
    Layout repeated = layout(dense, 284.5f, 177.6f);
    assert(two.systems[0].end == repeated.systems[0].end);
    assert(two.pixelsPerBeat == repeated.pixelsPerBeat);
    assert(two.primitives.size() == repeated.primitives.size());
    for (std::size_t i = 0; i < two.glyphs.size(); ++i)
        assert(two.glyphs[i].x == repeated.glyphs[i].x && two.glyphs[i].y == repeated.glyphs[i].y);
    }

    {
    Score tied = regular(2, 2.);
    tied.events[0].span = 1.25;
    tied.events[1].onset = 1.25;
    tied.events[1].span = .75;
    Layout tie = layout(tied, 284.5f, 177.6f);
    checkLayout(tied, tie);
    assert(tie.ties > 0);
    assert(tie.activeGlyph(0, .5) != tie.activeGlyph(0, 1.1));
    assert(tie.glyphs[tie.activeGlyph(0, 1.1)].event == 0);
    }

    {
    Score crossing;
    crossing.length = 8.;
    crossing.settings.complexity = -10.;
    double beat = 0.;
    while (beat < crossing.length) {
        auto& event = crossing.events[crossing.count++];
        event.onset = beat;
        event.span = beat == 3.75 ? 1.25 : .0625;
        beat += event.span;
    }
    Layout crossingLayout = layout(crossing, 284.5f, 177.6f);
    checkLayout(crossing, crossingLayout);
    bool crossingTie = false;
    for (std::size_t i = 1; i < crossingLayout.glyphs.size(); ++i)
        if (crossingLayout.glyphs[i - 1].tied &&
            crossingLayout.glyphs[i - 1].system != crossingLayout.glyphs[i].system) {
            crossingTie = true;
            assert(crossingLayout.glyphs[i - 1].event == crossingLayout.glyphs[i].event);
        }
    assert(crossingTie);
    }

    {
    Score triplets = regular(3, 1.);
    triplets.settings.complexity = 0.;
    Layout triplet = layout(triplets, 284.5f, 177.6f);
    checkLayout(triplets, triplet);
    assert(triplet.tuplets == 1);
    }
    checkExpressionAndContinuations();
    checkTuplets();
    checkSimpleSpelling();
    checkProportionalFallback();
    checkSpacingRobustness();
    checkHeading();

    int systems[2] = {0, 0}, proportionalScores = 0, crowded = 0, extended = 0, noteheads = 0;
    for (unsigned seed = 1; seed <= 120; ++seed) {
        Settings settings;
        settings.length = seed % 2 ? 8. : 16.;
        settings.density = seed % 3 == 0 ? 10. : seed % 3 == 1 ? 0. : -10.;
        settings.complexity = seed % 2 ? 10. : -10.;
        settings.range = seed % 2 ? 32 : 8;
        Engine engine(seed * 2654435761u);
        engine.reset(settings);
        Score before = engine.base;
        std::uint32_t rng = engine.rng.state;
        Layout result = layout(engine.base, 284.5f, 177.6f);
        checkLayout(engine.base, result);
        assert(supportsWritten(engine.base) == (result.unrenderable == 0));
        proportionalScores += result.unrenderable > 0;
        crowded += result.crowded;
        noteheads += result.collisionKinds.noteheads;
        extended += result.collisionKinds.extended();
        // Notehead overlaps only arise where strict proportional time crowds neighbouring heads.
        assert(result.outOfBounds == 0 && result.collisionKinds.noteheads <= result.crowded);
        assert(result.collisionKinds.marks == 0 && result.collisionKinds.beams == 0 &&
               result.collisionKinds.hairpins == 0);
        assert(engine.base == before && engine.rng.state == rng);
        ++systems[result.systemCount - 1];
    }
    assert(systems[0] && systems[1]);
    std::printf("120 seeds: %d with proportional segments (deferred R5b silence allocation), "
                "%d crowded pairs, %d overlapping noteheads, %d extended collisions\n",
                proportionalScores, crowded, noteheads, extended);
    std::puts("Motive engraving geometry tests passed.");
}
