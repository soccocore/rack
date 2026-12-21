# Otonal Motive R5b implementation report

## Verdict

R5b remains an experimental review build, not a release candidate. The
installed R5a plugin was not replaced. The latest population audit shows a
monotonic Metric Attachment response at all three tested Complexity settings,
and Space remains close to its silence targets. Complexity calibration still
fails its target range, contextual reference bounds are not implemented, and
the latest engraving diagnostic did not complete its unequal-system example.
This is the historical R5b result. The [R5c report](R5C-IMPLEMENTATION-REPORT.md)
covers the subsequent installation and engraving work.

## Implemented scope

- Exact rational written-time events and separate explicit rests; Space
  allocation is quantized to 1/960-beat units to bound fraction growth.
- Separate metrical and gestural hierarchies, rhythmic construction and
  development choices, gesture relationships, and structural score exports.
- Metric Attachment and Space controls, three-candidate generation/evaluation,
  separate mathematical/compositional/coherence measures, and persistent
  module/plan integration.
- Rest-aware performance compilation and playback behavior inherited from the
  R5a timeline, plus the R5b Rack adapter and display integration.
- At 100% Metric Attachment with zero Space, the generator preserves its
  metric-rhythm timeline. A separate zero-Attachment/minimum-Complexity,
  zero-Space case preserves its existing timeline. These are bounded
  preservation paths, not general rational-first rhythm generation.

The rhythmic hierarchy export contains 125 nodes across the four labelled
structural examples, depths 0-3. It records two 5:4 and one 3:2 tuplet
relationships. This small example set does not establish a complete
subdivision vocabulary or complete tuplet notation.

## Population and control audit

`make r5b-audit` generated 163,360 valid scores across the balanced grid and
historical/control cohorts. `validation-failures.csv` is empty, and all
generated CSVs have consistent row widths.

The 120,960-score balanced grid covers 21 Complexity levels, nine lengths,
five Density values, four Metric Attachment values, four Space values, and
eight seeds. In the `complexity-response.csv` cohort at Metric Attachment 0.6
and Space 0.3 (360 samples per Complexity level), mean overall Complexity
measures 0.333 at -10 V, 0.398 at 0 V, and 0.433 at +10 V, versus targets
0.00, 0.43, and 0.90. There are three local reversals across the 21-level
sweep; high Complexity remains 0.467 below target. The diagnostic fields
`simplicity_reference` and `upper_reference` are still hard-coded as 0 and 1,
not contextual bounds. Mathematical and compositional components remain
distinct, but neither closes the high-Complexity target gap.

The 1,200-sample Attachment sweep uses 100 samples per cell at four beats,
zero Density, and Space 0.3. Mean alignment increases monotonically across
the tested levels (0%, 30%, 60%, 100%):

| Complexity | 0% | 30% | 60% | 100% |
|---:|---:|---:|---:|---:|
| -10 V | 0.290 | 0.358 | 0.365 | 0.373 |
| 0 V | 0.246 | 0.343 | 0.362 | 0.384 |
| +10 V | 0.232 | 0.320 | 0.364 | 0.381 |

A separate fixed-count regression passes both without Space and with Space;
the latter verifies the population alignment increase while preserving the
first attack and written rests.

The 1,200-sample Space sweep also uses 100 samples per cell at four beats,
zero Density, and 60% Attachment:

| Space | Target silence | Realized silence by Complexity (-10 / 0 / +10 V) |
|---:|---:|---:|
| 0.0 | 0.000 | 0.000 / 0.000 / 0.000 |
| 0.3 | 0.125 | 0.119 / 0.124 / 0.122 |
| 0.6 | 0.325 | 0.327 / 0.321 / 0.322 |
| 1.0 | 0.700 | 0.717 / 0.707 / 0.693 |

Historical matched cohorts contain 1,000 samples at each reported level. At
Density 0, the historical default and zero-Space overall means are,
respectively, 0.387 and 0.296 at -10 V, 0.458 and 0.431 at 0 V, and 0.497
and 0.479 at +10 V. Attack counts are matched; timeline diversity differs.

## Performance and memory

The generation timing cohort in the balanced Complexity grid has 5,760
samples per level: mean latency ranges 132-177 microseconds, p95 406-568
microseconds, and p99 up to 1,036 microseconds. These are audit measurements,
not a release-performance certification.

The Rack adapter test reports a 315,752-byte Motive snapshot, 947,280-byte
snapshot ring, and 1,373,960-byte instance. The adapter test passes. These
figures describe the tested build and are not a host-wide memory guarantee.

## Engraving and examples

The standalone engraving diagnostic generated 29 SVG previews and an HTML
index. Its 1,080 layouts include 692 two-system layouts, with zero detected
major collisions and zero out-of-bounds primitives; measured mean layout time
was 46.211 microseconds, p95 100.3 microseconds, and p99 127.7 microseconds.
These fixtures use 100% Metric Attachment and zero Space to ensure their
written rhythms are spellable. The result is not proof of general layout,
collision, or rational-notation coverage.

The audit exports four labelled structural examples (simple/complex crossed
with independent/metrical), 11 gesture rows, 37 written-event rows, and 125
hierarchy rows. The example set remains smaller than the full R5b specification
requires. Unsupported written rhythms can still produce an explicit notation
warning rather than a falsely rounded score.

## Validation status

| Validation | Result |
|---|---|
| `make test-motive-r5b` | Passed |
| `make test-motive-time` | Passed |
| `make test-motive-engraving` | Passed after making its generated continuation fixture use full Metric Attachment and zero Space |
| `make test-motive-rack` | The Make recipe exited 127; the compiled adapter executable passed when run directly with the Rack runtime on `PATH` |
| `make engraving-diagnostics` | Built; the diagnostic executable stopped with `No unequal-system example found`, so the prior layout statistics are stale |
| `make r5b-audit` | Passed; 163,360 score rows, zero validation failures |
| Full `make test` | Incomplete: Cantus and Quantizer tests passed; the Motive test remained CPU-bound for over 25 minutes and was stopped. This is neither a pass nor a reported test failure. |

## Remaining release gates

1. Implement meaningful contextual `C_min`/`C_max` bounds and recalibrate
   Complexity to produce a target-appropriate population response.
2. Resolve the unequal-system diagnostic fixture and rerun engraving diagnostics.
3. Expand structural, tuplet, subdivision, and engraving examples and validate
   the full specification's required notation cases.
4. Complete the broad Motive native suite and perform a final Rack-host review.
5. Re-run the complete audit after calibration changes and review the new
   measurements before any install decision.

No R5b plugin package was installed. Preserve the existing R5a plugin until
these gates pass.

## Review-package contents

The review ZIP is a portable snapshot of the Motive module sources and
integration, related tests and diagnostics, current audit CSVs and SVGs, README,
Motive decisions, and this report. It excludes build executables, signing
metadata, and the installed plugin.
