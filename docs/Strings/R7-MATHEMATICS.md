# Strings R7 — mathematical description

This document describes the model implemented in `src/strings_dsp.hpp` and
`src/strings_dsp.cpp`. The Rack module (`src/StringsRack.cpp`) and the offline
diagnostics (`tests/strings_diagnostics.cpp`) both call exactly this code. The
implementation is original; it follows published principles, and no
third-party source code was copied (see §10).

Units throughout: force in newtons, velocity in m/s, impedance in kg/s, time in
seconds. β is the bow contact point as a fraction of the vibrating length,
measured from the bridge.

## 1. Layers

| Layer | R7 status | Code |
|---|---|---|
| Musical interpretation | Not implemented; reserved for R9 | — |
| Physical performance | Automatic bowing gestures, interventions, finite bow | `strings::Performer` |
| Acoustic simulation | String, bow–string junction, bridge, body, radiation | `strings::Instrument` |

`Performer::process()` maps gate, pitch, knob and CV state to a final
`Gesture {force, velocity, beta}`. `Instrument::process()` maps pitch, the
gesture and `Construction {stiffness, damping, bodySize, bodyResonance}` to one
output sample. Neither depends on Rack.

## 2. Sampling and oversampling

The string runs at an internal rate `R = os · fs`, where `os` is the smallest
factor from 1 to 4 that gives `R ≥ 88.2 kHz`. In practice that is 2× at 44.1
and 48 kHz, and 1× at 96 kHz and above.

The bridge force is decimated back to `fs` by a windowed-sinc FIR (24 taps per
phase, Blackman–Harris window, cutoff 0.45 fs) before it reaches the body, which
runs at `fs`.

Rates and smoothing:

- Coefficients are redesigned every 32 base samples and linearly interpolated
  per internal sample.
- Pitch is smoothed in the log domain (1.5 ms).
- Gestures are smoothed with a 1 ms one-pole filter.
- Construction controls are smoothed with a 20 ms one-pole filter.

## 3. Digital waveguide with a moving contact point

### 3.1 Spatial rails

Two velocity-wave delay lines span the whole string, rather than separate
bridge-side and nut-side segments:

- `right[]` carries waves travelling from the bridge towards the finger. Its
  delay `d` is the distance from the bridge in samples.
- `left[]` carries waves travelling from the finger towards the bridge. At
  spatial position `x` its delay is `M − x`.

`M` is the spatial length in samples and may be fractional. The rails are
fixed 16 384-sample buffers.

Both terminations read their rail at delay `M` using third-order Lagrange
interpolation. Using the central interval keeps |H| ≤ 1.

Moving the bow does not change the rails; it only changes where the junction
reads and writes. A moving contact point therefore neither discards nor
duplicates stored wave energy.

Changing `M` (a glissando) slides the termination read points. This smoothly
compresses or expands the waves arriving at the finger and bridge, much as a
sliding finger does.

### 3.2 Bow junction

At spatial position `x_b`, with `n = floor(x_b)` and `φ = x_b − n`, the
incoming ("history") velocity is read with a linear kernel:

    v_h = (1−φ) r[n] + φ r[n+1] + (1−φ') l[n'] + φ' l[n'+1]

The primed terms are the corresponding position and fraction on the left rail.

The friction solution adds Δ = f / (2Z) to both rails using the same kernel
(the adjoint of the read). Energy therefore enters at the true contact point.

**Self-overlap correction.** One sample after an injection, the cells it wrote
have advanced by one cell and partly overlap the read kernel, with weight
`φ(1−φ)` per rail. Left uncorrected, the bow reads part of its own output. That
acts like a spring and creates a spurious stationary sticking state
(Δ = v_bow / k). In early tests the bow held a 98 Hz string still for more than
a second.

The known overlap contribution of the previous injection is therefore
subtracted from `v_h`. The friction law then sees only incoming waves, and
constant sticking builds up string displacement until the string slips, as on a
rigidly terminated string.

### 3.3 Terminations

- **Bridge:** a one-pole loss filter `H_L(z) = g(1−a)/(1−a z⁻¹)`, then an
  inverting reflection. The bridge force `F_bridge = Z (v_in − v_out)` drives
  the body.
- **Finger/nut:** K = 8 identical first-order allpass sections
  `(a_d + z⁻¹)/(1 + a_d z⁻¹)`, then an inverting reflection.

### 3.4 Frequency-dependent loss

The target decay rate is `σ(f) = σ₀ + σ₂ (f / 1 kHz)²` per second. The required
loop gains are `G(f) = exp(−σ(f)/f0)`, evaluated at `f0` and at
`f₂ = clamp(4 kHz, 3 f0, 0.3 R)`.

The filter coefficients come from a closed-form two-point magnitude match
(Välimäki):

    r = G₂/G₁
    p = (cos ω₁ − r² cos ω₂)/(r² − 1)
    a = −p − √(p² − 1)
    g = G₁ √(1 − 2a cos ω₁ + a²)/(1 − a)

`a` is clamped to [0, 0.95], and `g` is clamped to at most 0.99999 so that the
filter is always passive.

Damping-knob mapping (`d` = knob value 0–1):

    σ₀ = 2.5 · 2^(7(d − 0.5))    → 0.22 / 2.5 / 28 s⁻¹ at d = 0 / 0.5 / 1
    σ₂ = 6 · 2^(5(d − 0.5))      → 1.1 / 6 / 34 s⁻¹ at d = 0 / 0.5 / 1

The default gives a fundamental T60 of 2.8 s.

### 3.5 Stiffness, dispersion, and cancelling the loss filter's dispersion

A stiff string has partials `f_n = n f0' √(1 + B n²)`. Its loop phase delay at
partial n must therefore be:

    P(ω_n) = (R/f0) √((1+B)/(1+Bn²))

The allpass coefficient `a_d` is solved so that the *whole* loop matches the
delay difference between the fundamental and a fit partial near 2 kHz:

    K[τ_A(ω₁) − τ_A(ω_n)] + [τ_L(ω₁) − τ_L(ω_n)] = P₁ (1 − √((1+B)/(1+Bn²)))

Here τ_A and τ_L are the phase delays of one allpass section and of the loss
filter.

Including the loss filter is essential. Its minimum-phase lowpass shortens the
delay of upper partials, so the broadband Helmholtz corner circulates slightly
faster than the fundamental's phase delay. The bowed pitch then comes out
sharp: +2 to +5 cents before this correction, +1 to +2 cents after.

With negligible stiffness, the solution is a *positive* `a_d`, which cancels the
loss filter's dispersion.

The solve uses warm-started Newton steps with bracketing: at most 6 Newton
iterations plus up to 30 bisection steps. The coefficient is limited to
[max(−0.97, a_loop), 0.9], so the allpass never consumes more than half the
loop.

Stiffness-knob mapping (`s` = knob value 0–1):

    B = 1.2·10⁻⁵ · 10^(5.2(s − 0.5))

That gives about 3·10⁻⁸ at 0, 1.2·10⁻⁵ by default (a wound cello string) and
4.8·10⁻³ at 1. B is constant across pitch; on a real stopped string B rises as
the vibrating length shortens.

### 3.6 Tuning compensation

With `P = R / f0`:

    M   = (P − τ_L(ω₁) − τ_A,total(ω₁)) / 2
    x_b = (β P − τ_L(ω₁)) / 2,   clamped to [1, M − 1]

The bridge-side round trip, including the loss filter, therefore equals β P;
the finger side absorbs the allpass delay.

## 4. Bow–string friction

### 4.1 Default: hyperbolic curve with hysteresis

    μ(Δv) = μ_d + (μ_s − μ_d) v₀ / (v₀ + |Δv|)
    μ_s = 0.8, μ_d = 0.3, v₀ = 0.1 m/s

With `y = v_bow − v_h` and `a = F · Y_c`, where `Y_c` is the contact admittance
(§4.3), the post-interaction relative velocity `x` satisfies:

    x = y − a μ(x) sgn(x)

For a slip with `u = x > 0`:

    u² + u (v₀ + a μ_d − y) + v₀ (a μ_s − y) = 0

This is solved in closed form using a cancellation-free root formula; negative
slip is handled symmetrically.

- **Sticking** (`x = 0`) is possible whenever `|y| ≤ a μ_s`.
- **State persistence** (the McIntyre–Schumacher–Woodhouse / Friedlander rule):
  the current state (stick, slip +, slip −) is kept for as long as a consistent
  solution exists. When two slip roots exist, the outer one is taken.

This provides friction with memory and needs no iteration.

### 4.2 Comparison: smooth memoryless curve

    μ(x) = tanh(x/ε) (μ_d + (μ_s − μ_d) e^{−|x|/v₀}),   ε = 4 mm/s

It is solved by Newton iteration (at most 8 steps) from the previous solution,
inside the guaranteed bracket `[y − aμ_s, y + aμ_s]`, with a 40-step bisection
fallback. It is available through `setFrictionModel()` for the diagnostics only.

### 4.3 Torsion

Schoonderwaldt, and Woodhouse & Galluzzo, show that the bow also rotates the
string. The contact admittance is therefore:

    Y_c(s) = 1/(2Z) + HP(s)/(2 r Z),   r = Z_t/Z = 2

`HP` is a first-order high-pass at 5.5 f0, near a cello string's first
torsional mode (543 Hz for a 98 Hz G string). Below that frequency torsion is
stiff and cannot absorb a steady displacement. Above it, the strongly damped
torsional waves are treated as a non-returning resistance. Only the transverse
share of the friction force is injected into the waveguide.

r was calibrated against the Guettler sweep and pitch accuracy:

| r | Failed attacks | Nominal pitch (mean \|error\| / max) |
|---|---|---|
| 0 | 602 of 896 | 0.34 / 2.9 cents |
| 2 | 574 of 896 | 0.82 / 3.4 cents |

## 5. Bridge, body and radiation

**Coupling.** The bridge force drives the body one way only. Energy the string
loses into the body is folded into the loss filter. Body→string feedback, and
therefore wolf notes, is **not** reproduced.

**Body resonators.** 52 modes, each a complex one-pole "rotation" resonator:

    s[n] = p s[n−1] + x[n],   p = r e^{jθ}

The output is `Σ g_k Im(s_k)`, with peaks normalised by `2(1 − r)`. Changing θ
leaves the stored magnitude unchanged, so body sweeps cause no transients.

**Low modes** (12 modes, 97–462 Hz). These are anchored on published
measurements: the A0 air resonance near 97 Hz and the main body ("wolf")
resonance near 174 Hz (Woodhouse; Ailin & Woodhouse). The remaining
frequencies, Q values (20–35) and strengths are design values informed by
Bynum & Rossing's 90–400 Hz modal survey.

**Higher modes** (40 modes, 0.5–7 kHz).

- Spacing is deterministic quasi-random, with density rising with frequency.
- Q = 32 (f/500 Hz)^−0.3.
- Strength follows a bridge-hill envelope centred at 1.35 kHz (in-situ bridge
  resonance is 1.2–1.5 kHz), rolling off at −10 dB/octave above 3 kHz.

**Radiation.**

- The fundamental below A0 is radiated weakly, as on a real cello.
- A small high-passed direct path (gain 0.06/√(Q multiplier)) fills
  anti-resonances.
- A 5 Hz DC blocker follows.

**Body Size** multiplies the body's dimensions by `2^(4(z − 0.5))` (0.25–4×).
Modal frequencies scale by 1/size, and modes fade out as they approach
0.45 fs.

**Body Resonance** multiplies every Q by `2^(6(q − 0.5))` (1/8–8×) and scales
peak gains by √(Q multiplier). This keeps broadband radiated power roughly
constant while peaks grow and ring longer. It is a fixed design scaling, not
signal-dependent normalisation.

## 6. Physical performance

**Nominal values:** bow speed v = 0.15 m/s, contact point β = 0.10, usable hair
0.62 m.

**Sustained force** is a fixed fraction of the Schelleng maximum:

    F_max = 2 Z v / (β (μ_s − μ_d)),   F = κ F_max,   κ = 0.6

**Gate rise:**

1. The stroke direction alternates from the previous stroke. In finite mode, if
   less than a quarter of the hair remains in that direction, the direction with
   more hair is chosen.
2. The bow lands over 6 ms.
3. Velocity is slew-limited at 2.5 m/s².
4. The attack force equals the nominal force and blends into the coordinated
   sustained force over 80 ms.

**Force–velocity coordination:**

    F = F_nominal · clamp(|v|/v_nom, 0.35, 1.5)^0.7

This keeps the bow inside the Schelleng region while it slows down.

**Gate fall.** The bow lifts over 45 ms while still moving (decelerating at
0.6 m/s²). With zero force the friction term vanishes; the string and body then
ring and decay naturally. Nothing gates the audio.

**Legato.** Pitch changes never start a new stroke.

**Finite bow.**

- Bow travel is the integral of the final signed velocity.
- A reversal starts when the remaining hair equals the stopping distance,
  `v²/(2·3 m/s²) + 4 mm`.
- Velocity is slewed through zero at 3 m/s², and force follows the
  coordination law above.
- The string state is never touched during a reversal.

### Interventions

**Modulate** (`i = knob + atten · CV/5 V`):

- Force: `F = F_auto · 2^(2·clamp(i, ±2))`, a range of 0.0625–16×.
- Velocity: `v = v_auto · 2^(2·clamp(i, ±2))`; the sign (bow direction) is kept.
- Position: `V_pos = V(β_auto) + 4 · clamp(i, ±2.5)`.

**Replace** (a cable is connected and Replace is selected):

- Force: `F = max(0, atten·CV) · 1 N/V`.
- Velocity, infinite bow: `v = atten·CV · 0.1 m/s/V`, signed.
- Velocity, finite bow: the speed is `|CV|`, and the direction is the CV sign ×
  the stroke direction. The direction flips automatically at the ends of the
  hair, using the reversal profile.
- Position: `V_pos = atten·CV`.

Replace signals are never multiplied by the gate. Unplugging a cable restores
automatic control on the next sample.

**Position volts:** `β = 0.5 · 2^(−V/2)`. 0 V is mid-string; each +2 V halves the
distance to the bridge.

**Gesture outputs** carry the final values after automatic performance,
interventions and Replace:

| Output | Scale | Clamp |
|---|---|---|
| Force | 1 V per N | 0–12 V |
| Velocity | 1 V per 0.1 m/s, signed (+ = down-bow) | ±12 V |
| Position | position volts (above) | 0–12 V |

## 7. Numerical safety

- **Real-time safety.** Buffers are fixed. `process()` does no allocation, I/O
  or locking, and the display uses a lock-free triple buffer.
- **Input sanitisation.** Non-finite inputs fall back to the previous value.
  Inputs are clamped:
  - pitch: `[R/32640, R/18]`
  - force: 60 N
  - velocity: ±5 m/s
  - β: [0.008, 0.5]
- **Passivity.** Every linear element has |H| ≤ 1, and the torsion path is
  passive. The bow can deliver at most F μ_s v_bow.
- **Amplitude-dependent safety loss.** The reflected bridge wave is scaled by
  `1/(1 + (|v|/40 m/s)⁴)`.
  - This removes less than 0.1 % at the ≤ 7 m/s wave velocities of ordinary or
    strongly pushed bowing.
  - Without it, extreme gestures such as 880 Hz with all three gesture knobs at
    +1 pumped the waves beyond 200 m/s, because the linear losses are light at
    high pitch.
  - **This is a numerical safeguard, not calibrated physics.**
- **Recovery guard.** A non-finite value, or a wave above 1000 m/s, clears the
  string and is counted. No recoveries occurred in any final diagnostic.
- **Denormals.** Rack's engine threads run with flush-to-zero; the diagnostics
  set FTZ/DAZ explicitly.
- **Output safety.** The output is untouched below 8 V and approaches 10 V
  smoothly above it.

## 8. Empirical calibration

**Sustained force fraction κ = 0.6.** At κ = 0.45 the low strings (C2, G2)
started in double slip, and the nominal pitch averaged +1.2 cents. At κ = 0.6
the nominal pitch averages −0.2 cents (mean |error| 0.8 cents).

The Schelleng map shows strong hysteresis in where Helmholtz motion exists, as
a multiple of the Schelleng maximum F_max:

| Starting condition | Lower force limit (median) | Upper force limit (median) |
|---|---|---|
| From rest | 0.34 × F_max | 0.79 × F_max |
| From established Helmholtz motion | 0.05 × F_max | 0.80 × F_max |

Other calibrated choices:

- **β = 0.10:** starts reliably from C2 to C6.
- **Torsion:** see §4.3.
- **Dispersion fit at 2 kHz:** smallest bowed-pitch bias of the fit
  frequencies tried.
- **Internal rate ≥ 88.2 kHz:** 4× oversampling (over 2×) lowers non-harmonic
  energy at 1.3–1.8 kHz but costs 1.6× as much.

## 9. Simulated versus approximated

| Phenomenon | Treatment |
|---|---|
| Travelling waves, reflections, Helmholtz corner | Simulated |
| Stick–slip with hysteresis | Simulated |
| Pitch flattening, multiple slip, raucous motion | Emergent |
| Moving contact point and finger without energy loss or duplication | Simulated (spatial rails) |
| Frequency-dependent loss | Approximated: one lumped filter at the bridge |
| Stiffness / inharmonicity | Approximated: lumped allpass fitted at two frequencies |
| Torsion | Approximated: high-passed, non-returning admittance |
| Finite bow width, hair compliance, thermal or plastic friction | Not modelled |
| Body→string coupling, wolf notes | **Not modelled** (one-way filtering) |
| Body | Modal bank: literature-anchored low modes, synthetic high modes |
| Directivity, room | Not modelled |
| Impedance across the register | Smooth virtual string family `Z(f)`, 1.45 → 0.56 kg/s; no discrete strings |
| Amplitude-dependent safety loss above about 30 m/s | Numerical safeguard |

## 10. Sources and licences

This implementation is informed by the following published work:

- Helmholtz: bowed-string motion.
- McIntyre, Schumacher & Woodhouse (1983): friction junction and hysteresis
  rule.
- Schelleng (1973): bow-force limits.
- Guettler (2002): attack diagrams.
- J. O. Smith, *Physical Audio Signal Processing*: waveguides and the bowed
  string.
- Välimäki et al.: loop-filter design.
- Rauhala & Välimäki: dispersion filters.
- Serafin (2004): friction models.
- Woodhouse & Galluzzo (2004): bowed-string physics and cello torsion.
- Schoonderwaldt: contact impedance including torsion.
- Bilbao & Desvages: energy-consistent bow coupling.
- Ailin & Woodhouse: cello bridge motion.
- Bynum & Rossing: modal analysis of the cello.

No code from STK, Faust physmodels or any other project was copied. All code is
original and released under GPL-3.0-or-later.
