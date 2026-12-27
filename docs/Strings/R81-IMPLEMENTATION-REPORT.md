# Bowed Strings R8.1 — implementation report

R8.1 adds a stateful left hand, physical vibrato, two-hand coordination, a
revised attack and a restrained adaptive musician to the R8 bowed string.
The mathematics is in [R81-MATHEMATICS.md](R81-MATHEMATICS.md); the user-facing
current development description is in the [R8.2 listening guide](R82-LISTENING-GUIDE.md).

All numbers below are **measured** by `strings-diagnostics` (48 kHz unless
noted) and are reproducible with the commands at the end. Statements marked
*(listening)* are subjective judgments that require the composer's evaluation;
none of them has been confirmed by listening.

## 1. Left-hand physical model and its assumptions

- Three pitches are kept apart: **intended** (from V/OCT + FINE), **executed**
  (where the finger actually is) and **sounding** (what the string produces).
  The instrument receives the executed pitch; the performer observes the
  sounding result.
- The finger is a contact on a chosen string at a position along the
  fingerboard. String choice is cost-based like a player: a note reachable in
  the current hand position costs nothing (same string preferred), an open
  string little, otherwise the cheapest shift by distance travelled, preferring
  lower positions; with vibrato requested, open strings are replaced by the
  stopped unison on a lower string. The finger's contact width/pressure enters the
  instrument as a termination loss
  `D = a·(0.16·c·(1−p)² + 0.003·min(1, slide/2))`; open strings remove the
  finger share.
- Transitions (`Transition` enum): Place, Release, PlaceBehindRelease,
  LiftToOpen, FromOpen, Shift, Slide, StringChange. Note
  events are recognised only when the pitch CV jumps (velocity > 20 oct/s,
  then quiet for 0.5 ms, change > 35 cents). Anything slower is followed as a
  continuous slide, so LFOs, glides and CV noise never create note events.
- Assumptions: one string sounds at a time (single-string model); the
  fingerboard is a uniform scale length; hand mass and finger dynamics are
  represented by a second-order control-rate system, not a biomechanical model.

## 2. Initial finger placement, intonation and correction

- Placement error is drawn per note with σ = (1.1 + 0.1·cm of travel) cents,
  scaled by INTONATION (ADV, default 0.5) and HUMAN.
- Correction begins 50–120 ms after arrival and follows a damped second-order
  approach. Measured at normal settings: placement RMS 2.4–2.8 cents, settled
  error ≈ 0.8 cents, correction complete 175–190 ms after arrival, overshoot
  ≈ 1 cent. Phrase bias ±0.4 cents with no consistent sign (errors do not
  accumulate; `intonationDoesNotAccumulate` test).
- Pitch Interpretation **Direct**, INTONATION 0 and mechanical mode give exactly
  0 placement error (tests `directPitchIsExact`, `preciseIntonationAtZero`).
- Repeated attacks of the same note keep the finger where it is
  (`repeatedAttackKeepsPlacement`).

## 3. Sustained pitch variability

Involuntary finger motion is two Ornstein–Uhlenbeck processes (0.12 mm τ 0.3 s,
0.28 mm τ 2.5 s). Over 90 s at HUMAN 0.5 the executed pitch range was 1.1 cents
and the sounding range 1.6 cents. *(listening)* Whether this reads as "alive"
without vibrato is for the composer to judge (groups A and F2).

## 4. Vibrato implementation and measured pitch centering

- Vibrato is finger rolling about the placed position, symmetric in cents
  around the intended pitch. Depth `200·k^2.3` cents one-sided (dead zone below
  k = 0.005), rate `20·k^1.6` Hz (default 5.2 Hz), each with CV and attenuverter.
- Automatic mode: onset delay and development (`5·k^2.5` s, defaults 0.25 s /
  0.35 s), stopped during shifts, phase preserved across legato
  (`vibratoPhaseSurvivesLegato`). Continuous mode: no gating.
- Variability (default 0.3) modulates rate and depth slowly.
- Measured (regular vibrato, depth 25 cents p-p target): rate 5.20 Hz,
  25.0 cents peak-to-peak, mean offset −0.15 cents (centred within the
  measurement resolution). Sounding-pitch centering is N/A for slurred notes
  and for depths above 60 cents, where the per-period pitch tracker is unreliable.

## 5. Legato and finger-state transitions

Transitions are classified as finger placement (Place, PlaceBehindRelease),
release (Release, LiftToOpen), from open (FromOpen), string change, shift and
slide. Each has its own timing,
set in `LeftHand::noteEvent`. The test `fingerTransitionsAreDistinguished`
verifies the classification. Finger-state changes are reflected in the
instrument's termination loss, so placing or lifting a finger is audible as a
brief change of damping, not just a pitch step. *(listening: groups C1–C4, C8)*

## 6. Position shifting and portamento

Shift travel time is `(0.025 + 0.006·cm)·(1 + 2p)` s with p = PORTAMENTO (ADV,
default 0.15). Clean shifts are dominated by the finger leaving pressure during
travel; portamento keeps contact and slides audibly. Glissando (continuous CV)
uses the slide path with no events. *(listening: C5–C7)*

## 7. Coordination between the hands

During a shift or string crossing the bow reduces force and slightly changes
speed (handCoordination factors), and re-establishes after arrival.
*(listening: C9)*. No objective metric was defined for coordination quality
beyond the absence of unintended slips in the stability suite.

## 8. Attack-to-sustain improvements

Root cause of the reported overshoot/trough: excessive initial force at onset
(raucous) in low strings, followed by withdrawal. The revised attack holds an
attack factor `0.65 + 0.75·c` until Helmholtz motion is established (or raucous
onset, or 0.15 s), then withdraws with a 0.2 s raised cosine.

Measured peak-to-trough (two-period windows), R8 → R8.1:

| note | R8 dB | R8.1 dB |
|---|---|---|
| C2 | 3.17 | 2.17 |
| A4 | 2.14 | 1.28 |
| D3, A3, D4 | — | improved |
| G2 | 0.46 | **2.09 (regression)** |
| mean | 1.28 | 1.12 |

Max force / settled force fell from 1.48 to 1.22. *(listening: D1 vs D2,
D5)* — whether frictional character is retained is subjective.

## 9. Adaptive feedback and its limitations

The musician observes the sounding result per window (≥ 50 ms and ≥ 8
periods), with a two-slip dead band, gain 0.6 and a 4 s leak. The sign is
derived from felt force relative to the maximum bow force. Authority
`A = adaptation · e^(−3|force intervention|)`; in *Execution only* additionally
`· e^(−4·construction distance)`. *Include instrument changes* also applies a
sounding-pitch finger correction every 200 ms, bounded to ±60 cents.

Measured Helmholtz fraction under a force disturbance:

| A | ×0.4 | ×2.5 |
|---|---|---|
| 0 | 0 | 0.18 |
| 0.35 (default) | 0 | 0 |
| 0.7 | 0.55 | 0.73 |
| 1.0 | 0.82 | 0.91 |

Limitation: at the default 35 % the musician is deliberately restrained and does
not rescue disturbances this large; it only trims small errors.
`adaptationIsBoundedAndQuiet` verifies it never drives the instrument outside
the normal range and is silent when there is nothing to correct.

## 10. External intervention and replacement behavior

A patched FORCE/VEL/POS CV in replace mode gives A = 0 for that parameter: the
musician never fights the patch (`replaceBeatsAdaptation`). Offset-mode CV
reduces authority exponentially with the size of the intervention. Build
(construction) CV is treated as a transformation of the instrument; in
*Execution only* the musician does not compensate it (E4), with
*Include instrument changes* it does (E5).

## 11. Tuning accuracy and drift

- Mechanical: 0.757 cents mean absolute error; pitch section 0.72 cents at
  48 kHz.
- HUMAN 0.5 (per-note seeds): 0.90–1.24 cents; HUMAN 1: 2.13 cents.
- Drift over 90 s: 1.1 cents executed / 1.6 cents sounding, no accumulation.

## 12. Computational performance

| case (48 kHz, % of one core) | R8 | R8.1 |
|---|---|---|
| modulated ×4 | 5.9 | 9.1 |
| modulated ×16 | 25 | 39.4 |
| sustained ×16 | 21.9 | 29.3 |
| 96 kHz modulated ×16 | 39 | 68 |

Per voice: R8.1 default 0.372 µs/sample (model 8: 0.268; Direct 0.353; with
vibrato 0.49; left hand alone 0.187). In Rack (headless probe), p50 53 µs per
64-frame block against a 1333 µs budget.

## 13. Numerical stability

Stability suite 12/12 pass, 0 recoveries. No clipping in any listening81 file.
The R7 and R8 null tests reproduce their frozen references bit-exactly at 0 V
(model 7 / model 8 paths), so previous releases are preserved.

## 14. Incomplete features, unsuccessful experiments and known regressions

Known regressions / limits:
- G2 attack trough worsened (0.46 → 2.09 dB) while the other strings improved.
- Default adaptation (0.35) is too weak to compensate large disturbances — by
  design, but it may feel inert.
- Cost is up ~40 % per voice, ~80 % with vibrato at 96 kHz.
- Single sounding string; no double stops, no sympathetic open strings driven
  by the left hand.
- Sounding-pitch measurement is unreliable for slurs and wide vibrato.
- BEAU's experimental sources could not be downloaded (HTTP 503), and no code was used. *Correction (R8.2): a copy, `beau-main.zip`, was already in the Downloads folder at that time and was overlooked. It was examined for R8.2.*

Rejected approaches:
- Hold-only attack (trough remained; replaced by hold + raised-cosine withdrawal).
- Adaptation sign from slips-per-period alone (ambiguous between too little and
  too much force; replaced by felt force / Fmax).
- 10 ms analysis windows (artefactual troughs at low pitches; two-period windows).
- Single-pass band-pass pitch tracking (A2 octave errors; two-pass + `measurePitch`).
- Shared seed in the tuning section (correlated errors; per-note seeds).
- Per-sample transcendental functions in the left hand (cost; control-rate caches).

## 15. Readiness for R9 musical interpretation and Motive integration

- `LeftHand::noteEvent` is the single entry point for a note; R9 can call it
  with knowledge of the next note (transition type, string, intended shift)
  instead of relying on CV jump detection.
- The performer exposes intended/executed/sounding pitch, finger index and
  transition type through `PerformerTrace`/snapshot, so a score layer can read
  what the hand did.
- Vibrato delay/development/variability, portamento and intensity hooks are
  parameters, ready to be driven per note by R9 phrasing.
- Remaining work for R9: score-aware fingering (choosing string/position ahead
  of time), phrase-level dynamics, and the Motive → Strings note protocol.

## 16. Locations

| item | location |
|---|---|
| Review ZIP | `soccocore-strings-r81-review.zip` (local artifact, not in repository) |
| Listening ZIP | `soccocore-strings-r81-listening.zip` (local artifact, not in repository) |
| Implementation report | `soccocore_rack\docs\Strings\R81-IMPLEMENTATION-REPORT.md` |
| Signed package | `soccocore-2.1.1-strings-r81-signed-win-x64.vcvplugin` (local artifact; SHA-256 `D538C8F4…`) |
| Installed dll | `%LOCALAPPDATA%\Rack2\plugins-win-x64\soccocore\plugin.dll` (SHA-256 `D10BEC24…`, Authenticode Valid) |
| R8 backup | Local backup (dll `EE20F10C…`) |

## Reproduction

From `soccocore_rack` with MSYS2 g++ and the Rack SDK:

```
make test-strings                      # unit + R7/R8 null tests
make strings-diagnostics               # writes build/r81/diagnostics (CSVs, listening81/)
make dist                              # signed plugin
```

Regression suites for the other modules:
`make test test-motive-time test-motive-engraving test-motive-r5b test-motive-r5c test-motive-rack`
(all passed for R8.1; log `build/r81/regression.log`).
