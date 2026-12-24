#include "motive_engraving.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <set>
#include <stdexcept>
#include <tuple>
#include <utility>

namespace motive {
namespace engraving {
namespace {

constexpr int legacyBeatTicks = notation::ticksPerBeat;
// Finest written value is a 128th note: 1/32 of a written beat.
constexpr int writtenGrid = 32;
constexpr std::int64_t maxResolution = std::int64_t(1) << 22;
constexpr int maxNesting = 2;

int legacyTicks(double beats) {
    return int(std::lround(beats * legacyBeatTicks));
}

std::int64_t gcd64(std::int64_t a, std::int64_t b) {
    a = a < 0 ? -a : a;
    b = b < 0 ? -b : b;
    while (b) {
        std::int64_t r = a % b;
        a = b;
        b = r;
    }
    return a;
}

std::int64_t lcm64(std::int64_t a, std::int64_t b) {
    if (!a || !b) return std::max(a, b);
    return a / gcd64(a, b) * b;
}

std::int64_t oddPart(std::int64_t value) {
    while (value > 0 && value % 2 == 0) value /= 2;
    return value;
}

int normalFor(int actual) {
    int normal = 1;
    while (normal * 2 < actual) normal *= 2;
    return normal;
}

int smallestFactor(std::int64_t value) {
    for (int f = 3; f * f <= value; f += 2)
        if (value % f == 0) return f;
    return int(value);
}

struct Value {
    int units = 0, power = 0, dots = 0;
};

const std::vector<Value>& writtenValues() {
    static const std::vector<Value> values = [] {
        std::vector<Value> result;
        for (int power = 0; power <= 7; ++power) {
            const int straight = 4 * writtenGrid >> power;
            Value v;
            v.units = straight; v.power = power;
            result.push_back(v);
            if (straight % 2 == 0) {
                v.units = straight * 3 / 2; v.dots = 1;
                result.push_back(v);
            }
            if (straight % 4 == 0) {
                v.units = straight * 7 / 4; v.dots = 2;
                result.push_back(v);
            }
        }
        std::sort(result.begin(), result.end(), [](const Value& a, const Value& b) {
            return a.units > b.units;
        });
        return result;
    }();
    return values;
}

// Spells `units` written grid units with the fewest graphical values: a single plain value,
// then a single dotted, then a double-dotted value, and only then tied values (R6.1). Beat,
// grouping and implied bar positions never split a value; they only choose between spellings
// that already need the same number of tied values. Positions are absolute written units; `beat`
// is the written beat length.
bool spell(int units, double offset, double beat, const std::vector<double>& strong,
           bool rest, std::vector<Value>& out) {
    out.clear();
    if (units <= 0) return false;
    const auto& table = writtenValues();
    const double inf = std::numeric_limits<double>::infinity();
    std::vector<double> cost(units + 1, inf);
    std::vector<int> choice(units + 1, -1);
    cost[units] = 0.;
    for (int at = units - 1; at >= 0; --at) {
        for (int i = 0; i < int(table.size()); ++i) {
            const auto& v = table[i];
            const int next = at + v.units;
            if (next > units || !std::isfinite(cost[next]))
                continue;
            const double start = offset + at, end = start + v.units;
            const double phase = std::fmod(start, beat);
            const bool offBeat = phase > 1e-6 && beat - phase > 1e-6;
            const bool crosses = offBeat &&
                std::floor(start / beat + 1e-9) != std::floor((end - 1e-6) / beat);
            // One value costs 3; each dot .4. Metrical tie-breakers stay below one dot.
            double candidate = cost[next] + 3. + .4 * v.dots + (crosses ? .1 : 0.);
            for (double s : strong)
                if (s > start + 1e-6 && s < end - 1e-6)
                    candidate += rest ? .15 : .05;
            if (candidate < cost[at] - 1e-9) {
                cost[at] = candidate;
                choice[at] = i;
            }
        }
    }
    if (choice[0] < 0) return false;
    for (int at = 0; at < units;) {
        out.push_back(table[choice[at]]);
        at += table[choice[at]].units;
    }
    return true;
}

notation::Rhythm rhythmOf(const Value& v, int ticks, int tuplet) {
    notation::Rhythm r;
    r.ticks = ticks;
    r.flags = std::max(0, v.power - 2);
    r.dots = v.dots;
    r.tuplet = tuplet;
    r.hollow = v.power <= 1;
    r.whole = v.power == 0;
    return r;
}

struct Item {
    RationalBeat onset, end;
    int event = -1, written = -1;
    bool rest = false;
};

struct Evidence {
    RationalBeat begin, end;
    int count = 0;
};

struct Group {
    RationalBeat begin, end;
    int actual = 0, normal = 0, depth = 0, parent = -1;
    bool ratio = false, failed = false;
};

struct Piece {
    RationalBeat onset, end;
    int item = 0, group = -1;
    bool spellable = false;
};

struct Analysis {
    RationalBeat length;
    std::vector<Item> items;
    std::vector<RationalBeat> boundaries, beats, strong;
    std::vector<Evidence> metric, gestural;
    std::vector<Group> groups;
    std::vector<Piece> pieces;
    std::int64_t resolution = legacyBeatTicks;
    int simplified = 0, unrenderable = 0;
    bool exact = true;
};

const Evidence* findSpan(const std::vector<Evidence>& spans, const RationalBeat& begin,
                         const RationalBeat& end) {
    for (const auto& span : spans)
        if (span.begin == begin && span.end == end) return &span;
    return nullptr;
}

std::int64_t need(const Analysis& a, const RationalBeat& begin, const RationalBeat& end) {
    const RationalBeat length = end - begin;
    std::int64_t q = 1;
    for (auto it = std::upper_bound(a.boundaries.begin(), a.boundaries.end(), begin);
         it != a.boundaries.end() && *it < end; ++it) {
        q = lcm64(q, ((*it - begin) / length).denominator());
        if (q > maxResolution) break;
    }
    return q;
}

bool crossed(const Analysis& a, const RationalBeat& t) {
    for (const auto& item : a.items)
        if (item.onset < t && t < item.end) return true;
    return false;
}

bool partitioned(const Analysis& a, const RationalBeat& begin, const RationalBeat& end, int parts) {
    const RationalBeat step = (end - begin) / RationalBeat(parts);
    for (int k = 0; k < parts; ++k)
        if (!findSpan(a.gestural, begin + step * RationalBeat(k), begin + step * RationalBeat(k + 1)))
            return false;
    return true;
}

int oddSixths(const Analysis& a, const RationalBeat& begin, const RationalBeat& end) {
    int count = 0;
    for (auto it = std::upper_bound(a.boundaries.begin(), a.boundaries.end(), begin);
         it != a.boundaries.end() && *it < end; ++it)
        count += ((*it - begin) / (end - begin)).denominator() == 6;
    return count;
}

int rootOf(const Analysis& a, int group) {
    while (group >= 0 && a.groups[group].parent >= 0) group = a.groups[group].parent;
    return group;
}

void analyzeSpan(Analysis& a, const RationalBeat& begin, const RationalBeat& end,
                 int nesting, int parent, int halving) {
    const std::int64_t q = need(a, begin, end);
    const std::int64_t odd = oddPart(q);
    if (odd == 1 || q > maxResolution) return;
    const RationalBeat length = end - begin;
    if (halving < 6) {
        const RationalBeat mid = begin + length / RationalBeat(2);
        if (!crossed(a, mid)) {
            const std::int64_t left = oddPart(need(a, begin, mid));
            const std::int64_t right = oddPart(need(a, mid, end));
            // Six attacks grouped as two triplets split here only with hierarchical evidence.
            if (left != right || left == 1 ||
                (findSpan(a.gestural, begin, mid) && findSpan(a.gestural, mid, end))) {
                analyzeSpan(a, begin, mid, nesting, parent, halving + 1);
                analyzeSpan(a, mid, end, nesting, parent, halving + 1);
                return;
            }
        }
    }
    if (nesting > maxNesting) {
        if (parent >= 0) a.groups[rootOf(a, parent)].failed = true;
        return;
    }
    int actual = 0;
    if (const Evidence* m = findSpan(a.metric, begin, end))
        if (m->count > 2 && m->count % 2 && odd % m->count == 0) actual = m->count;
    if (!actual)
        if (const Evidence* g = findSpan(a.gestural, begin, end))
            if (g->count > 2 && g->count % 2 && odd % g->count == 0) actual = g->count;
    // A composite denominator such as 15 is nested (3 then 5), not a fifteen-note tuplet.
    if (!actual) actual = odd <= 13 ? int(odd) : smallestFactor(odd);
    Group group;
    group.begin = begin; group.end = end;
    group.actual = actual; group.normal = normalFor(actual);
    group.depth = nesting; group.parent = parent;
    if (actual == 3 && q == 6 && oddSixths(a, begin, end) >= 2 && !partitioned(a, begin, end, 3)) {
        group.actual = 6;
        group.normal = 4;
    }
    group.ratio = nesting > 0 || group.actual >= 9;
    const int index = int(a.groups.size());
    a.groups.push_back(group);
    if (odd / actual > 1) {
        const int parts = a.groups[index].actual;
        const RationalBeat step = length / RationalBeat(parts);
        for (int k = 0; k < parts; ++k)
            analyzeSpan(a, begin + step * RationalBeat(k), begin + step * RationalBeat(k + 1),
                        nesting + 1, index, 0);
        if (int(a.groups.size()) > index + 1) a.groups[index].ratio = true;
    }
}

RationalBeat scaleOf(const Analysis& a, int group) {
    RationalBeat scale(1);
    for (; group >= 0; group = a.groups[group].parent)
        scale = scale * RationalBeat(a.groups[group].actual, a.groups[group].normal);
    return scale;
}

bool spellableLength(const RationalBeat& written) {
    return written > RationalBeat() && writtenGrid % written.denominator() == 0;
}

void buildPieces(Analysis& a) {
    for (auto& group : a.groups)
        if (group.parent >= 0 && a.groups[group.parent].failed) group.failed = true;
    std::vector<RationalBeat> cuts;
    for (const auto& group : a.groups)
        if (!group.failed) {
            cuts.push_back(group.begin);
            cuts.push_back(group.end);
        }
    std::sort(cuts.begin(), cuts.end());
    cuts.erase(std::unique(cuts.begin(), cuts.end()), cuts.end());
    a.pieces.clear();
    for (int i = 0; i < int(a.items.size()); ++i) {
        const auto& item = a.items[i];
        RationalBeat cursor = item.onset;
        for (auto it = std::upper_bound(cuts.begin(), cuts.end(), item.onset);
             it != cuts.end() && *it < item.end; ++it) {
            Piece piece;
            piece.onset = cursor; piece.end = *it; piece.item = i;
            a.pieces.push_back(piece);
            cursor = *it;
        }
        Piece piece;
        piece.onset = cursor; piece.end = item.end; piece.item = i;
        a.pieces.push_back(piece);
    }
    for (auto& piece : a.pieces) {
        for (int g = 0; g < int(a.groups.size()); ++g) {
            const auto& group = a.groups[g];
            if (!group.failed && group.begin <= piece.onset && piece.end <= group.end &&
                (piece.group < 0 || group.depth > a.groups[piece.group].depth))
                piece.group = g;
        }
        piece.spellable = spellableLength((piece.end - piece.onset) * scaleOf(a, piece.group));
    }
}

Analysis analyze(const Score& score) {
    Analysis a;
    if (score.written.count) {
        a.length = score.written.length;
        for (int i = 0; i < score.written.count; ++i) {
            const auto& written = score.written.events[i];
            Item item;
            item.onset = written.onset;
            item.end = written.onset + written.duration;
            item.rest = written.kind == WrittenEventKind::Rest;
            item.event = written.attack;
            item.written = i;
            a.items.push_back(item);
        }
    }
    else {
        a.length = RationalBeat(legacyTicks(score.length), legacyBeatTicks);
        for (int event = 0; event < score.count; ++event) {
            Item item;
            item.onset = RationalBeat(legacyTicks(score.events[event].onset), legacyBeatTicks);
            item.end = item.onset + RationalBeat(legacyTicks(score.events[event].span), legacyBeatTicks);
            item.event = event;
            a.items.push_back(item);
        }
    }
    for (const auto& item : a.items) {
        if (item.end <= item.onset || item.onset < RationalBeat() || item.end > a.length)
            throw std::invalid_argument("Invalid Motive engraving event");
        a.boundaries.push_back(item.onset);
        a.boundaries.push_back(item.end);
    }
    std::sort(a.boundaries.begin(), a.boundaries.end());
    a.boundaries.erase(std::unique(a.boundaries.begin(), a.boundaries.end()), a.boundaries.end());

    if (score.written.count && score.metric.count > 1 && validMetricStructure(score)) {
        for (int i = 0; i < score.metric.count; ++i) {
            const auto& node = score.metric.nodes[i];
            Evidence e;
            e.begin = node.onset;
            e.end = node.onset + node.duration;
            for (int child = node.firstChild; child >= 0; child = score.metric.nodes[child].nextSibling)
                ++e.count;
            a.metric.push_back(e);
            if (node.depth == 2) a.beats.push_back(node.onset);
            if (node.depth == 1 && node.onset > RationalBeat()) a.strong.push_back(node.onset);
        }
        std::sort(a.beats.begin(), a.beats.end());
        std::sort(a.strong.begin(), a.strong.end());
    }
    if (a.beats.empty() || a.beats.front() != RationalBeat())
        a.beats.clear();
    if (a.beats.empty())
        for (std::int64_t beat = 0; RationalBeat(beat) < a.length; ++beat)
            a.beats.push_back(RationalBeat(beat));
    a.beats.push_back(a.length);

    if (score.written.count && score.gestural.count > 0 &&
        score.gestural.count <= kMaxGesturalNodes) {
        for (int i = 0; i < score.gestural.count; ++i) {
            const auto& node = score.gestural.nodes[i];
            if (node.kind != GesturalNodeKind::Group && node.kind != GesturalNodeKind::Subdivision)
                continue;
            if (node.firstWritten < 0 || node.endWritten > score.written.count ||
                node.firstWritten >= node.endWritten)
                continue;
            Evidence e;
            e.begin = score.written.events[node.firstWritten].onset;
            e.end = node.endWritten == score.written.count ? score.written.length :
                score.written.events[node.endWritten].onset;
            e.count = node.actual;
            a.gestural.push_back(e);
        }
    }

    std::vector<std::pair<RationalBeat, RationalBeat>> spans;
    for (std::size_t i = 0; i + 1 < a.beats.size(); ++i)
        if (a.beats[i] < a.beats[i + 1])
            spans.push_back(std::make_pair(a.beats[i], a.beats[i + 1]));
    // Merge beats when one tuplet spans them without requiring a finer subdivision.
    for (std::size_t i = 0; i + 1 < spans.size();) {
        const auto& first = spans[i];
        const auto& second = spans[i + 1];
        const RationalBeat combined = second.second - first.first;
        const std::int64_t q1 = need(a, first.first, first.second);
        const std::int64_t q2 = need(a, second.first, second.second);
        const bool strong = std::binary_search(a.strong.begin(), a.strong.end(), second.first);
        if (crossed(a, second.first) && !strong && oddPart(q1) > 1 && oddPart(q2) > 1 &&
            combined.denominator() == 1 && combined <= RationalBeat(4) &&
            !(combined.numerator() & (combined.numerator() - 1)) &&
            need(a, first.first, second.second) <= std::max(q1, q2)) {
            spans[i].second = second.second;
            spans.erase(spans.begin() + i + 1);
            continue;
        }
        ++i;
    }
    for (const auto& span : spans)
        analyzeSpan(a, span.first, span.second, 0, -1, 0);

    for (int iteration = 0; iteration < 16; ++iteration) {
        buildPieces(a);
        bool changed = false;
        for (const auto& piece : a.pieces) {
            if (piece.group < 0 || piece.spellable) continue;
            auto& root = a.groups[rootOf(a, piece.group)];
            if (!root.failed) {
                root.failed = true;
                ++a.simplified;
                changed = true;
            }
        }
        if (!changed) break;
    }

    // Boundaries join the tick grid in order of increasing denominator while it stays within
    // maxResolution. A boundary left off the grid makes only the pieces that touch it
    // proportional (and abandons tuplets bounded by it) rather than the whole motive.
    std::int64_t resolution = lcm64(legacyBeatTicks, a.length.denominator());
    if (resolution > maxResolution) {
        a.exact = false;
        resolution = maxResolution;
    }
    else {
        std::vector<RationalBeat> order(a.boundaries);
        std::stable_sort(order.begin(), order.end(), [](const RationalBeat& x, const RationalBeat& y) {
            return x.denominator() < y.denominator();
        });
        for (const auto& boundary : order) {
            const std::int64_t next = lcm64(resolution, boundary.denominator());
            if (next <= maxResolution) resolution = next;
        }
    }
    for (const auto& piece : a.pieces) {
        if (!a.exact || !piece.spellable) continue;
        const RationalBeat unit = RationalBeat(1, writtenGrid) / scaleOf(a, piece.group);
        const std::int64_t next = lcm64(resolution, unit.denominator());
        if (next <= maxResolution) {
            resolution = next;
            continue;
        }
        if (piece.group >= 0 && !a.groups[rootOf(a, piece.group)].failed) {
            a.groups[rootOf(a, piece.group)].failed = true;
            ++a.simplified;
        }
    }
    const auto onGrid = [&](const RationalBeat& beat) { return resolution % beat.denominator() == 0; };
    for (auto& group : a.groups)
        if (!group.failed && (!onGrid(group.begin) || !onGrid(group.end))) {
            group.failed = true;
            if (group.parent < 0 || !a.groups[group.parent].failed) ++a.simplified;
        }
    buildPieces(a);
    a.resolution = resolution;
    for (auto& piece : a.pieces) {
        if (piece.spellable)
            piece.spellable = onGrid(piece.onset) && onGrid(piece.end) &&
                onGrid(RationalBeat(1, writtenGrid) / scaleOf(a, piece.group));
        a.unrenderable += !piece.spellable || !a.exact;
    }
    return a;
}

int toTicks(const RationalBeat& beat, std::int64_t resolution) {
    return int(std::int64_t(beat.numerator()) * resolution / beat.denominator());
}

void line(Layout& l, float x1, float y1, float x2, float y2, float width) {
    Primitive p;
    p.shape = Shape::Line;
    p.x1 = x1; p.y1 = y1; p.x2 = x2; p.y2 = y2; p.width = width;
    l.primitives.push_back(p);
}

void curve(Layout& l, float x1, float y1, float c1x, float c1y,
           float c2x, float c2y, float x2, float y2, float width) {
    Primitive p;
    p.shape = Shape::Curve;
    p.x1 = x1; p.y1 = y1; p.c1x = c1x; p.c1y = c1y;
    p.c2x = c2x; p.c2y = c2y; p.x2 = x2; p.y2 = y2; p.width = width;
    l.primitives.push_back(p);
}

void ellipse(Layout& l, float x, float y, float rx, float ry, float width,
             bool filled, int noteGlyph = -1) {
    Primitive p;
    p.shape = Shape::Ellipse;
    p.x1 = x; p.y1 = y; p.x2 = rx; p.y2 = ry;
    p.width = width; p.filled = filled; p.noteGlyph = noteGlyph;
    l.primitives.push_back(p);
}

void text(Layout& l, float x, float y, float size, const std::string& value) {
    Primitive p;
    p.shape = Shape::Text;
    p.x1 = x; p.y1 = y; p.width = size; p.text = value;
    l.primitives.push_back(p);
}

void box(Layout& l, BoxKind kind, int system, int glyph, int owner,
         float x1, float y1, float x2, float y2) {
    Box b;
    b.kind = kind; b.system = system; b.glyph = glyph; b.owner = owner;
    b.left = std::min(x1, x2); b.right = std::max(x1, x2);
    b.top = std::min(y1, y2); b.bottom = std::max(y1, y2);
    l.boxes.push_back(b);
}

void segmentBox(Layout& l, BoxKind kind, int system, int glyph, int owner,
                float x1, float y1, float x2, float y2, float width) {
    const float h = .5f * width;
    box(l, kind, system, glyph, owner, std::min(x1, x2) - h, std::min(y1, y2) - h,
        std::max(x1, x2) + h, std::max(y1, y2) + h);
}

// Curved markings are checked along their path rather than by their full bounding box.
void curveBoxes(Layout& l, BoxKind kind, int system, int glyph, int owner,
                float x1, float y1, float c1x, float c1y, float c2x, float c2y,
                float x2, float y2, float width) {
    float px = x1, py = y1;
    for (int i = 1; i <= 10; ++i) {
        const float t = i / 10.f, u = 1.f - t;
        const float x = u * u * u * x1 + 3.f * u * u * t * c1x + 3.f * u * t * t * c2x + t * t * t * x2;
        const float y = u * u * u * y1 + 3.f * u * u * t * c1y + 3.f * u * t * t * c2y + t * t * t * y2;
        segmentBox(l, kind, system, glyph, owner, px, py, x, y, width);
        px = x; py = y;
    }
}

bool overlaps(const Box& a, const Box& b, float tolerance) {
    return a.system == b.system && a.left + tolerance < b.right && b.left + tolerance < a.right &&
           a.top + tolerance < b.bottom && b.top + tolerance < a.bottom;
}

float candidateSpatium(const Layout& l, int split, float low, float high) {
    const int total = l.systems[0].end;
    const int count = split > 0 ? 2 : 1;
    const float rowHeight = (l.height - 51.f - (count - 1) * 3.f) / count;
    const float available = l.width - 58.f;
    const int longest = count == 1 ? total : std::max(split, total - split);
    const double pixelsPerTick = double(available) / longest;
    std::vector<float> gaps;
    int previous = -1;
    for (std::size_t i = 0; i < l.glyphs.size(); ++i) {
        // Tie continuations come from spelling, not from the motive, so they do not set the spacing.
        if (i > 0 && l.glyphs[i - 1].tied)
            continue;
        const int a = previous, b = l.glyphs[i].onset;
        const int previousIndex = previous >= 0 ? l.glyphs[previous].index : 0;
        previous = int(i);
        if (a < 0) continue;
        const int ta = l.glyphs[a].onset;
        if (b <= ta || (count == 2 && ta < split && b >= split))
            continue;
        // Neighbours a step or less apart, or with ledger lines, need a full notehead of
        // clearance; wider intervals may sit closer without their heads touching.
        auto ledgered = [](const Glyph& g) { return !g.rest && (g.index <= -2 || g.index >= 10); };
        const bool conflict = std::abs(l.glyphs[i].index - previousIndex) <= 1 ||
                              l.glyphs[i].rest || l.glyphs[a].rest ||
                              ledgered(l.glyphs[i]) || ledgered(l.glyphs[a]);
        gaps.push_back(float((b - ta) * pixelsPerTick) / (conflict ? 1.7f : 1.15f));
    }
    float horizontal = available / 1.7f;
    if (!gaps.empty()) {
        std::sort(gaps.begin(), gaps.end());
        // A few exceptionally short durations are reported as crowded instead of shrinking
        // every symbol in the motive; time remains strictly proportional.
        const std::size_t index = gaps.size() < 3 ? 0 : std::max<std::size_t>(1, gaps.size() / 16);
        horizontal = gaps[index];
    }
    const float vertical = rowHeight / (4.f * (high - low + 2.8f));
    return std::max(.01f, std::min(13.75f, std::min(vertical, horizontal)));
}

bool gestureBoundary(const Score& s, int event) {
    for (int i = 0; i < s.plan.groups && i < kMaxEvents; ++i)
        if (s.plan.gestures[i].first == event)
            return true;
    return false;
}

int beatGroup(const Score& s, int beat) {
    if (s.plan.rhythm.character == RhythmCharacter::Additive) {
        int pos = beat % 7, base = beat - pos;
        switch (s.plan.rhythm.hierarchy) {
        case MetricHierarchy::Additive223: return base + (pos < 2 ? 0 : pos < 4 ? 2 : 4);
        case MetricHierarchy::Additive232: return base + (pos < 2 ? 0 : pos < 5 ? 2 : 5);
        case MetricHierarchy::Additive322: return base + (pos < 3 ? 0 : pos < 5 ? 3 : 5);
        case MetricHierarchy::Additive34: return base + (pos < 3 ? 0 : 3);
        case MetricHierarchy::Additive43: return base + (pos < 4 ? 0 : 4);
        default: break;
        }
    }
    return beat;
}

int rootTuplet(const Layout& l, int tuplet) {
    while (tuplet >= 0 && l.tupletGroups[tuplet].parent >= 0)
        tuplet = l.tupletGroups[tuplet].parent;
    return tuplet;
}

void drawClef(Layout& l, const System& sys) {
    const float h = sys.height, sp = l.metrics.spatium;
    const float x = 22.f, center = sys.bottom - .5f * h;
    const float top = center - .75f * h;
    line(l, x, top - .22f * sp, x, top + 1.5f * h + .22f * sp, .09f * sp);
    for (int i = 0; i < 3; ++i) {
        float a = top + .5f * h * i, b = a + .5f * h;
        float wide = .29f * h;
        curve(l, x, a, x - wide, a + .3f * (b - a),
              x - wide, b - .3f * (b - a), x, b, (i == 1 ? .18f : .09f) * sp);
        curve(l, x, a, x + wide, a + .3f * (b - a),
              x + wide, b - .3f * (b - a), x, b, (i == 1 ? .09f : .18f) * sp);
    }
    for (int i = 0; i < 4; ++i)
        ellipse(l, x, top + .5f * h * i, .15f * sp, .15f * sp, 0.f, true);
}

void drawArc(Layout& l, BoxKind kind, int system, int glyph, int owner,
             float x1, float y1, float x2, float y2, float depth, float width) {
    float dx = x2 - x1;
    curve(l, x1, y1, x1 + dx * .28f, y1 + depth, x2 - dx * .28f, y2 + depth, x2, y2, width);
    curveBoxes(l, kind, system, glyph, owner, x1, y1, x1 + dx * .28f, y1 + depth,
               x2 - dx * .28f, y2 + depth, x2, y2, width);
}

float beamY(const Beam& beam, const std::vector<Glyph>& glyphs, float x) {
    float x1 = glyphs[beam.first].x, x2 = glyphs[beam.last].x;
    return beam.y1 + (beam.y2 - beam.y1) * (x - x1) / (x2 - x1);
}

bool beamable(const Glyph& g) {
    return !g.rest && !g.proportional && g.rhythm.flags > 0;
}

void positionBeams(Layout& l, const Score& s) {
    float sp = l.metrics.spatium;
    for (int first = 0; first < int(l.glyphs.size());) {
        const auto& start = l.glyphs[first];
        if (!beamable(start)) {
            ++first;
            continue;
        }
        int last = first;
        while (last + 1 < int(l.glyphs.size())) {
            const auto& a = l.glyphs[last];
            const auto& b = l.glyphs[last + 1];
            if (!beamable(b) || a.system != b.system ||
                a.onset + a.rhythm.ticks != b.onset || a.beamGroup != b.beamGroup ||
                s.events[a.event].group != s.events[b.event].group)
                break;
            ++last;
        }
        if (last == first) {
            ++first;
            continue;
        }
        float middle = float(notation::staffY(4, l.systems[start.system].bottom,
                                              l.systems[start.system].height));
        float minY = l.glyphs[first].y, maxY = minY, sum = 0.f;
        for (int i = first; i <= last; ++i) {
            minY = std::min(minY, l.glyphs[i].y);
            maxY = std::max(maxY, l.glyphs[i].y);
            sum += l.glyphs[i].y - middle;
        }
        bool up = maxY - middle > middle - minY + .01f * sp ? true :
                  middle - minY > maxY - middle + .01f * sp ? false : sum > 0.f;
        float x1 = l.glyphs[first].x, x2 = l.glyphs[last].x;
        float dy = std::max(-sp, std::min(sp, (l.glyphs[last].y - l.glyphs[first].y) * .35f));
        dy = std::max(-.18f * (x2 - x1), std::min(.18f * (x2 - x1), dy));
        float base = up ? std::numeric_limits<float>::max() : -std::numeric_limits<float>::max();
        for (int i = first; i <= last; ++i) {
            float offset = x2 > x1 ? dy * (l.glyphs[i].x - x1) / (x2 - x1) : 0.f;
            float desired = l.glyphs[i].y + (up ? -1.f : 1.f) *
                (l.metrics.stemLength() + std::max(0, l.glyphs[i].rhythm.flags - 2) * .4f * sp);
            base = up ? std::min(base, desired - offset) : std::max(base, desired - offset);
        }
        if (x2 <= x1) dy = 0.f;
        Beam beam;
        beam.first = first; beam.last = last; beam.y1 = base; beam.y2 = base + dy; beam.up = up;
        l.beams.push_back(beam);
        for (int i = first; i <= last; ++i) {
            l.glyphs[i].up = up;
            l.glyphs[i].beamed = true;
            l.glyphs[i].stemEnd = x2 > x1 ? beamY(beam, l.glyphs, l.glyphs[i].x) : base;
        }
        first = last + 1;
    }
}

// Secondary beams break between the equal parts of a tuplet whose parts hold several symbols,
// so three duplets read differently from a sextuplet.
bool secondaryBreak(const Layout& l, int i) {
    const auto& a = l.glyphs[i];
    const auto& b = l.glyphs[i + 1];
    if (a.tuplet < 0 || a.tuplet != b.tuplet) return false;
    const auto& t = l.tupletGroups[a.tuplet];
    const std::int64_t span = std::int64_t(t.end - t.begin);
    const std::int64_t offset = std::int64_t(b.onset - t.begin) * t.actual;
    return offset % span == 0 && span / t.actual > std::max(a.rhythm.ticks, b.rhythm.ticks);
}

void drawBeams(Layout& l) {
    float sp = l.metrics.spatium;
    for (int index = 0; index < int(l.beams.size()); ++index) {
        const auto& beam = l.beams[index];
        int levels = 0;
        for (int i = beam.first; i <= beam.last; ++i)
            levels = std::max(levels, l.glyphs[i].rhythm.flags);
        const int system = l.glyphs[beam.first].system;
        float side = beam.up ? 1.f : -1.f;
        float stemOffset = (beam.up ? .5f : -.5f) * l.metrics.headWidth();
        auto connected = [&](int i, int level) {
            return i >= beam.first && i < beam.last && l.glyphs[i].rhythm.flags > level &&
                   l.glyphs[i + 1].rhythm.flags > level && !(level > 0 && secondaryBreak(l, i));
        };
        auto segment = [&](float x1, float x2, int level) {
            const float y1 = beamY(beam, l.glyphs, x1) + side * level * l.metrics.beamStep();
            const float y2 = beamY(beam, l.glyphs, x2) + side * level * l.metrics.beamStep();
            line(l, x1 + stemOffset, y1, x2 + stemOffset, y2, l.metrics.beamWidth());
            segmentBox(l, BoxKind::Beam, system, -1, index, x1 + stemOffset, y1,
                       x2 + stemOffset, y2, l.metrics.beamWidth());
        };
        for (int level = 0; level < levels; ++level) {
            for (int i = beam.first; i < beam.last; ++i)
                if (connected(i, level))
                    segment(l.glyphs[i].x, l.glyphs[i + 1].x, level);
            for (int i = beam.first; i <= beam.last; ++i) {
                if (l.glyphs[i].rhythm.flags <= level || connected(i - 1, level) || connected(i, level))
                    continue;
                bool leftOk = i > beam.first && !(level > 0 && secondaryBreak(l, i - 1));
                bool rightOk = i < beam.last && !(level > 0 && secondaryBreak(l, i));
                int neighbor = leftOk && rightOk ?
                    (l.glyphs[i].x - l.glyphs[i - 1].x < l.glyphs[i + 1].x - l.glyphs[i].x ? i - 1 : i + 1) :
                    rightOk ? i + 1 : leftOk ? i - 1 : (i < beam.last ? i + 1 : i - 1);
                float dx = l.glyphs[neighbor].x - l.glyphs[i].x;
                float hook = std::min(.8f * sp, std::abs(dx) * .45f) * (dx < 0.f ? -1.f : 1.f);
                segment(l.glyphs[i].x, l.glyphs[i].x + hook, level);
            }
        }
    }
}

// Returns the rest's bounds when displaced by `steps` staff lines (positive is lower); draws it
// only when `draw` is set.
Box drawRest(Layout& l, int i, int steps, bool draw) {
    const auto& g = l.glyphs[i];
    const auto& sys = l.systems[g.system];
    const float sp = l.metrics.spatium;
    auto staff = [&](int index) { return float(notation::staffY(index - 2 * steps, sys.bottom, sys.height)); };
    Box bounds;
    bounds.kind = BoxKind::Rest; bounds.system = g.system; bounds.glyph = i;
    if (g.proportional) {
        const float y = .5f * (staff(4) + staff(6));
        float end = l.xAt(double(g.onset + g.rhythm.ticks) / l.resolution, g.system) - .15f * sp;
        if (i + 1 < int(l.glyphs.size()) && l.glyphs[i + 1].system == g.system)
            end = std::min(end, l.glyphs[i + 1].x - .5f * l.metrics.headWidth() - .35f * sp);
        const float x2 = std::max(g.x + .3f * sp, end);
        if (draw) {
            line(l, g.x, y, x2, y, .35f * sp);
            line(l, g.x, y - .45f * sp, g.x, y + .45f * sp, .10f * sp);
            line(l, x2, y - .45f * sp, x2, y + .45f * sp, .10f * sp);
        }
        bounds.left = g.x; bounds.top = y - .45f * sp; bounds.right = x2; bounds.bottom = y + .45f * sp;
        return bounds;
    }
    const float gy = staff(g.index);
    float top = gy - 1.2f * sp, bottom = gy + 1.2f * sp, left = g.x - .55f * sp, right = g.x + .55f * sp;
    if (g.rhythm.hollow) {
        const int staffLine = g.rhythm.whole ? 6 : 4;
        const float baseline = staff(staffLine);
        const float y = baseline + (g.rhythm.whole ? .225f : -.225f) * sp;
        if (draw) line(l, g.x - .55f * sp, y, g.x + .55f * sp, y, .45f * sp);
        top = y - .25f * sp; bottom = y + .25f * sp;
    }
    else if (!g.rhythm.flags) {
        if (draw) {
            line(l, g.x - .2f * sp, gy - 1.15f * sp, g.x + .35f * sp, gy - .48f * sp, .18f * sp);
            line(l, g.x + .35f * sp, gy - .48f * sp, g.x - .32f * sp, gy + .2f * sp, .18f * sp);
            line(l, g.x - .32f * sp, gy + .2f * sp, g.x + .3f * sp, gy + .65f * sp, .18f * sp);
            curve(l, g.x + .3f * sp, gy + .65f * sp, g.x - .35f * sp, gy + .4f * sp,
                  g.x - .55f * sp, gy + 1.2f * sp, g.x, gy + 1.1f * sp, .18f * sp);
        }
    }
    else {
        if (draw) {
            line(l, g.x + .32f * sp, gy - sp, g.x - .32f * sp,
                 gy + (1.f + .35f * (g.rhythm.flags - 1)) * sp, .16f * sp);
            for (int flag = 0; flag < g.rhythm.flags; ++flag) {
                float y = gy - (.75f - .55f * flag) * sp;
                ellipse(l, g.x - .25f * sp, y, .24f * sp, .20f * sp, 0.f, true);
                curve(l, g.x - .25f * sp, y, g.x - .15f * sp, y + .42f * sp,
                      g.x + .2f * sp, y + .4f * sp, g.x + .22f * sp, y + .24f * sp, .13f * sp);
            }
        }
        bottom = gy + (1.f + .35f * (g.rhythm.flags - 1)) * sp;
    }
    if (g.rhythm.dots) {
        for (int dot = 0; draw && dot < g.rhythm.dots; ++dot)
            ellipse(l, g.x + (.95f + .45f * dot) * sp, gy - .15f * sp, .15f * sp, .15f * sp, 0.f, true);
        right = g.x + (1.1f + .45f * (g.rhythm.dots - 1)) * sp;
    }
    bounds.left = left; bounds.top = top; bounds.right = right; bounds.bottom = bottom;
    return bounds;
}

// Rests are displaced by whole staff spaces, away from neighbouring stems, beams and noteheads.
void drawRests(Layout& l) {
    const float sp = l.metrics.spatium;
    auto blocker = [&](const Box& b) -> const Box* {
        for (const auto& o : l.boxes) {
            if (o.glyph == b.glyph) continue;
            if (o.kind != BoxKind::Stem && o.kind != BoxKind::Beam && o.kind != BoxKind::Head &&
                o.kind != BoxKind::Flag && o.kind != BoxKind::Ledger && o.kind != BoxKind::Tie &&
                o.kind != BoxKind::Rest)
                continue;
            if (overlaps(b, o, .04f * sp)) return &o;
        }
        return nullptr;
    };
    for (int i = 0; i < int(l.glyphs.size()); ++i) {
        if (!l.glyphs[i].rest) continue;
        const auto& sys = l.systems[l.glyphs[i].system];
        int chosen = 0;
        const Box start = drawRest(l, i, 0, false);
        if (const Box* hit = blocker(start)) {
            const int direction = hit->top + hit->bottom < start.top + start.bottom ? 1 : -1;
            const int steps[] = {1, 2, 3, -1, -2, -3};
            for (int step : steps) {
                const Box b = drawRest(l, i, direction * step, false);
                if (b.top >= sys.rowTop && b.bottom <= sys.rowBottom && !blocker(b)) {
                    chosen = direction * step;
                    break;
                }
            }
        }
        l.boxes.push_back(drawRest(l, i, chosen, true));
        auto& g = l.glyphs[i];
        g.index -= 2 * chosen;
        g.y = float(notation::staffY(g.index, sys.bottom, sys.height));
    }
}

// Ledger lines are shortened rather than reaching into neighbouring symbols.
void drawLedgers(Layout& l) {
    const float sp = l.metrics.spatium, half = .5f * l.metrics.ledgerWidth();
    const float minimum = .5f * l.metrics.headWidth() + .12f * sp;
    for (int i = 0; i < int(l.glyphs.size()); ++i) {
        const auto& g = l.glyphs[i];
        if (g.rest) continue;
        const auto& sys = l.systems[g.system];
        auto ledger = [&](int n) {
            const float y = float(notation::staffY(n, sys.bottom, sys.height));
            float left = g.x - half, right = g.x + half;
            for (const auto& o : l.boxes) {
                if (o.system != g.system || o.glyph < 0 || o.glyph == i) continue;
                if (o.kind != BoxKind::Head && o.kind != BoxKind::Flag && o.kind != BoxKind::Stem &&
                    o.kind != BoxKind::Ledger)
                    continue;
                if (o.top > y + .3f * sp || o.bottom < y - .3f * sp) continue;
                const float centre = .5f * (o.left + o.right);
                if (centre < g.x) left = std::max(left, o.right + .15f * sp);
                else if (centre > g.x) right = std::min(right, o.left - .15f * sp);
            }
            left = std::min(left, g.x - minimum);
            right = std::max(right, g.x + minimum);
            line(l, left, y, right, y, .11f * sp);
            box(l, BoxKind::Ledger, g.system, i, -1, left, y - .06f * sp, right, y + .06f * sp);
        };
        for (int n = -2; n >= g.index; n -= 2) ledger(n);
        for (int n = 10; n <= g.index; n += 2) ledger(n);
    }
}

void drawGlyphs(Layout& l) {
    float sp = l.metrics.spatium;
    for (int i = 0; i < int(l.glyphs.size()); ++i) {
        const auto& g = l.glyphs[i];
        const auto& sys = l.systems[g.system];
        // Rests and ledger lines are placed once all stems, flags and beams are known.
        if (g.rest)
            continue;
        ellipse(l, g.x, g.y, .5f * l.metrics.headWidth(), .5f * l.metrics.headHeight(),
                .12f * sp, !g.rhythm.hollow, i);
        box(l, BoxKind::Head, g.system, i, -1, g.x - .5f * l.metrics.headWidth(),
            g.y - .5f * l.metrics.headHeight(), g.x + .5f * l.metrics.headWidth(),
            g.y + .5f * l.metrics.headHeight());
        if (!g.rhythm.whole) {
            float side = g.up ? 1.f : -1.f;
            float x = g.x + side * .5f * l.metrics.headWidth();
            line(l, x, g.y, x, g.stemEnd, l.metrics.stemWidth());
            segmentBox(l, BoxKind::Stem, g.system, i, -1, x, g.y, x, g.stemEnd, l.metrics.stemWidth());
            for (int f = 0; !g.beamed && f < g.rhythm.flags; ++f) {
                float y = g.stemEnd + side * f * l.metrics.beamStep();
                curve(l, x, y, x + .95f * sp, y + side * .25f * sp,
                      x + 1.05f * sp, y + side * .95f * sp, x + .3f * sp, y + side * 1.35f * sp, .13f * sp);
                curveBoxes(l, BoxKind::Flag, g.system, i, -1, x, y, x + .95f * sp, y + side * .25f * sp,
                           x + 1.05f * sp, y + side * .95f * sp, x + .3f * sp, y + side * 1.35f * sp, .13f * sp);
            }
        }
        if (g.proportional) {
            // Exact proportional duration: no conventional symbol represents this length.
            const float end = l.xAt(double(g.onset + g.rhythm.ticks) / l.resolution, g.system);
            const float x1 = g.x + .5f * l.metrics.headWidth(), x2 = end - .3f * sp;
            if (x2 > x1 + .2f * sp) {
                line(l, x1, g.y, x2, g.y, .16f * sp);
                line(l, x2, g.y - .35f * sp, x2, g.y + .35f * sp, .10f * sp);
            }
        }
        for (int dot = 0; dot < g.rhythm.dots; ++dot)
            ellipse(l, g.x + (.95f + .45f * dot) * sp, g.y - .15f * sp, .15f * sp, .15f * sp, 0.f, true);
        if (g.tied && i + 1 < int(l.glyphs.size())) {
            const auto& next = l.glyphs[i + 1];
            float side = g.up ? 1.f : -1.f;
            float y = g.y + side * .65f * sp;
            if (g.system == next.system) {
                drawArc(l, BoxKind::Tie, g.system, i, i, g.x + .35f * sp, y, next.x - .35f * sp, y,
                        side * .65f * sp, .10f * sp);
            }
            else {
                drawArc(l, BoxKind::Tie, g.system, i, i, g.x + .35f * sp, y, sys.right, y,
                        side * .65f * sp, .10f * sp);
                float ny = next.y + side * .65f * sp;
                drawArc(l, BoxKind::Tie, next.system, i + 1, i, l.musicStart - 1.15f * sp, ny,
                        next.x - .35f * sp, ny, side * .65f * sp, .10f * sp);
                ++l.continuations;
            }
            ++l.ties;
        }
    }
    drawBeams(l);
    drawLedgers(l);
    drawRests(l);
}

void drawTuplets(Layout& l) {
    const float sp = l.metrics.spatium;
    const int count = int(l.tupletGroups.size());
    std::vector<int> height(count, 0), side(count, 0);
    for (int t = count - 1; t >= 0; --t)
        if (l.tupletGroups[t].parent >= 0)
            height[l.tupletGroups[t].parent] = std::max(height[l.tupletGroups[t].parent], height[t] + 1);
    for (int t = 0; t < count; ++t) {
        auto& tu = l.tupletGroups[t];
        if (tu.firstGlyph < 0) continue;
        if (tu.parent >= 0 && side[tu.parent]) side[t] = side[tu.parent];
        else {
            int votes = 0;
            for (int i = tu.firstGlyph; i <= tu.lastGlyph; ++i)
                if (!l.glyphs[i].rest) votes += l.glyphs[i].up ? 1 : -1;
            side[t] = votes >= 0 ? -1 : 1;
        }
        const bool above = side[t] < 0;
        const auto& sys = l.systems[tu.system];
        float y = above ? std::numeric_limits<float>::max() : -std::numeric_limits<float>::max();
        for (int i = tu.firstGlyph; i <= tu.lastGlyph; ++i) {
            const auto& g = l.glyphs[i];
            float extent = g.y + (above ? -1.2f : 1.2f) * sp;
            if (!g.rest && !g.rhythm.whole && g.up == above)
                extent = g.stemEnd + (above ? -.2f : .2f) * sp;
            y = above ? std::min(y, extent) : std::max(y, extent);
        }
        for (const auto& mark : l.marks)
            if (mark.glyph >= tu.firstGlyph && mark.glyph <= tu.lastGlyph)
                y = above ? std::min(y, mark.y - .5f * sp) : std::max(y, mark.y + .5f * sp);
        y += (above ? -1.f : 1.f) * (1.1f + 1.3f * height[t]) * sp;
        y = std::max(sys.rowTop + .8f * sp, std::min(sys.rowBottom - .8f * sp, y));
        const auto& first = l.glyphs[tu.firstGlyph];
        const auto& last = l.glyphs[tu.lastGlyph];
        tu.x1 = first.x - .5f * l.metrics.headWidth();
        tu.x2 = last.proportional || last.rest ?
            l.xAt(double(last.onset + last.rhythm.ticks) / l.resolution, tu.system) - .3f * sp :
            last.x + .5f * l.metrics.headWidth();
        tu.x2 = std::max(tu.x2, tu.x1 + sp);
        tu.y = y;
        bool covered = false;
        for (const auto& beam : l.beams)
            covered |= beam.first == tu.firstGlyph && beam.last == tu.lastGlyph;
        tu.bracket = !covered;
        char label[16];
        if (tu.ratio) std::snprintf(label, sizeof(label), "%d:%d", tu.actual, tu.normal);
        else std::snprintf(label, sizeof(label), "%d", tu.actual);
        const std::string value = label;
        const float size = 1.2f * sp, middle = .5f * (tu.x1 + tu.x2);
        const float half = size * .35f * value.size();
        text(l, middle, y, size, value);
        box(l, BoxKind::Tuplet, tu.system, -1, t, middle - half, y - .6f * size, middle + half, y + .6f * size);
        if (tu.bracket) {
            const float hook = (above ? 1.f : -1.f) * .5f * sp, gap = half + .25f * sp;
            line(l, tu.x1, y, middle - gap, y, .10f * sp);
            line(l, middle + gap, y, tu.x2, y, .10f * sp);
            line(l, tu.x1, y, tu.x1, y + hook, .10f * sp);
            line(l, tu.x2, y, tu.x2, y + hook, .10f * sp);
            box(l, BoxKind::Tuplet, tu.system, -1, t, tu.x1, y - .05f * sp, tu.x2, y + .05f * sp);
            box(l, BoxKind::Tuplet, tu.system, -1, t, tu.x1 - .05f * sp, y, tu.x1 + .05f * sp, y + hook);
            box(l, BoxKind::Tuplet, tu.system, -1, t, tu.x2 - .05f * sp, y, tu.x2 + .05f * sp, y + hook);
        }
        ++l.tuplets;
    }
}

int firstGlyph(const Layout& l, int event) {
    for (int i = 0; i < int(l.glyphs.size()); ++i)
        if (l.glyphs[i].event == event && !l.glyphs[i].rest)
            return i;
    return -1;
}

void addMark(Layout& l, int glyph, MarkKind kind, int level) {
    const auto& g = l.glyphs[glyph];
    const auto& sys = l.systems[g.system];
    float sp = l.metrics.spatium, side = g.up ? 1.f : -1.f;
    float y = g.y + side * (1.05f + level * 1.05f) * sp;
    for (int attempt = 0; attempt < 16; ++attempt) {
        bool collision = false;
        int lowestLine = std::min(-2, g.index - 2);
        if (lowestLine % 2) --lowestLine;
        for (int n = lowestLine; n <= std::max(10, g.index + 2); n += 2) {
            float ly = float(notation::staffY(n, sys.bottom, sys.height));
            if (std::abs(y - ly) < .24f * sp)
                collision = true;
        }
        for (const auto& other : l.glyphs)
            if (other.system == g.system && std::abs(other.x - g.x) < 1.15f * sp &&
                std::abs(other.y - y) < .70f * sp)
                collision = true;
        for (const auto& other : l.marks)
            if (l.glyphs[other.glyph].system == g.system &&
                std::abs(other.x - g.x) < 1.3f * sp && std::abs(other.y - y) < .8f * sp)
                collision = true;
        if (!collision)
            break;
        y += side * .35f * sp;
    }
    Mark mark;
    mark.kind = kind; mark.glyph = glyph; mark.x = g.x; mark.y = y;
    l.marks.push_back(mark);
    const int owner = int(l.marks.size()) - 1;
    float halfWidth = .5f * sp, halfHeight = .2f * sp;
    if (kind == MarkKind::Staccato || kind == MarkKind::Portato) {
        ellipse(l, g.x, y + (kind == MarkKind::Portato ? side * .20f * sp : 0.f),
                .15f * sp, .15f * sp, 0.f, true);
        if (kind == MarkKind::Portato)
            line(l, g.x - .45f * sp, y - side * .25f * sp, g.x + .45f * sp, y - side * .25f * sp, .12f * sp);
        else halfWidth = .2f * sp;
        halfHeight = .4f * sp;
    }
    else if (kind == MarkKind::Tenuto)
        line(l, g.x - .5f * sp, y, g.x + .5f * sp, y, .12f * sp);
    else if (kind == MarkKind::Accent) {
        line(l, g.x - .6f * sp, y - .30f * sp, g.x + .6f * sp, y, .12f * sp);
        line(l, g.x + .6f * sp, y, g.x - .6f * sp, y + .30f * sp, .12f * sp);
        halfWidth = .65f * sp; halfHeight = .35f * sp;
    }
    else {
        line(l, g.x - .4f * sp, y - side * .4f * sp, g.x, y + side * .4f * sp, .12f * sp);
        line(l, g.x, y + side * .4f * sp, g.x + .4f * sp, y - side * .4f * sp, .12f * sp);
        halfWidth = .45f * sp; halfHeight = .45f * sp;
    }
    box(l, BoxKind::Mark, g.system, glyph, owner, g.x - halfWidth, y - halfHeight,
        g.x + halfWidth, y + halfHeight);
}

void drawMarks(Layout& l, const Score& score) {
    bool performance = validPerformance(score);
    bool expression = validExpression(score);
    for (int event = 0; event < score.count; ++event) {
        int glyph = firstGlyph(l, event);
        if (glyph < 0) continue;
        int level = 0;
        if (performance) {
            auto a = score.interpretation.events[event].articulation;
            if (a == Articulation::Staccato || a == Articulation::Portato) {
                addMark(l, glyph, a == Articulation::Staccato ? MarkKind::Staccato : MarkKind::Portato, 0);
                level = 1;
            }
        }
        if (!expression)
            continue;
        const auto& accent = score.expression.accents[event];
        auto value = evaluateExpression(score.expression, accent.center, 120.);
        double strength = score.expression.accentDepth * value.accent;
        bool revised = score.expression.accentDepth > kAccentDepth;
        bool r3 = score.expression.accentDepth > kExpressiveAccentDepth;
        if (r3 ? accent.emphasis == Emphasis::Marcato :
            (accent.amplitude > 0. && strength > (revised ? .85 : .165) &&
             (revised || accent.importance > .45))) {
            addMark(l, glyph, MarkKind::Marcato, level);
        }
        else if (r3 ? (accent.emphasis == Emphasis::Accent || accent.emphasis == Emphasis::Strong) :
                 (accent.amplitude > 0. && strength > (revised ? .30 : .075))) {
            addMark(l, glyph, MarkKind::Accent, level);
        }
        else if (!level) {
            int group = score.events[event].group;
            if (group >= 0 && group < score.expression.groups &&
                score.expression.gestures[group].shape == ExpressionShape::Sustained &&
                score.events[event].span >= 1. && value.gesture >= .1 &&
                accent.amplitude >= 0. && std::abs(strength) <= .03)
                addMark(l, glyph, MarkKind::Tenuto, 0);
        }
    }
}

void drawSlurPart(Layout& l, int system, int firstEvent, int lastEvent,
                  float x1, float y1, float x2, float y2, float side) {
    if (x2 <= x1) {
        ++l.redundant;
        return;
    }
    float sp = l.metrics.spatium;
    const auto& sys = l.systems[system];
    float depth = std::min(1.6f * sp, .12f * (x2 - x1) + .5f * sp);
    float edge = side > 0.f ? sys.rowBottom - 1.7f * sp : sys.rowTop + 1.2f * sp;
    y1 = side > 0.f ? std::min(y1, edge) : std::max(y1, edge);
    y2 = side > 0.f ? std::min(y2, edge) : std::max(y2, edge);
    float control = side > 0.f ? std::max(y1, y2) + depth : std::min(y1, y2) - depth;
    for (const auto& glyph : l.glyphs) {
        if (glyph.system != system || glyph.x <= x1 || glyph.x >= x2) continue;
        float extent = glyph.y + side * 1.3f * sp;
        // Stems and flags on the slur side are cleared as well as noteheads.
        if (!glyph.rest && !glyph.rhythm.whole && (glyph.up == (side < 0.f)))
            extent = glyph.stemEnd + side * (glyph.beamed ? .9f : 1.6f) * sp;
        control = side > 0.f ? std::max(control, extent) : std::min(control, extent);
    }
    for (const auto& mark : l.marks)
        if (l.glyphs[mark.glyph].system == system && mark.x > x1 && mark.x < x2)
            control = side > 0.f ? std::max(control, mark.y + .9f * sp) :
                                   std::min(control, mark.y - .9f * sp);
    control = side > 0.f ? std::min(control, edge) : std::max(control, edge);
    // Raise the curve until its path clears marks and the symbols of enclosed notes.
    auto blocked = [&](float c) {
        const float dx = x2 - x1;
        float px = x1, py = y1;
        for (int k = 1; k <= 10; ++k) {
            const float t = k / 10.f, u = 1.f - t;
            const float x = u * u * u * x1 + 3.f * u * u * t * (x1 + .28f * dx) +
                            3.f * u * t * t * (x2 - .28f * dx) + t * t * t * x2;
            const float y = u * u * u * y1 + 3.f * (u * u * t + u * t * t) * c + t * t * t * y2;
            Box segment;
            segment.system = system;
            segment.left = std::min(px, x) - .06f * sp; segment.right = std::max(px, x) + .06f * sp;
            segment.top = std::min(py, y) - .06f * sp; segment.bottom = std::max(py, y) + .06f * sp;
            for (const auto& o : l.boxes) {
                const bool inner = o.glyph >= 0 && l.glyphs[o.glyph].x > x1 + 1e-3f &&
                                   l.glyphs[o.glyph].x < x2 - 1e-3f;
                const bool obstacle = o.kind == BoxKind::Mark ||
                    (inner && (o.kind == BoxKind::Head || o.kind == BoxKind::Stem || o.kind == BoxKind::Flag));
                if (obstacle && overlaps(segment, o, .04f * sp)) return true;
            }
            px = x; py = y;
        }
        return false;
    };
    for (int attempt = 0; attempt < 10 && blocked(control); ++attempt) {
        float next = control + side * .35f * sp;
        next = side > 0.f ? std::min(next, edge) : std::max(next, edge);
        if (next == control) break;
        control = next;
    }
    Slur slur;
    slur.system = system; slur.firstEvent = firstEvent; slur.lastEvent = lastEvent;
    slur.x1 = x1; slur.y1 = y1; slur.x2 = x2; slur.y2 = y2;
    l.slurs.push_back(slur);
    float dx = x2 - x1;
    curve(l, x1, y1, x1 + .28f * dx, control, x2 - .28f * dx, control, x2, y2, .12f * sp);
    curveBoxes(l, BoxKind::Slur, system, -1, int(l.slurs.size()) - 1, x1, y1, x1 + .28f * dx, control,
               x2 - .28f * dx, control, x2, y2, .12f * sp);
}

float slurEnd(const Layout& l, int index, float side) {
    const float sp = l.metrics.spatium;
    const auto& g = l.glyphs[index];
    float y = !g.rhythm.whole && g.up == (side < 0.f) ? g.stemEnd + side * .6f * sp : g.y + side * 1.5f * sp;
    // Slurs end outside the articulation marks of their first and last notes.
    for (const auto& b : l.boxes)
        if (b.kind == BoxKind::Mark && b.glyph == index)
            y = side > 0.f ? std::max(y, b.bottom + .35f * sp) : std::min(y, b.top - .35f * sp);
    return y;
}

void drawSlurs(Layout& l, const Score& score) {
    if (!validPerformance(score))
        return;
    float sp = l.metrics.spatium;
    for (int group = 0; group < score.plan.groups; ++group) {
        int first = score.plan.gestures[group].first;
        int end = std::min(score.count, first + score.plan.gestures[group].size);
        while (first + 1 < end) {
            int last = first;
            while (last + 1 < end &&
                   (!score.written.count ||
                    score.written.attackToWritten[last] + 1 == score.written.attackToWritten[last + 1]) &&
                   score.interpretation.events[last].articulation == Articulation::Legato)
                ++last;
            if (last > first && firstGlyph(l, first) >= 0 && firstGlyph(l, last) >= 0) {
                const int ia = firstGlyph(l, first), ib = firstGlyph(l, last);
                const auto& a = l.glyphs[ia];
                const auto& b = l.glyphs[ib];
                int votes = 0;
                for (int e = first; e <= last; ++e)
                    votes += l.glyphs[firstGlyph(l, e)].up ? 1 : -1;
                float side = votes >= 0 ? 1.f : -1.f;
                float y1 = slurEnd(l, ia, side), y2 = slurEnd(l, ib, side);
                if (a.system == b.system)
                    drawSlurPart(l, a.system, first, last, a.x, y1, b.x, y2, side);
                else {
                    drawSlurPart(l, a.system, first, last, a.x, y1, l.systems[a.system].right, y1, side);
                    drawSlurPart(l, b.system, first, last, l.musicStart - .7f * sp, y2, b.x, y2, side);
                    ++l.continuations;
                }
            }
            first = last + 1;
        }
    }
}

void drawHairpins(Layout& l, const Score& score) {
    if (!validExpression(score))
        return;
    const auto& e = score.expression;
    std::vector<double> times;
    for (int i = 0; i < e.motiveCount; ++i) times.push_back(e.motive[i].beat);
    for (int i = 0; i < e.gestureCount; ++i) times.push_back(e.gesture[i].beat);
    for (int i = 0; i < e.accentCount; ++i) {
        const auto& a = e.accents[i];
        if (a.amplitude < -.3f) {
            times.push_back(std::max(0., double(a.center - a.attack)));
            times.push_back(a.center);
            times.push_back(std::min(score.length, double(a.center + a.release)));
        }
    }
    std::sort(times.begin(), times.end());
    times.erase(std::unique(times.begin(), times.end()), times.end());
    if (times.size() < 2)
        return;
    std::vector<double> values;
    for (double t : times)
        values.push_back(evaluateExpression(e, t, 120.).voltage - kDynamicsCenter);
    std::vector<int> retained{0, int(times.size()) - 1};
    bool remaining = false;
    while (true) {
        double error = .035;
        int best = -1;
        for (std::size_t part = 1; part < retained.size(); ++part) {
            int first = retained[part - 1], last = retained[part];
            for (int i = first + 1; i < last; ++i) {
                double f = (times[i] - times[first]) / (times[last] - times[first]);
                double delta = std::abs(values[i] - (values[first] + f * (values[last] - values[first])));
                if (delta > error) { error = delta; best = i; }
            }
        }
        if (best < 0) break;
        if (retained.size() >= 6) {
            remaining = true;
            break;
        }
        retained.push_back(best);
        std::sort(retained.begin(), retained.end());
    }
    // The dynamic contour is deliberately reduced to at most five hairpin segments.
    l.simplified += remaining;
    float sp = l.metrics.spatium;
    for (std::size_t n = 1; n < retained.size(); ++n) {
        int a = retained[n - 1], b = retained[n];
        double start = times[a], end = times[b];
        if (std::abs(values[b] - values[a]) < .165)
            continue;
        if ((end - start) * l.pixelsPerBeat < 2.5f * sp) {
            ++l.suppressed;
            continue;
        }
        bool crescendo = values[b] > values[a];
        int parts = 0;
        for (int sysIndex = 0; sysIndex < l.systemCount; ++sysIndex) {
            const auto& sys = l.systems[sysIndex];
            double partStart = std::max(start, double(sys.start) / l.resolution);
            double partEnd = std::min(end, double(sys.end) / l.resolution);
            if (partEnd <= partStart)
                continue;
            if ((partEnd - partStart) * l.pixelsPerBeat < .8f * sp) {
                ++l.redundant;
                continue;
            }
            float f1 = float((partStart - start) / (end - start));
            float f2 = float((partEnd - start) / (end - start));
            Hairpin h;
            h.system = sysIndex; h.start = partStart; h.end = partEnd;
            h.x1 = l.xAt(partStart, sysIndex); h.x2 = l.xAt(partEnd, sysIndex);
            h.y = sys.rowBottom - .8f * sp;
            h.opening1 = .4f * sp * (crescendo ? f1 : 1.f - f1);
            h.opening2 = .4f * sp * (crescendo ? f2 : 1.f - f2);
            l.hairpins.push_back(h);
            line(l, h.x1, h.y - h.opening1, h.x2, h.y - h.opening2, .10f * sp);
            line(l, h.x1, h.y + h.opening1, h.x2, h.y + h.opening2, .10f * sp);
            const float opening = std::max(h.opening1, h.opening2) + .05f * sp;
            box(l, BoxKind::Hairpin, sysIndex, -1, int(l.hairpins.size()) - 1,
                h.x1, h.y - opening, h.x2, h.y + opening);
            ++parts;
        }
        l.continuations += std::max(0, parts - 1);
    }
}

void diagnose(Layout& l) {
    float minY = l.height, maxY = 0.f;
    float sp = l.metrics.spatium;
    auto& kinds = l.collisionKinds;
    l.minimumClearance = l.width;
    l.crowdingTicks = int(std::ceil(l.metrics.headWidth() / l.pixelsPerBeat * l.resolution));
    for (std::size_t i = 1; i < l.glyphs.size(); ++i) {
        const auto& a = l.glyphs[i - 1];
        const auto& b = l.glyphs[i];
        if (a.system != b.system) continue;
        float clear = b.x - a.x - l.metrics.headWidth();
        l.minimumClearance = std::min(l.minimumClearance, clear);
        if (clear >= 0.f) continue;
        // Strict proportional time places these symbols closer than one notehead; heads that also
        // overlap vertically are still reported as notehead collisions.
        ++l.crowded;
        if (!a.rest && !b.rest && std::abs(a.y - b.y) < l.metrics.headHeight()) ++kinds.noteheads;
    }
    for (std::size_t i = 0; i < l.marks.size(); ++i) {
        const auto& mark = l.marks[i];
        int system = l.glyphs[mark.glyph].system;
        for (const auto& glyph : l.glyphs)
            if (glyph.system == system && std::abs(glyph.x - mark.x) < 1.15f * sp &&
                std::abs(glyph.y - mark.y) < .70f * sp)
                ++kinds.marks;
        for (std::size_t j = 0; j < i; ++j)
            if (l.glyphs[l.marks[j].glyph].system == system &&
                std::abs(l.marks[j].x - mark.x) < 1.3f * sp &&
                std::abs(l.marks[j].y - mark.y) < .8f * sp)
                ++kinds.marks;
    }
    for (const auto& beam : l.beams) {
        const auto& first = l.glyphs[beam.first];
        const auto& last = l.glyphs[beam.last];
        for (int i = 0; i < int(l.glyphs.size()); ++i) {
            const auto& g = l.glyphs[i];
            if (!g.rest && g.system == first.system && g.x >= first.x && g.x <= last.x &&
                last.x > first.x &&
                std::abs(g.y - beamY(beam, l.glyphs, g.x)) < .5f * (l.metrics.beamWidth() + l.metrics.headHeight()))
                ++kinds.beams;
        }
    }
    for (const auto& h : l.hairpins) {
        for (const auto& g : l.glyphs) {
            float opening = std::max(h.opening1, h.opening2);
            if (g.system == h.system && g.x + .5f * l.metrics.headWidth() >= h.x1 &&
                g.x - .5f * l.metrics.headWidth() <= h.x2 &&
                std::abs(g.y - h.y) < opening + .5f * l.metrics.headHeight())
                ++kinds.hairpins;
        }
    }
    std::vector<std::vector<int>> byKind(int(BoxKind::Count));
    for (int i = 0; i < int(l.boxes.size()); ++i)
        byKind[int(l.boxes[i].kind)].push_back(i);
    const float tolerance = .04f * sp;
    // Collisions are counted once per pair of symbols, however many boxes trace each symbol.
    auto count = [&](BoxKind a, BoxKind b, bool differentGlyph, bool differentOwner) {
        std::set<std::tuple<int, int, int, int>> found;
        for (int i : byKind[int(a)])
            for (int j : byKind[int(b)]) {
                if (a == b && j <= i) continue;
                const auto& p = l.boxes[i];
                const auto& q = l.boxes[j];
                if (differentGlyph && p.glyph >= 0 && p.glyph == q.glyph) continue;
                if (differentOwner && p.owner >= 0 && p.owner == q.owner) continue;
                if (overlaps(p, q, tolerance)) {
                    std::pair<int, int> first(p.glyph, p.owner), second(q.glyph, q.owner);
                    if (a == b && second < first) std::swap(first, second);
                    found.insert(std::make_tuple(first.first, first.second, second.first, second.second));
                }
            }
        return int(found.size());
    };
    kinds.flagSlur = count(BoxKind::Flag, BoxKind::Slur, false, false);
    kinds.flagTie = count(BoxKind::Flag, BoxKind::Tie, true, false);
    kinds.slurMark = count(BoxKind::Slur, BoxKind::Mark, false, false);
    kinds.tupletBeam = count(BoxKind::Tuplet, BoxKind::Beam, false, false);
    kinds.tupletNesting = count(BoxKind::Tuplet, BoxKind::Tuplet, false, true);
    kinds.ledger = count(BoxKind::Ledger, BoxKind::Head, true, false) +
                   count(BoxKind::Ledger, BoxKind::Mark, true, false) +
                   count(BoxKind::Ledger, BoxKind::Flag, true, false) +
                   count(BoxKind::Ledger, BoxKind::Rest, true, false);
    kinds.hairpinExpression = count(BoxKind::Hairpin, BoxKind::Mark, false, false) +
                              count(BoxKind::Hairpin, BoxKind::Hairpin, false, true);
    kinds.restBeamStem = count(BoxKind::Rest, BoxKind::Beam, true, false) +
                         count(BoxKind::Rest, BoxKind::Stem, true, false);
    l.collisions = kinds.major();
    l.omittedMarks = l.suppressed + l.redundant;
    for (const auto& p : l.primitives) {
        float left, right, top, bottom;
        if (p.shape == Shape::Ellipse) {
            left = p.x1 - p.x2; right = p.x1 + p.x2;
            top = p.y1 - p.y2; bottom = p.y1 + p.y2;
        }
        else if (p.shape == Shape::Text) {
            left = p.x1 - p.width * .35f * p.text.size();
            right = p.x1 + p.width * .35f * p.text.size();
            top = p.y1 - p.width * .6f; bottom = p.y1 + p.width * .6f;
        }
        else {
            left = std::min(p.x1, p.x2); right = std::max(p.x1, p.x2);
            top = std::min(p.y1, p.y2); bottom = std::max(p.y1, p.y2);
            if (p.shape == Shape::Curve) {
                left = std::min(left, std::min(p.c1x, p.c2x));
                right = std::max(right, std::max(p.c1x, p.c2x));
                top = std::min(top, std::min(p.c1y, p.c2y));
                bottom = std::max(bottom, std::max(p.c1y, p.c2y));
            }
            left -= p.width * .5f; right += p.width * .5f;
            top -= p.width * .5f; bottom += p.width * .5f;
        }
        minY = std::min(minY, top); maxY = std::max(maxY, bottom);
        if (left < 0.f || right > l.width || top < 42.f || bottom > l.height)
            ++l.outOfBounds;
    }
    l.verticalExtent = maxY - minY;
}

}

// Positions are converted back to ticks in floating point; the sub-tick tolerance keeps a beat
// computed as ticks / resolution on the correct side of the boundary it came from.
constexpr double tickTolerance = 1e-6;

int Layout::systemAt(double beat) const {
    return systemCount == 2 && beat * resolution + tickTolerance >= systems[1].start ? 1 : 0;
}

float Layout::xAt(double beat, int system) const {
    return musicStart + float(beat - double(systems[system].start) / resolution) * pixelsPerBeat;
}

int Layout::activeGlyph(int event, double scoreBeat) const {
    if (event < 0) return -1;
    int found = -1;
    const double position = scoreBeat * resolution + tickTolerance;
    for (int i = 0; i < int(glyphs.size()); ++i)
        if (glyphs[i].event == event && !glyphs[i].rest && (found < 0 || position >= glyphs[i].onset))
            found = i;
    return found;
}

bool supportsWritten(const Score& score) {
    if (score.written.count < 0 || score.written.count > kMaxWrittenEvents)
        return false;
    try {
        return analyze(score).unrenderable == 0;
    }
    catch (const std::exception&) {
        return false;
    }
}

std::string heading(const Score& score) {
    char result[120];
    const double length = score.written.count ? score.written.length.beats() : score.length;
    std::snprintf(result, sizeof(result), "h%d \xC2\xB7 %.4g beat%s \xC2\xB7 %d note%s",
                  8 + score.mode, length, length == 1. ? "" : "s",
                  score.count, score.count == 1 ? "" : "s");
    return result;
}

Layout layout(const Score& score, float width, float height) {
    if (score.count <= 0 || score.count > kMaxEvents || score.length <= 0. ||
        width <= 58.f || height <= 52.f ||
        (score.written.count && !validWrittenTimeline(score)))
        throw std::invalid_argument("Invalid Motive engraving score or display size");
    const Analysis a = analyze(score);
    const std::int64_t R = a.resolution;
    Layout l;
    l.width = width; l.height = height;
    l.resolution = int(R);
    l.systems[0].end = toTicks(a.length, R);
    l.unrenderable = a.unrenderable;
    std::vector<int> map(a.groups.size(), -1);
    for (int g = 0; g < int(a.groups.size()); ++g) {
        const auto& group = a.groups[g];
        if (group.failed) continue;
        Tuplet t;
        t.begin = toTicks(group.begin, R);
        t.end = toTicks(group.end, R);
        t.actual = group.actual;
        t.normal = group.normal;
        t.depth = group.depth;
        t.parent = group.parent >= 0 ? map[group.parent] : -1;
        t.ratio = group.ratio;
        map[g] = int(l.tupletGroups.size());
        l.tupletGroups.push_back(t);
    }
    l.shift = notation::octaveShift(score, 0, score.count);
    float low = 0.f, high = 1.f;
    std::vector<Value> values;
    for (int p = 0; p < int(a.pieces.size()); ++p) {
        const auto& piece = a.pieces[p];
        const auto& item = a.items[piece.item];
        const bool lastPiece = p + 1 == int(a.pieces.size()) || a.pieces[p + 1].item != piece.item;
        const int index = item.rest ? 4 : score.mode + score.events[item.event].degree - l.shift * 8;
        if (!item.rest) {
            float pitch = float(harmonicVoltage(index));
            low = std::min(low, pitch);
            high = std::max(high, pitch);
        }
        const int tuplet = piece.group >= 0 ? map[piece.group] : -1;
        int onset = toTicks(piece.onset, R);
        const int end = toTicks(piece.end, R);
        Glyph g;
        g.event = item.event; g.index = index; g.rest = item.rest;
        g.written = item.written; g.tuplet = tuplet;
        const bool exact = a.exact && piece.spellable;
        values.clear();
        if (exact) {
            const RationalBeat scale = scaleOf(a, piece.group);
            const RationalBeat length = (piece.end - piece.onset) * scale;
            const int units = int(length.numerator() * (writtenGrid / length.denominator()));
            double offset = 0., beat = writtenGrid;
            std::vector<double> strong;
            if (piece.group >= 0) {
                const auto& group = a.groups[piece.group];
                offset = ((piece.onset - group.begin) * scale).beats() * writtenGrid;
                beat = ((group.end - group.begin) * scale).beats() * writtenGrid;
            }
            else {
                auto it = std::upper_bound(a.beats.begin(), a.beats.end(), piece.onset);
                const RationalBeat b0 = it == a.beats.begin() ? RationalBeat() : *(it - 1);
                const RationalBeat b1 = it == a.beats.end() ? b0 + RationalBeat(1) : *it;
                offset = (piece.onset - b0).beats() * writtenGrid;
                beat = std::max(1., (b1 - b0).beats() * writtenGrid);
                for (const auto& s : a.strong)
                    strong.push_back((s - b0).beats() * writtenGrid);
            }
            if (!spell(units, offset, beat, strong, item.rest, values))
                throw std::logic_error("Motive engraving cannot spell an exact written duration");
            for (std::size_t v = 0; v < values.size(); ++v) {
                const int ticks = toTicks(RationalBeat(values[v].units, writtenGrid) / scale, R);
                g.rhythm = rhythmOf(values[v], ticks, tuplet >= 0 ? l.tupletGroups[tuplet].actual : 0);
                g.onset = onset;
                g.tied = !item.rest && !(lastPiece && v + 1 == values.size());
                l.glyphs.push_back(g);
                onset += ticks;
            }
            if (onset != end)
                throw std::logic_error("Motive engraving spelling does not cover the written duration");
        }
        else {
            g.rhythm = notation::Rhythm{};
            g.rhythm.ticks = end - onset;
            g.proportional = true;
            g.onset = onset;
            g.tied = !item.rest && !lastPiece;
            l.glyphs.push_back(g);
        }
    }
    for (auto& g : l.glyphs)
        g.beamGroup = g.tuplet >= 0 ? 1000000 + rootTuplet(l, g.tuplet) : beatGroup(score, int(g.onset / R));

    float single = candidateSpatium(l, 0, low, high), best = 0.f;
    int split = 0;
    const int total = l.systems[0].end;
    for (std::size_t i = 1; i < l.glyphs.size(); ++i) {
        int t = l.glyphs[i].onset;
        if (t < total / 4 || t > total * 3 / 4 || t == l.glyphs[i - 1].onset)
            continue;
        bool inside = false;
        for (const auto& tu : l.tupletGroups)
            inside |= tu.parent < 0 && tu.begin < t && t < tu.end;
        if (inside)
            continue;
        const auto& before = l.glyphs[i - 1];
        const auto& after = l.glyphs[i];
        float quality = candidateSpatium(l, t, low, high);
        float penalty = .06f * std::abs(2.f * t / total - 1.f);
        if (before.tied) penalty += .035f;
        else if (after.event >= 0 && !after.rest && gestureBoundary(score, after.event)) penalty -= .015f;
        if (t % R) penalty += .025f;
        for (const auto& s : a.strong)
            if (toTicks(s, R) == t) penalty -= .02f;
        quality *= 1.f - penalty;
        if (quality > best) { best = quality; split = t; }
    }
    if (split && best > single * 1.12f) {
        l.metrics.spatium = candidateSpatium(l, split, low, high);
        l.systemCount = 2;
        l.systems[0].end = split;
        l.systems[1].start = split;
        l.systems[1].end = total;
    }
    else {
        l.metrics.spatium = single;
    }
    float sp = l.metrics.spatium;
    int longest = l.systemCount == 1 ? total : std::max(split, total - split);
    l.pixelsPerBeat = float(double(width - 58.f) * R / longest);
    float rowHeight = (height - 51.f - (l.systemCount - 1) * 3.f) / l.systemCount;
    for (int i = 0; i < l.systemCount; ++i) {
        auto& sys = l.systems[i];
        sys.rowTop = 46.f + i * (rowHeight + 3.f);
        sys.rowBottom = sys.rowTop + rowHeight;
        sys.height = 4.f * sp;
        sys.bottom = (sys.rowTop + sys.rowBottom) * .5f + (low + high) * .5f * sys.height;
        sys.right = l.xAt(double(sys.end) / R, i);
        for (int n = 0; n <= 8; n += 2) {
            float y = float(notation::staffY(n, sys.bottom, sys.height));
            line(l, 7.f, y, sys.right + .6f * sp, y, l.metrics.staffLine());
        }
        line(l, 7.f, float(notation::staffY(8, sys.bottom, sys.height)),
             7.f, sys.bottom, l.metrics.staffLine());
        drawClef(l, sys);
        if (l.shift) {
            const char* mark = l.shift == 1 ? "8va" : l.shift == 2 ? "15ma" :
                               l.shift == -1 ? "8vb" : "15mb";
            float y = l.shift > 0 ? sys.rowTop + .6f * sp : sys.rowBottom - 2.f * sp;
            text(l, l.musicStart + 1.2f * sp, y, 1.2f * sp, mark);
            float start = l.musicStart + 2.7f * sp;
            for (float x = start; x < sys.right; x += 1.2f * sp)
                line(l, x, y, std::min(x + .65f * sp, sys.right), y, .1f * sp);
        }
    }
    for (auto& g : l.glyphs) {
        g.system = l.systemCount == 2 && g.onset >= split ? 1 : 0;
        const auto& sys = l.systems[g.system];
        g.x = l.xAt(double(g.onset) / R, g.system);
        g.y = float(notation::staffY(g.index, sys.bottom, sys.height));
        float middle = float(notation::staffY(4, sys.bottom, sys.height));
        g.up = g.y > middle;
        g.stemEnd = g.y + (g.up ? -1.f : 1.f) * l.metrics.stemLength();
    }
    for (auto& tu : l.tupletGroups) {
        for (int i = 0; i < int(l.glyphs.size()); ++i)
            if (l.glyphs[i].onset >= tu.begin && l.glyphs[i].onset < tu.end) {
                if (tu.firstGlyph < 0) tu.firstGlyph = i;
                tu.lastGlyph = i;
            }
        if (tu.firstGlyph >= 0) tu.system = l.glyphs[tu.firstGlyph].system;
    }
    positionBeams(l, score);
    drawGlyphs(l);
    drawMarks(l, score);
    drawTuplets(l);
    drawSlurs(l, score);
    drawHairpins(l, score);
    diagnose(l);
    return l;
}

}
}
