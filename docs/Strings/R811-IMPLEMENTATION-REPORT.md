# Bowed Strings R8.1.1 — corrective release: pitch slides at note onset

R8.1.1 corrects the unintended pitch slides that R8.1 produced at newly articulated notes in Automatic
pitch interpretation. It also makes Portamento 0 % (the new default) a genuinely clean transition, bounds
ordinary placement error, and fixes a related adaptive-pitch defect. Nothing else in the instrument or the
performer changed.

Measured values come from `strings-diagnostics` sections `onset811`, `cost811`, `stability`, `tuning`,
`intonation`, `vibrato`, `fingering` and `benchmark81` (48 kHz, fixed seeds), the native tests and the
headless Rack probe. Items marked *(listening)* need the composer's evaluation.

## 1. Confirmed root cause

Reproduced first with the frozen R8.1 engine (`tests/reference/strings_r81_dsp.*`), running the whole
performer: E3 held, gate low for 500 ms with the old pitch, then the new pitch and gate together,
intonation humanization 0, vibrato 0, Portamento 15 %. The executed-pitch errors matched the brief exactly
(−400 c and −1200 c at 10 ms, −120 c and −515 c at 100 ms, 0 and −64 c at 150 ms). Direct mode was exact.

The cause spans three places:

1. **`LeftHand::process()` had no knowledge of the gate.** Every V/OCT jump was a legato event, whatever
   the bow was doing. The `phraseStart` flag reached the hand only for vibrato, and only for attacks after
   more than 0.3 s of silence (`attackScale ≥ 1`), so short articulations were excluded anyway.
2. **`LeftHand::noteEvent()` executed every leap as a timed physical transition starting at the moment the
   jump was recognised.** For a shift, the executed pitch stayed at the previous note for the release time
   (`tSwitch`, 12 ms) and then travelled from `fromLog` (the previous executed pitch) to `targetLog` over
   `(0.025 + 0.006·d)(1 + 2p)` s. Because conventional patches change pitch and gate together, this travel
   always fell inside the new bow attack. Place and release transitions likewise held the old pitch for 4–9 ms.
3. **The pending-jump recognition held the previous executed pitch** for its 0.5 ms quiet period.

Portamento 0 did not remove the travel: the travel time only fell to `(0.025 + 0.006·d)`, i.e. 25–100 ms.

A related defect was found while testing adaptation across onsets. *Include instrument changes* compared
the sounding pitch with the executed pitch, which already contained the correction, and updated
`a ← a − 0.5·A·e`. A constant instrument offset was therefore integrated without limit, ran to the ±60 c
bound, and carried into every following note in any register. The frozen R8.1 shows this too, e.g. −60 c
corrections at the default stiffness.

## 2. Description of the correction

All changes are in `src/strings_dsp.{hpp,cpp}`, plus the Rack default in `src/StringsRack.cpp`.

**Articulation state in the left hand.** The hand now tracks the gate itself (`gateWas`, `sinceGateRise`).
A pitch event is *prepared* when the gate is low, or when it is recognised less than 10 ms after a gate rise:

- string, position, finger state and placement error are chosen as before (with no "little preparation"
  penalty);
- the transition is complete immediately: no switch delay, no travel, no landing impulse, no bow
  coordination. The executed pitch is the destination plus its placement error;
- while such a jump is still being recognised, the executed pitch already follows V/OCT;
- correction starts only once the new stroke has begun;
- a gate rise also completes any legato transition still in progress, so a stale shift cannot leak into a
  new attack.

The acoustic state is never cleared: string, body and release vibration continue, and the instrument only
receives a new executed pitch.

**Portamento.** The programmed travel time is multiplied by `t(p) = min(1, p/0.15)`. At 0 % there is no
intermediate pitch, only the finger release, landing, pressure, damping and bow easing. Travel fades in
continuously and is identical to R8.1 from 15 % upward. The Rack default is 0 %; patches saved with R8.1
keep their stored value. External V/OCT trajectories are untouched at any setting.

**Bounded placement error.** The shift σ is now `0.9 + 0.04·d[cm]` mm (R8.1: `1.1 + 0.1·d[cm]`). Every
drawn error is soft-limited in cents (`B·tanh(c/B)`, B = 10 c × max(1, scale)). Exaggerated
Intonation and Humanization settings scale B, so they keep their wider range. Vibrato, portamento, external
trajectories and acoustic effects are not limited.

**Adaptive pitch (Include instrument changes).**

- The correction now converges to minus the measured instrument offset: `a ← a + 0.5·A·(−e − a)`.
- A note event discards the partial measurement window.
- The learned correction is stored per half-octave register, and each new note starts from its own
  register's value instead of the previous note's.

## 3. Before and after: executed pitch

Executed − intended pitch in cents. E3 to the new note after 500 ms of silence, pitch and gate together.
R8.1 uses its default Portamento of 15 %, R8.1.1 its default of 0 %.

| Interval, settings | engine | 1 ms | 10 ms | 30 ms | 50 ms | 80 ms | 100 ms | 150 ms | 250 ms |
|---|---|---|---|---|---|---|---|---|---|
| E3→G#3, intonation off | R8.1 | −400 | −400 | −371 | −285 | −119 | −31 | 0 | 0 |
| | R8.1.1 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| E3→E4, intonation off | R8.1 | −1200 | −1200 | −1134 | −934 | −513 | −243 | 0 | 0 |
| | R8.1.1 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| E3→G#3, module defaults | R8.1 | −400 | −400 | −383 | −328 | −208 | −124 | −5.4 | −4.9 |
| | R8.1.1 | −3.5 | −3.5 | −3.5 | −3.5 | −3.4 | −2.8 | −1.1 | −0.9 |
| E3→E4, module defaults | R8.1 | −1200 | −1200 | −1160 | −1032 | −737 | −512 | −59 | +6.3 |
| | R8.1.1 | +3.7 | +3.8 | +3.5 | +3.7 | +3.9 | +3.8 | +2.4 | +1.4 |

**Intervals matrix** (`onset_r81_vs_r811.csv`, group `intervals`):

- Coverage: 124 cases, from six starting notes C2–A4, up and down by a semitone, whole tone, minor and
  major third, fourth, fifth, octave, two octaves, and 7/4, 11/8, 13/8 and 9/8.
- Intonation off: the mean |error| at 10 ms was 216 c in R8.1 and 0.000 c in R8.1.1, and the R8.1.1
  worst case was 0.000 c.
- Module defaults: R8.1.1 had a mean |error| of 2.3 c from 1 ms (the placement error, then corrected to
  0.9 c by 250 ms), with a worst case of 11.1 c.

**Every setting** (group `gaps`, 27 cases each), mean |error| from 1 ms:

- Humanization off, intonation off, Portamento 15 % and Portamento 100 %: 0.000 c.
- Defaults: 2.5 c.
- Exaggerated: 15 c, deliberately wide.
- Direct: 0.000 c, bit-identical to R8.1 (null test).

**Sounding pitch, evaluated separately:**

- From 100 ms onward, confident `measurePitch` windows agree with the executed pitch within a few cents.
- Earlier windows mix the attack transient with the previous note's decay, and YIN often locks on
  subharmonics there. Direct mode shows the same early scatter, so those windows are not taken as evidence.
- The level of the previous note's fundamental relative to the new one, 5–45 ms after the rise:
  - gaps group: R8.1 +8.4 to +9.8 dB; R8.1.1 +4.0 to +5.5 dB; Direct +4.4 dB;
  - intervals group: R8.1 +2.3/+3.1 dB; R8.1.1 −1.0/−1.3 dB.

  R8.1.1 Automatic is therefore at parity with Direct, the mode the composer confirmed as correct. The
  remaining early energy at the old pitch is the previous note's ringing in the string and body, which is
  physically legitimate and is not suppressed.

**Rack processing path** (headless probe, real module, default parameters). Separately articulated
E3–E4–E3–G#3, gate low 100 ms, pitch with the gate:

| Note | Measure | R8.1 plugin | R8.1.1 plugin |
|---|---|---|---|
| E3→E4 | 60–160 ms | −1199.5 c | +1.5 c |
| E3→E4 | previous fundamental, 5–45 ms | +13.7 dB | +9.4 dB |
| E4→E3 | 60–160 ms | −8.5 c | −0.5 c |
| E4→E3 | previous fundamental, 5–45 ms | +6.5 dB | −0.2 dB |
| E3→G#3 | 60–160 ms | −2.4 c | +1.6 c |
| E3→G#3 | previous fundamental, 5–45 ms | +11.0 dB | +5.5 dB |

## 4. Simultaneous and offset pitch and gate

Tested for E3→G#3 and E3→E4 with intonation off (`gateGapsAndPitchTiming` test and the `timing` group).
The error is measured from when the destination pitch actually becomes available:

| Pitch relative to gate rise | Handling | Measured |
|---|---|---|
| 10 ms, 1 ms or 1 sample before (gate low) | prepared during the gap | exact from the rise |
| simultaneous | prepared; executed follows V/OCT during recognition | exact from the first sample |
| 1 sample, 1 ms, 5 ms after | prepared when it arrives (within the 10 ms onset window) | exact from arrival |
| more than 10 ms after | treated as legato | — |
| gate held, pitch 30 ms earlier (legato shift still travelling), then a 1-sample gap | the rise completes the transition | exact from the rise |

Gate-low durations of 1 sample, 1, 5, 10, 25, 50, 100, 500 ms and 2 s were all detected as one new stroke
and were exact from the rise. When the pitch arrives after the gate, the first samples of the attack
necessarily sound the previous pitch: there is nothing to anticipate. No latency was added to any note.

## 5. Revised Portamento semantics

Legato under a continuous gate, intonation off (`legato_r811.csv`). Intermediate time is the time the
executed pitch was more than 20 c from both endpoints:

| Portamento | E3→G#3 R8.1 | E3→G#3 R8.1.1 | E3→E4 R8.1 | E3→E4 R8.1.1 |
|---|---|---|---|---|
| 0 % | 77 ms | **0** | 104 ms | **0** |
| 5 % | 85 ms | 28 ms | 115 ms | 38 ms |
| 15 % | 100 ms | 100 ms | 135 ms | 135 ms |
| 50 % | 154 ms | 154 ms | 208 ms | 208 ms |
| 100 % | 231 ms | 231 ms | 313 ms | 313 ms |

In-hand finger changes (D3→E3, E4→E3) have no intermediate pitch in either version. A positive Portamento
never makes a prepared, newly articulated note slide (`gaps` group at 15 % and 100 %: 0.000 c).

## 6. Ordinary humanized intonation

| Measure (defaults, 6 seeds × 60 notes) | R8.1 | R8.1.1 |
|---|---|---|
| placement RMS within the hand | 2.5 c (max 8.1) | 2.3 c (max 6.6) |
| placement RMS on shifts | 7.1 c (max 25.9) | 3.6 c (max 8.8) |
| sustained involuntary motion, stopped notes | 1.5–2.0 c RMS | 1.5–2.0 c RMS (unchanged) |

- **Against the brief's targets:** placement within the hand is 1–3 c, shifts 3–6 c, the soft maximum
  about 10 c (worst observed 11.1 c, including involuntary drift), and sustained movement 0.5–2 c.
- **Intonation suite** (`intonation_summary.csv`, normal settings, three seeds): placement RMS 1.0–3.8 c,
  settled error 0.3–1.3 c, phrase bias within ±1.1 c with no consistent sign.
- **Higher settings:** strong (Intonation 100 %) gives 4.8–6.5 c RMS; extreme (both 100 %) gives
  9.6–13 c RMS, as intended.
- **Repeated notes:** 60 re-bowings of G3 created no finger events and no drift; the mean offset was
  −0.93 c for the first ten and −0.08 c for the last ten, identical to R8.1.
- *(listening)* Whether the subtle placement and correction in 02/05 sound humanly in tune.

## 7. Effect on legato and glissando

- Legato at 15 % and above is identical to R8.1 (table above), and at 0 % now clean.
- External glissandi are followed with 0.0000 c error at Portamento 0, 15 % and 100 %, as in R8.1, and the
  test-suite external glissando passes at 0 %.
- Finite-bow reversals created 0 finger events (4 reversals in 15 s), as in R8.1.
- Vibrato is unaffected: the vibrato phase and centring tests pass, and pitch modulation does not retrigger
  vibrato (its development restarts only at gate rises, as in R8.1). Re-running the R8.1 suites changed only
  the slurred automatic-vibrato row (23.4 → 24.8 c peak-to-peak against a 25 c target; mean +0.6 → −1.5 c including placement), because of
  the new default Portamento and placement σ. `tuning_summary.csv` and `fingering_false_events.csv` are
  identical to R8.1.
- Release tails with constant pitch are unchanged (RMS in every window identical to R8.1 at four decimals). If V/OCT changes during a release, the
  finger moves to the new note and the decaying string follows it (RMS 150–300 ms after release: 0.308 V,
  against 0.244 V in R8.1, which slid instead).

## 8. Regression and stability

- `make test-strings` passes all checks, including five new tests:
  - `articulatedNotesStartOnPitch`
  - `gateGapsAndPitchTiming`
  - `portamentoSemantics`
  - `ordinaryPlacementIsBounded`
  - `reversalsCreateNoFingerEvents`
- Null tests:
  - R7 (R8 engine in R7 mode) and R8 (current engine in R8 mode): 0 V difference.
  - New R8.1 null test: Direct mode against frozen R8.1, 0 V difference over articulated notes, legato
    with vibrato, and glide with full adaptation.
- All other module regression suites pass: cantus, quantizer, Motive engine, R5b, R5c, R6, time, engraving
  and the Rack adapter (`regression.log`).
- Stability suite: 12/12 pass with 0 recoveries, including 400 random attacks, abrupt random changes,
  extreme corners and a 30-minute sustain.
- Rack: the plugin loads, the R8.1 parameters load at their new defaults (Portamento 0.00), there are no
  non-finite samples, and the peak is 12.000 V, the same as R8.1 (Replace phase).
- Cost, measured interleaved in one process: R8.1 0.635 µs/sample, R8.1.1 0.588 µs/sample. That is equal
  within noise; the machine was loaded during this run.
- Rack probe block times are the same for the R8.1 and R8.1.1 plugins (p50 about 50–70 µs; worst about
  1.1–1.3 ms in this 22 s probe for both builds).

## 9. Remaining limitations

- A pitch arriving after the gate rise cannot be anticipated: those samples of the attack sound the
  previous pitch. A pitch arriving more than 10 ms after a gate rise is legato by definition.
- In the first ~45 ms after a short gap, the previous note's ringing remains audible at the old pitch
  (+4–5 dB re the new fundamental, the same as Direct). This is the instrument model's own decay and
  was deliberately left alone.
- Changing V/OCT during a release moves the ringing string to the new note immediately. A player might
  wait, but cannot know whether a new note will follow.
- At default settings the worst observed onset error was 11.1 c (placement plus involuntary drift),
  slightly above the ~10 c soft bound.
- *Include instrument changes*: the slip-rate pitch estimate disagrees with the radiated pitch on strongly
  stiffened strings. At stiffness 0.9 the mean absolute sounding error over a 10-note leap sequence is
  about 28 c (R8.1: 93 c; no adaptation: 23 c); at default stiffness it is about 5 c (R8.1: 30 c). The
  option is experimental and off by default; a better pitch estimator is future work.
- Early sounding-pitch estimates (< 100 ms) are unreliable for every engine, including Direct, and are
  reported with their confidence only.

## 10. Locations

| Item | Location |
|---|---|
| Review ZIP | `soccocore-strings-r811-review.zip` (local artifact, not in repository) |
| Listening ZIP | `soccocore-strings-r811-listening.zip` (local artifact; 10 WAVs and `LISTENING-GUIDE.md`) |
| This report | `soccocore_rack\docs\Strings\R811-IMPLEMENTATION-REPORT.md` |
| Signed package | `soccocore-2.1.1-strings-r811-signed-win-x64.vcvplugin` (local artifact; SHA-256 `ABBF204E…`) |
| Installed dll | `%LOCALAPPDATA%\Rack2\plugins-win-x64\soccocore\plugin.dll` (SHA-256 `30801280…`, Authenticode Valid) |
| R8.1 backup | Local backup (dll `D10BEC24…`) |
| Frozen R8.1 reference | `tests/reference/strings_r81_dsp.{hpp,cpp}` |
| Diagnostics | `build/r811/diagnostics` (`onset_matrix_r811.csv`, `onset_r81_vs_r811.csv`, `placement_r811.csv`, `involuntary_r811.csv`, `legato_r811.csv`, `glissando_r811.csv`, `reversals_r811.csv`, `adaptive_onset_r811.csv`, `release_r811.csv`, `repeated_r811.csv`, `cost_r811.csv`, plus the R8.1 suites re-run) |

## Reproduction

```
make test-strings                                        # contract tests + R7, R8, R8.1 null tests
make strings-audit STRINGS_SECTIONS="onset811 listening811"   # R8.1 vs R8.1.1 onsets, listening package
make strings-audit STRINGS_SECTIONS="stability tuning intonation vibrato fingering benchmark81"
make dist
```

Outputs go to `build/r811/diagnostics`.
