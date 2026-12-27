# Strings R7 — implementation report

**Module:** *Bowed Strings* (slug `Strings`), soccocore plugin 2.1.1.

**Scope:** R7 delivers one bowed cello string, a preliminary modal cello body,
and an integrated automatic bowing performer. Musical interpretation, Motive
S-Link and the other members of the string family are out of scope.

**Status:** Built, tested, installed and verified in a headless Rack engine.
**Nobody has listened to it yet.** Every judgement below is a measurement, and
passing these checks is not evidence of a convincing cello sound. The listening
review is the next step.

Further reading:

- [R7-MATHEMATICS.md](R7-MATHEMATICS.md): equations, parameter mappings and
  sources.
- [R8.2 listening guide](R82-LISTENING-GUIDE.md): current development guide.

## 1. What physical model was implemented

The model is a hybrid physical model running at 88.2 kHz or higher internally:

- **String.** A bidirectional digital waveguide. Two velocity-wave rails span
  the whole string, and fractional (Lagrange-3) reads at the finger and bridge
  give continuous length.
- **Bow.** A point contact anywhere along the rails. The friction curve is
  nonlinear with stick/slip hysteresis.
- **Torsion.** A torsional admittance at the contact.
- **Losses.** Frequency-dependent loss in a one-pole bridge filter, designed
  from a decay-rate law.
- **Stiffness.** Dispersion from an 8-section allpass at the finger.
- **Body.** A one-way bridge force drives a 52-mode cello body (complex
  rotation resonators). Its output is the radiated audio.

The physical-performance layer, `Performer`, turns gate, pitch, knobs and CV
into force, signed velocity and contact point. The same C++ code runs in Rack
and in the offline diagnostics.

**Main departures from the brief's preferred architecture:**

- **Moving contact point.** I chose spatial rails rather than two segment delay
  lines. Moving the bow then changes only where the junction reads and writes,
  so stored waves are neither destroyed nor duplicated.
- **Torsion was added.** Without it, Helmholtz motion rarely established itself
  from rest. The model locked into persistent multiple slip.
- **Bridge coupling is one-way.** The bridge is a lumped loss plus one-way body
  excitation. It does not feed back into the string.

## 2. How the bow-string interaction works

The junction reads the incoming wave velocity at the contact point. It then
solves the friction law in closed form: a quadratic in the slip velocity.
Hysteresis follows the McIntyre–Schumacher–Woodhouse rule: the current
stick/slip state persists while a consistent solution exists. The solution's
force is injected into both rails with the same 2-tap kernel used to read them.

**Junction bug found and fixed.** The first version let the bow re-read part
of its own previous injection, because the read kernel overlaps the cells it
wrote one sample earlier. This created an unphysical sticking equilibrium: the
bow held a 98 Hz string still for more than a second. The known overlap is now
subtracted before the friction solve.

**Torsion.** It is modelled as a high-passed admittance (corner at 5.5 f0) in
parallel with the transverse string, with Z_t = 2 Z. With it, attacks settle
into Helmholtz motion more often, and the model is still a point contact.

**Alternative friction model.** A memoryless smooth friction curve, solved by
bounded Newton iteration with a bisection fallback, is kept for comparison.
The diagnostics use it; it is not on the panel. Compared with the default
model it:

- gives a narrower Helmholtz region;
- produces more irregular and multiple-slip results;
- costs about 8× as much per voice.

Thermal and elasto-plastic friction were not attempted. The friction
calculation is a separate class behind one call site, so those models can be
added later.

## 3. How pressure, velocity and position interact

The interaction is not imposed by rules; it emerges from the simulation.

### 3.1 Schelleng map

**Sweep:** 5 pitches × 4 bow speeds × 12 contact points × 18 forces, using
two protocols — *from rest*, and *starting from established Helmholtz motion*.

**Upper force limit.** In both protocols it sits at a median 0.8× the
Schelleng formula (interquartile range 0.65–1.07). The formula is a good
predictor of the upper limit in this model.

**Lower force limit and hysteresis.** Helmholtz motion that is already running
survives down to about 0.05 × F_max. Starting it from rest needs about
0.34 × F_max, roughly 7× more force. This explains why the automatic performer
needs κ = 0.6.

**Low strings.** C2 has the narrowest region: 37 of 48 speed/position rows
contain a Helmholtz cell, against 48 of 48 at D3 and A3.

### 3.2 Sweeps from the default A3 gesture (`spectral_sweeps.csv`)

| Change from the default A3 gesture | Result |
|---|---|
| Force ×0.25 | Double slip |
| Force ×0.35–1.4 | Helmholtz motion; pitch flattens to −8 cents at ×1.4 |
| Force ×2 or more | Raucous motion (aperiodic, irregular slips) |
| Bow speed lower (×0.5 or less) at constant force | Raucous |
| Bow speed ×4 at constant force | Double slip (the minimum-force side) |
| Bow toward the bridge (β 0.05–0.025) at constant force | Two to four slips per period |
| Bow toward the fingerboard (β 0.2–0.4) | Raucous / irregular |

### 3.3 Candid findings

- **Default force placement.** At A3 the default force sits in the upper half
  of the Helmholtz window: there is about 3× headroom downwards but only 1.4×
  upwards. A lower κ makes the low strings double-slip.
- **Moving toward the bridge does not brighten the tone.** At constant force,
  the spectral centroid of Helmholtz motion barely changes. Brightness appears
  only through the change to multiple slip. A player would add force while
  moving toward the bridge; the automatic performer does not.

## 4. How pitch accuracy is maintained

- **Rail length.** The rails' length `M` is set from the requested period minus
  the phase delays, at f0, of the loss filter and the dispersion allpass.
- **Bow position.** The contact point is placed so that the bridge-side round
  trip, including the filter's delay, equals β × period.
- **Loss-filter dispersion.** The one-pole loss filter shortens the delay of
  upper partials, which made the bowed tone 2–5 cents sharp. This is a
  discretisation artifact, since real string damping is essentially
  non-dispersive. The allpass coefficient is now solved to cancel it at the fit
  partial (≈2 kHz).
- **Calibrated force.** The remaining bowed-pitch offset is the physical
  force-dependent shift: slightly sharp at low force, flat at high force.
  κ = 0.6 centres it.
- **Measurement.** The diagnostics measure the *sounding* pitch of the audio
  output. They maximise a 16-harmonic power sum, and the method was validated
  to 0.001 cent on synthetic signals. Each note also has its free decay
  measured after the bow lifts, which separates implementation tuning error
  from bowing effects.
- **Pitch input.** Fine tuning and V/OCT feed a continuous exponential
  converter. Glides are smoothed in the log domain over 1.5 ms, with no
  quantisation.

## 5. How the cello body is represented

The body is 52 modal resonators:

- **Literature-anchored low modes.**
  - A0 air resonance near 97 Hz.
  - Main body ("wolf") mode near 174 Hz.
  - Ten further modes up to 462 Hz, informed by Bynum & Rossing's modal
    survey.
- **Synthetic higher modes.** 40 modes from 0.5 to 7 kHz, with rising modal
  density, falling Q, a bridge hill near 1.35 kHz and a roll-off above 3 kHz.
- **Body Size** scales all modal frequencies (0.25–4× dimensions).
- **Body Resonance** scales every Q (1/8–8×) and the peak heights.
- **Stability during sweeps.** Rotation-form resonators keep their stored
  energy while frequencies sweep, so body transformations produce no clicks.

**Coupling.** It is one-way. The body has no effect on the string, so no wolf
notes and no body-induced pitch pulling. This one-way filtering does **not**
reproduce body–string feedback.

## 6. Simulated versus approximated

See [R7-MATHEMATICS.md §9](R7-MATHEMATICS.md#9-simulated-versus-approximated).

**Simulated:**

- travelling waves and reflections;
- the stick–slip friction law with hysteresis;
- regime changes (Helmholtz, multiple slip, raucous);
- force-dependent pitch flattening;
- energy-preserving changes of contact point and length.

**Approximated:**

- lumped loss and dispersion filters;
- torsion as a non-returning high-passed admittance;
- the body as a synthetic modal bank above 462 Hz;
- impedance changing smoothly with pitch, instead of four discrete strings.

**Numerical safeguards** (not physics):

- an amplitude-dependent bridge loss above about 30 m/s wave velocity
  (engaged only by extreme gestures);
- the output limiter above 8 V.

## 7. Measured tuning accuracy

Source: `pitch_accuracy.csv` and `pitch_summary.csv`. The test bows each note
with the default gesture and measures the last second of the sustain.

**Nominal register.** 81 notes from C2 to C6: 49 chromatic, plus harmonics
8/8–15/8 over C2, C3, C4 and C5.

| Sample rate | Stable | Mean error | Mean \|error\| | Max \|error\| | Within 1 cent | Within 3 cents | Free-decay mean / max \|error\| |
|---|---|---|---|---|---|---|---|
| 44.1 kHz | 81/81 | +0.14 c | 0.93 c | 5.7 c (B5) | 55 | 76 | 0.020 / 0.29 c |
| 48 kHz | 81/81 | −0.18 c | 0.82 c | 3.4 c | 60 | 80 | 0.021 / 0.28 c |
| 96 kHz | 81/81 | −0.18 c | 0.82 c | 3.4 c | 60 | 80 | 0.020 / 0.28 c |

Notes:

- 48 kHz and 96 kHz give identical results, because both run the string at a
  96 kHz internal rate.
- **The free-decay column is the implementation's systematic tuning error,**
  below 0.3 cent everywhere in the nominal register.
- The bowed error is larger. It contains the physical bowing shift plus
  slip-timing quantisation, which grows with pitch because a period spans
  fewer internal samples: about ±1 cent at A5 at 96 kHz internal, ±3–6 cents
  at 88.2 kHz.
- Sub-cent accuracy is achieved on average, but not for every note.

**Harmonic-series ratios 8/8–15/8.** These were measured in four octaves:
mean |error| 0.8–0.9 cents, maximum 2.7 cents, all stable.

**Beyond the cello register** (16 Hz – 4.2 kHz). Every note was stable in
Helmholtz motion. Errors:

- 16–49 Hz: −0.7 to −3.1 cents.
- 1.3–4.2 kHz: −5.7 to +11 cents (the worst case is 3.5 kHz at 48 kHz).
- Free-decay error rises above 2.5 kHz, to −10 cents at 4.2 kHz. One 34-cent
  free-decay outlier at 2637 Hz / 96 kHz came from a weak decay window and is
  probably a measurement artifact; it is reported as measured.

**Supported range.** The fundamental is accepted from R/32 640 to R/18, where R
is the internal sample rate. At 48 kHz that is 2.9 Hz to 5.3 kHz; notes
outside the range are clamped, and the display shows "(limit)".

**Tested range.** 16 Hz – 4.2 kHz.

## 8. Measured computational performance

**Test system:**

- Intel Core Ultra 9 290HX Plus (24 cores), 31 GB RAM, Windows.
- MSYS2 g++ 16.2.0 with the plugin's own flags
  (`-O3 -funsafe-math-optimizations -march=nehalem`).
- Single thread, 64-sample blocks.

**Benchmark results** (`benchmark.csv`):

| Rate | Voices | Static: % of one core | Modulated*: % of one core |
|---|---|---|---|
| 44.1 kHz | 1 / 4 / 8 / 16 | 0.35 / 1.6 / 2.7 / 5.8 | 2.5 / 7.7 / 15 / 30 |
| 48 kHz | 1 / 4 / 8 / 16 | 0.40 / 1.5 / 3.1 / 6.5 | 2.5 / 8.3 / 16 / 33 |
| 96 kHz | 1 / 4 / 8 / 16 | 0.51 / 2.1 / 4.1 / 8.8 | 3.8 / 15 / 30 / 60 |

\*The "modulated" scenario changes every input on every sample: pitch, force,
position, stiffness, body size, body resonance and gate. Its own LFO driver
costs 0.26 µs per sample per voice (1.25 % of a core per voice at 48 kHz), so
the DSP's share is roughly half of each modulated figure.

**Cost of modulating one input at a time** (48 kHz, per voice per sample):

| Modulated input | Cost |
|---|---|
| None (static) | 0.075 µs |
| Pitch glide | 0.118 µs |
| Stiffness or damping | 0.10 µs |
| Body size + resonance | 0.13 µs |
| Force + position | 0.10 µs |

**Components** (48 kHz, per voice per sample):

| Component | Cost |
|---|---|
| String without body | 0.059 µs |
| Body (by difference) | ≈ 0.016 µs |
| Performer | 0.008 µs |
| Without oversampling (1×) | 0.052 µs |
| Memoryless friction model instead of default | 0.59 µs (8×) |

**Optimisations made during R7.** Before caching and throttling, a modulated
voice cost 1.2 µs per sample. The main costs were per-sample `pow` and `exp`
calls, and redesigning all 52 body modes every 16 samples. Changes:

- Mappings are memoised with sub-0.1 % tolerances.
- Pitch is smoothed in the log domain.
- Coefficients are held while nothing changes.
- The body is redesigned at most every 128 samples.

**Inside Rack** (headless engine, one voice plus the probe, 48 kHz): 9.6 µs
median, 18 µs at p99 and 68 µs worst per 64-frame block, against a 1333 µs
budget.

**Worst-case block times.** In the standalone benchmark, worst-case 64-sample
blocks reach several hundred µs even for one voice. These outliers appear
regardless of voice count, which points to scheduling noise on the shared
Windows machine. I have not proved this.

**Oversampling** (`oversampling.csv`). Non-harmonic energy is a combined
measure of aliasing, noise and modulation; about −32 dB is the measurement
floor.

| Setting | Non-harmonic energy | Cost (ms per second of audio) |
|---|---|---|
| 2× (default) | At the floor up to 880 Hz; −13.5 to −24 dB at 1.3–1.8 kHz | 3.6 |
| 4× | At the floor at every pitch | 5.7 |
| 1× | −16 to −21 dB from 880 Hz up | 2.5 |

## 9. Stability and attack diagnostic results

**Stability** (`stability.csv`). All 10 tests pass, with no NaN/Inf and no
state recoveries in any of them.

| Test | Result |
|---|---|
| 30-minute sustain | 10-second RMS stayed within 0.993–0.994 V; slips/period 0.997–1.000; \|DC\| < 2.2 mV |
| 120 s finite bow | 29 reversals; quietest 50 ms block 0.53 × the median |
| 400 random attacks | Max 6.2 V |
| 4-octave glissandi | Continuous; minimum 1 s RMS 1.3 V |
| Slow LFO on every control | Bounded (max 25 V before the output limiter) |
| Random jumps every 50 ms | Out-of-range CV, mode flips and pitches of 8 Hz – 8 kHz; bounded (max 97 V before the limiter) |
| 128 extreme corners | Bounded (max 88 V before the limiter) |
| Silence and release | Exact digital silence before the first gate; natural decay to −60 dB in 2.6 s; tail reaches 1e-32 V |
| Sample-rate changes and resets mid-note | Passed |
| NaN / Inf / 1e9 Hz inputs | Passed |

The safety loss was added after the first run of the extreme tests. In that
run, the extreme-corner and random-jump tests triggered 140 and 17
state-clearing recoveries.

**Attacks** (`guettler_attacks.csv`).

- **Grid:** 2 pitches × 2 contact points × 16 forces (0.03–10 N) ×
  14 accelerations (0.1–40 m/s²), starting from rest.
- **Perfect attacks** (Helmholtz within the first period): 14 of 896.
- **Regular within 5 periods:** about 37.
- **Regular within 10 periods:** about 69.
- **Never regular within 0.7 s:** about 64 %, concentrated where force and
  acceleration are mismatched.

The successful attacks form a Guettler-like wedge: force roughly proportional
to acceleration. At A3, β = 0.1 the wedge lies around 0.6–2 N per m/s².
Examples:

- 0.67 N at 1 m/s² gives Helmholtz motion within the first period, 24 ms after
  bow contact.
- 1.4 N at 2.5 m/s² does the same, 22 ms after contact.

The automatic attack (about 2 N at 2.5 m/s²) lies inside the wedge. Clean
attacks are rarer in this model than Guettler reports for real strings.

**Stiffness.** The free-decay partials follow stiff-string theory. Partial 15
is 8.2 cents sharp, against 7.7 cents predicted at B = 4e-5 (stiffness 0.6).
The fit is only approximate at extreme stiffness, because the allpass is
fitted at one partial. The bowed tone stays exactly periodic (mode-locked) up
to stiffness 0.8, which is physically expected. Stiffness is therefore heard
mainly in attacks, releases and decays.

**Damping and body.** Higher damping lowers the spectral centroid. Very low
damping (0.125) tipped A3 into double slip. Body Size and Resonance change the
RMS level by up to 2.5× and the centroid by up to 2.7×, with the pitch
unchanged.

## 10. Remaining acoustic and engineering limitations

1. **No listening evaluation yet.** Realism, attack quality and the character
   of the body are unjudged.
2. **No bidirectional bridge coupling.** No wolf notes, no body-dependent decay
   per note, no pitch pulling.
3. **The upper body modes (above 462 Hz) are synthetic.** They are not fitted
   to a measured cello, and the body is the same at every pitch.
4. **One virtual string.** Impedance varies smoothly with pitch, so there is no
   change of string colour (C vs A string) and no open-string resonance. B does
   not scale with stopped length.
5. **Default force is near the upper end at A3.** The automatic force leaves
   only about 1.4× headroom before raucous motion at A3, though more at C2.
6. **Attacks.** Perfect attacks are rare from rest, and the attack wedge is
   narrow.
7. **Bowing near the bridge does not brighten Helmholtz tone** at constant
   force, and the performer does not add force when position changes.
8. **High-register accuracy.** Above about 900 Hz, bowed pitch scatters by
   ±3–6 cents at 44.1 kHz from slip-timing quantisation. Above 1.3 kHz, 2×
   oversampling shows more non-harmonic energy than 4×.
9. **Torsion** is a high-passed resistance, not a torsional waveguide. Its
   ratio of 2 was calibrated, not measured.
10. **Approximated losses.** The safety loss alters extreme gestures (high
    pitch with the bow at the bridge and large force) at wave velocities above
    about 30 m/s. Loss and stiffness are lumped at the terminations.
11. **Display.** Shows the slip rate and the string shape. No bowing-regime
    *labels* are shown, because those classifications are not validated.
12. **No Rack-GUI test.** The panel was not opened in the Rack GUI during this
    session (headless only), so layout and readability need checking by eye.
13. **Contour is not in this repository.** The advanced screen follows Motive's
    conventions; Contour's could not be compared.

## 11. Recommended priorities for R8

1. **Listening review** of the 15 examples. Choose κ, β, torsion and damping by
   ear, with the CSVs as guides.
2. **Bidirectional bridge coupling.** Replace the lumped bridge loss with a
   bridge admittance from the modal body: reflection `(1 − ZY)/(1 + ZY)`.
   This gives wolf notes, pitch-dependent decay and a body that shapes the
   string.
3. **Fit the body to measured data.** Fit the modal bank to a published cello
   bridge admittance and radiation measurement.
4. **Pitch-dependent performer.** Make κ and β depend on pitch, and add force
   compensation for position changes. This gives more headroom at A3 and
   brighter tone near the bridge.
5. **Friction comparison.** Compare thermal friction (Woodhouse) against the
   hyperbolic curve. Add a torsional waveguide and finite bow width. Re-run the
   Guettler sweep.
6. **Oversampling.** Consider 4× for pitches above about 1 kHz, or sub-sample
   slip timing, to reduce high-register scatter and aliasing.
7. **Discrete strings.** Four impedance/stiffness sets with open-string
   behaviour, in preparation for violin, viola and double bass in R10.

## 12. Locations

| Item | Location |
|---|---|
| Review ZIP | `soccocore-strings-r7-review.zip` (local artifact, not in repository) |
| Listening ZIP | `soccocore-strings-r7-listening.zip` (local artifact, not in repository) |
| Listening examples (working copy) | `build\r7\diagnostics\listening\` (15 WAVs + `TRAJECTORIES.md`) |
| This report | `docs\Strings\R7-IMPLEMENTATION-REPORT.md` |
| Mathematical documentation | `docs\Strings\R7-MATHEMATICS.md` |
| Backup of the previously installed plugin (Motive R6.1) | Local backup (10 files; plugin.dll SHA-256 `73AF2D20…D491C9`) |
| Installed plugin | `%LOCALAPPDATA%\Rack2\plugins-win-x64\soccocore` (11 files, 0 hash mismatches, Authenticode valid; plugin.dll SHA-256 `067BAA93…D2C29D`) |
| Signed package | `soccocore-2.1.1-strings-r7-signed-win-x64.vcvplugin` (local artifact; SHA-256 `066C71D4…60629D`) |

## 13. Reproducing the tests

Run these from the repository root in an MSYS2 MINGW64 shell, with `RACK_DIR`
set. On this machine, add `CODESIGN=...` to sign the executables.

```bash
make test                       # all native suites, including tests/test_strings.cpp
make test-strings               # Strings contract tests only
make strings-audit              # every diagnostic -> build/r7/diagnostics (about 2 min)
make strings-audit STRINGS_SECTIONS="pitch schelleng"   # subsets:
#   pitch schelleng guettler spectral stability oversampling friction benchmark wav
```

Environment overrides for calibration experiments:

- `STRINGS_KAPPA` — sustained force fraction κ
- `STRINGS_TORSION` — torsion ratio r
- `STRINGS_TORSION_CORNER` — torsion high-pass corner, in multiples of f0
- `STRINGS_MIN_INTERNAL` — minimum internal sample rate

Run `benchmark` alone on an otherwise idle machine.

### Headless Rack check

1. Build `tests/rack_probe_strings/probe.cpp` as a separate test plugin. Use the
   same Makefile pattern as `tests/rack_probe`, with the slug `StringsProbe`.
2. Install it and the soccocore package into an **isolated** Rack user
   directory.
3. Run:

   ```powershell
   Rack.exe -h -u <isolated-dir> tests\rack_probe_strings\strings-test.vcv
   ```

4. The probe drives the engine through six phases: note, release, legato glide,
   gate-free Replace, cable removal and finite bow. It then logs per-phase RMS
   and block timing to `log.txt`, and writes `strings-signals.f32`.
5. The review package includes this run's log, the capture and a WAV.

## 14. Files

**New:**

- `src/strings_dsp.hpp`, `src/strings_dsp.cpp` — DSP and performer, independent
  of Rack.
- `src/StringsRack.cpp`, `src/StringsDisplay.hpp` — the Rack module and its
  display.
- `res/Strings.svg` — panel.
- `tests/test_strings.cpp`, `tests/strings_diagnostics.cpp`,
  `tests/strings_analysis.hpp` — tests and diagnostics.
- `tests/rack_probe_strings/*` — headless Rack probe.
- `docs/Strings/*` — this documentation.

**Modified:**

- `src/plugin.cpp`, `src/plugin.hpp` — module registration.
- `plugin.json` — new module entry.
- `Makefile` — the Strings tests run as part of `make test`; the
  `test-strings`, `strings-diagnostics` and `strings-audit` targets.
- `README.md` — development status and documentation links.

**Unchanged:** existing modules, parameter IDs and saved patches.
