# Strings R8: implementation report

R8 responds to the composer's assessment of R7: *"sounds like an oscillator; unchanging sustain; scratchy attacks good; reversals and legato unconvincing; transformation excellent."*

What this report covers:
- R8 adds a physical performer that moves continuously, a bow–string contact that depends on rosin and has a finite width, a stopping finger, and a body that pushes back on the string.
- R7 is preserved as a frozen, bit-exact reference, and every R8 addition can be switched on or off independently. That makes the A–H listening comparisons possible.
- **Measured** means a number from the diagnostics in `build/r8/diagnostics` (included in the review ZIP).
- **Subjective** marks expectations about sound. These have not been listened to by the developer, because no listening was possible in this environment. The composer's listening evaluation of the A–H files is the decisive test.

## 1. Physical improvements implemented

| Addition | Switch | Panel |
|---|---|---|
| R8 physical performer: motor control, slow drift, per-stroke variation, coordinated force, bow mechanics, Verrel-style reversals, Guettler-informed attack character | `PerformerTuning::model = 8` | HUMAN knob + CV (main panel), attenuverter (ADV) |
| Rosin-dependent friction curve | `InstrumentFeatures::rosinCurve` | ROSIN knob + CV (main panel), attenuverter (ADV) |
| Rosin frictional texture: correlated per-contact friction fluctuation | `rosinTexture` | (ROSIN) |
| Finite bow width: three contacts with differential slipping | `finiteWidth` | ADV Bow-string: Bow width 0–16 mm |
| Finger model: stopping-point loss, landing/lifting transients, slide lightening, length-dependent stiffness | `fingerModel` | ADV Bow-string: Finger |
| Bidirectional bridge–body coupling: 16 passive mobility modes, implicit junction | `bodyCoupling` | ADV Bow-string: Coupling |
| R9 hook: musical intensity mapped to coordinated speed, force and contact point | `PerformerInput::intensity` | (not exposed; for Motive in R9) |

The full mathematics is in [R8-MATHEMATICS.md](R8-MATHEMATICS.md).

**Panel.** There are 11 knobs, 11 inputs and 4 outputs. All R7 parameter, input and output IDs are unchanged; the R8 IDs are appended. A patch saved with R7 loads with the R8 controls at their defaults; this was verified headlessly in Rack.

**ADV.** The ADV tab now has four pages:
- **Bow:** bow length and the Modulate/Replace modes.
- **Gesture CV:** attenuverters for FORCE, VELOCITY, POSITION and HUMAN.
- **Build CV:** attenuverters for STIFFNESS, DAMPING, SIZE and RESONANCE.
- **Bow-string:** the ROSIN attenuverter, bow width, finger and coupling.

**Reproducible R7.**
- `tests/reference/strings_r7_dsp.*` is a frozen copy of R7 in `namespace strings_r7`.
- `make test` includes `strings-r7-null-test`. It runs the R8 engine with every feature off against the frozen reference and passes with a maximum difference of 0 V (strict IEEE build).
- A full snapshot of the R7 tree is at `build/r8/r7-baseline`.

## 2. How continuous performance movement is generated

The performer sits between musical intent (gate, pitch, interventions, and in R9 intensity) and the acoustic model. It produces force, signed velocity and contact point. It never touches pitch.

Every deviation is physical, generated on log force, log speed and contact-point volts, and smooth by construction. There are no LFOs, no periodic modulation and no white jitter. There are three timescales:

1. **Motor corrections.** Ornstein–Uhlenbeck processes with correction times of 120, 250 and 400 ms. The force partly follows the speed, which keeps the force/speed ratio, and the contact point shares part of the force noise.
2. **Slow intentional drift.** Critically damped second-order processes with time constants of 2.5, 3.5 and 5 s: smooth, non-periodic redistribution of bow effort.
3. **Per stroke.** Force, speed, contact point, attack character and acceleration are redrawn at each stroke or reversal.

The player keeps the force coordinated with the rest of the gesture:
- **Speed:** force ∝ √speed.
- **Contact point:** force ∝ 2^(0.6 d), close to the log-centre of the Schelleng window.
- **Rosin and bow width:** the operating point κ(f, w) and the friction curve's Schelleng window.

With a finite bow, the bow is heavier at the frog; the player compensates 80 % of this with a 0.4 s lag, and the contact point drifts along the stroke.

Everything is evaluated at a control rate of 16 samples and interpolated, so the statistics do not depend on the sample rate. Operating-point arithmetic is cached; see §11 for cost.

**Measured (sustain analysis, 60 s, infinite bow, `sustain_summary.csv`):**

| D3, infinite bow | RMS SD (dB) | Centroid CV | Mean harmonic SD (dB) | RMS autocorrelation at 1 s | Strongest modulation line |
|---|---|---|---|---|---|
| A, R7 | 0.05 | 0.02 % | 0.001 | 0.14 | 3.2 Hz, **72 dB** above median |
| G, R8 h = 0 | 0.05 | 0.33 % | 0.035 | 0.69 | 3.1 Hz, 32 dB |
| F, R8 h = 0.5 | 0.72 | 1.5 % | 0.68 | 0.73 | 0.42 Hz, 21 dB (red spectrum, no line) |
| H, R8 h = 1 | 2.10 | 4.0 % | 2.48 | 0.73 | 0.42 Hz, 21 dB |

What the measurements show:
- R7's sustain is static, with one strongly periodic modulation line. This is the measurable counterpart of "sounds like an oscillator".
- With Humanization, F moves slowly and smoothly (autocorrelation 0.73 at 1 s). Its modulation spectrum is red, with no conspicuous rate.
- G (h = 0) is still more alive than R7 in centroid and harmonics. Its movement comes from the rosin texture and finite width alone.
- C2 and A4 show the same pattern.
- Pitch is not humanized directly. In F the pitch moves by 0.5–0.7 cents (robust SD, 0.1 s windows) through the force-pitch coupling of the string itself.

## 3. How Humanization operates

The single HUMAN control `h` (0–100 %, default 50 %, CV +10 V = full range, with an attenuverter) scales every deviation in §2 by `s(h) = 2h(0.5 + h)`. That is 0 at 0 %, 1 at 50 % and 3 at 100 %, so the upper half of the knob grows faster.

**At h = 0 the performer is the deterministic R8 mechanics.**
- Its gestures are bit-identical for any seed; this is tested.
- This is not R7: the R8 operating point, attack, reversal profile and bow mechanics remain.

**Above 0.**
- Each Rack instance has its own seed (`random::u64()` at construction), so two instances differ.
- The diagnostics use fixed seeds and are reproducible.

**Replace.** FORCE, VELOCITY and POSITION in Replace are never humanized; this is tested.

**No pitch random walk.**
- All processes are stationary: OU processes, clamped second-order processes, and clipped per-stroke draws.
- Pitch is never an input to them.
- Measured over 120 s (`tuning_drift.csv`): at h = 0.5 the 5 s means vary by 0.38–0.40 cents (SD), with a trend of −0.2 cents/minute; at h = 1, SD 0.6–1.0 cents. Mechanical: SD ≤ 0.05 cents.

## 4. How Rosin and bow width operate

**Rosin** maps the hyperbolic friction law (R7's law, with hysteresis kept) from smooth to sticky:
- μd = 0.3 − 0.1e
- μs = μd + 0.5·2^(1.6e)
- v0 = 0.1·2^(−2.2e)
- where e = r − 0.5; r = 0.5 is exactly R7's curve.

Rosin also sets the **grain**: a per-contact, 0.3 ms-correlated multiplicative fluctuation of μ, with relative size 0.03·(r/0.5)². The grain acts only through the friction force, so it is physically shaped and vanishes off the string.

The player feels the rosin: its force is placed in the Schelleng window of the actual curve.

Measured at D3, width 8 mm (`rosin_width_steady.csv`):

| Rosin | HNR | Centroid/f0 | Pitch |
|---|---|---|---|
| 0 % | 33.0 dB | 2.67 | +2.2 c |
| 50 % | 28.2 dB | 2.61 | +1.1 c |
| 100 % | 23.2 dB | 2.54 | −0.8 c |

Every rosin value remains Helmholtz. Force windows: `rosin_width_force_window.csv`.

**Bow width** (0–16 mm, default 8 mm) uses three contacts with weights 0.22, 0.56 and 0.22. Each has its own friction state, torsion and grain, and they interact through travelling waves. Measured:
- At 8 mm the contacts are in different states (differential slipping) for 4.4–6.7 % of contact time at D3.
- At 4 mm, 37–49 %, because the lightly loaded edge contacts slip freely.
- A wider ribbon needs more force. The player follows with κ = 0.55 + 0.40 w (bass) and 0.50 + 0.08 w + 0.32 w² (A3 and up).
- Width 100 % (16 mm) narrows the window to 0.25–0.75 octave and fails at A4. This is an experimental extreme (a flat, wide ribbon).

## 5. Friction model selected, and why

The R7 hyperbolic law with hysteresis and torsion (R7-MATHEMATICS §4.1) is kept as the single friction model, extended rather than replaced:
- **Rosin** parametrises its curve.
- **Grain** makes it stochastic per contact.
- **Finite width** splits it across three contacts.

The alternatives compared in `friction_models.csv` and `oversampling.csv`:
- The memoryless smooth curve costs 3.35 µs/sample, about 13× the full R8 voice, and gives the familiar softer Schelleng boundary.
- A thermal (plastic) friction model was not implemented; see §13.

The hyperbolic law already gives the stick-slip transitions the composer liked in R7 ("scratchy attacks good"). R8 adds texture and width-dependent irregularity on top of it without changing its character at Rosin 50 %.

## 6. How attacks and reversals changed

**Attacks.** One Attack character `c` (default 0.6) sets the acceleration 0.6·20^c m/s² and an initial force factor 0.5 + 2c, which settles with τ = 0.15 s:
- c = 0.48 reproduces R7's 2.5 m/s² (preferred attacks 4–6);
- c = 1 reproduces 12 m/s² (attacks 7–9).

The character varies by ±0.12·s(h) per stroke. A string that is still ringing gets less bite.

Measured automatic attacks (`automatic_attacks.csv`): Helmholtz within 250 ms in 4 of 4 strokes at D3 and A4 for every rosin and character, except two character-1 cells at D3 (3 of 4). Mean settling at D3:
- R7: 44 ms;
- R8: 44 ms at c = 0.5, 123 ms at c = 0.75 (scratchier, more extra slips by design).

At C2, R8 attacks settle more slowly (122–220 ms, against R7's 112 ms), and fail the 250 ms criterion more often at characters ≥ 0.75 or rosin 0/100 %. This is a measured regression for the lowest notes; low strings speak slowly on real cellos too.

Guettler maps (fixed force, `guettler_attacks.csv`): R8 has 4 "perfect" attacks of 896, against R7's 14. The fixed-force grid is very strict, and the texture and width add jitter that breaks the 3 % regularity criterion. `rosin_width_guettler.csv` shows the same for all rosin/width combinations.

**Reversals.**

| | R7 | R8 |
|---|---|---|
| Velocity profile | Constant-acceleration ramp | v0·(1 − 2S(τ^0.85)), quintic smootherstep, T = 0.2 s (×0.9 frog, ×1.05 tip) |
| Speed before the turn | Ramps down | Held until late |
| Acceleration | Constant (peak at −19.5 ms is arbitrary) | One dominant peak, **4.6–4.8 ms before zero velocity** (Verrel et al. 2013) |
| Friction re-establishment | — | Force bite +12 % decaying over 60 ms |
| Lead-in | — | Prepared by bow mechanics |

Measured (`reversals.csv`, 40 s finite bow):

| | Peak acceleration | Single peak | RMS dip | Helmholtz regained (median) |
|---|---|---|---|---|
| R7 | 3.0 m/s² | — | −7.2 to −7.7 dB | 31–60 ms |
| R8 h = 0.5 | 2.7 m/s² | 18/18 | −7.3 to −9.1 dB | 49–81 ms |
| R8 h = 1 | — | 10/16 | — | 102–129 ms, with 4 of 16 not regular within 0.5 s |

The R8 reversal is closer to the documented kinematics, but it is acoustically about as disruptive as R7's: the dip is similar and recovery slightly slower. Whether it is more convincing is for listening (`19_reversals.wav`, A–H).

## 7. How finger transitions changed

R7 had no left hand; a pitch jump simply changed the delay length. R8 treats a requested jump of more than 0.012 octave between samples as a finger change, and a continuous change as a slide. A finger change adds, at the stopping point only:
- a short loss bump: up 15 ms, down 25 ms;
- a 0.6 ms landing or lifting impact.

Slides lighten the finger slightly. Part of the string loss is moved to the finger end, and stopped strings stiffen as they shorten.

The pitch trajectory is untouched: no retrigger, no quantisation, no portamento. Measured (`transitions.csv`):
- exactly one finger event per discrete step and none on any glide or microtonal drift;
- the target pitch is reached within ±5 cents for 100 ms after a mean of 94–104 ms, the same in all configurations, because this is the string's own settling;
- slow-glide tracking error 2.8–4.5 cents in every configuration, including R7;
- microtonal drift tracking 0.5–1.5 cents.

Helmholtz regularity after a step: E 6 ms mean, R7 21 ms, F 20 ms.

## 8. How body resonances and coupling changed

**R7:** a rigid bridge with a feed-forward radiation filter.

**R8:**
- The string sees a passive bridge mobility of 16 modes (A0 ≈ 97 Hz, main body mode ≈ 174 Hz), scaled by SIZE, by √(RESONANCE Q) and by Coupling².
- The junction is implicit and the modes are positive-real, so it is passive under any modulation.
- The radiation body of R7 is kept for the output.

Measured (`coupling_decay.csv`, `coupling_pulling.csv`, `coupling_self_excitation.csv`):

| | R7 | R8, Coupling 30 % (default) |
|---|---|---|
| Free-string T60 across C2–C4 | 2.1–2.7 s, nearly uniform | **1.1–2.9 s**, pitch-dependent (notes near body modes lose energy to the body faster, as on a real cello) |
| Free-decay fundamental | — | Pulled by mean 2.9 cents (max 15) |
| Bowed pitch error | 0.71 cents mean | 0.70 cents mean (max 1.9) |

The bowed pitch is compensated by the 16-harmonic bridge phase (R8-MATHEMATICS §4).

**Wolf region.** At Coupling 100 % and RESONANCE 100 %, bowing at 173–178 Hz becomes irregular and pitch is pulled by up to 25 cents near the region. This is the model's wolf note. At the default coupling the maximum pull with full resonance is 1.5 cents.

**Self-excitation.** None after release in all 24 combinations of coupling, resonance, size and pitch. The worst block-to-block rise is −1.6 dB, at full resonance.

The 30-minute sustain and 128 extreme corners have zero recoveries.

## 9. Measured improvements and regressions relative to R7

**Improvements (measured):**
- Sustained tone develops: RMS, centroid and harmonic trajectories move 10–700× more than R7, at slow and smooth rates, with R7's single dominant modulation line (66–72 dB prominence) gone (§2).
- The frictional texture lowers HNR from 32 dB (R7, D3) to 18–22 dB. This is physically generated irregularity, not added noise, and is controlled by ROSIN.
- Pitch-dependent decay and a wolf region from real bridge coupling.
- Reversal kinematics now match the published expert profile.
- Finger events on steps only.
- Mechanical tuning is slightly better than R7's (§10).
- Rosin and width extend the instrument's transformational range (examples 17, 18, 25).

**Regressions (measured):**
- Cost is 3.2× R7 (§11).
- Lowest-note attacks are slower and less reliable at extreme character or rosin (§6).
- Reversal recovery is 10–20 ms slower.
- Free-decay partials are pulled by the body, a few cents on some notes.
- Width 100 % at A3 and above, or Rosin ≥ 75 % with width 100 %, may not reach Helmholtz motion.
- 12_instability.wav has 6 samples above the 20 V file full scale (peak 22.6 V; R7 peaked at 17.7 V). It is kept at the common gain, and the Rack output limiter would hold the module at 10 V.

**Subjective (unverified):** the expected answers to the R7 complaints are in the A–H comparisons (§14). The composer's listening is required to confirm that the sustain is less oscillator-like and that legato and reversals are more convincing.

## 10. Tuning accuracy

Nominal C2–C6 at 48 kHz, chromatic plus otonal, 81 notes, 3 s analysis (`tuning_summary.csv`):

| Variant | Mean | Mean abs | Max abs | Within 1 c | Within 3 c | Pitch SD (0.25 s) |
|---|---|---|---|---|---|---|
| R7 reference | −0.18 | 0.82 | 3.37 | 60 | 80 | 1.08 |
| **R8 mechanical (h = 0)** | +0.53 | **0.75** | 2.39 | 58 | 81 | 1.74 |
| R8 h = 50 %, seed 1 / 2 / 3 | +0.48 / −0.92 / +0.59 | 0.77 / 1.20 / 0.79 | 2.86 / 5.90 / 1.97 | 49–65 | 68–81 | 3.3–4.3 |
| R8 h = 100 % (extreme) | +0.06 | 0.68 | 4.13 | 64 | 80 | 6.28 |
| R8 h = 50 %, finite bow | −0.24 | 0.64 | 3.54 | 69 | 80 | 8.9 |

The pitch accuracy section (`pitch_summary.csv`, h = 0, three sample rates) gives 0.749 cents mean abs at 48 kHz.

Seed 2 draws a firm first stroke (about +12 % force), which flattens all its notes by about 1 cent. This is the physical force-pitch coupling, held for the whole note because only one stroke is drawn.

Pitch variability is reported separately from accuracy (the SD column). Long-term drift is in §3. Pitch under extreme force or position follows the real flattening law (`spectral_sweeps.csv`).

## 11. Computational performance

All figures are measured single-threaded, in µs per sample per instance (`benchmark_features.csv`, `benchmark.csv`; 48 kHz).

| Configuration | 1 instance | 8 instances (% of one core) | 16 instances (% of one core) |
|---|---|---|---|
| A, R7 | 0.081 | 3.3 % | 6.8 % |
| B, performer only | 0.146 | 5.7 % | 11.7 % |
| C, rosin + width | 0.122 | 5.2 % | 10.8 % |
| D, coupling | 0.111 | 4.4 % | 9.1 % |
| E, finger | 0.086 | 3.5 % | 7.3 % |
| **F, combined (default)** | **0.265** | **10.7 %** | **21.6 %** |
| G, h = 0 | 0.189 | 7.8 % | 16.0 % |
| H, h = 1 | 0.265 | 10.9 % | 21.9 % |

Costs of individual parts:
- Performer component alone: 0.049 µs/sample.
- The diagnostic modulation driver (sin/pow per control) costs 0.26 µs/sample. It is reported separately and is not part of the engine.
- Four independently modulated instances use 11.5 % of one core including the driver.
- In headless Rack, one instance takes 26 µs per 64-frame block at p50 (budget 1333 µs).

An early R8 performer evaluated exp/pow/log every sample (0.33 µs). Caching the operating point and moving the humanized factors to the control rate halved the combined voice cost.

Blanket 4× oversampling was not pursued.

## 12. Remaining physical and acoustic limitations

- **Effective width on short strings.** The bow width is limited to a 2-sample contact spacing. Above about A3 the effective width is held to the physical one by load weighting, not by geometry.
- **Width extremes.** Width 100 % is an experimental extreme with a narrow Helmholtz window.
- **Finger.** The finger model is a localised loss and impulse, not a mass-spring finger pad. There is no string-change model (one string, as in R7).
- **Body.** The body is 16 modes. There is no body-radiated noise and no sympathetic strings.
- **Fixed-force attacks.** The Guettler "perfect" rate at fixed force is low, as it was in R7.
- **Analysis windows.** The diagnostics' fundamental-tracking analysis is distorted inside windows that contain a reversal. The robust spread is reported for that reason, and the last-10-minus-first-10 drift column in finite-bow runs is unreliable.
- **No listening yet.** All subjective claims remain unverified until the composer listens.

## 13. Approaches rejected or deferred

- **Thermal (plastic) friction** (Woodhouse 2003). Deferred: it needs a contact-temperature state per contact, and the stated priority was sustained development. The rosin curve, grain and width already provide texture.
- **Larger κ from A3 upward with a narrow-point contact** ("improve headroom at A3"). Not achieved as specified: a lower κ made the tone sharp and unstable once width was active. Instead the force is placed at the log-centre of the measured window for each width.
- **Contact point growing with pitch (β to 0.2).** Rejected: it broke the high register.
- **Bridge compensation at f0 only, or weighted 1/k².** Rejected: it measured +2 to +15 cents of bowed sharpening with coupling. Equal weights over 16 harmonics are used.
- **Contact weights 0.35/0.40/0.25.** Rejected: about 1.8 slips per period. Centre-loaded 0.22/0.56/0.22 is used.
- **Mobility Q scaling with the full RESONANCE factor.** Rejected: +35 cents pulling at default coupling. √ is used.
- **Excluded by the brief:** vibrato, Motive S-Link, separate Performer, Contour, multiple strings, sympathetic strings, other instruments.

## 14. Recommended priorities for R9

1. Connect Motive S-Link to `PerformerInput::intensity` and the stroke planner (bow distribution per phrase, so that reversals fall at musical places).
2. Act on the composer's verdict on A–H. If B or F is preferred, tune the Humanization amplitudes by ear, not by variance targets.
3. Low-register attacks: a register-dependent attack character, or pre-attack bow placement.
4. Thermal friction as an optional third rosin dimension.
5. A finger-pad mass-spring model for audible legato "click" detail, if E is judged too subtle.
6. Multiple strings and string crossings (R10).

## 15. Locations

| Item | Path |
|---|---|
| Review ZIP | `soccocore-strings-r8-review.zip` (local artifact, not in repository) |
| Listening ZIP | `soccocore-strings-r8-listening.zip` (local artifact, not in repository) |
| Installed plugin | `%LOCALAPPDATA%\Rack2\plugins-win-x64\soccocore` (plugin.dll SHA-256 `EE20F10C…090F`, Authenticode valid) |
| Signed package | `soccocore-2.1.1-strings-r8-signed-win-x64.vcvplugin` (local artifact) |
| Backup of the previously installed plugin (R7, dll `067BAA93…`) | Local backup |
| R7 reference | `tests/reference/strings_r7_dsp.*`; tree snapshot `build/r8/r7-baseline` |
| Documentation | this file, [R8-MATHEMATICS.md](R8-MATHEMATICS.md), `README.md` |
| Diagnostics | `build/r8/diagnostics` (CSVs and `listening/`) |

## Reproducing the tests

```
make test-strings                      # contract tests + R7 null test (also part of make test)
make strings-audit                     # all diagnostics -> build/r8/diagnostics (about 3 minutes)
make strings-audit STRINGS_SECTIONS="tuning sustain"   # subsets:
#   pitch schelleng guettler spectral stability oversampling friction benchmark
#   tuning sustain gesture rosin coupling transitions features wav
```

On Windows, executables must be signed: pass `CODESIGN=...` as in R7.

**Headless Rack check.**
1. Build `tests/rack_probe_strings` as a standalone plugin.
2. Install it with the dist into an isolated user folder.
3. Run `Rack.exe -h -u <user> strings-test.vcv`.

The log reports the R8 parameter defaults after loading a patch without them, block timing, and RMS for each phase, including Humanization and Rosin CV modulation.
