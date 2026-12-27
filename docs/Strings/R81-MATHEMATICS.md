# Strings R8.1 / R8.1.1: mathematics of the left hand, vibrato and adaptive performance

R8.1.1 is a corrective release: new notes after silence are prepared instead of sliding from the previous note, Portamento 0 means no programmed glide, placement error is bounded, and the sounding-pitch correction of *Include instrument changes* converges. The changed sections are marked R8.1.1. See [R811-IMPLEMENTATION-REPORT.md](R811-IMPLEMENTATION-REPORT.md).

This document describes what R8.1 adds to the physical performance layer and the small instrument interface it needs. Everything else is unchanged and is described in [R8-MATHEMATICS.md](R8-MATHEMATICS.md) and [R7-MATHEMATICS.md](R7-MATHEMATICS.md).

**Reproducing R8.** The R8.1 engine reproduces the frozen R8 engine (`tests/reference/strings_r8_dsp.*`) bit for bit when two things hold:
- the performer runs `PerformerTuning::model = 8`;
- the instrument receives no external finger control (`FingerControl::external = false`).

The R8 null test in `make test` checks this, and the R7 null test still passes.

**Status of the numbers.** The values below are proposed implementation parameters, calibrated against the musical ranges suggested in the brief and against the measurements in `build/r81/diagnostics`. Published findings are marked as such. Everything else is an engineering or artistic choice.

## 1. Three pitches

| Quantity | Where | Meaning |
|---|---|---|
| intended `f_i` | `PerformerInput::pitchHz` (V/OCT + FINE) | Exact requested pitch; never modified |
| executed `f_e` | `Performer::executedPitch()` | Pitch implied by finger placement, correction, involuntary motion, deliberate vibrato and adaptive sounding-pitch correction |
| sounding | radiated output | Actual vibration of the physical string; also depends on bow force, body coupling and stiffness |

The instrument receives `f_e` as its vibrating length. Each note's error is drawn relative to that note's `f_i`, so errors never accumulate from note to note.

## 2. Fingerboard geometry

- **Open strings:** C2, G2, D3, A3 (65.41, 98.00, 146.83, 220.00 Hz).
- **String length:** L0 = 0.69 m.
- **Note position:** a note `s` semitones above the open string has vibrating length `L(s) = L0 · 2^(−s/12)`.
- **Hand position:** `h` is the semitone of the first finger. The hand reaches `[h − 0.6, h + 3.6]` semitones, which covers four fingers plus a backward or forward extension. Finger `k = round(s − h) + 1`.
- **Shift distance:** `d = L0 · |2^(−h_old/12) − 2^(−h_new/12)|`.

**String choice.** The hand chooses a string the way a player would, by minimising a cost:

| Option | Cost |
|---|---|
| Note reachable in the current position | 0 (any string other than the current one: 0.3) |
| Open string | 0.2 |
| Shift | 2 + d / 1 cm, plus a penalty above the 7th semitone (higher positions) |

When vibrato is requested, open strings are replaced by the same pitch stopped on a lower string, because an open string cannot be vibrated. This is ordinary practice.

**Finger offsets.** A finger displaced by δ toward the bridge changes the pitch by

    Δc = 1200 · log2( L / (L − δ) )   cents      (≈ 2.5 c/mm at 690 mm, 10 c/mm at 172 mm)

## 3. Classifying pitch movement (Automatic interpretation)

Let `v = |Δlog2 f_i| / Δt` in octaves per second.

- **Fast change:** while `v > 20 oct/s` the change is *pending*. The hand waits until the pitch has been quiet for 0.5 ms.
  - If the accumulated change exceeds 35 cents, it is one **note event** from the start pitch to the end pitch. An instantaneous step is recognised within 0.5 ms; a slewed step is recognised when it ends.
  - Otherwise the change is applied continuously.
- **Slower change:** the stopping finger **slides** with the pitch. There is no event, no added portamento, and the curve is preserved. The finger's slide speed is passed to the instrument as `slideRate`.
- **Musical scale of the threshold:** 20 oct/s is faster than any musical glissando in the test set; the fastest tested sweep was 8 oct/s. It is slower than a quantised CV step.
- **Repeats:** changes under 3 cents are ignored. Re-bowing an unchanged pitch keeps the finger and its placement state.

### Transition types

| Type | Condition | Executed pitch | Finger contact and pressure | Impulse |
|---|---|---|---|---|
| Place | new finger toward the bridge in the hand; previous fingers stay down | old until contact at 5 ms, then new | pressure 0.25 → 1 (raised cosine, 12 ms) | +0.012 m/s × technique (hammer) |
| Release | finger already down behind (prepared) | old until 4 ms, then new | 0.7 → 1 (6 ms): the remaining finger is already firm | −0.009 m/s (lift-off pluck) |
| PlaceBehindRelease | lower finger not yet down | lands silently, active finger lifts at 9 ms | as Release | −0.009 m/s |
| LiftToOpen | target is the open string | old until 4 ms | contact 1 → 0 (nut termination) | −0.010 m/s |
| FromOpen | finger lands on a ringing open string | open until 6 ms | contact 0 → 1, pressure 0.2 → 1 (15 ms) | +0.015 m/s |
| Slide | same finger, small distance | smoothstep in log pitch over 25 ms × t(Portamento) (R8.1.1) | 0.85 | — |
| Shift | target outside the hand | release (12 ms) → travel → land (15 ms) | 1 → p_t → 1 with p_t = 0.12 + 0.7·Portamento | +0.006 m/s at landing |

**Shift travel.** Travel takes `T = (0.025 + 0.006·d[cm]) · (1 + 2·Portamento) · t(Portamento)` seconds, with `t(p) = min(1, p / 0.15)` (R8.1.1; R8.1 had no `t`, so even Portamento 0 kept a 25–100 ms programmed glide). The executed pitch moves along a smoothstep between the departure pitch and the destination (including its new placement error). Because the finger only touches lightly during travel, a clean shift damps the intermediate pitches strongly. With portamento the finger keeps pressure and travels more slowly. At Portamento 0, `T = 0`: the old pitch sounds while the finger releases (12 ms), the new pitch while it lands; there is no intermediate pitch. From 15 % upward the travel is exactly R8.1's.

### Articulation: prepared notes (R8.1.1)

The hand tracks the gate. A pitch event is **prepared** when the gate is low, or when it is recognised less than `W = 10 ms` after a gate rise (pitch CV arriving a few ms after the gate):

- the hand classifies the transition, chooses string and position and draws the placement error as usual (with `P = 1`: there was time to prepare);
- there is no switch delay, no travel, no landing impulse and no bow coordination: the executed pitch is the destination plus its placement error;
- while such a jump is still pending (the 0.5 ms recognition time), the executed pitch already follows V/OCT;
- correction starts only once the new stroke has begun (not during the previous note's release);
- a gate rise completes any legato transition still in progress.

| Pitch arrives | Behaviour |
|---|---|
| during a gate-low interval of any length (≥ 1 sample) | prepared before the attack |
| 1 sample to 10 ms before the rise, gate still high (gap shorter than the lead) | legato event; the rise completes it, so the attack starts at the destination |
| with the rise | prepared; executed pitch exact from the first sample |
| 1 sample to 10 ms after the rise | prepared at the moment it arrives; the first samples of the attack sound the previous pitch (nothing to anticipate) |
| more than 10 ms after the rise | legato transition |

Bow reversals of the finite bow are not gate rises and never create finger events.

### In the instrument (R8.1 finger interface)

A lightly touching finger is a lossy boundary. The reflection at the stopping point is multiplied by `1 − D`, where

    D = a · (0.16 · c · (1 − p)²  +  0.003 · min(1, slideRate / 2 oct/s))

- `a` is Finger technique (the R8 FINGER parameter, same ID).
- `c` is contact and `p` is pressure.
- Impulses are injected at the stopping point with a sin² shape over 0.6–0.8 ms.
- For an open string (`c = 0`) the finger's share of the loss is removed, so open strings ring a little longer.

## 4. Intonation

The overall scale is `S = s(I) · s(H)`, capped at 6, where:
- `s(x) = 2x(0.5 + x)` (0, 1 and 3 at 0, 50 % and 100 %);
- `I` is Intonation humanization;
- `H` is the master Humanization.

### Placement error

A new placement draws `δ0 = σ · √(L/L0) · P · S · g` in mm, where:
- `g` is Gaussian, clipped to ±3;
- `√(L/L0)` is partial compensation of register difficulty: errors shrink in mm but grow in cents in high positions;
- `P = 1 + 0.3·e^(−t_prep/0.15 s)` penalises little preparation time.

| Transition | σ (mm) |
|---|---|
| Place / string change in position | 0.45 · (1 + 0.08·\|interval\|) |
| PlaceBehindRelease | 0.40 |
| Release onto a prepared finger | reuses that finger's stored residual, + 0.08 mm |
| FromOpen | 0.5 + 0.04·d[cm] |
| Slide | 0.25 |
| Shift | 0.9 + 0.04·d[cm] (R8.1: 1.1 + 0.1·d[cm]) |

The drawn error is then soft-limited in cents: `c ← B·tanh(c/B)` with `B = 10·max(1, S)` cents, so ordinary settings stay within about 10 cents and exaggerated settings keep proportionally wider errors (R8.1.1).

At the default settings (S = 1) R8.1.1 measures an RMS placement error of 2.3 cents within the hand (max 6.6) and 3.6 cents for shifts (max 8.8); R8.1 gave 7.1 cents RMS and up to 26 cents for shifts (`placement_r811.csv`).

### Correction

The musician corrects only after the finger has arrived and the result is audible. The correction starts after a reaction delay τ_d ~ U(50, 120) ms. From then the finger offset x follows

    ẍ + 2ζω ẋ + ω² x = ω² x_r,     ω = 4 / (ζ T),   T ~ U(100, 220) ms,   ζ ~ 0.7 ± 0.1·min(1,S)

- Mild overshoot is occasional (ζ < 1).
- The residual is `x_r = δ0 · (1 − 0.92·(1 − e^(−|c0|/2.5 c)))`: errors below about 2–3 cents are only partly corrected.
- The correction acts only on x. Vibrato, glissandi and the adaptive offset are separate terms that the corrector never sees, so it cannot cancel them.

### Involuntary motion

Two Ornstein–Uhlenbeck processes act on the finger position:
- **fast:** τ 0.3 s, σ 0.12 mm;
- **slow:** τ 2.5 s, σ 0.28 mm.

Both are scaled by S and √(L/L0), clamped to ±4σ, and updated every 16 samples. They are zero-mean and stationary, so there is no random walk and no systematic sharp or flat tendency. They are independent of the bowing arm's processes, with a separate generator seed.

## 5. Vibrato

Vibrato is a rocking of the stopping finger, implemented as a modulation of the vibrating length (the executed pitch). The spectrum's movement through body resonances, and the resulting amplitude modulation, therefore come from the instrument itself.

    v(t) = A(t) · (1 + m_d(t)) · g_c · [ sin φ + 0.12·V_e·sin 2φ ],     φ' = 2π f_v (1 + m_r(t))

**Shape and centring.** The shape is zero-mean in log pitch, so vibrato is centred on the executed pitch, and therefore on the intended pitch. Listeners perceive vibrato pitch near its mean (Geringer et al.; published). In Hz the mean is above the log-centre by (A·ln2/1200)²/2: about 0.0001 cents for ±12.5 cents, which is negligible. Both are reported.

**Depth control.** The Depth knob sets A = 200·k^2.3 cents ONE-SIDED, so the peak-to-peak width is 2A. There is a dead zone below k = 0.005, where depth is exactly 0. Suggested natural setting: k ≈ 0.30 (±12.5 cents, 25 cents peak-to-peak).

**Rate control.** f_v = 20·k^1.6 Hz (default 5.2 Hz). Rate and depth may be modulated continuously without phase resets.

**Variability.** `V_e = Variability · (0.5 + 0.5·min(2, s(H)))`. It sets:
- `m_d`: OU process, τ 1.5 s, σ 0.15·V_e;
- `m_r`: OU process, τ 1.2 s, σ 0.05·V_e;
- `g_c`: per-cycle gain 1 ± 0.07·V_e;
- the mild asymmetry term 0.12·V_e.

Variability 0 gives a mechanically regular reference, even with Humanization at 0.

**Automatic mode.** The target amplitude is

    D · (1 − e^(−(age − delay)/development))

where `age` counts sounding time since the phrase began (an attack after ≥ 0.3 s of silence). The target is multiplied by a transition factor:
- 0.4 → 1 over 60 ms after a placement;
- 0.5 → 1 over 50 ms after a release;
- 0 during shift travel, recovering over 120 ms after landing.

The amplitude follows the target with τ = 60 ms. A new phrase starts upward or downward at random (with variability > 0). In legato the phase and the motor state continue. The mode is causal: it does not know note durations.

**Continuous mode.** The target is D · (0.3 + 0.7·transition factor).

## 6. Two-hand coordination

During shifts the bow is eased:
- force × (1 − 0.18·(1 − 0.6·Portamento)·w);
- speed × (1 − 0.06·w);
- `w` follows the release–travel–landing envelope.

During placements and releases there is a 2–3 % force easing over 30 ms. The bow keeps moving; there is no re-attack and no amplitude envelope. This can be switched off (`PerformerTuning::handCoordination`; comparison file C9).

## 7. Attacks (R8.1)

**R8.** The extra attack force factor 0.5 + 2c decayed exponentially (τ 0.15 s) from the first sample, while the acceleration 0.6·20^c used the same character c.

**Measured cause of the trough.** In the low register the attack force exceeds the Schelleng maximum. The onset is raucous and loud, and the string reaches Helmholtz motion late (C2 about 230 ms). The amplitude rises during the raucous phase, then dips while the motion reorganises.

**R8.1 changes:**
- Force factor 0.65 + 0.75c, so it is less correlated with the acceleration.
- The extra force is held until the musician perceives established stick-slip (3 consecutive slip intervals within 4 % of the period), or a raucous onset, or 0.15 s.
- It is then withdrawn with a raised cosine over 0.2 s.
- The acceleration mapping is unchanged, so the character of the R7-preferred attacks (2.5–12 m/s²) is kept.

## 8. Adaptive performance

**Observation.** The previous sample's `Observation` (slip onsets with internal-tick timestamps, loop length) is read every sample at integer cost. It is evaluated in windows of at least 50 ms and 8 periods, at most 250 ms. Each window gives slips per period `r`, slip excess `e_s = slips − periods`, and irregularity (mean |interval − P|/P).

**Error.**
- Multiple slipping (`e_s ≥ 2`, `r > 1.12`), missing slips (`e_s ≤ −2`, `r < 0.88`), no slips (`r < 0.05`) and irregularity > 0.1 give an error magnitude.
- The sign is resolved by the musician's felt force relative to the Schelleng window of the note, `ρ = F / F_max`:
  - **too much** if ρ > max(0.85, 1.15κ), or if slips are missing while ρ > 0.8κ;
  - **too little** otherwise.

Slip counts alone are ambiguous: raucous motion counts extra irregular slips, and continuous slipping counts none.

**Correction.** One window later (reaction delay):

    a ← a + A · 0.6 · e         (log2 force),   |a| ≤ 0.8 A

- With no error, `a` leaks back with τ 4 s (0.8 s when not bowing).
- The musician's force is multiplied by 2^a.
- A dead band of two slips and the one-window delay prevent hunting (tested).

**Authority.**

    A = Adaptation · e^(−3|force intervention|) · [Execution only: e^(−4·Δ_construction)]

- Δ_construction is the L1 distance of the construction from the cello defaults. Rosin and width are weighted 0.5 because the performer already accounts for them.
- A replaced force has A = 0; adaptation never alters a replaced gesture.
- **Attribution is approximate.** The musician cannot know why the string misbehaves. It infers responsibility only from what it knows: its own deviations, explicit interventions, and the declared construction.

**Include instrument changes** also corrects the sounding pitch through the finger:
- every 200 ms of regular motion, sounding pitch = (slips − 1)·f_int/(t_last − t_first), compared with the mean executed pitch over the same window; the difference `e` is the instrument's own offset;
- for |e| over 2 cents the correction moves toward −e: `a ← a + 0.5·A·(−e − a)`, bounded to ±60 cents (R8.1.1; R8.1 used `a ← a − 0.5·A·e`, which integrates a constant offset without limit and ran to ±60 cents);
- a note event discards the partial window, and the correction is stored per half-octave register (C2 … C6, 9 bins). A new note starts from its register's learned value (0 if none), not the previous note's.

Because it compares against the executed pitch, deliberate vibrato, glissandi and Direct-mode curves are never cancelled. The slip-rate estimate can differ from the radiated pitch on strongly stiffened strings (`adaptive_onset_r811.csv`), which limits this option on extreme instruments.

## 9. Measurement definitions (R8.1 diagnostics)

| Quantity | Definition |
|---|---|
| sounding pitch of a settled note | `measurePitch` (YIN + 16-harmonic refinement) over the last 40 % of the note |
| per-crossing pitch | zero crossings of a two-pass zero-phase band-pass (Q 1.5, applied twice). One pass let the strong second harmonic of A2 double the crossings |
| attack peak/trough | RMS over windows of exactly two periods, hop 5 ms. With 10 ms windows, low notes showed fractional-cycle artefacts of several dB |
| envelope modulation | Hann-weighted 0.2 s windows or integer-period windows. Rectangular 0.1 s windows (R8) create spurious lines when 0.1 s is not a multiple of the period; see `analysis_quality.csv` |
| correction time | from arrival at the placed position until the executed offset last leaves ±1 cent of its settled value |
| adaptive success | 0.25 s windows (slip-count quantisation < 3 % at D3) |
| onset error (R8.1.1) | executed − intended at 1, 5, 10, 20, 30, 50, 80, 100, 150, 250 ms after the destination pitch becomes available (`onset_matrix_r811.csv`) |
| onset sounding pitch (R8.1.1) | `measurePitch` over 20–50, 50–100, 100–150, 150–250 ms with its confidence. Early windows mix the attack transient and the previous note's decay; Direct mode shows the same early scatter, so only confident windows are summarised |
| previous-fundamental level (R8.1.1) | Hann-windowed DTFT magnitude at the previous and the new fundamental, 5–45 ms after the rise, in dB |

## 10. Sources

- Chen, Woollacott, Pologe & Moore (2008), *Pitch and space maps of skilled cellists: accuracy, variability, and error correction* (PubMed 18425504). Used qualitatively: skilled cellists show measurable placement variability that depends on position and are able to correct errors. No numerical values from the paper are used; the cent ranges are the brief's proposed calibration ranges.
- *Stochastic aspects of motor behavior and their dependence on auditory feedback in experienced cellists* (PMC3728976). Used for: placement variability depends on auditory feedback, and correction follows hearing.
- Geringer, MacLeod & Allen (2010), *Perceived pitch of violin and cello vibrato tones among music majors*. As summarised in the R8.1 brief: listeners generally perceive vibrato pitch near its mean, and players move both above and below the target. Used for: vibrato centred on the intended pitch.
- Studies of vibrato among high-school and university string players (cited in the brief). Used for the conventional ranges given in the brief (4–7 Hz, ±5–25 cents) and for allowing either initial direction.
- Baader, Kazennikov & Wiesendanger (2005), *Coordination of bowing and fingering in violin playing*. Used for: finger and bow events are coordinated but not simultaneous; reactive coordination is used.
- *Left hand finger force in violin playing: tempo, loudness, and finger differences* (violin study cited in the brief). Used only qualitatively: contact is followed by a build-up of stopping force whose time course varies with context. No cello force values are assumed.
- Desvages & Bilbao (finger–string interaction). Used for: a lightly touching finger is a lossy, partially reflecting boundary.
- Schoonderwaldt, Guettler, Woodhouse & Galluzzo. Used for the Schelleng and Guettler logic used in attack and adaptation.
- BEAU by Thorinside (https://github.com/thorinside/beau, MIT licence): the repository layout and READMEs were consulted. The experimental sources (`experiments/cello/musician.hpp`, `player.hpp`, `ribbon.hpp`, `coupled.hpp`, `V4.md`) could not be downloaded in this session (raw downloads returned HTTP 503), so no BEAU code was read or used. *(Correction, R8.2: a local copy, `beau-main.zip`, was in the Downloads folder and was overlooked. It was examined for R8.2, see R82-MATHEMATICS.md.)* Its delayed adaptation of pressure and speed from resistance and slip over about 50 ms windows is known here only from the R8.1 brief. The R8.1 mechanism is an original design and is deliberately more restrained.
