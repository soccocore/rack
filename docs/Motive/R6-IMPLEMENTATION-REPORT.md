# Otonal Motive R6 implementation report

## Verdict

R6 replaces Motive's composer. Variation, expression, performance, notation,
persistence and the Rack adapter keep their interfaces. A signed build was
installed and tested during development.

| Check | Result |
|---|---|
| Test suites | All pass, including a new R6 composer suite |
| R5c Variation audit (16,632 performances) | 24 of 24 checks |
| Headless Rack 2 | Seven signal stages verified |
| Legacy patch migration | Three saved v6 Motives migrated unchanged |
| Engine timing | Unchanged within run-to-run noise; composition is faster |

Against R5c, on 5,832 matched seeds and settings:

- **Melodies** use more of the Range (.56 against .36) with half as many
  repeated notes. Two-note oscillation is about a fifth as common.
  Leap-bearing shapes recur more often (.090 against .065), and 82% of motives
  have a single highest note (53% before).
- **Complexity** now changes the rhythmic vocabulary across a far wider range:
  subdivision indigestibility rises 3.9× from -10 to +10 V, against 1.4× in
  R5c. The attack count is unchanged.
- **Notation:** proportional segments appear in 0.7% of layouts instead of 64%.

This is not a listening verdict. The measures describe the output; whether
the motives are more compelling must be judged by ear (§9). Listening material
is described in §8.

Design reasoning is in [R6-DESIGN.md](R6-DESIGN.md).

## 1. Assessment of R5c (summary)

The full assessment is in [R6-DESIGN.md §2](R6-DESIGN.md). In short:

- **Order of decisions.** About eight decision layers ran before any pitch was
  chosen, and rhythm passed through five successive generators, each partly
  overwriting the last. The metrical hierarchy was generated *after* the
  rhythm from an independent seed, so Metric Attachment could only be
  measured and selected for.
- **Pitch.** Pitches were chosen one at a time, pulled toward eight competing
  curves. Nothing recurred as a motivic cell. With rhythm removed, most lines
  were stepwise noodling within a few degrees.
- **Complexity measure.** Half of R5b's `overall` measure is computed from the
  plan's own labels. Space was allocated in 1/960-beat units, and a legacy
  pre-pass wrote 64th-note clusters even at low Complexity. These are
  structural causes of the compressed Complexity response and of the
  proportional notation.
- **Worth keeping.** The data model, otonal tuning, Variation, expression,
  performance, notation and persistence were sound and independent of the
  composer.

## 2. What changed

### Redesigned: the composer (`src/motive_composer.cpp`)

The composer makes its decisions in this order, on six principles:

1. **Meter first.** The existing `MetricHierarchy` types and builder are used,
   so stored trees and seeds keep their meaning. Rhythm is placed in the tree.
2. **Germ and form.** The first gesture binds an interval cell to a rhythmic
   cell. Later gestures are either derived from an earlier one or contrast
   with it.
   - Derived gestures apply named transformations to pitch and rhythm:
     repetition, sequence, inversion, retrograde, widening or narrowing,
     augmentation or diminution, rotation, fragmentation and extension.
   - Contrasting gestures reuse the germ's characteristic interval.
   - The classical archetypes AA, ABA and ABA′B′ have their own probability,
     which falls as Complexity rises.
3. **Time and silence.** Each gesture receives a sounding span and a trailing
   rest.
   - Spans snap to beats in proportion to Metric Attachment.
   - Exact restatements reserve the room they need.
   - Rests use the meter's own quantum (1/4, 1/3 or 1/6 beat).
   - Leftover silence goes inside gestures, on the cell's own units.
4. **Rhythmic cells.** A gesture's span is divided into D equal units, and the
   cell is a pattern of those units. The patterns are even (Euclidean),
   long–short, dotted, additive (2/3), accelerating, decelerating,
   palindromic, irregular, or nested (an outer tuplet with some parts
   subdivided). Metric Attachment rotates cells toward or against the meter.
   At minimum Complexity, onsets blend evenness and metrical weight according
   to Attachment.
5. **Structural pitches.** One contour, from the existing trajectory families,
   is mapped onto the Range. It fixes the gesture beginnings, the climax (the
   heaviest note near the peak) and the ending (the closure type). Choices
   follow Tenney height from the mode's centre: consonant at low Complexity,
   increasingly distant above, released or not by the closure.
6. **Gesture pitches.** Derived gestures restate their source's intervals,
   transformed and moved as a whole to fit the Range. Original gestures move
   toward the next structural pitch, with these tendencies:
   - continuation of small intervals;
   - gap-fill after leaps;
   - stepwise motion away from short notes;
   - leaps landing on heavier notes;
   - avoidance of a-b-a-b oscillation;
   - a Complexity-dependent characteristic interval size.

   Over-wide leaps are folded by octaves, which keeps the harmonic.

Three complete candidates are composed. The one with the best pitch-centred
quality is kept: recurrence of the opening cell, a single high point, range
use, repetition, oscillation and leap handling.

The plan's descriptive fields describe the result. These are the curves, form,
cell types, rhythm labels and transform flags. The contour is time-warped so
its peak falls on the realized climax, and a restatement whose pitch or rhythm
had to be adjusted is flagged `Substitute` or `Redistribute`.

### Shared and simplified

- **Vocabulary.** The Complexity thresholds are defined once in
  `motive_composer.hpp` and used by the composer and Variation: triplets .35,
  quintuplets .42, septuplets and nested tuplets .62, unrelated divisions .9.
  The same applies to the 1/6720-beat grid.
- **Gestural hierarchy.** One builder now serves composition, Variation and
  legacy inference (`appendGestureGroup` and `appendGestureSegments` in
  `motive_hierarchy.cpp`). A gesture contains beat-level segments, and exact
  tuplets are recorded only when the durations really are equal tuplet values.
  This replaces the count-based splitting, which labelled any three notes as a
  triplet.
- **Composer memory.** The composer's working memory is owned by the `Engine`
  and allocated with it, so nothing is allocated on the audio thread.

### Removed

About 1,830 lines:

- From `motive.cpp`:
  - `plan()`, `realize()`, `ending()` and `chooseDegree()` with its nine role
    weightings;
  - `coherence()` and `agreement()` as selection criteria;
  - `planRhythm()`, `fitRhythm()`, `straightRhythm()`, `shapeRhythm()`,
    `cellWeight()`, `hierarchicalRhythm()`, `metricRhythm()`,
    `wellFormedRhythm()`, `balancedRhythm()` and `writeTickRhythm()`.
- From `motive_plan.hpp`: `drama()`, `familyFor()`, `chooseForm()`,
  `structurePlan()` and `makeCurve()`.
- From `motive_r5b.cpp`: `generateWrittenRhythm()`, its 1/960-beat silence
  allocator, `fillWeights()` and `developmentWeight()`.
- The old count-based gestural splitting in `motive_hierarchy.cpp`.

The new composer has 1,816 lines, so overall size is about the same. The
reduction is in interacting decisions: one ordered pipeline replaces eight
plan layers, five rhythm generators and three selection criteria.

### Changed in Variation (deliberately small)

- The cost function now also penalises changes to written-rhythm
  (mathematical) complexity. The label-derived half of R5b's `overall`
  measure never changes under Variation, so the R5c guard worked at half
  strength. Without this change, the R5c audit flagged a systematic
  complexity increase at medium Variation.
- Above the triplet threshold, Variation may use one binary level finer than
  the committed base. R5c allowed any level.
- A performance that leaves the written rhythm unchanged keeps the committed
  gestural hierarchy, including nested cells.

### Retained unchanged

- Tuning tables, `harmonicVoltage` and `modePitch`, and Tenney height.
- `densityBudget` and the identity rules.
- Expression and performance generation.
- The engraver, persistence (module data version 7, plan schema 4) and the
  Rack adapter: all parameter, input and output IDs, preview, COMMIT, PLAY,
  tempo and clock behaviour.
- `r5b::measure` and the legacy rhythm measures, kept for analysis and
  comparison.

## 3. Before-and-after diagnostics

All figures are from `make r6-comparison`
(`diagnostics/comparison/summary.md`). The tool builds the same program
against the archived R5c sources and against R6, and composes 5,832 motives
in each. The grid covers length, Density, Complexity, Range, Attachment and
Space, three seeds per cell, with identical engine seeds. Every measure is
computed from the written result, not from plan labels.

### Pooled

| Measure | R5c | R6 |
|---|---:|---:|
| Range used (fraction of Range) | .362 | .557 |
| Mean \|interval\| (degrees) | 1.37 | 2.03 |
| Interval entropy | .552 | .683 |
| Repeated-note fraction | .110 | .052 |
| Two-note oscillation rate | .094 | .020 |
| Recurring 4-note shapes (any) | .168 | .130 |
| Recurring 4-note shapes containing a leap | .065 | .090 |
| Highest pitch occurs once | .531 | .818 |
| Short notes moving by step (base rate: all notes) | .917 (.900) | .793 (.747) |
| Leaps landing on a heavier note (base rate: all intervals) | .537 (.437) | .485 (.409) |
| Awkward units (e.g. 7/40 beat) | .304 | .024 |
| Layouts with proportional segments | 64.2% | 0.7% |
| Crowded notehead pairs per layout | 1.15 | .77 |
| Major collisions per layout | .89 | .49 |
| Written silence fraction | .168 | .166 |

The any-shape recurrence measure counts R5c's step runs and oscillations as
recurrence. The leap-bearing measure excludes them.

Coordination is reported as lift over its base rate:

| Tendency | R5c lift | R6 lift |
|---|---:|---:|
| Short notes moving by step | +1.7 points | +4.6 points |
| Leaps landing on a heavier note | +10.0 points | +7.6 points |

### Complexity response (attack count is unchanged in both)

| Complexity | Subdivision R5c / R6 | Tuplet notes R5c / R6 | Distinct durations R5c / R6 | Mean \|interval\| R5c / R6 | Range use R5c / R6 |
|---|---|---|---|---|---|
| -10 V | 3.17 / 0.64 | .28 / .00 | 4.2 / 1.5 | 1.21 / 1.51 | .33 / .45 |
| -2 V | 3.79 / 1.30 | .34 / .16 | 5.4 / 3.4 | 1.33 / 1.94 | .35 / .53 |
| +10 V | 4.51 / 2.52 | .38 / .39 | 6.3 / 4.5 | 1.58 / 2.53 | .41 / .67 |

R5b's `overall` measure falls from .437 to .325 because R6's rhythm labels
describe the result and the 1/960 artefacts are gone. Its -10 to +10 V span
widens from .13 to .17.

### Metric Attachment and Space

| | R5c | R6 |
|---|---|---|
| Alignment, Attachment 0 → 1 | .340 → .454 | .357 → .425 |
| Silence, Space 0 / .3 / .7 | 0 / .119 / .386 | 0 / .132 / .366 |
| Rests per motive, Space .7 | 2.0 | 3.1 |

R6's Attachment response is narrower than R5c's. At Attachment 1, nearly all
beats already carry an onset; the remaining difference is in sub-beat
placement.

### R5c Variation audit on R6 bases

Both runs use the same 264 bases × 21 voltages × 3 repeats.

| Retention | -5 V R5c / R6 | 0 V R5c / R6 | +5 V R5c / R6 | +9 V R5c / R6 |
|---|---|---|---|---|
| Structural function | 1.000 / 1.000 | 1.000 / .999 | .978 / .965 | .685 / .615 |
| Structural pitch | .993 / .997 | .939 / .969 | .346 / .445 | .078 / .089 |
| Characteristic interval | .926 / .976 | .704 / .902 | .667 / .812 | .370 / .271 |
| Gesture identity | .928 / .980 | .812 / .913 | .655 / .756 | .322 / .305 |
| Hierarchy subtree | .966 / .971 | .848 / .900 | .750 / .789 | .333 / .396 |
| Ornamental pitch change | .070 / .020 | .164 / .084 | .717 / .609 | .921 / .913 |

| Mean distance | -9 V | -5 V | 0 V | +5 V | +9 V | +10 V |
|---|---|---|---|---|---|---|
| R5c | .0013 | .0115 | .0371 | .1328 | .2620 | .3174 |
| R6 | .0013 | .0090 | .0234 | .1153 | .2517 | .3035 |

Distance still rises at every step (rank correlation passes). Around 0 V, R6
performances are more conservative: fewer rhythmic edits and insertions, and
more retained pitch. This is a trade-off of the complexity guard and of the
preserved hierarchy (§9).

Engraving over 16,896 audit layouts (R5c → R6):

| Measure | R5c | R6 |
|---|---:|---:|
| Proportional layouts | 10,132 | 500 |
| Major collisions | 16,782 | 10,037 |
| Crowded pairs | 22,219 | 17,398 |
| Extended collisions | 5,958 | 6,327 |

Extended collisions are tuplet-related. R6 writes about four times as many
real tuplets where R5c drew proportional segments; per tuplet-bearing
layout the rate is unchanged (1.62 against 1.68).

## 4. Tests

| Suite | Result |
|---|---|
| `make test`: Cantus, Quantizer, legacy engine, R5b, **R6** | Passed |
| `make test-motive-r5c` (identity, metre, correspondence, playback, expression) | Passed |
| `make test-motive-engraving` | Passed |
| `make test-motive-time` (exact time, written timelines) | Passed |
| `make test-motive-rack` (Rack adapter, persistence, migration) | Passed |
| `make test-motive-r6` (new) | Passed |
| `make r5c-audit` on R6 | 24 of 24 |
| Headless Rack 2 probe and `verify.ps1` | Passed; three v6 migrations PASS |

The new suite (`tests/test_motive_r6.cpp`) checks:

- **Invariants on a 3,000-base grid:**
  - valid score, plan and both hierarchies;
  - the first note at beat 0;
  - Density budget respected, with one note at minimum Density;
  - no rests at Space 0;
  - every value at least 1/16 beat and on the 1/6720 grid;
  - binary values on the 1/16 grid below the triplet threshold;
  - pitches within Range.
- **Metre first:** the metric tree is rebuilt exactly from its type and seed,
  and +10 V reuses it.
- **Restatements:** a literal restatement is identical in pitch, rhythm and
  accent.
- **Vocabulary:** no tuplets below the threshold, more above it, and nested
  cells at high Complexity.
- **Determinism.**

### Tests changed, and why

| Test | R5c assertion | R6 replacement and reason |
|---|---|---|
| `test_motive_r5b` generated timeline | All 6/5/10/9 values of four plan labels occur at one setting | At least three temporal constructions. Labels now describe the result instead of being drawn independently. |
| `test_motive_r5b` bounded silence | Seed 1283678488 draws exactly the target count | Count within the Density budget. The intent (≥1/16, within length) is unchanged. |
| `test_motive` rhythmic characters | RegularMetric vs Nonmetrical **label** coverage, already deferred in R5c | Matched-seed behaviour: Attachment 1 covers the quarter grid more than Attachment 0 (passes). |
| `test_motive` rhythm complexity at maximum Density | Distance from sixteenths increases at all four levels | Distance increases through the binary range, and distinct written values increase at all levels. Tuplet values lie closer to 1/4 beat while being more sophisticated. |
| `test_motive` low-Complexity print order | Printed after asserting | Printed first. No assertion changed. |
| `test_motive` minimum Complexity, maximum Density | Deferred warning | **Stricter:** every committed base must be even. The note reports Space-driven rests that Variation adds (7 of 124 performances). |

The three `DEFERRED R5b` conditions from R5c are resolved:

- Low-Complexity spans not on the sixteenth grid: 887 of 2,000 → 0.
- RegularMetric coverage: replaced by the behavioural test above.
- Uneven maximum-Density bases at -10 V: 124 of 124 → 0. Seven Variation
  performances add Space-driven rests.

## 5. Performance and memory

Two back-to-back runs of each revision's audit benchmark on this machine
(`diagnostics/timing/matched-timing.md`), in µs:

| Cohort | R5c mean | R6 mean | R5c p99 | R6 p99 |
|---|---:|---:|---:|---:|
| Exact recall | 2.6–2.8 | 2.3–2.4 | 3.9–4.5 | 3.4–4.1 |
| v = .5 | 96–99 | 87 | 215–252 | 152–253 |
| v = .95 | 145–204 | 142–145 | 334–485 | 398–406 |
| Independent (+10 V) | 70–76 | 63–83 | 96–243 | 160–195 |
| Dense 16-beat, v = .9 | 335–382 | 320–361 | 883–906 | 841–872 |
| Composition/reset | 181–216 | 159–160 | 917–1,031 | 605–735 |
| Eight PLAYs (combined) | 775–881 | 829–962 | 1,939–2,146 | 2,141–2,176 |

- The R5c audit's budgets pass: p99 below 64 frames at 48 kHz for one PLAY and
  below 128 frames for eight. Single-sample maxima reach 1.1–1.8 ms in both
  revisions under load. These are measurements, not guarantees.
- The headless Rack probe measured 18.6 µs p99 per 64-frame block on the final
  build.
- The matched comparison measured composition at a mean of 55 µs in R6
  against 70 µs in R5c.
- The `Engine` grows by one pointer, to 224,704 bytes. Its separately
  allocated composer workspace is about 31 KB.
- `Score` and the snapshot sizes are unchanged.

## 6. Installation and backup

The development installation contained ten matching files and a valid
Authenticode signature. The plugin version stays 2.1.1, and the module and
plan schemas are unchanged. The host test used an isolated user folder with
Soccocore, Fundamental and the probe.

## 7. Saved patches and compatibility

- Committed motives keep their saved content. COMMIT, recall and Variation
  read the stored base, so R6 changes only *new* previews and independent
  recompositions at +10 V.
- Intermediate Variation of an existing committed motive uses the slightly
  revised Variation cost (§2).
- Three v6 Motives in a test patch migrated in the Rack host
  with identical events, written timelines, both hierarchies, RNG state and
  all 28 parameters.

## 8. Listening material

`diagnostics/listening/index.html` presents each case side by side, R5c and
R6, with identical settings and seeds. There are 12 cases of three motives
each, plus four Variation families at -10, -5, 0, +5, +9 and +10 V.

Each case provides:

- the module's own engraving (SVG);
- **performed** audio: the real PITCH, GATE, DYN and VEL output through a
  simple test synth at 96 BPM;
- **pitch-only** audio: equal durations at equal loudness, to judge each
  melody without rhythm or expression;
- text listings with harmonics, intervals and exact durations
  (`examples.txt`).

The headless Rack recording, a free-running Fundamental VCO through a VCA,
is in `diagnostics/rack-host`.

## 9. Limitations, trade-offs and open questions

### Completed

- The R6 composer.
- The shared vocabulary and hierarchy builder.
- The Variation guard.
- Tests, diagnostics, documentation and installation.

### Experimental, with coefficients chosen by inspection rather than listening

- Cell-family ramps and the unit cost.
- Interval-choice weights: goal, size, continuation, gap-fill, harmonic colour
  and oscillation.
- Form archetype probability.
- Selection weights.

### Measured trade-offs

- **Variation is more conservative around 0 V.** Mean distance is .023 against
  .037. Should the midrange be bolder? A lighter guard recovered little
  distance (.027) and reintroduced a complexity shift at high Variation.
- **Metric Attachment's alignment range is narrower than R5c's** (.068 against
  .114), although beat placement and syncopation are produced directly.
- **Coordination.** Leaps land on heavier notes slightly less often (lift
  +7.6 against +10.0 points). Stepwise departure from short notes is stronger.
- **Harmonic tension responds weakly to Complexity** (.356 → .393 mean
  Tenney height). A stronger pull toward the centre made heavy notes collapse
  onto h8–h9 oscillation, so it was softened. The otonal chord-versus-odd-
  harmonic distinction is a candidate for a clearer principle.
- **Literal restatement is rare** (2.4% of derived gestures). Most
  restatements are transposed or transformed.
- **Space-driven rests at extremes.** With high Space and Density, gestures
  compress into 32nd-note bursts between long rests. That is the intended
  meaning of Space, but it may be too extreme.

### Unverified

- No listening review.
- Rack screenshots were not captured. Earlier OpenGL captures were black, as in
  R5c.
- Expression on R6 material has not been audited separately; it passed the R5c
  checks. One informational systematic shift (mean VEL at high Variation) is
  reported, not failing.

### Questions for listening

1. Do the pitch-only recordings now have recognisable character, and do
   restatements read as the same idea?
2. Is the Complexity range (even values → dotted/additive → tuplets → nested)
   perceived as increasing sophistication rather than busyness?
3. Should the most complex rhythms be denser in irregular proportions
   (`irrational` divisions such as 10:7, from .9)?
4. Is Variation around 0 V too gentle?
5. Does low Metric Attachment sound independent or merely syncopated?

## 10. Review package

`soccocore-motive-r6-review.zip` uses portable relative paths:

- **Source:** the Motive sources (including `motive_composer.*`), the Rack
  integration, `plugin.cpp` and `plugin.hpp`, `res/Motive.svg`, `Makefile`,
  `plugin.json`, README, MANUAL and `docs/Motive`.
- **Tests:** all Motive tests and diagnostics, including the new
  `test_motive_r6.cpp`, `motive_r6_comparison.cpp`, `motive_r6_compare.py`,
  `motive_r6_examples.cpp`, and the Rack probe.
- **Diagnostics:**
  - `comparison`: both CSVs and the summary;
  - `r5c-audit-on-r6` and `r5c-audit-baseline`: the full audit outputs;
  - `timing`: the matched runs;
  - `listening`;
  - `rack-host`: the log, summary CSV and WAV;
  - `r5c-reference/src`: the R5c sources for rebuilding the baseline, used
    with `R6_BASELINE_SRC=diagnostics/r5c-reference/src`.
- **Excluded:** executables, DLLs, private patches and signing files.
