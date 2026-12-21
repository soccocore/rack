# Motive R6 — assessment and design rationale

This document records how R6 was arrived at: the independent review of R5c, the
conclusions drawn from it, and the design chosen before implementation. Results
are in [R6-IMPLEMENTATION-REPORT.md](R6-IMPLEMENTATION-REPORT.md).

## 1. How the review was done

- Read the engine (`motive.cpp`, `motive_plan.hpp`, `motive_r5b.cpp`,
  `motive_hierarchy.cpp`, `motive_variation.cpp` interfaces and vocabulary,
  expression/performance interfaces), the Rack adapter's threading, the
  R5b/R5c reports and DECISIONS.md.
- Built and ran every R5c suite (all pass; three `DEFERRED R5b` warnings).
- Wrote `tests/motive_r6_examples.cpp`, which compiles unchanged against the
  R5c and R6 trees and prints every motive as pitches (harmonic numbers),
  degrees, intervals, written rhythm, marks and skeleton, plus scores (SVG),
  performed audio and *pitch-only* audio (equal durations, equal loudness).
  The R5c listing is preserved in `build/r6/examples-r5c/`.

## 2. Assessment of R5c

### 2.1 The composition pipeline

A new motive passes through these decision layers:

1. `drama()` chooses one of 10 trajectories, a climax type, closure,
   expectation, strength and **eight independent dimension curves**
   (register, harmony, interval, density, rhythm, accent, surprise,
   instability), each possibly countering, displacing or transferring the
   primary curve.
2. `plan()` independently draws a temporal construction (6), metric
   relationship (5), rhythmic development (10), complexity trajectory (9),
   rhythmic character (9) and metric hierarchy (8).
3. `structurePlan()` chooses a form (15) and gesture transforms (12 bits).
4. `planRhythm()` builds proportional spans from 11 cell weights, fits them,
   reshapes them by curves, fits again, then may replace the result with one
   of `metricRhythm`, `hierarchicalRhythm`, `wellFormedRhythm`,
   `balancedRhythm` or `shapeRhythm`/`straightRhythm` on a 96-tick grid.
5. `r5b::generateWrittenRhythm()` then rewrites the rhythm again with seven
   more weight families and allocates Space in 1/960-beat units.
6. `realize()` chooses pitches with nine role-weighted cost functions that
   pull toward eight curves at once.
7. **Only then** is the metrical hierarchy built — from a seed — and the
   melodic skeleton is *annotated* onto the finished pitches.
8. Three candidates are compared by `coherence + agreement + 1.4 × R5b
   rhythmic selection score`.

### 2.2 Conclusions

**Rhythm has more authority than pitch.** Five rhythm generators run in
sequence, each partially overwriting the previous one, before a single
local, greedy pitch pass. Candidate selection weights rhythm (1.4×) above
melody, and two of the three quality terms are agreement with curves rather
than properties of the melody.

**The pitch layer has no identity mechanism.** Pitches are chosen one at a
time from a ±3-degree window around a target that blends eight curves. There
is no motive cell whose intervals recur; gesture "transforms" copy degrees
only when a gesture happens to have a source. In the listings this produces
stepwise noodling within a few degrees (a Range of 20 using five degrees),
runs of five repeated pitches, and two-note oscillations repeated ten times.
With rhythm removed (pitch-only audio) most R5c lines have little character.

**The metre is not used to compose.** The metrical tree that Metric
Attachment, the variation system and expression depend on is generated
*after* the rhythm, from an independent seed. Rhythm is therefore never
composed against the hierarchy it is later evaluated against; alignment can
only be measured and selected for.

**Contradictory constraints.** Space is allocated in 1/960-beat units after
the onsets are fixed, which creates spans such as 241/960 and forces
proportional notation in ~60% of layouts. The legacy pre-pass produces
1/16-beat (64th-note) clusters such as `1 1/16 1/16 1/16 13/16` even at
Complexity −8. Several generators fall back to one another, so the
character label often does not describe the result.

**Why the Complexity response is compressed.** Half of R5b's `overall`
measure (`compositional`) is computed from the plan's own labels
(construction ≠ Divisive, development ≠ Stable, relationship) and from
pulse/recurrence terms that hover near the middle for any rhythm. The other
half rewards nPVI and duration entropy, which the legacy clusters and 1/960
rests inflate at low Complexity. With three candidates, selection cannot move
the mean far. The generator never makes Complexity *mean* a vocabulary.

**The skeleton is descriptive, not compositional.** PrincipalArrival is the
attack nearest a time fraction, not the highest or most emphasised pitch.

**What works and should be kept.** The data model (exact written timeline,
rests separate from articulation, metric and gestural trees, skeleton,
correspondence), the otonal pitch tables and Tenney height, the variation
system's identity rules and correspondence tracking, expression and
performance, engraving, persistence and the Rack adapter are sound and
largely independent of how a base motive is composed.

## 3. Design principles for R6

R6 replaces steps 1–8 above with one composer built on six principles.
Everything downstream (variation, expression, performance, engraving,
persistence, Rack) keeps its interface.

1. **Metre first.** The metrical hierarchy is generated before anything
   else (same `MetricHierarchy` types and builder, so saved trees and seeds
   remain valid). Rhythm is placed *in* it. Metric Attachment directly
   controls where gestures begin (beats vs. subdivision grid) and how
   rhythmic cells are rotated against metrical weight.
2. **A motive grows from a germ.** The first gesture is a germ: an interval
   cell bound to a rhythmic cell. Later gestures are either derived from an
   earlier gesture by named transformations applied to *both* pitch and
   rhythm (repetition, sequence, inversion, retrograde, interval
   expansion/contraction, augmentation/diminution, fragmentation, extension,
   rotation) or are contrasting gestures that still share the germ's
   characteristic interval.
3. **Structural pitches are composed first, as a harmonic path.** A single
   contour (one of the existing trajectories) fixes the gesture-start
   pitches, the climax and the ending. Their harmonic tension is Tenney
   height relative to the motive's tonal centre: consonant at low
   Complexity, increasingly distant as Complexity rises, released (or not)
   by the chosen closure. Gestures then connect these goals, so every note
   either states the germ or moves toward the next structural pitch.
4. **Pitch and rhythm are coordinated by structural weight.** Each attack's
   weight is its metrical importance plus its agogic length. The climax and
   characteristic leaps land on heavy attacks; fast notes move by step
   unless Complexity is high.
5. **Complexity is a vocabulary, not a quantity.** It never changes the
   attack count (Density does). It opens, in order: binary even values →
   dotted/long–short → additive 2+3 groupings → triplets (.35) → quintuplets
   (.42) → septuplets and nested tuplets (.62), irregular proportional cells
   and retrograde/rotation; and for pitch, wider leaps, higher Tenney
   heights, inversion and freer expectation. These thresholds are shared
   with Variation from one definition.
6. **Silence is composed on the same grid.** Space sets the target silence
   (the R5b mapping is kept). Most silence is placed between gestures by
   compressing the sounding span of a gesture (breath, separation); some is
   placed inside gestures at higher Complexity. Rest values use the
   gesture's own subdivision, never a 1/960 unit.

Selection is reduced to comparing three complete candidates on a short,
pitch-centred quality measure (identity, contour, repetition, leap handling,
range use). The plan's descriptive fields (curves, form, rhythm labels) are
written from what was composed, so they describe the music instead of
competing with it.

## 4. Correctness requirements kept separate from preferences

Mandatory: first event is a note at beat 0; attack count within the Density
budget; one sustained note at minimum Density; no silence at Space 0; every
duration exact and on the 1/6720-beat variation grid; notes ≥ 1/16 beat;
pitches inside Range; valid timeline, plan, hierarchies and skeleton; no
allocation on the audio thread; deterministic for a given RNG state.
Everything else above is compositional preference.

## 5. Alternatives considered

- *Retuning R5c's weights and selection.* Rejected: the problems are
  ordering and authority (metre after rhythm, rhythm before pitch, eight
  competing curves), which weights cannot fix.
- *Larger candidate searches scored on more measures.* Rejected: it costs
  audio-thread time and optimises toward measures that the review found to
  be partly label-driven.
- *Replacing Variation as well.* Rejected: its identity, correspondence and
  hierarchy guarantees are among R5c's best results and are independent of
  the composer. R6 only shares its vocabulary definition.
