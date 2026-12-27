# Strings R8: mathematical description of the additions

This document describes only what R8 adds to or changes in the R7 model. Everything not mentioned here is unchanged and is described in [R7-MATHEMATICS.md](R7-MATHEMATICS.md). That includes the waveguide with moving contact, the oversampling, the hyperbolic friction with hysteresis, torsion, the loss filter, the dispersion cascade, tuning compensation, radiation body modes and the numerical safeguards.

Every R8 addition can be switched off on its own:
- `InstrumentFeatures` controls finite width, rosin texture, rosin curve, finger model and body coupling.
- `PerformerTuning::model` selects the performer: 7 is the R7 performer, 8 is the R8 performer.

With every switch off, the R8 code reproduces the frozen R7 engine (`tests/reference/strings_r7_dsp.*`) bit for bit under strict IEEE arithmetic (`make test-strings`, R7 null test).

Symbols:
- `P`: loop length in internal samples.
- `Z`: string wave impedance (kg/s).
- `β`: contact point measured from the bridge, as a fraction of the vibrating length.
- `F`: bow force (N).
- `v_b`: bow velocity (m/s).
- `h ∈ [0, 1]`: Humanization.

## 1. Performer (R8)

The performer is the "physical performance" layer between musical intent (gate, pitch, interventions, and in R9 Motive's intensity) and the acoustic simulation. It produces the gesture `(F, v_b, β)` that the instrument receives. It never touches pitch.

### 1.1 Operating point

Register weight: `r = smoothstep((log2 f − log2 65.4) / (log2 220 − log2 65.4))`.

The sustained force is a fraction κ of the Schelleng maximum force. That maximum is computed with the friction curve the player is actually bowing with (Rosin, §2.1):

    F_nom = κ(f, w) · 2 Z v_nom / (β (μs − μd))
    κ(f, w) = (1 − r)(0.55 + 0.40 w) + r(0.50 + 0.08 w + 0.32 w²)

Here `w` is the bow-width control (0–1). A wider contact raises the minimum force of the Helmholtz window, so the player bows harder; the measured windows are in `rosin_width_force_window.csv`.

Both Schelleng limits scale with `1/(μs − μd)`, so following the rosin keeps the force at the same relative position in the window. The automatic contact point is β = 0.1, as in R7.

Three couplings shape the force within a stroke:
- Speed: `F ∝ sqrt(|v|/v_target)`, clamped to the range 0.45–1.5.
- Contact point: `F ∝ 2^(0.6 d)`, where `d` is the performer's own contact-point deviation in volts (2 V per halving of β). This is about 80 % of the `β^−1.5` law that keeps the force at the logarithmic centre between `Fmin ∝ β^−2` and `Fmax ∝ β^−1`.
- Intensity: `v × 2^(0.8 i)`, `F × 2^(0.9 i)`, β + 0.6 i V, with i ∈ [−1, 1]. This is the R9 hook; nothing drives it yet.

### 1.2 Continuous movement (Humanization)

Every process below is multiplied by

    s(h) = 2h(0.5 + h)        (s = 0, 1, 3 at h = 0, 0.5, 1)

so h = 0 is exactly the deterministic R8 mechanics.

Deviations are generated at a control rate of 16 samples and interpolated linearly, so their statistics do not depend on the sample rate. They act on log force, log speed and contact-point volts.

**Motor control.** Three unit-variance Ornstein–Uhlenbeck processes with correction times τ = 120, 250 and 400 ms:

    x[n+1] = ρ x[n] + sqrt(1 − ρ²) ξ,   ρ = exp(−Δt/τ)

The position noise is correlated with the force noise (weights 0.8 and 0.6). The deviations are:

    m_v = 0.03 s x1
    m_F = 0.04 s x0 + 0.5 m_v
    m_P = 0.08 s x2 (V)

The force partly follows the speed (factor 0.5): the player keeps the force/speed ratio.

**Slow intentional drift.** Critically damped second-order processes with ω = 1/τ, τ = 2.5, 3.5 and 5 s:

    ẍ = −2ω ẋ − ω² x + 2ω^1.5 ξ

These have unit stationary variance and smooth trajectories, with no periodicity. The deviations are:

    s_v = 0.04 s y1
    s_F = 0.06 s y0 + 0.5 s_v
    s_P = 0.25 s y2 (V)

**Per stroke.** At each new stroke or reversal, values are drawn and held for the stroke. Each Gaussian draw is clipped to ±2.5 σ:
- force: `exp(0.06 s g)`
- speed: `exp(0.05 s g)`
- contact point: `0.15 s g` V
- attack character: `c + 0.12 s g`
- attack acceleration: `exp(0.15 s g)`

**Bounds.** The motor processes are stationary OU processes with unit variance. The slow states are clamped to ±4 σ, and the per-stroke draws are clipped to ±2.5 σ. None of the processes integrates pitch, so no random walk in tuning is possible. The measured pitch drift is in `tuning_drift.csv`.

**What is not used.** There are no LFOs, no periodic modulation and no white per-sample jitter. The deviations are smooth because the processes are smooth.

### 1.3 Attacks

There is one Attack character `c ∈ [0, 1]`, default 0.6. It replaces R7's separate acceleration and force factor:

    a_attack = 0.6 · 20^c m/s²       (0.6 … 12; c = 0.48 gives R7's 2.5 m/s², c = 1 gives R7's 12 m/s²)
    F_attack / F_sustain = 0.5 + 2c, decaying with exp(−t / 0.15 s)

If the string is still ringing (released less than 0.3 s earlier), the extra attack force is reduced by up to 40 %.

### 1.4 Bow mechanics (finite bow)

With travel `s ∈ [0, 1]` measured from the frog:
- The bow's own weight adds a relative force of `0.22 (1 − 2s)`.
- The player cancels 80 % of it through a first-order lag of 0.4 s. The residual force change follows the stroke and leads it slightly at each end.
- The contact point drifts by `0.1 (2s − 1)` V across the stroke (the bow arc).

### 1.5 Reversal

A reversal is triggered when the remaining hair falls below `0.344 |v| T + 4 mm`. The velocity is then replaced by

    v(τ) = v0 (1 − 2 S(τ^0.85)),   S(x) = 6x⁵ − 15x⁴ + 10x³,   τ = t / T

The duration is `T = 0.2 s` (×0.9 at the frog, ×1.05 at the tip, with a stroke-to-stroke variation of `exp(0.1 s g)`). The skewed smootherstep has a single acceleration maximum just before zero velocity. This follows Verrel et al. (2013): experts hold the speed until late, then reverse with one dominant acceleration peak.

As the friction re-establishes in the new direction, a "bite" adds force:

    ΔF/F = 0.12 (×1.3 at the frog, ×0.8 at the tip) · exp(−t / 60 ms)

### 1.6 Interventions

Modulate and Replace are applied after humanization, with the R7 semantics. A replaced gesture contains no hidden humanization (this is tested).

## 2. Bow–string contact (R8)

### 2.1 Rosin: friction curve

The hyperbolic law with hysteresis from R7 is kept:

    μ(Δv) = μd + (μs − μd) v0 / (v0 + |Δv|)

Its parameters now follow the Rosin control `r ∈ [0, 1]`, with `e = r − 0.5`:

    μd = 0.3 − 0.1 e,   μs = μd + 0.5 · 2^(1.6 e),   v0 = 0.1 · 2^(−2.2 e) m/s

r = 0.5 gives exactly R7's curve (0.8 / 0.3 / 0.1). Moving from smooth to sticky increases the static/dynamic contrast and steepens the negative slope. That reduces the Schelleng window and makes the slip transitions sharper.

### 2.2 Rosin: frictional texture

Each contact `k` has its own correlated random multiplier on μs and μd:

    g_k[n] = ρ g_k[n−1] + κ u,   u ~ U(−1, 1),   ρ = exp(−1/(0.3 ms · f_int)),
    κ chosen so that var(g) = 1
    μ → μ · (1 + G clamp(g, −3, 3)),   G = 0.03 (r/0.5)²

The texture acts only through the friction force. It therefore vanishes when the bow is off the string, scales with bow load, and is shaped by the string's own response. It is physically generated noise, not added noise.

### 2.3 Finite bow width

There are three contacts. Their spacing in samples is

    sp = clamp(max(2, 0.5 W · P / (2 L)), ·, (M − 2)/2)

where `W = 16 mm · w` is the effective width and `L` the vibrating length. Each contact `k` carries the load `w_k F`, with weights (0.22, 0.56, 0.22).

Each contact is a complete R7 junction:
- linear read and adjoint injection;
- correction for its own previous injection (self-overlap);
- its own torsional history;
- its own friction hysteresis state and rosin-texture state.

The contacts are solved in sequence within an internal tick and interact only through travelling waves. That is how differential slipping arises: the contacts can be in different stick/slip states at the same moment (`differentialTicks`).

Two corrections keep the effective width physical:
- On a short bridge-side segment, the outer share fades smoothly to zero (`q = clamp(0.25 x_b − 1, 0, 1)`).
- When the physical half-width is below the 2-sample minimum, the outer share is multiplied by `(sp_phys / sp)²`. This makes the second moment of the load distribution (the effective width) equal to the physical one rather than to the sampling grid.

Slip onsets are counted on the centre contact.

## 3. Left hand (finger model)

**Stopping-point loss.** Part of the R7 decay law moves to the nut/finger end as a separate one-pole loss filter:
- σ_f0 = 0.8 a
- σ_f2 = 2 a (at 1 kHz)
- `a` is the Finger amount; neither share exceeds half of the total.

The total decay law is unchanged. Its phase is compensated in the loop length and in the dispersion fit.

**Length-dependent stiffness.** The inharmonicity of a stopped string grows as its length shrinks:

    B(f) = B_open · (f / f_open)²,   f_open = clamp(f, 65.4, 220) Hz

**Finger events.** A requested-pitch jump of more than 0.012 octave between two samples is a finger change. A continuous trajectory is a slide. A finger change adds, at the stopping point only:
- a sin² loss bump: up 15 ms with depth 0.03 a, down 25 ms with depth 0.045 a;
- a 0.6 ms impact: +0.015 a m/s when the finger lands, −0.008 a m/s when it lifts.

There is a 10 ms refractory period between events.

During slides, the finger lightens slightly: an extra loss of `0.003 a · min(1, rate / 2 oct/s)`.

The finger model never changes the pitch trajectory. There is no retrigger, no quantisation and no portamento: the instrument follows exactly the requested pitch.

## 4. Body: bidirectional bridge coupling

In R7 the bridge was a rigid inverting reflection and the body only filtered the radiated sound. In R8 the string sees the bridge mobility

    Y(s) = Σ_k A_k · (s ω_k/Q_k) / (s² + s ω_k/Q_k + ω_k²),   A_k = m_s · Q_k / (M_k ω_k)

`Y` is the sum of 16 modes:
- 12 low "radiation" modes, including A0 ≈ 97 Hz and the main body resonance ≈ 174 Hz;
- 4 higher modes;
- effective masses `M_k` of 0.22–1.2 kg.

The mode parameters scale with the controls:

| Quantity | Scales with |
|---|---|
| Frequency | 1 / Body Size |
| Mass | (Body Size)² |
| Q | sqrt(Body Resonance Q multiplier) |
| Amplitude | `m_s = (2 · Coupling)²` (0.36 at the default 0.3) |

Each mode is a state-variable band-pass filter in TPT form (bilinear, prewarped). Each is positive-real, so the termination is passive for any frequency, Q or mass, including under modulation.

The junction is implicit, with incoming wave `v_in` and bridge velocity `v_b`:

    F = Z (2 v_in − v_b),   v_b = Σ_k A_k (h_k + c_k F)
    ⇒  v_b = (H + 2 A Z v_in) / (1 + A Z),   reflected wave r = v_b − v_in

With `Y = 0` this reduces to R7's `r = −v_in`.

When coupled, a share `0.3 · min(1, m_s)` of the string's frequency-independent and quadratic losses is taken off the string filter, because the body now absorbs that energy explicitly.

**Tuning.** The phase delay of the coupled termination relative to a rigid one is

    τ_b(ω) = −arg(−(1 − YZ)/(1 + YZ)) / ω

It is compensated by its mean over the first 16 harmonics. The equal weights were chosen empirically: the bowed (Helmholtz) period follows the sharp travelling corner, which the friction re-sharpens every period. With 1/k² weights the bowed pitch was 2 cents sharp at Coupling 0.3 and 15 cents sharp at full coupling in the bass; with equal weights the error is below 1 cent.

The bridge's frequency-dependent phase is also included in the dispersion fit. Individual free partials keep their physical pull by the body. For example, the free-decay fundamental at C2–D#2 is 1–5 cents flat at the default coupling.

**Wolf region.** At strong coupling and high resonance, the string and the 174 Hz body mode form a strongly coupled pair. Near 165–180 Hz, bowing becomes irregular (see `coupling_pulling.csv`).

## 5. Analysis definitions used by the R8 diagnostics

| Quantity | Definition |
|---|---|
| fundamental track | Zero-phase RBJ band-pass at the nominal f0 (Q 1.5, forward plus backward). Upward zero crossings are located by linear interpolation; the mean period over a window gives the pitch. |
| period-to-period variation (jitter) | Mean of \|T_{i+1} − T_i\| / T_0 over consecutive band-passed periods within ±20 % of T_0. The band-pass smooths very fast changes, so this is a lower bound. |
| short-window analysis | 0.1 s rectangular windows with a 0.1 s hop (envelope rate 10 Hz). |
| rms_db | 20 log10(rms / 1 V) |
| centroid | Power-weighted mean frequency of the first 20 harmonics (Hann-windowed DTFT at k f0). |
| hf_db | Energy above 3 kHz relative to the total (Hann FFT), in dB. |
| HNR | Minus the off-harmonic energy fraction: energy more than 3 bins from any harmonic, in 1 s Hann windows. |
| modulation spectrum | DFT of the detrended, Hann-windowed 10 Hz envelope (rms dB or centroid). Resolution 1/60 Hz, reported up to 5 Hz. |
| peak prominence | Largest bin divided by the median bin above 0.1 Hz, in dB. A high value means one conspicuous modulation rate. |
| robust spread | 1.4826 × median absolute deviation. Insensitive to the few windows in which a bow reversal interrupts the fundamental. |
| Helmholtz regained | Time until 10 consecutive centre-contact slip intervals fall within 3 % of the period. |

## 6. Sources

- Verrel, J., Woollacott, M. & Lindenberger, U. (2013). *Articulated motion at bow reversals in expert violinists: Kinematics and timing.* PMC3636511. Used for: single dominant acceleration peak shortly before velocity zero, and speed held until late.
- Schelleng (1973), Guettler (2002), Woodhouse & Galluzzo (2004), and Pitteroff & Woodhouse (1998, finite bow width), as cited in R7.
- Ailin & Woodhouse; Bynum & Rossing (cello body modes and bridge mobility), as cited in R7.

All implementations are original. No code was taken from these sources.
