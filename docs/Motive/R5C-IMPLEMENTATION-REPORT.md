# Otonal Motive R5c implementation report

## Verdict

During development, a signed R5c build was installed. Rack 2.6.6 played the release through
Fundamental's VCO and VCA, and three legacy motives migrated without changing
their notes or written time. Both final audits passed 24 checks. Across
16,632 performances, mean distance increased at every voltage step while
the complete committed meter remained unchanged.

This is not a listening verdict. The review ZIP includes the Rack recording,
ten families of scores and the timing results, including an earlier burst
timing miss. R5b Complexity calibration and crowded notation remain open.

Details are in [DECISIONS.md](DECISIONS.md).

## 1. Completed R5c features

- Committed identity (`preservesCommittedIdentity`), and exact recall at -10 V.
- An invariant metrical hierarchy at every Variation setting, including +10 V.
- The melodic skeleton, with seven structural functions and persistent
  storage. Older plans infer the skeleton on load.
- Structural context for timing, expression and reduction.
- Ten Variation strategies, comparing up to four candidates (two for longer
  attack lists) with a voltage-dependent distance target.
- Hierarchical rhythmic operations: rotation, reversal, redistribution, family
  replacement and gesture exchange.
- Elaboration and reduction within the Density budget, with ornamental tone
  types and leap repair.
- Silence transformation with seven rest functions, and a ban on adding
  silence at Space 0.
- Event correspondence for every performance. Independent recomposition uses a
  bounded alignment instead.
- Variation-distance measurement with surface, gestural, structural and
  overall components.
- Structural expression, articulation balancing and the paired-breakpoint
  correction in `varyExpression`.
- Rewritten engraving: exact rational spelling, tuplets 3–13 with nesting up
  to two levels, local exact proportional segments and collision avoidance.
- Diagnostics: `make r5c-audit`, `make r5b-benchmark` and
  `make engraving-diagnostics`.
- Documentation: README, MANUAL and DECISIONS.

## 2. Outstanding R5a and R5b dependencies

R5c was built on R5b. The R5b issues below were deferred at your request and
are unchanged by R5c:

- **Complexity calibration.** In the R5b response cohort, mean overall
  Complexity is 0.333 at -10 V and 0.433 at +10 V, against targets of 0.00 and
  0.90. Contextual `C_min`/`C_max` bounds are not implemented.
- **Low-Complexity spans.** 887 of 2,000 low-Complexity bases and 899
  independent motives contain spans that are not multiples of a sixteenth.
  All 124 maximum-Density motives at -10 V are uneven. The legacy suite reports
  these as `DEFERRED R5b` lines instead of failing.
- **Rhythmic-character coverage.** RegularMetric quarter coverage is 0.8571,
  which is not 0.2 above Nonmetrical's 0.8333. This is also reported as
  `DEFERRED R5b`.
- **Silence quantization.** Space allocates silence in 1/960-beat units. As a
  result, about 60% of audited layouts (10,132 of 16,896) contain at least one
  proportional segment.
- **Rest boundaries (R5a).** Rest boundaries keep the conservative R5a
  behaviour: expression does not cross written rests.

## 3. Incomplete R5c requirements

- **Musical review.** The measurements and audio establish signal behavior,
  not whether a listener recognizes the motive throughout the range.
- **Rack screenshots (§72).** Earlier OpenGL captures were black. No usable
  screenshot was available; previews use the actual engraving geometry.
- **Engraving and expression.** Dense layouts still have collisions, and
  some subgroups retain systematic DYN or VEL shifts (§§12–14).
- **Timing.** PLAY stays on the audio thread. The measured p99 budgets in
  §16 are not hard guarantees for every buffer size or host workload.
- **Backup (§70).** R5b was never installed. Both actual predecessors were
  backed up instead (§18).

## 4. Changed files

Compared with the R5b review snapshot (`soccocore-motive-r5b-review.zip`):

- **Added:**
  - `src/motive_variation.cpp`, `src/motive_variation.hpp`
  - `tests/test_motive_r5c.cpp`
  - `tests/motive_r5c_diagnostics.cpp`
  - `tests/motive_play_benchmark.hpp`
  - `tests/motive_r5b_benchmark.cpp`
  - `tests/motive_hierarchy_export.hpp` and `tests/rack_probe/` (probe,
    manifest, patch and sample verifier)
  - this report
- **Modified:**
  - `src/motive.cpp`, `src/motive.hpp`
  - `src/motive_hierarchy.cpp`, `src/motive_rhythm.hpp`,
    `src/motive_r5b.cpp`, `src/motive_r5b.hpp`
  - `src/motive_engraving.cpp`, `src/motive_engraving.hpp`
  - `src/motive_expression.cpp`, `src/motive_expression.hpp`
  - `src/motive_performance.cpp`, `src/motive_performance.hpp`
  - `src/MotiveDisplay.hpp`, `src/MotivePlanJson.hpp`
  - `tests/test_motive.cpp`, `tests/test_motive_engraving.cpp`,
    `tests/test_motive_rack.cpp`, `tests/test_motive_written.cpp`,
    `tests/motive_engraving_diagnostics.cpp`, `tests/motive_r5b_diagnostics.cpp`
  - `Makefile`, `README.md`, `MANUAL.md`, `docs/Motive/DECISIONS.md` and
    a historical clarification in `docs/Motive/R5B-IMPLEMENTATION-REPORT.md`
- **Unchanged:** `src/MotiveRack.cpp`, `plugin.json`, the other Soccocore
  modules and every other Rack plugin.

## 5. Melodic skeleton

`buildMelodicSkeleton()` assigns these functions:

| Function | Importance |
|---|---|
| Anchor | 1.00 |
| PrincipalArrival | 0.94 |
| Resolution or final Destination | 0.88 |
| GestureBeginning | 0.82 |
| LocalClimax | 0.76 |
| Gesture-final Destination | 0.68 |
| CharacteristicInterval | 0.62 |

The skeleton is stored with the plan. A sample of 24 audited bases has 5.6
skeletal attacks on average: 43 destinations, 43 gesture beginnings, 24
anchors, 11 principal arrivals, 8 resolutions, 3 characteristic intervals and
2 local climaxes. `remapSkeleton()` carries each function through every
transformation.

## 6. Hierarchical Variation

Intermediate PLAY evaluates up to four candidates, or two when the count or
budget maximum exceeds 16. For these larger bases, Independent gets one
realization inside the search or two at +10 V; otherwise it gets three.
The size rule does not use elapsed time or previous trigger frequency.
Each non-Interpretive strategy is tried at most once. Near ties (within .04)
can replace the best result with probability .3. The cost combines:

- distance from the target `.36·v^1.6`;
- gestural change beyond `.5v²` and structural change beyond `.55v³`;
- losses in quality, Complexity, alignment and coherence;
- silence change beyond its tolerance.

| Voltage | Realized Interpretive | Realized Independent | Fallback rate |
|---|---|---|---|
| -9 V | 719 of 792 | 0 | 3.0% |
| 0 V | 236 | 3 | 3.8% |
| +5 V | 131 | 128 | 4.0% |
| +9 V | 110 | 452 | 1.4% |
| +10 V | 0 | 792 | 0% |

Every strategy has at least one realized example in the audit.

## 7. Metrical invariance

Across all 16,632 audited performances (264 bases × 3 repeats × 21 voltages),
the audit found:

- 0 metric-hierarchy violations;
- 0 committed-identity violations;
- 0 invalid attack correspondences;
- 0 invalid scores;
- 0 illegal initial rests;
- 0 exact-recall failures at -10 V.

## 8. Structural-function retention

| Measure | -9 V | -5 V | 0 V | +5 V | +9 V | +10 V |
|---|---|---|---|---|---|---|
| Structural function | 1.000 | 1.000 | 1.000 | .978 | .685 | .411 |
| Structural pitch | 1.000 | .993 | .939 | .346 | .078 | .072 |
| Exact pitch | .995 | .965 | .893 | .318 | .078 | .073 |
| Gesture boundary | 1.000 | 1.000 | 1.000 | .992 | .677 | .355 |
| Rhythmic cell | 1.000 | .954 | .836 | .742 | .381 | .094 |
| Ornamental pitch change | .012 | .070 | .164 | .717 | .921 | .925 |

From -5 V to +5 V, function retention exceeds structural-pitch retention by
0.191 on average and is at least as high at all 11 voltages. Ornamental pitches
change 0.283 more often than principal functions. Mode rotation accounts for
part of the pitch change; it occurred in 51.3% of performances at +5 V.

## 9. Attack-count transformation

| Region | Count changed | More attacks | Fewer attacks | Inserted | Removed |
|---|---|---|---|---|---|
| Low (0 < v ≤ .35) | 111 of 5,544 | 62 | 49 | 85 | 67 |
| Medium (.35 < v ≤ .7) | 913 of 5,544 | 528 | 385 | 786 | 629 |
| High (.7 < v < 1) | 1,298 of 3,960 | 663 | 635 | 1,407 | 1,397 |
| Independent | 369 of 792 | 191 | 178 | 598 | 603 |

Every count stays within the committed Density budget.

## 10. Silence transformation

The base mean is 1.113 beats of silence.

| Region | Rest IoU | Structural | Local | Terminal | Fragmented | Consolidated |
|---|---|---|---|---|---|---|
| Low | .986 | 1.000 | .989 | .989 | 92 | 0 |
| Medium | .937 | .993 | .942 | .955 | 470 | 4 |
| High | .830 | .882 | .795 | .876 | 287 | 34 |
| Independent | .610 | .565 | .430 | .723 | 25 | 11 |

The Structural, Local and Terminal columns are rest-retention rates.

- At Space 0, no variation added silence in any region.
- 1,441 performances were SilenceCentered; 420 preserved all attack positions.
- Playback produced 0 violations across 6,754 audited rest regions.

## 11. Variation-distance calibration

Mean overall distance:

| Voltage | -9 V | -5 V | 0 V | +5 V | +9 V | +10 V |
|---|---|---|---|---|---|---|
| Distance | .0013 | .0115 | .0371 | .1328 | .2620 | .3174 |

Distance rises at every one of the 20 voltage steps. Its rank correlation with
Variation is 0.90346. The progression is a population result, not a promise
that the next random performance will be more distant.

## 12. Independence from other controls

The audit compared 11 measures across Complexity, Density, Metric Attachment,
Space and Range subgroups.

- **Pooled:** no flags.
- **Subgroups:** 23 of 704 rows are flagged: 0 low, 3 medium, 16 high and 4
  Independent.
- **Medium-region flags:**
  - mean VEL at high Metric Attachment is 0.110 V lower;
  - mean VEL at high Space is 0.057 V lower;
  - mean DYN at high Range is 0.058 V lower.
- **Interpretation:** light ornamental accents are intentional. The data do
  not establish the cause of every subgroup shift.
- **High Variation:** flagged pitch ranges widen by 0.33–0.46 degrees.

## 13. Expression and articulation

- **Structural accents.** A motive-level metric stance determines accents,
  emphasis falls on arrivals and destinations, and ornamental attacks are
  limited to Light emphasis.
- **Articulation balance.** The base legato fraction is .715; varied
  fractions are .713 (low), .707 (medium), .700 (high) and .696 (Independent).
- **Expression.** Matching gesture breakpoints one to one avoids resampling
  and flattening a moved peak. Mean DYN at written attacks differs from
  the base by −0.002 V at low Variation and −0.011 V in the middle. Grouped
  by strategy, Melodic shifts by −0.016 V and Transformational by −0.048 V.

## 14. Engraving improvements

- **Spelling.** Durations are spelled exactly with dots and ties down to
  128ths.
- **Tuplets.** Tuplets of 3, 5, 6, 7, 9, 11 and 13 are supported, nested up to
  two levels. Labels use `n:m` where needed, and brackets are drawn when a
  tuplet is not covered by a single beam.
- **Proportional fallback.** Durations with no conventional spelling are drawn
  as local exact proportional segments, which the heading counts.
- **Audit.** The R5c audit engraved 16,896 layouts:
  - 0 verification failures and 0 glyphs out of bounds;
  - 19 distinct notation examples, each drawn from a different base;
  - 7,674 two-system layouts, 22,219 crowded pairs, 16,782 major and 5,958
    extended collisions, 5,000 suppressed and 5,125 omitted marks;
  - layout time of 94.1 µs mean, 502.6 µs p99 and 1,386.2 µs maximum.
- **Standalone diagnostic.** All 1,080 layouts completed, including unequal
  systems. There were 717 two-system layouts, 524 major and 512 extended
  collisions and no out-of-bounds primitives (139.5 µs mean, 1,565.8 µs maximum).

## 15. Test results

All nine signed test executables returned success. This excludes three
deferred R5b conditions from the pass criteria, as detailed in §2.

| Suite | Result |
|---|---|
| `make test` | Passed |
| `make test-motive-r5c` | Passed |
| `make test-motive-engraving` | Passed |
| `make test-motive-rack` | Passed |
| `make test-motive-time` | Passed |
| `make r5c-audit` | 24 of 24 checks passed, also on independent replay |
| R5b export smoke test | 84 scores, no validation failures |
| Headless Rack 2.6.6 | Seven signal stages and three v6 round-trips passed |

`make test` covers Cantus, Quantizer, legacy Motive and R5b. The time target
also runs the written-timeline tests. Cache reuse, invalidation after COMMIT
and reset, and immediate first-sample GATE are covered. Eight musical and
structural CSVs matched byte for byte on replay. The export check found gate
and velocity measurements for all 6,521 note rows, including beat zero, and
matched 7,110 written events to their gestural leaves in the subset and families.
Gate durations use a 2 kHz simulation at 120 BPM (0.001 beat resolution);
the separate Rack loopback runs at 48 kHz.

Legacy assertions changed for R5c semantics:

- **Retained onsets.** Variation keeps the committed meter even at +10 V, so
  metric positions recur. The assertion now requires high Variation to depart
  clearly from low Variation instead of requiring near-zero retention.
  Measured retention is 0.6229 at .99 and 0.4781 at 1.
- **R5b checks.** Three R5b composer checks now print `DEFERRED R5b` instead of
  failing.

Defects found and fixed by the audit before release:

- the legato bias;
- Interpretive dominance and a distance plateau;
- 10 engraving verification failures;
- a jump in distance at the top of the range;
- flattening of expression peaks.

## 16. Performance and memory

PLAY still renders its first attack on the triggering sample. The engine
caches committed measurements, follows metric paths instead of scanning
the whole tree, uses two rolling alignment rows with bounded back-pointers,
and fits expressive timing with a bounded piecewise-linear solver. There is
no new audio-thread lock, worker or trigger queue.

Shared benchmark, 128 seeds × 8 repeats per PLAY cohort. Figures in µs;
the last row measures eight consecutive starts **combined**.

| Case | R5b mean | R5c mean | R5c p50 | p95 | p99 | Max |
|---|---:|---:|---:|---:|---:|---:|
| Exact recall | 2.6 | 3.9 | 2.9 | 6.4 | 10.2 | 43.8 |
| v = .5 | 88.9 | 120.3 | 97.7 | 241.6 | 331.9 | 493.5 |
| v = .95 | 107.0 | 166.1 | 166.0 | 194.0 | 204.5 | 222.2 |
| Independent | 103.1 | 85.0 | 84.6 | 102.0 | 108.8 | 203.7 |
| Dense 16-beat, v = .9 | 702.4 | 335.2 | 336.4 | 432.8 | 692.2 | 788.7 |
| Dense 16-beat, maximum | 705.1 | 335.6 | 329.3 | 374.0 | 674.0 | 868.4 |
| Max Complexity, v = .6 | 205.6 | 95.5 | 94.5 | 126.5 | 147.9 | 179.4 |
| Composition/reset | 284.4 | 210.2 | 172.2 | 436.5 | 515.4 | 986.4 |
| COMMIT + PLAY | 223.5 | 114.1 | 105.7 | 222.9 | 303.3 | 508.2 |
| Rapid PLAY, each | 214.0 | 100.6 | 90.3 | 178.2 | 275.7 | 446.5 |
| Eight PLAYs | 1,712.3 | 805.0 | 753.1 | 1,491.2 | 1,898.1 | 2,317.0 |

The sweep averaged 96.8 µs per PLAY (p99 356.9 µs). Mean transformation cost
was 8.2–11.3 µs for composition-changing operations. Alignment averaged
3.6 µs, distance 2.9 µs, timing variation 4.6 µs and expression 5.2 µs.
Continuous playback averaged 0.042 µs/sample versus 0.041 in R5b.
The Rack adapter's combined Density change + COMMIT + PLAY had p99 337.4 µs;
dense preview p99 was 981.9 µs. These are separate from the engine cohorts.

**Timing limits.** We chose p99 targets of 64 frames at 48 kHz for one PLAY
(1,333.3 µs) and 128 frames for eight (2,666.7 µs). These are engineering
checks, not guarantees. One earlier 192-burst sample missed the second target
(p99 3,191.4 µs, maximum 4,426.8 µs). At that size p99 was the second slowest
observation. The shared driver now reserves measurement storage before timing
and runs 1,024 bursts per revision. With unchanged thresholds, the paired run
above and independent repeat (single p99 653.5 µs; burst p99 1,751.5 µs)
passed. The short-run miss is preserved in the ZIP, not averaged away.

Memory use:

| Object | Bytes |
|---|---|
| `Engine` | 224,680 plus two separately allocated `Score` buffers |
| `Score` | 109,336 |
| `WrittenTimeline` | 12,812 |
| `WrittenEvent` | 24 |
| `MotiveSnapshot` / `MotiveSnapshots` | 328,064 / 984,216 |
| Rack `Motive` object | 1,434,064 excluding heap allocations |

## 17. Installation status

The development installation contained ten matching files and a valid
Authenticode signature. The host check used an isolated Rack user folder and
a test patch without an audio interface module. The Rack log recorded:

- `Loaded plugin soccocore 2.1.1`;
- creation of all nine Soccocore modules, including three Otonal Motives;
- no warnings or fatal errors, and a clean exit.

The second isolated host test round-tripped all three v6 Motives through
the release DLL. All 28 existing parameters per module, 9/11/9 events,
written timelines, metric and gestural trees and RNG states matched. Module
version 7 saved plan version 4 with 4/5/6 inferred skeleton entries.

**Signal test.** The probe drove the actual Rack engine offline through 13
cables for 432,000 frames at 48 kHz. No hardware audio output was opened.
The 6,750 blocks of 64 frames took 17.4 µs p99, 201.3 µs maximum. This is
the whole test graph, mostly ordinary playback, not a PLAY-only benchmark.

| WAV offset | Input | Observed |
|---|---|---|
| 0.00 s | High-density preview, COMMIT button | Silent until PLAY |
| 0.25 s | PLAY jack, −10 V; lower preview density | 16 attacks from the committed base |
| 1.50 s | PLAY button, 0 V | 16 attacks, changed performance |
| 2.75 s | PLAY jack, +10 V | 16 attacks, independent performance |
| 4.00 s | PLAY jack, −10 V | Original pitch, TRIG, GATE and VEL exactly repeated |
| 5.25 s | PLAY, then COMMIT after 2 ms | GATE closed after exactly 96 frames |
| 6.50 s | PLAY, −10 V | One attack held for 48,000 frames |
| 7.75 s | High-density COMMIT + PLAY together | 16 attacks from the new base |

All 82 pulses lasted 48 frames. VEL held between attacks; DYN moved and
repeated after the initial smoothing window. VCO frequency tracked 36
sustained segments at nonzero V/OCT. The VCA output was silent whenever GATE
was low after one cable frame. A button start reached the probe in one
frame; a cabled start took two. The oscillator is free-running, so exact
musical recall does not imply identical oscillator phase.

## 18. Previous plugin backup

The previously installed R5a and earlier R5c builds were backed up before
replacement during development.

## 19. Remaining issues

**Musical**

- No listening review has been done.
- High Variation may move further from the base than desired: at +9 V only 7.8%
  of structural pitches remain.
- Complexity calibration is inherited from R5b.
- Proportional segments are common at moderate Space.

**Engineering**

- Burst timing is load-sensitive (§16). Other modules also need buffer time.
- Overlapping noteheads in crowded passages.
- Subgroup DYN and VEL offsets (§§12–13).
- No Rack screenshots.

## Review package

`soccocore-motive-r5c-review.zip` uses portable relative paths. The plugin
files are kept separate from the diagnostics.

**Plugin and documentation**

- Motive sources and Rack integration, `plugin.cpp` and `plugin.hpp`
- `res/Motive.svg`
- Motive tests, diagnostic programs and the separate Rack probe
- `Makefile`, `plugin.json`, README, MANUAL and the Motive docs

**Diagnostics**

- `diagnostics/r5c-audit`: the audit CSVs, 19 notation SVGs, one example
  per strategy (10 SVGs with their CSVs), and 10 variation families with
  skeleton, correspondence, hierarchy, node and event CSVs. The main event
  subset covers 24 bases at all 21 voltages, first repeat. Join event
  `node_id` to the gestural tree by base and variation ID. Group nodes
  carry local Complexity targets and realized values.
- `diagnostics/engraving`: the engraving diagnostic layouts.
- `diagnostics/rack-host`: filtered logs, six interleaved little-endian
  float32 channels (pitch, TRIG, GATE, DYN, VEL, audio), summary CSV and WAV.
- `diagnostics/timing`: the earlier short sample and independent repeat.
- `diagnostics/r5b-reference/src`: archived engine sources for the shared
  benchmark. Set `R5B_SRC=diagnostics/r5b-reference/src` to use them.

This is a Motive review snapshot, not a replacement for the full Soccocore
checkout needed to build all modules. It contains no executables, DLLs,
private patches, signing files or screenshots.
