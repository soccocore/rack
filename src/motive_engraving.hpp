#pragma once

#include "motive_notation.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace motive {
namespace engraving {

struct Metrics {
    float spatium = 1.f;
    float staffLine() const { return .10f * spatium; }
    float headWidth() const { return 1.15f * spatium; }
    float headHeight() const { return .85f * spatium; }
    float stemWidth() const { return .12f * spatium; }
    float stemLength() const { return 3.5f * spatium; }
    float beamWidth() const { return .45f * spatium; }
    float beamStep() const { return .75f * spatium; }
    float ledgerWidth() const { return 1.65f * spatium; }
};

struct System {
    int start = 0, end = 0;
    float bottom = 0.f, height = 0.f, right = 0.f;
    float rowTop = 0.f, rowBottom = 0.f;
};

// Onsets and tick durations use Layout::resolution ticks per beat.
struct Glyph {
    notation::Rhythm rhythm;
    int onset = 0, event = 0, index = 0, system = 0, written = -1;
    int tuplet = -1, beamGroup = 0;
    float x = 0.f, y = 0.f, stemEnd = 0.f;
    bool tied = false, up = true, beamed = false, rest = false;
    // No exact conventional spelling exists; drawn with an exact proportional duration line.
    bool proportional = false;
};

// Tuplet group derived from the metric and gestural hierarchy; begin/end are layout ticks.
struct Tuplet {
    int begin = 0, end = 0;
    int actual = 0, normal = 0, depth = 0, parent = -1;
    int firstGlyph = -1, lastGlyph = -1, system = 0;
    bool ratio = false, bracket = false;
    float x1 = 0.f, x2 = 0.f, y = 0.f;
};

enum class BoxKind : std::uint8_t {
    Head, Stem, Flag, Beam, Tie, Slur, Mark, Tuplet, Ledger, Hairpin, Rest, Count
};

struct Box {
    BoxKind kind = BoxKind::Head;
    int system = 0, glyph = -1, owner = -1;
    float left = 0.f, top = 0.f, right = 0.f, bottom = 0.f;
};

struct CollisionCounts {
    // R4 major checks.
    int noteheads = 0, marks = 0, beams = 0, hairpins = 0;
    // R5c extended checks.
    int flagSlur = 0, flagTie = 0, slurMark = 0, tupletBeam = 0, tupletNesting = 0;
    int ledger = 0, hairpinExpression = 0, restBeamStem = 0;
    int major() const { return noteheads + marks + beams + hairpins; }
    int extended() const {
        return flagSlur + flagTie + slurMark + tupletBeam + tupletNesting +
               ledger + hairpinExpression + restBeamStem;
    }
};

struct Beam {
    int first = 0, last = 0;
    float y1 = 0.f, y2 = 0.f;
    bool up = true;
};

enum class MarkKind { Staccato, Portato, Tenuto, Accent, Marcato };

struct Mark {
    MarkKind kind = MarkKind::Staccato;
    int glyph = 0;
    float x = 0.f, y = 0.f;
};

struct Hairpin {
    int system = 0;
    double start = 0., end = 0.;
    float x1 = 0.f, x2 = 0.f, y = 0.f, opening1 = 0.f, opening2 = 0.f;
};

struct Slur {
    int system = 0, firstEvent = 0, lastEvent = 0;
    float x1 = 0.f, y1 = 0.f, x2 = 0.f, y2 = 0.f;
};

enum class Shape { Line, Curve, Ellipse, Text };

struct Primitive {
    Shape shape = Shape::Line;
    float x1 = 0.f, y1 = 0.f, x2 = 0.f, y2 = 0.f;
    float c1x = 0.f, c1y = 0.f, c2x = 0.f, c2y = 0.f;
    float width = 0.f;
    bool filled = false;
    int noteGlyph = -1;
    std::string text;
};

struct Layout {
    float width = 0.f, height = 0.f, musicStart = 43.f, pixelsPerBeat = 0.f;
    int shift = 0, systemCount = 1;
    Metrics metrics;
    System systems[2];
    std::vector<Glyph> glyphs;
    std::vector<Beam> beams;
    std::vector<Mark> marks;
    std::vector<Hairpin> hairpins;
    std::vector<Slur> slurs;
    std::vector<Primitive> primitives;
    std::vector<Tuplet> tupletGroups;
    std::vector<Box> boxes;
    int resolution = notation::ticksPerBeat;
    // collisions counts R4 major collisions; extended categories are in collisionKinds.
    int ties = 0, tuplets = 0, collisions = 0, outOfBounds = 0, omittedMarks = 0;
    // Separately reported notation outcomes.
    int unrenderable = 0;   // segments drawn proportionally because no exact spelling exists
    int simplified = 0;     // tuplet structures or hairpins deliberately simplified
    int redundant = 0;      // very small graphical segments not drawn
    int suppressed = 0;     // markings suppressed due to crowding
    int continuations = 0;  // ties, slurs and hairpins continued across a system break
    int crowded = 0;        // notehead pairs closer than one head in strict proportional time
    int crowdingTicks = 0;
    CollisionCounts collisionKinds;
    float minimumClearance = 0.f, verticalExtent = 0.f;

    int systemAt(double beat) const;
    float xAt(double beat, int system) const;
    int activeGlyph(int event, double scoreBeat) const;
};

// Layout is pure with respect to the score and must only be called on the UI thread.
// True when every written duration has an exact conventional spelling.
bool supportsWritten(const Score& score);
Layout layout(const Score& score, float width, float height);
// Display heading such as "h8 · 4 beats · 9 notes" (UTF-8 middle dots).
std::string heading(const Score& score);

}
}
