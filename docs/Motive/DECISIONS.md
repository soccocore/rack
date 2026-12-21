# Motive decisions

## R6 implementation status: implemented and installed; experimental where noted

R6 replaces the composer. The meter is chosen first, and a germ cell of pitch
and rhythm is restated and transformed. One contour and a Tenney-height path
place the structural pitches, and Complexity selects a vocabulary.
Variation, expression, performance, notation, persistence and the Rack adapter
keep their interfaces. All suites pass, and the R5c audit passes 24 of 24 checks
on R6 bases. See the [R6 design rationale](R6-DESIGN.md) and the [R6
implementation report](R6-IMPLEMENTATION-REPORT.md). The R5c sections below
remain accurate for Variation, which R6 changes only as listed here. Statements
about how R5b and R5c composed a base motive are superseded.

### Implemented: composition order

1. **Metre:** `MetricHierarchy` and `buildMetricStructure` are unchanged and
   build the tree first. Compound meters enter at the triplet threshold.
2. **Attack count:** drawn from the Density budget with triangular weights. No
   other control changes it.
3. **Contour and closure:** one trajectory, mapped onto the Range. Closure
   type is chosen with Complexity-dependent weights.
4. **Form:** gestures are derived (repetition, sequence, inversion,
   retrograde, widening or narrowing, augmentation or diminution, rotation,
   fragmentation, extension) or contrasting. The AA, ABA and ABA′B′
   archetypes have probability `.3(1 - c)`.
5. **Time:** each gesture's sounding span and trailing rest are snapped to the
   meter's positions. Beats are preferred in proportion to Metric Attachment
   and avoided below 35%. Exact restatements reserve their room.
6. **Cells:**
   - D equal units, in nine pattern families plus nested cells.
   - Cells are rotated toward the meter (Attachment > .375) or against it.
   - At c = 0, onsets blend Euclidean evenness and metric weight by
     Attachment.
7. **Silence:** Space keeps the R5b target mapping. Rests use the meter's
   quantum or the cell's units, never 1/960 beat.
8. **Pitch:**
   - Gesture beginnings, climax, secondary climax and ending are placed first.
   - Derived gestures restate transformed intervals.
   - Original gestures move toward the next structural pitch.
   - Over-wide leaps fold by octaves.
   - The climax is unique unless a literal restatement repeats it.
9. **Selection:** the best of three candidates by `melodicQuality`. This is
   also `compositionQuality`, which Variation's cost uses.
10. **Description:** the plan's curves, form, cells, labels and transform flags
    describe the result. The contour is time-warped onto the realized climax.

### Implemented: one vocabulary definition

| Item | Value |
|---|---|
| Triplets | `kTripletComplexity` = .35 |
| Quintuplets | `kQuintupletComplexity` = .42 |
| Septuplets and two odd levels | .62 |
| Divisions unrelated to their span | .9 |
| Grid | `kRhythmGrid` = 6720 per beat |
| Units | Numerator 1 or 3 times a power of two |
| Below .35 | Binary values on the 1/16-beat grid |

The composer and Variation (`familiesAvailable`, `binaryLimit`) share these
definitions.

### Implemented: one gestural hierarchy principle

Each gesture holds beat-level segments: the events that begin in the same
metric beat. An exact tuplet (3:2, 5:4, 6:4 or 7:4) is recorded only for equal
values that complete a binary span. The composer adds outer and inner nodes
for nested cells. Variation keeps the committed tree when the written rhythm
is unchanged. Legacy inference uses the same builder.

### Implemented: Variation changes

- The cost penalises changes in written-rhythm (mathematical) complexity
  (weight 1.2) as well as overall complexity.
- Above .35, Variation may use one binary level finer than the base, not an
  unlimited number.

### Experimental

- All weights in the composer.
- The more conservative Variation around 0 V: mean distance .023 against .037
  in R5c.
- The narrower Metric Attachment alignment range.

Listening review is pending.

## R5c implementation status: implemented and installed; experimental where noted

R5c replaces the earlier interpolating Variation with hierarchical,
correspondence-tracked development of the committed motive. It is built on the
R5b rhythm generator, whose Complexity calibration is still unfinished (see the
R5b status below), so the installed R5c build inherits those R5b limitations.
The nine test executables passed with three deferred R5b warnings. Both final
audits passed all 24 checks. The signed plugin also passed a headless Rack
signal and patch-migration test. Section headings below separate what is implemented from
what is experimental or unfinished. Measurements are from the latest
`make r5c-audit` run (792 performances per Variation voltage; see the
[R5c implementation report](R5C-IMPLEMENTATION-REPORT.md)).

### Implemented: committed musical identity

COMMIT stores one base score. Every PLAY derives a performance from that base and
never writes back to it. `preservesCommittedIdentity()` rejects any candidate
that changes the length, written length, Settings, metric tree, rhythm hierarchy
or metric seed, or the Density attack budget. A candidate is also rejected if
its score or written timeline is invalid, if it does not begin with a note at
beat 0, if its attack count leaves a realized budget, or if it adds written
silence when Space is 0. Variation −10 V recalls the committed score,
hierarchies and interpretation exactly. Saved patches store the base, plan,
skeleton and RNG state. Older plans (version ≤ 3) infer a skeleton
deterministically on load. R5a-era patches (module data version 6) migrate to
version 7 without changing events, written time or parameters.

### Implemented: invariant metrical hierarchy

The metrical hierarchy belongs to the committed motive and is identical in every
variation, including Independent recomposition. Independent recomposition calls
`compose()` with the committed Settings and the base as a metric reference.
Rhythmic operations move durations only within that tree. The audit found 0
metric violations across all 15,840 audited variations.

### Implemented: melodic skeleton

`buildMelodicSkeleton()` marks structurally important attacks and stores their
function, gesture, degree, relative position and importance:

| Function | Importance | Rule |
|---|---|---|
| Anchor | 1.00 | First attack |
| PrincipalArrival | 0.94 | Attack nearest the plan's peak position |
| Resolution | 0.88 | Final attack when closure is Complete or Motivic |
| Destination | 0.88 | Final attack when the phrase stays open |
| GestureBeginning | 0.82 | First attack of each later gesture |
| LocalClimax | 0.76 | Nearest the secondary peak (Secondary or Multiple climax) |
| Destination | 0.68 | Last attack of each gesture |
| CharacteristicInterval | 0.62 | Leap of at least four scale degrees |

`structuralContext()` combines the skeleton with metric weight, syncopation,
hierarchy depth, tuplet family, acceleration, gesture boundaries and adjacent
rest functions. Performance timing and expression use this context.
Non-skeletal attacks that are short, weak and not acceleration destinations are
ornamental.

### Implemented: structural function versus exact pitch

Pitch changes respect the skeleton. Skeletal attacks change with probability
`1.6·s²·(1 − importance)`, recorded as `StructuralPitch`. Non-skeletal attacks
change with probability `.15 + .65·s`. Here `s` is the strength of the melodic
operation (Variation for the Melodic strategy, `.5 + .5·v` inside
Transformational). Replacement pitches favour low Tenney height and small
motion. After a transformation, `remapSkeleton()` carries each function to its
corresponding varied attack, so a function can survive a pitch change. At +5 V
the structural-function retention is 0.978 while structural-pitch retention is
0.346. From −5 V through +5 V, function retention exceeds structural-pitch
retention by 0.191 on average and is at least as high at all 11 settings. Ornamental pitches change about
0.28 more often than principal functions.

### Implemented: hierarchical rhythmic transformation

Rhythmic operations act on runs of sounding notes inside one gesture (local
subdivision groups) or on whole gestures:

- rotation or reversal of a run's durations;
- redistribution between neighbours, either equalizing them or moving 1/4,
  1/8 or 1/16 beat from one to the other. When triplets are permitted it can
  also move 1/6, 1/12 or 1/2 beat. Only 1/4 and 1/8 are used when Metric
  Attachment is at least 50%;
- family replacement, which equalizes an uneven run or turns an even run into
  dotted (3:1) or triplet (2:1) long–short pairs;
- augmentation of one gesture by 1/2 or 1/4 beat with proportional diminution
  of another (gesture exchange). When triplets are permitted, 1/3 beat is also
  allowed, and 1 beat above v = .6.

All results stay on the bounded rational grid and inside the metric tree.

### Implemented: Variation strategies and selection

Ten strategies are available: Exact, Interpretive, Articulative, Melodic,
Rhythmic, SilenceCentered, Elaborative, Reductive, Transformational (2–4
combined operations) and Independent. Their weights depend on Variation `v`
(0 at −10 V, 1 at +10 V); `bell(v, c, w)` peaks at `c`:

| Strategy | Weight (0 when not applicable) |
|---|---|
| Interpretive | `.05 + 1.6(1 − v)²` |
| Articulative | `.9·bell(v, .25, .22)` with at least two attacks |
| Melodic | `1.1·bell(v, .4, .25)` |
| Rhythmic | `1.1·freedom·bell(v, .45, .25)` with note runs or two or more gestures |
| SilenceCentered | `bell(v, .45, .25)` when the base has rests; otherwise `(.2 + .6·Space)·bell(v, .45, .25)` when Space exceeds 5% |
| Elaborative | `.9·freedom·bell(v, .55, .25)` with budget room and a splittable note |
| Reductive | `.9·freedom·bell(v, .55, .25)` with budget room and two or more attacks |
| Transformational | `1.2·v²` with at least two attacks |
| Independent | `1.5·v⁶` |

`freedom` is `unit(complexity / .1)`, so rhythm-changing strategies vanish at
minimum Complexity.

Intermediate PLAY evaluates at most four candidates on the audio thread, or
two if the committed count or budget maximum exceeds 16. Independent composition
uses three realizations normally; for larger motives it uses two at +10 V or
one when competing with other proposals. Preview composition still uses three.
Neither elapsed time nor trigger history changes this budget. Each non-Interpretive
strategy is tried at most once. A candidate whose transformation is infeasible
falls back to Interpretive. The lowest cost wins, and a later candidate within
.04 of the best replaces it with probability .3. The cost is:

```text
(1.5 + 1.5v⁴)·|overall − .36·v^1.6|
+ .8·max(0, gestural − .5v²) + .9·max(0, structural − .55v³)
+ .25·quality loss + .8·|complexity change|
+ .5·|alignment change|·unit(attachment + .3) + .3·coherence loss
+ 1.2·silence change beyond tolerance (+2 if silence is added at Space 0)
+ .02·noise
```

Above 0 V the mode may rotate, with probability `2(v − .5)`, which reaches 1 at
+10 V.
+10 V always performs Independent recomposition. If every candidate fails, the
committed score plays with a fresh light interpretation. The realized strategy
is reported separately from the selected one. Interpretive performances fall
from 719 of 792 at −9 V to 131 at +5 V. Independent recompositions rise from 3
at 0 V to 452 at +9 V and 792 at +10 V. The interpretive fallback rate is about
1–5%.

### Implemented: elaboration and reduction

Elaboration splits a note at 1/2 or 3/4 of its length. When triplets are
permitted it can also split at 2/3, 1/3 or 1/4. The new attack is a
Repetition, Passing, Neighbor or Anticipation tone with 55% of the source
accent. Reduction merges ornamental
attacks into their predecessor. Skeletal and important attacks resist reduction,
and an unsupported leap that remains afterwards is repaired by step. Both
respect the committed Density budget. Measured attack-count changes:

| Region | Changed | Inserted | Removed |
|---|---|---|---|
| Low (0 < v ≤ .35) | 111 of 5,544 | 85 | 67 |
| Medium (.35 < v ≤ .7) | 913 of 5,544 | 786 | 629 |
| High (.7 < v < 1) | 1,298 of 3,960 | 1,407 | 1,397 |
| Independent | 369 of 792 | 598 | 603 |

### Implemented: silence transformation

Every written rest is classified as one of:

| Function | Meaning | Resistance |
|---|---|---|
| Breath | Short rest inside a gesture | .2 |
| Hesitation | Rest of at least half a beat inside a gesture | .5 |
| Interruption | Rest of at least a quarter beat, or in the second half | .5 |
| Punctuation | Short boundary rest, or rest after an arrival | .75 |
| Separation | Boundary rest of at least a quarter beat | .8 |
| Structural | Boundary rest of at least .75 beat, or after an arrival | .92 |
| Terminal | Final rest | .7 |

Silence operations are duration change, displacement, fragmentation,
consolidation, introduction and removal. Introduction requires Space > 0.
Total silence must stay within `(.05 + .4v)·max(committed silence, length/8)`
of the committed amount. A base without rests may gain only a small,
Space-dependent amount.
Mean rest-region IoU against the base is .986 at low Variation, .937 at medium,
.830 at high and .610 for Independent. Structural-rest retention is 1.000, .993,
.882 and .565 in the same regions. Rests are written exactly and played as
silence. The audit found 0 playback violations over 6,754 rest regions.

### Implemented: event correspondence

`VariationCorrespondence` records, for each varied attack, its base source,
link (Retained, Elaborated, Merged or Inserted) and operation. For each base
attack it records the target and link (Retained, Elaborated, Merged or
Removed). Independent recomposition uses a bounded banded alignment
(`alignAttacks`) instead. Performance timing and expression follow the
correspondence, so retained attacks keep their committed interpretation in
proportion to Variation. The audit found 0 correspondence violations.

### Implemented: Variation-distance measurement

```text
surface = .22 pitch + .14 displacement + .14 duration + .10 insertion
          + .12 silence + .14 articulation + .14 expression
expression = .35 accent + .25 timing + .4·unit(1.5·curve)   (16 warped points)
gestural = .30 gesture + .30 subdivision + .20 displacement + .20 insertion
structural = .45 function + .35 skeletonPitch + .20 gesture
overall = .45 surface + .35 gestural + .20 structural
```

Mean overall distance rises monotonically with every voltage step: .0013 at
−9 V, .0371 at 0 V, .1328 at +5 V, .2620 at +9 V and .3174 at +10 V. The rank
correlation with Variation is 0.903. Individual performances need not be monotonic.

### Implemented: interaction with Complexity, Density, Metric Attachment and Space

Variation is measured against cached baselines of the committed base so it does
not systematically move the other controls:

- **Complexity:** rhythmic freedom scales with committed Complexity. New triplet,
  quintuplet, septuplet and nested-triplet families need Complexity of at least
  .35, .42, .62 and .62. Other odd divisions are never introduced, although
  families already present in the base remain available. Below .35, a
  variation cannot introduce a binary subdivision finer than the sixteenth or
  the base's own. The cost penalizes the measured Complexity change (weight .8).
- **Density:** elaboration and reduction stay within the committed attack
  budget.
- **Metric Attachment:** alignment change is penalized in proportion to
  attachment. Strong attachment restricts redistribution to 1/4 and 1/8.
- **Space:** silence is never added at Space 0. Elsewhere it stays within the
  tolerance above.
- **Articulation:** `balanceArticulation()` redraws the legato count
  symmetrically around the committed proportion. The mean legato fraction is
  .715 in the base and .713, .707 and .700 at low, medium and high Variation.

The independence analysis has 0 pooled flags. Of 704 rows (including the
pooled rows), 23 subgroups are flagged: 0 low, 3 medium, 16 high, 4 Independent.
In flagged high-Variation subgroups, pitch range widens by 0.33–0.46 degrees.
In the medium region, mean velocity with high Metric Attachment is 0.11 V
lower. Light ornamental accents are intentional, but the observed subgroup
differences are not proven to come exclusively from them.

### Implemented: expressive interpretation

Structural expression (R5c §44–47) derives accents and timing from the
structural context:

- A motive-level metric stance, `clamp(2·(punctuation − expectation))`, either
  reinforces or understates the meter.
- PrincipalArrival, LocalClimax, Destination and acceleration destinations gain
  emphasis. Resolutions are more often unaccented.
- Ornamental attacks are limited to Light emphasis.
- Performance importance blends 40% structural context.

`varyExpression()` pairs gesture breakpoints one to one when the gesture
structure is unchanged. It interpolates each destination's relative position and
each value from the committed curve. This removed a −0.03 V dynamics bias caused
by sampling a moved peak. Rest boundaries remain exact (the conservative R5a
behaviour).

### Implemented: rational notation and tuplets

The engraver spells exact rational durations on the binary grid down to 128ths,
with dots and ties. Odd divisions become tuplets, taken from metric or gestural
evidence where available:

- 3, 5, 6 (6:4), 7, 9, 11 and 13;
- larger composite divisions nest (for example, 15 becomes 3:2 containing three
  5:4 groups), up to two levels;
- `n:m` labels are used for nested tuplets and n ≥ 9;
- a bracket is drawn unless one beam spans exactly the tuplet.

Durations with no exact conventional spelling at a resolution of up to 2²² ticks
per beat fall back locally to exact proportional segments. The display heading
reports "· N proportional", and hovering explains it. Spacing is strictly
proportional. Rests, ledgers, slurs and marks avoid collisions where they can;
remaining collisions are counted by category.

### Performance characteristics

`Engine::start` prepares the score synchronously and renders the first attack
without a queue or look-ahead. COMMIT and reset invalidate the cached baseline;
the first intermediate PLAY measures it once. Metric queries follow a
root-to-leaf path, keeping the strongest coincident boundary. Alignment uses
two cost rows and a fixed ±24 band of back-pointers. Expressive time fitting
uses bounded piecewise-linear steps with a bracketed fallback.

Mean time for the shared benchmark (128 seeds × 8 repeats per PLAY cohort):

| Case | R5b (µs) | R5c (µs) |
|---|---|---|
| Exact recall | 2.6 | 3.9 |
| v = .5 | 88.9 | 120.3 |
| v = .95 | 107.0 | 166.1 |
| Dense 16-beat motive, v = .9 | 702.4 | 335.2 |
| 8-start burst (aggregate) | 1,712.3 | 805.0 |
| COMMIT + PLAY | 223.5 | 114.1 |
| Composition/reset | 284.4 | 210.2 |

The slowest individual PLAY cohort p99 was 692.2 µs, with an observed
maximum of 868.4 µs. The eight-start aggregate p99 was 1,898.1 µs, maximum
2,317.0 µs. Playback averaged 0.042 µs/sample versus 0.041 in R5b.
Stage means were 8.2–11.3 µs for composition-changing transformations,
3.6 µs for alignment, 2.9 µs for distance and 4.7 µs for scoring. Layout
averaged 94.1 µs (1,386.2 µs maximum). An `Engine` occupies 224,680 bytes
plus two reusable 109,336-byte `Score` buffers.

### Limitations and unfinished work

- **Inherited from R5b (not addressed):**
  - Complexity calibration is incomplete.
  - Some base rhythms at low Complexity are not sixteenth-even (887 of 2,000).
  - The 1/960-beat silence allocation makes about 60% of audited layouts
    contain proportional segments.
- **Audio-thread latency:** both 1,024-burst audits met the 128-frame p99
  target at 48 kHz. An earlier 192-burst run missed it (3,191.4 µs p99).
  These are measured budgets, not guaranteed deadlines under host load.
- **Expression:** mean DYN at written attacks shifts by −0.016 V for Melodic
  and −0.048 V for Transformational material, despite no pooled flag.
- **Engraving:** strict proportional spacing leaves overlapping noteheads in
  crowded passages (16,782 major collisions over 16,896 audited layouts). This
  is reported by category rather than hidden.
- **Musical review:** the audit cannot replace listening; musical success is
  not yet established beyond the automated measures.

## R5b implementation status: experimental, not release-ready

R5b currently implements generated metrical and gestural hierarchies, exact
written rests, rational subdivision durations, Metric Attachment and Space
controls, separate mathematical/compositional/coherence measures, and a
bounded three-candidate selection pass. It is not complete or installed:
the measured Complexity output remains far below its target, contextual
reference bounds are placeholders, and the latest engraving diagnostic did
not complete. Metric Attachment now shows a monotonic population response at
the four tested settings. R5c (above) is built on this R5b state; the R5b
calibration work is still outstanding.

The full balanced audit generated 163,360 valid scores with zero validation
failures. The balanced Complexity grid contains 120,960 samples. In its
360-sample-per-level response cohort at 60% Metric Attachment and 30% Space,
mean overall complexity is 0.333 at -10 V, 0.398 at 0 V, and 0.433 at +10 V
against targets 0.00, 0.43, and 0.90; three local reversals remain. In the
1,200-sample controlled Metric Attachment sweep (100 samples in each of 12
cells), alignment increases monotonically across 0%, 30%, 60%, and 100%:
0.290/0.358/0.365/0.373 at -10 V, 0.246/0.343/0.362/0.384 at 0 V, and
0.232/0.320/0.364/0.381 at +10 V. In the 1,200-sample Space sweep, mean
written silence is 0 at Space 0, then 0.119-0.124, 0.321-0.327, and
0.693-0.717 at Space 0.3, 0.6, and 1.0, close to targets 0, 0.125, 0.325,
and 0.700. See the R5b implementation report and CSVs for the full results.

## R5a: exact musical time and rhythmic architecture

R5a establishes the exact written score, independent rhythmic hierarchies,
and rest-aware playback. R5b extends this foundation, and R5c (above) adds
hierarchical count-changing Variation, structural expression and rational
notation. Statements below about Variation and notation describe R5a behaviour
that R5c has since replaced.

- `RationalBeat` stores reduced signed 32-bit numerators and positive 32-bit
  denominators. Checked operations use 64-bit intermediates and throw on an
  invalid denominator, division by zero, or a reduced result outside that
  domain. Inputs equal to the minimum signed 64-bit integer are rejected.
  Exactly representable legacy ticks convert at 96 ticks per beat; conversion
  back fails rather than rounding when the fraction is not representable.
- The written timeline stores notes and explicit rests separately from the
  attack-indexed pitch and expression arrays. Written onset and duration are
  exact fractions; note-oriented doubles are compiled caches. The existing
  generators choose bounded integer-grid attack boundaries and write exact
  rational note/rest durations directly to the timeline before pitch
  composition and candidate evaluation. Space allocation is rounded to
  1/960-beat units to bound fraction growth; note proportions are then
  distributed with exact rational arithmetic. Provisional attack shaping and
  the rhythmic vocabulary still depend on the legacy grid, so unrestricted
  rational-first attack placement is not yet implemented. Variation
  conservatively retains the written rhythm of rest-containing and non-tick
  scores below maximum Variation.
- Playback compiles rest boundaries before starting and keeps pitch and
  velocity through silence. Expressive timing is fitted inside each uninterrupted
  sounding passage, including after rubato. Performed note ends are distinct
  from inter-onset intervals and from articulation-shortened gate ends.
  Expression reaches the written boundary when a rest begins and follows the
  clock through the silence; the display cursor always follows the steady
  clock. Legacy-compatible rests have basic vector symbols;
  unsupported rational notation displays an explicit warning instead of a
  falsely rounded rhythm. An engraving regression verifies that a nine-beat
  rest crossing a system break is spelled continuously across both systems
  without note ties or beams, and triggers none of the current collision or
  bounds checks. That fixture was also inspected as SVG and played in Rack
  with a scope on GATE and TRIG. The checks are not a general collision proof.
- Intermediate Density selects a bounded triangularly weighted attack count.
  For four beats, the half-width profile at -10, -8, -5, 0, +5, +8 and
  +10 V is respectively 0, 1, 1, 2, 2, 1 and 0 attacks, linearly
  interpolated, scaled by the square root of length / 4 and rounded. Endpoints
  remain fixed. A small feasibility weight considers the planned metrical
  grouping and overall dramatic strength before detailed gestures are built;
  it does not compose every possible count. Intermediate Variation preserves
  the committed attack count. Minimum Variation preserves the exact written
  timeline and both hierarchies; maximum Variation composes independently
  inside the Density budget.
- Metrical and gestural hierarchies are separate fixed-capacity score data.
  Metric nodes represent exact independent time spans, including binary or
  ternary beat subdivisions. Gestural nodes refer to
  exact written-event boundaries and preserve successful hierarchical rhythm
  decisions; other generators receive a minimal explicitly inferred tree.
  Tuplet nodes can record nominal unit and actual-to-normal relationships.
  Normal composition still begins with legacy tick-based rhythmic generation;
  broader rational generation and complete tuplet notation are future work.
- Schema 7 persists the exact written timeline, attack budget and both
  hierarchies. Schemas
  2-6 still migrate from their note-oriented 96-tick representation. The new
  named Character representation defaults Metric Attachment to 0.6 and Space
  to 0.3; old six-element arrays remain supported.
  Early schema 6 data without hierarchies is reconstructed as inferred;
  partially missing or invalid hierarchies are rejected.
- On the current Windows build, `Score` is 105,232 bytes, `Engine` is 213,096
  bytes, and the Rack adapter reports a 315,752-byte snapshot, 947,280-byte
  snapshot ring and 1,373,960-byte Motive instance. Audio snapshot publication
  writes directly into the producer-owned slot. Rack adapter fixtures with
  multiple large Score/Engine copies must keep those values off the default
  Windows test stack.
- Exact-time, R5b mathematics/hierarchy, engraving and adapter tests pass.
  These tests verify invariants, not perceptual success. The full R5b audit
  measured Engine reset at roughly 110-133 us mean per Complexity level
  (three-candidate generation included); p95 ranged roughly 330-424 us and
  p99 438-582 us in this run. See the report for the methodology and
  R5a-comparable limitations.

## R3 development

- VEL holds an onset-calculated 0-10 V velocity between attacks. Intended
  emphasis is saved with each accent; older expression schemas retain their
  original DYN evaluation.
- ADV opens Instrument, Expression, and Character pages. Drag the sliders;
  double-click one to reset it, click the preset label to cycle presets, or
  click RESET to restore the current page. Instrument and Expression settings
  affect rendering without recomposing; Character settings affect new previews.
- Default local emphasis has tempo-adjusted durations of approximately 45 ms
  for light emphasis, 75 ms for ordinary or strong accents, and 120 ms for
  marcato, shortened when the written event cannot accommodate them. Playback
  timing can scale these durations slightly. DYN is slew-limited for R3 plans.
- Gate separation, minimum gap, force retrigger, velocity calibration, and
  expression depth are independent of committed musical identity. Rubato is
  sampled on PLAY and does not change the stored base.
- R3 validation remains incomplete: the existing patch reopened and the new
  panel was seen in Rack, but Advanced-page interaction has not been verified.
  The sample-accurate envelope cases are examples,
  not a substitute for the full requested downstream converter and instrument
  preset audits. Do not treat diagnostic envelope models as proof of audibility.

For a modular patch, use GATE to drive an external envelope, DYN to control a
second VCA, and VEL when a separate onset-held intensity signal is useful.
For MIDI conversion, connect PITCH, GATE, and VEL to a compatible converter.
Force Retrigger can add a short gate interruption for every attack; repeated
pitches receive a technical interruption even when it is off. Converter
scaling and retrigger sensitivity vary between modules and require testing.
The Instrument presets are Modular Fast, General, Slow, MIDI Velocity, and
MIDI Continuous; manually adjusted values show Custom. Character presets are
Balanced, Lyrical, Restrained, Assertive, Detached, and Mercurial.

The corrected handoff is in `Motive_corrected.zip`. The following choices
were confirmed for this local development build:

- COMMIT (formerly RESET) stops playback and copies the silent Compose
  preview exactly into the stored base and performance. Simultaneous
  COMMIT and PLAY starts a performance from that committed base.
- Length, Density, Complexity, Range and Mode regenerate the Compose preview
  when their effective controls change, at a display update rate of 60 Hz.
  Unchanged controls leave the preview stable. Preview generation has its
  own random state and cannot change the active performance.
- Every PLAY (formerly START) applies Variation, including the first PLAY
  after COMMIT. The Play screen shows the actual performance.
- One wide display has clickable Compose, Play, Base and ADV tabs. Base shows
  the committed motive before Variation, independently of the performance.
  Changing any of the seven knobs selects Compose; a COMMIT button press
  or trigger selects Play, taking priority over simultaneous knob changes.
  Base is selected only manually. Ordinary CV modulation and PLAY triggers
  do not change screens. Initial view is Compose.
- The 16 HP panel has a 75.28 x 47 mm display. Row centers are 12 mm
  apart and column centers are 13 mm apart. The upper pair of rows
  groups BPM, Length, Density, Variation and Commit with their inputs;
  the lower pair groups Complexity, Range, Mode and Play with their inputs.
  Pitch, Gate, Trigger and Dynamics run down the right edge; VEL occupies the
  previously blank bottom position below Variation. The display
  divider uses Rack's LedDisplay frame at the same height and horizontal
  margin as Quantizer and Generator. The two-line title uses their size and
  vertical positions. The score display aligns with Quantizer's harmonic
  cells at its top and bottom; its inset lower line remains separated.
  The four screws are one Rack grid space in from the panel edges.
  Bottom ports are at 112 mm and the output box
  bottom is at 117.5 mm. Seven knob arcs and nine
  vertical lines identify the corresponding inputs. Lower control labels are
  centered between the upper inputs and lower controls. COMMIT and PLAY each
  have a momentary button and an independent trigger input. Simultaneous
  PLAY edges start one performance; holding either source leaves the other active.
  A connected CV overrides its knob even at 0 V. The knob and its label
  turn gray until disconnected; the knob retains its manual setting.
- The clef follows the supplied StringClef image, using a fixed-aspect
  reconstruction of the existing vector design. Staff spacing is exactly
  proportional to cents; ledgers repeat the eight-note octave vocabulary.
  The reference space is one quarter of the staff height, not a replacement
  for its unequal harmonic spacing. All score symbols use that shared scale.
- All three screens show every event in the entire motive. Horizontal
  positions are proportional to written time. The layout compares one and
  two systems and chooses a break near the midpoint when the latter offers
  meaningfully larger notation. Both systems use the same pixels per beat;
  the shorter system is not stretched. Ties, slurs and hairpins continue
  over a break without additional attacks. The PLAY cursor uses the steady
  transport position; the sounding event's written notehead is highlighted
  independently while the gate is high, using performed score position to
  select tied components. Playback display state is sampled at up to 60 Hz,
  so very short notes or gaps may not appear in every frame.
  Stem direction uses displayed pitch, with a shared direction and limited
  slope for each beam. Beam groups use beat, gesture and available additive
  hierarchy information; this is the integration point for future explicit
  rhythmic-hierarchy data. Complete equal triplets share a numeral.
  Notation layout is cached on the display thread until relevant score
  content, expression, interpretation or display size changes.
- Expressive notation uses vector-drawn tenuto, accent and marcato symbols
  opposite stems near their noteheads, as do staccato and portato. Combined
  marks stack outward from the attack; tied continuation heads do not repeat
  them. Slurs follow connected runs, and hairpins occupy a lower region.
  Hairpin endpoints use musical time, including positions inside notes; the
  combined motive/gesture trajectory is simplified and short hairpins may
  be omitted. The three tabs use their own stored expression plans. R3 accent
  and marcato markings use the committed categories rather than a fixed-tempo
  voltage. Noteheads are never moved away from proportional time.
  Collision handling is bounded and does not exhaustively compare every
  curved symbol or flag. Extremely dense scores can become very small and
  may still contain collisions; individual tuplet fragments can require
  separate numerals.
- Written notes retain their full rhythmic spans. Playback is predominantly
  legato, with optional rearticulated, portato and selectively staccato gate
  interruptions at the ends of performed events. A one-note motive remains
  fully gated. TRIG still marks every performed onset, not tied continuations.
  Preview, variation and older saved motives use the same 96 ticks per
  quarter-note beat. A bounded display-only search weighs symbol count,
  dots, triplets and obscured beat boundaries when spelling exact durations.
  Below -3 V Complexity, newly generated
  straight-grid durations are written using straight values and ties instead;
  legacy durations that cannot be spelled that way retain their exact timing.
  Hovering shows the resulting beats.
- A fresh instance generates a base. Compatible saved bases are restored;
  incompatible earlier Motive state is rejected with a warning and regenerated.
- BPM ranges from 15 to 480 in whole numbers for the knob, text edits
  and CV. The former precision switch's parameter ID is reserved.
- Range is 1-32 scale steps: at 1 the available pitches are the center and
  the degree above; 32 spans four octaves around the center.
- At maximum Variation a fresh composition retains the stored density and
  range. Accidental similarity is allowed.
- State version 5 stores the committed plan, expression (schema 4), and
  performance interpretation (schema 1). Versions 2 and 3 reconstruct
  expression and performance deterministically without changing
  saved pitches; malformed expression metadata is warned about and similarly
  reconstructed. Version 4 preserves its expression curves and reconstructs
  missing performance information. Earlier expression metadata has directional
  change and curvature inferred from the stored breakpoints. Invalid
  performance metadata is warned about and reconstructed independently.
  Version 3 continues to store the committed musical plan.
  For version 2 or
  invalid/missing metadata, infer contiguous groups, register contour and
  closure without RNG draws. Mark the plan inferred; other curves are neutral.
  The nested motive-plan schema is now version 2 and stores rhythmic character,
  metric hierarchy, metric strength and complexity target. Schema 1 plans
  receive a deterministic rhythmic interpretation without regenerating notes.
  Expression schemas 1 and 2 retain the former 0.60 V accent depth and
  evaluation behavior; schema 3 stores the accent depth explicitly, and schema
  4 adds intended emphasis categories.
- The composer chooses a plan, then compares three realizations. Ten
  trajectory families, fifteen gesture architectures, seven climax types
  and seven closures replace the universal late arch and tonic ending.
  Architecture names describe the opening relationships; long motives can
  develop further. One to three attacks use a single gesture. Register,
  harmony, interval, density, rhythm, accent, surprise and instability can
  reinforce, oppose, displace or take over from one another, or move
  independently. Curves use elapsed beats divided by phrase length.
- Eleven proportional cell types feed a first timing pass. The second
  applies density and irregularity, source transformations and ending
  behavior. Structural pitches precede ornamental filling. Recurrence and
  range constraints can override local targets; peaks are preferences.
- The maximum-density paired-duration special case has been removed. Nine
  overlapping internal rhythmic intentions influence cells and selection:
  regular, syncopated, additive, proportional, well-formed, balanced irregular,
  gestural, fragmented and nonmetrical. At higher Complexity, regular and
  syncopated intentions can anchor attacks to one- or two-beat segments;
  additive intentions use 2+2+3, 2+3+2, 3+2+2, 3+4 or 4+3 segments.
  Counts may move between segments, so this does not impose half-beat pairs.
  Well-formed intentions can use a balanced distribution of two feasible tick
  durations. Balanced-irregular intentions can repeat a half-cycle without
  making its intervals equal. These constructions fall back to the existing
  quantized grammar when the count or time budget cannot support them.
- Melodic roles weight pitch distance, scale steps and reduced-ratio Tenney
  height differently. Direction, leap recovery, repetition, structural
  harmony, modal return and recurring rhythmic ratios also influence selection.
- Density maps linearly to `round(1 + (4 * beats - 1) * (volts + 10) / 20)`
  attacks. Four beats give 1, 9 and 16 attacks at -10, 0 and +10 V.
  At minimum Complexity, attacks start at beat one and are distributed
  as evenly as possible on the coarsest straight-note grid that fits the
  length and attack count. Below -3 V, increasingly frequent balanced
  split-and-merge transformations follow the planned cells, creating shorter
  and longer straight values while preserving count and total length. When
  a split-and-merge cannot fit, balanced straight-grid shifts provide another
  way to develop the rhythm; related cells can recur or be reversed.
  Between -3 V and the midpoint, dotted values and aligned groups of three
  equal triplets can gradually enter. At the midpoint the grid is at most
  two binary subdivisions finer. Above +8 V, increasingly free timing
  can include incomplete triplets; +10 V retains the free high-complexity
  generator. Intermediate Variation may change the count; zero and maximum
  Variation retain the density-derived count. The spacing floor remains
  1/16 beat.
  Loading older bases quantizes their rhythm, retaining pitches, note count
  (up to 256) and total length. Exact recalls keep that quantized base.
- Intermediate Variation develops groups from the base, evaluating sounding
  pitch, intervals, direction, accent, timing, grouping and harmonic shape.
  These are musical preferences, not hard guarantees of perceived similarity.
- The outputs are pitch, gate, note trigger and DYN. The former EOC jack
  is removed, with its numeric output ID reserved and held at 0 V so other
  ports keep their IDs. Gates/triggers are 10 V; note triggers last 1 ms.
- DYN retains the former accent output ID and is continuous expressive voltage
  centered at 5 V and bounded to 2-8 V. It starts at 5 V, holds its final
  value when idle and uses a 10 ms smooth transition on PLAY/retrigger. It is
  independent of GATE and TRIG, including during gate interruptions.
- Expression is generated after score selection, stored with each score and
  evaluated from bounded musical-time data. The existing Accent plan shapes
  a subtle motive curve; gesture destinations are chosen from structural,
  duration, pitch, harmonic and rhythmic significance. Related gestures can
  inherit transformed expressive shapes. Piecewise cubic Hermite curves use
  shared, limited slopes; selected positive and negative accents use smooth,
  bounded local pulses. Depth constants are 0.90 V motive, 1.50 V gesture,
  and 2.60 V for new accent plans before nonlinear pulse compression and
  tempo-sensitive attenuation. Generated pulses begin no earlier than the
  written attack and include positive and negative emphasis at several
  strengths. These coefficients are experimental, not guarantees of audibility
  with every envelope and VCA. Use GATE to drive the envelope and DYN as a
  control signal for its VCA or another modulation destination.
  Tempo-sensitive detail is smoothed during live
  tempo changes. Minimum Variation recalls the stored plan exactly; higher
  Variation can reinterpret expression, occasionally without changing notes.
  The evaluator uses bounded binary searches and a fixed neighborhood of
  accents rather than scanning the score on every audio sample.
- A fixed-capacity performance plan separates written onsets from performed
  onsets and stores correlated phrasing, timing and articulation preferences.
  Context-sensitive shape and accent weights use gesture direction, harmonic
  relationships, closure and interpretation; source gestures can inherit
  directional change, curvature, destination, accents and articulation manner.
  Reduced-ratio Tenney heights are calculated separately relative to the modal
  center, previous structural anchor and preceding pitch. They are experimental
  complexity measures, not claims about perceived dissonance.
- Within each gesture, bounded timing weights are redistributed while keeping
  the written gesture boundaries and total motive length exact. Each performed
  span remains at least 1/16 beat and within 15% of its written span. Playback
  maps performed position back to written musical time for DYN and tied-note
  highlighting. Exact minimum Variation recalls the stored interpretation; unchanged
  written material at intermediate Variation blends timing and can retain or
  change articulation. More extensive transformed-gesture timing inheritance
  remains an experimental limitation.
  New rearticulation gaps target 15-45 ms and 8-20% of performed span;
  portato targets 40-120 ms and 20-40%; staccato removes 45-70%. The
  shorter of the seconds and fractional bounds is used for the first two.
  Repeated pitches get a gate interruption, including in nonzero variations;
  older saved interpretations retain their original articulation at exact recall.
- `make expression-diagnostics` builds a standalone diagnostic executable.
  It writes representative CSVs to a supplied existing directory and reports
  seeded output ranges, expression relationships, variation and evaluator
  timing. Its example trajectory CSVs exclude the short technical retrigger
  transition. `engine-sample-events.csv` instead measures actual 48 kHz engine
  output and simulates a 5 ms attack/30 ms release envelope with linear and
  exponential VCA mappings. It does not measure a particular Rack VCA.
- `make rhythm-diagnostics` builds a standalone diagnostic executable. Pass an
  existing output directory and optionally `--all-events` to write a motive
  summary and complete event CSV, then print matched-seed comparisons.
  Without the option, event output contains representative examples. It generates 16,000 matched
  cases plus 11,200 balanced parameter cases, with 20 seeds per balanced
  combination. Generation time includes complete preview composition; written
  rhythm statistics exclude rubato and gate interruptions.

## Rhythmic analysis and limitations

- The hierarchy is an experimental, finite 96-tick importance profile inspired
  by metric stratification, not Barlow's published indispensability formula.
  Syncopation compares each onset to the strongest intervening position, with
  no wrap from the end back to the beginning. Pulse scoring compares several
  fixed periodicities and four phases, balances attack precision with expected
  position coverage, and reduces confidence for short or sparse phrases.
  It is an engineering heuristic, not a validated listener model.
- Adjacent duration ratios use exact reduced-ratio Tenney height for reporting;
  selection also uses an experimental 3.5% tolerance for small ratios. nPVI,
  exact and first-symbol duration entropy, circular balance and evenness,
  linear centroid, and normalized-onset gesture similarity are calculated
  from written events. Circular metrics describe the event distribution, not
  an assumption that the ending loops into the opening. The coherence score
  combines pulse, realized recurrence, simple ratios and directional or
  balanced organization as a soft preference; it is not perceptual certainty.
- The three bounded full-score candidates retain the existing melodic quality
  evaluation and additionally compare mathematical complexity and rhythmic
character. The 0.8 rhythm weight, 0.03 random score perturbation, and 0.3
near-best selection window with 30% replacement probability are listening-test
starting points. The existing straight-grid transformation probability is
`0.4 * complexity` below its flexible region. Sparse scores reduce complexity
and coherence influence. Intermediate variation includes small realized
rhythmic-distance terms; metadata differences alone do not add distance.
- This remains a partial realization of the larger rhythmic research design.
  Some metric candidates and variations use a fixed-capacity binary/ternary
  subdivision tree with bounded depth and attack budgets. Its nodes are
  temporary generation data, not saved intended hierarchy; unrepresentable or
  incomplete triplet results fall back to existing rhythm generators. The
  original duration-based subdivision proxy remains in candidate scoring;
  diagnostics separately report realized binary/ternary onset depth and
  unclassified positions. Gesture-level intention is represented by the
  existing cell, source and transform fields. The
  recurrence estimate compares normalized onsets, not every possible musical
  transformation. Character-specific targets, detailed compositional
  complexity, pulse induction, notation-category entropy and tuplet diagnostics
  are simplified heuristics. Expression and performance now include small
  metric-importance and syncopation weights, but do not consume the temporary
  tree itself. Quintuplet and septuplet notation are not added. Maximum
  complexity can still use the existing quantization fallback, and generation
  remains synchronous on Rack's audio thread. These limitations and coefficients
  need listening-based evaluation.

## Experimental listening parameters

- Performance character uses correlated lyrical, energetic and dramatic
  dimensions, influenced by the R3 Character settings. The duration-contrast exponent ranges from
  0.95 to 1.10. Timing influence is bounded to 15% per written span and
  attenuated for notes shorter than half a beat. Internal gesture boundaries
  are currently fixed. Gesture, motive, dynamic-motion and agogic timing
  weights are 0.24, 0.20, 0.70 and 0.24 respectively, before character,
  duration and conservation constraints. Dynamic/timing relationships include reinforcement,
  resistance, independent motion, displacement and transfer.
- Rearticulation targets 15-45 ms, capped at 8-20% of the performed span;
  portato targets 40-120 ms, capped at 20-40%; staccato uses 45-70% of the span.
  R3 Instrument controls scale separation and apply a minimum gap where required,
  capped at 80% of the performed span to leave time for a sounding note.
  A gate that has dropped remains low until the next onset even if BPM changes.
  These probabilities, timing weights and gate durations are listening-test
  starting points rather than established perceptual rules.
- Normalize Complexity and Variation as `(volts + 10) / 20` (c and v).
  Elaborate trajectory probability is breadth times `0.35 + 0.55c`;
  breadth rises with attack count, length and range. Distributed climax
  probability is `0.12 + 0.36c` for eligible non-plateaus. Conventional
  arches retain the 55-85% peak window. Closure strength is 0.28-1.
- Target gesture size is `4.7 - 1.4c` attacks. Local density scales
  durations by `1.55 - 1.05 * densityCurve`. Augmentation and diminution
  use 3:2 and 2:3. Register reach is `0.58 + 0.42c` of available extent.
  Harmonic target cost blends modal and anchor Tenney heights 55:45,
  targeting 0.72 times harmonic tension. Leap recovery starts at three
  degrees; fulfillment mixes profile and inverse surprise 60:40.
- Coherence and plan agreement have equal weight in composition. Agreement
  uses duration-weighted curve error, peak mismatch (0.45), closure error
  (0.22 times strength) and complexity mismatch (0.12). No universal
  tonic or late-peak bonus. Tests now report late peaks and A returns
  instead of requiring them for every style.
- Intermediate PLAY samples three alternatives. Note edits scale with v,
  gesture edits with v squared, new plans and endings with v cubed.
  Rhythm and pitch preservation probabilities are `0.35(1-v)` and
  `0.24(1-v)`. Candidate targets are `0.78v`, `0.62v^2`, `0.61v^3`,
  with distance weights 1, 0.65, 0.75 and quality weight 0.24.
  Nearest onsets compare surface material; 16 elapsed-time samples compare
  plan and sound. These distances are heuristics, not listening scores.
  Mode remains fixed through v=0.5; above that, change probability is
  `2v-1`. Maximum Variation bypasses distance matching entirely.
