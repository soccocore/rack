# Bowed Strings R8.2: the mathematics

This document describes what [strings_dsp.cpp](../../src/strings_dsp.cpp) (instrument),
[strings_performer.cpp](../../src/strings_performer.cpp) (musician) and
[strings_ranges.cpp](../../src/strings_ranges.cpp) (ranges) compute. It replaces the R7 and R8
descriptions where they differ. Exact limits of every control are in
[R82-PARAMETER-RANGES.md](R82-PARAMETER-RANGES.md), results in
[R82-IMPLEMENTATION-REPORT.md](R82-IMPLEMENTATION-REPORT.md).

Each statement about the physics carries its standing:

| Mark | Meaning |
|---|---|
| **[measured]** | a published measurement, cited |
| **[model]** | a published physical model |
| **[derived]** | follows from the two above |
| **[approximation]** | a simplification made for cost or lack of data |
| **[calibrated]** | a number chosen here by experiment with this model |
| **[departure]** | deliberately not physical |

**Notation.** SI units throughout. Strings *s* = 0…3 are C, G, D, A. *L*₀ = 0.69 m is the open
length, *L* the vibrating length, *f* the fundamental, *y* the distance of the bow from the bridge,
β = *y*/*L*, *F* bow force, *v*<sub>b</sub> bow speed. *R* is the internal sample rate: 88.2, 96, 88.2,
96, 176.4, 192 kHz for Rack rates 44.1, 48, 88.2, 96, 176.4, 192 kHz.

**One sample.** The musician (16-sample control step, sample-exact for notes and gates) hands over a
stopping point for each string and one bow gesture: force, signed speed, distance and inclination.
The hair divides its force among the strings. Each touched string solves its own friction problem.
All four strings meet in one bridge. The bridge forces drive one radiating body.

---

## 1. Independent string parameters

One set of real strings, D'Addario Kaplan Solutions **[measured]** (Mansour, Woodhouse & Scavone
2016, Part 1, Table I):

| | C | G | D | A |
|---|---|---|---|---|
| Open frequency, Hz (standard tuning) | 65.406 | 97.999 | 146.832 | 220 |
| Tension *T*, N | 131.5 | 135.5 | 135.9 | 171.0 |
| Mass per length ρ, g/m | 16.14 | 7.40 | 3.31 | 1.85 |
| Bending stiffness *EI*, 10⁻⁴ N·m² | 6.20 | 1.88 | 2.48 | 3.26 |
| Loss coefficients η<sub>F</sub> (10⁻⁵), η<sub>B</sub> (10⁻²), η<sub>A</sub> (1/s) | 24.9, 9.6, 0.13 | 40.4, 28.1, 0.07 | 46.3, 21.9, 0.20 | 43.1, 16.5, 0.23 |

Two corrections to the printed table:

- It gives the unit of *EI* as N/m²; the values only make sense as N·m².
- **Its loss coefficients do not reproduce the paper's own measurements.** They yield *Q* values 1.5 to 2 times larger than the points plotted in Figs. 1 and 8. The coefficients above were therefore fitted to the measured points of Fig. 1 **[derived]**.

Everything else is **[derived]**. With *c* = 2 *L*₀ *f*<sub>open</sub>:

- tension *T* = ρ *c*², wave impedance *Z* = ρ *c* (1.46, 1.00, 0.67, 0.56 kg/s);
- inharmonicity of the open string *B*₀ = *EI* (π/*L*₀)² / *T*, of a stopped string *B* = *B*₀ (*L*₀/*L*)²;
- decay rate of a component at ω (section 4).

**Retuning** (Tuning, custom tuning) changes *f*<sub>open</sub> with ρ and *EI* fixed. Tension,
impedance, inharmonicity, losses, contact compliance and maximum bow force all follow **[derived]**.
The waves on the string are kept; the string glides to its new tension within milliseconds.

**STIFF** multiplies *EI*, **DAMP** multiplies all losses. Both are powers of two of the knob value.

**The same pitch on two strings** therefore differs in length, impedance, inharmonicity, losses,
bow force, contact distance and the direction in which the string shakes the bridge. Nothing in the
model is a function of the requested pitch alone any more. R8.1's `stringImpedance(f)` and
`openStringHz(f)` are gone.

---

## 2. Wave propagation

Each string carries two travelling velocity waves in ring buffers **[model]** (digital waveguide:
Smith; McIntyre, Schumacher & Woodhouse 1983). *M* samples separate the finger (or nut) from the
bridge:

> *M* = ½ ( *R*/*f* − τ<sub>dispersion</sub> − τ<sub>loss, nut side</sub> − τ<sub>loss, bridge side</sub> − τ<sub>bridge</sub> )

Every filter in the loop is subtracted with its **phase delay at the fundamental, computed from the
coefficient in use**, so stiffness, damping and body never detune the string. Fractional positions
are read with four-point Lagrange interpolation.

The travelling corner of a bowed string is a broadband feature. The bridge's phase delay is therefore
compensated by its mean over the first 16 partials **[calibrated]**, not by its value at the
fundamental alone.

All four strings are processed together in one four-lane vector instruction per operation. This,
one shared body and friction solved only where the hair touches, is why four strings cost no more
than R8.1.1's one.

---

## 3. Finger stopping

**Length.** A stopping finger ends the string: *L* = *L*₀ *f*<sub>open</sub> / *f*. The pitch is
continuous. A note below the open string is played on a string lengthened beyond its nut
**[departure]**; the pitch stays exact.

**Finger pad.** The friction loss of a stopped string is tripled (Saw's result, quoted by Mansour
et al. as a rough rule **[measured]**, coarse), plus a frequency-independent 0.8 1/s **[calibrated]**:

> σ<sub>finger</sub>(ω) = 2 *k* (0.8 + η<sub>F</sub> ω), with *k* = Finger technique (0.5 = ordinary)

**Landing and lifting.** A finger touching a vibrating string is a dashpot of resistance *r*<sub>f</sub>.
A wave that reaches it is

> reflected by *r* = *r*<sub>f</sub> / (*r*<sub>f</sub> + 2*Z*), passed on by 1 − *r*, and the rest,
> 2*r*(1 − *r*) of its energy, is absorbed.

This is passive for every *r* from 0 to 1 **[derived]**. While a finger lands, *r* moves from 0 to 1 in
3–7 ms; while it lifts, from 1 to 0. Old and new termination run side by side during that time. **The
delay line is never swept, so there is no glide between two notes** and nothing is crossfaded: the
waves between finger and bridge simply carry on.

**A finger that relaxes** on a string the bow has left rests there without pressing. It is a dashpot
of about 2*Z* (*r* = ½), which absorbs half the energy, or 30 % of the amplitude, at every pass
**[approximation]**. The note dies within about a tenth of a second. Then the finger lifts from a
quiet string. Finger technique scales the absorption.

**A sliding finger** moves the termination continuously, with slightly increased absorption.

---

## 4. String-specific dispersion and damping

**Dispersion.** A stiff string has partials *f*<sub>n</sub> = *n f*₁ √((1 + *B n*²)/(1 + *B*)) **[model]**.
Eight first-order allpass filters per string reproduce the extra phase. Their coefficient is found
numerically so that the fundamental and one point near 2 kHz (never below the second partial) lie where
the formula puts them, with all other delays in the loop taken into account **[approximation]**. Check
(`partials_near_bridge.csv`, bowed at 6.5 mm): on the C string, where the stretch is largest, partials 6
to 24 lie 8 cents (median) from the stiff-string values and 42 cents from whole multiples. On the
other strings the stretch at these partials is of the size of the measurement error, 4 to 8 cents, and
the two cannot be told apart.

**Damping.** The amplitude decays as e<sup>−σt</sup> with σ = ω/(2*Q*) and **[model]** (Mansour et al., after
Valette)

> 1/*Q*(ω) = (η<sub>F</sub> + η<sub>A</sub>/ω + η<sub>B</sub> *b*) / (1 + *b*) + 1/1200, *b* = *EI* ω² / (*T c*²)

The term 1/1200 stands for losses that belong to neither string, finger nor bridge **[calibrated]**.
*Q* never falls below 150, as in the paper. DAMP multiplies σ.

One-pole filters on both sides of the bow realise σ. They are matched exactly at the fundamental and
near the tenth partial (10 *f*<sub>open</sub> (*f*/*f*<sub>open</sub>)<sup>0.6</sup>), where a string's
losses and the audible partials overlap most **[approximation]**. Over the first 16 partials the filter
stays within 10 to 35 % of the law.

**Check against a real cello.** *Q* of open strings on the bridge of section 5, other strings damped by
hand (`open_string_q.csv`, plot `strings_and_bridge.png`; measured: the same paper, Fig. 8):

| Partial | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 |
|---|---|---|---|---|---|---|---|---|
| Open C, measured | 563 | 810 | 181 | 601 | 296 | 334 | 543 | 505 |
| Open C, R8.2 | 675 | 710 | 79 | 617 | 313 | 163 | 437 | 291 |
| Open C, R8.1.1 | 108 | 171 | 118 | 147 | 254 | 275 | 238 | 250 |
| Open D, measured | 630 | 337 | 477 | 490 | 426 | 502 | 490 | 553 |
| Open D, R8.2 | 552 | 494 | 155 | 533 | 301 | 369 | 315 | 343 |
| Open D, R8.1.1 | 75 | 177 | 389 | 350 | 396 | 369 | 342 | 318 |

The dip at the third partial of the C (196 Hz, a strong body resonance) appears where it should, without
having been fitted. Partials that fall on a bridge resonance decay up to three times too fast. The
others lie within 50 % of the cello, mostly below it. The fundamentals of the open C, D and A ring five to seven
times longer than in R8.1.1. The open G rings only a third longer: 98 Hz is the air resonance of a cello.

---

## 5. Shared bridge coupling

### 5.1 The model

The bridge is a **reciprocal, passive four-port**. String *s* pushes with *F*<sub>s</sub> and its notch
moves with velocity *v*<sub>s</sub>:

> *v*(ω) = *Y*(ω) *F*(ω), *Y*<sub>st</sub>(ω) = Σ<sub>m</sub> *A*<sub>m</sub> φ<sub>sm</sub> φ<sub>tm</sub> · (iωω<sub>m</sub>/*Q*<sub>m</sub>) / (ω<sub>m</sub>² − ω² + iωω<sub>m</sub>/*Q*<sub>m</sub>)

Twenty modes with positive mobility. Each mode turns the bridge about **one centre** (*x*<sub>m</sub>, *y*<sub>m</sub>), so

> φ<sub>sm</sub> ∝ *R*<sub>b</sub> + (*y*<sub>arc</sub> − *y*<sub>m</sub>) cos θ<sub>s</sub> − (*x*<sub>m</sub> − *x*<sub>arc</sub>) sin θ<sub>s</sub>

normalised to a mean square of 1 over the four notches. θ<sub>s</sub> is the notch angle on the bridge
curve (radius 43.3 mm, 19.8° between strings).

- **Rotation centres** lie in the regions measured by Zhang, Woodhouse & Stoppani (2016, Fig. 6) **[measured]**: near the soundpost foot up to 200 Hz, between the feet above, inside the bridge above 1.2 kHz. One centre per mode is an **[approximation]**; the exact place inside each region is **[calibrated]**.
- **Frequencies, *Q* and level** *A*<sub>m</sub> are fitted to the bridge admittance measured on one cello (Mansour et al., Part 1, Fig. 4a, digitised here) **[measured]**. Seventeen modes follow the curve in detail up to 1 kHz. Three broad ones stand for the overlapping modes above **[approximation]**. The model stays within 20 % rms of the measurement in every band from 90 Hz to 6.5 kHz. The fit can be repeated with [strings_bridge_fit.py](../../tests/strings_bridge_fit.py). R8.1's bridge was about five times too rigid between 300 and 1000 Hz.
- **Bridge and radiating body come from different cellos.** The bridge carries what was measured. The body bank (5.3) is the sound of R7–R8.1.1. Their resonances lie near each other, not on top of each other **[approximation]**.

SIZE divides the mode frequencies. RESON multiplies the *Q* of the bridge by the square root of its
factor (and the peak mobility with it). Body coupling multiplies all *A*<sub>m</sub>; at −12 octaves
the bridge is exactly rigid.

### 5.2 Solving it

The modes are discretised with the trapezoidal rule (which maps passive systems to passive systems).
At each sample their response to the still unknown force is *v* = *C F* + *h*, with *h* from the past
and *C* symmetric and positive semidefinite. A string delivers *F*<sub>s</sub> = *Z*<sub>s</sub>(2*v*⁺<sub>s</sub> − *v*<sub>s</sub>)
for its incoming wave *v*⁺<sub>s</sub>. Together:

> *F* = (*Z*⁻¹ + *C*)⁻¹ (2*v*⁺ − *h*)

One 4 × 4 symmetric matrix, inverted only when the construction changes. There is no unit delay in
the coupling, no feedback gain, and no path on which energy could be created.

**Passivity [derived], checked numerically.** Each mode is passive; the outer products φφᵀ are positive
semidefinite; all string filters have gain ≤ 1; the finger junction is passive. The sum of the energy
in all strings and in the bridge can therefore only fall when nobody bows. `passivity.csv` measures
it, including the energy stored inside the dispersion filters, in eleven extreme cases (mobility ×16,
body *Q* ×32, losses ÷128, stiffness ×4096 and combinations). The stored energy fell in every
observation window of every case.

### 5.3 The radiating body

The 52 modes that turn bridge force into sound are those of R7–R8.1.1, unchanged. Two signals drive
them: the sum of the four forces and their bass-to-treble tilt, weighted for each mode with a rotation
of the bridge from the same measured regions. So strings excite the body with different strength, but
there is one body.

This bank only listens. **The energy the strings lose to the body is accounted for once, in the bridge
mobility.** A direct path of 6 % above 120 Hz completes the sound, as before.

---

## 6. Sympathetic resonance

Nothing in the program knows a consonance, a harmonic series or an open-string pitch class. Unbowed
strings answer because they hang on the same bridge.

**What an open string does to a note that shares a partial with it [derived].** Near one of its own
resonances a string with impedance *Z* and quality *Q* resists the motion of the bridge with

> *Z*<sub>in</sub> ≈ 2 *Q Z* / (*n* π)

which is tens to hundreds of kg/s. The bridge velocity at that frequency falls by 1/(1 + *Y Z*<sub>in</sub>).
In the vocabulary of vibration engineering the open string is a tuned absorber:

- **while the note is bowed**, a partial that coincides exactly moves from the bridge into the open string and is radiated 7 to 22 dB more weakly;
- **a few cents beside it** the string cancels the bridge's own reactance and the partial becomes *stronger*, by up to 12 dB. Between two bridge resonances, where the bridge is mostly reactive, peak and notch lie only some cents apart;
- **when the bow leaves**, the open string gives the energy back. That is the familiar bloom.

**This is what a real cello does.** Mansour et al. (Part 1, Fig. 9a) measured the same bridge again with
all four strings free **[measured]**. The model's prediction, 1/(1/*Y* + Σ *Z*<sub>in</sub>) with
*Z*<sub>in</sub> = −i *Z* cot(*kL*), was not fitted to that figure. Peaks and notches fall at the same
frequencies and on the same sides. At 131, 147 and 196 Hz the notches agree within about 1 dB (−11, −12, −22 dB).
Elsewhere the real ones are 3 to 10 dB deeper and the real peaks 2 to 10 dB higher
(`bridge_free_strings.csv`, plot `open_strings_check.png`; the measured curve is in `docs/Strings/data`).

Two things a real instrument adds are missing: the second direction of vibration of each string, and
the strings' lengths behind the bridge **[approximation]**.

**Four states of a string:**

| State | Physics |
|---|---|
| open and free | losses of section 4 only |
| stopped, finger in contact | plus the finger pad (section 3) |
| just released by the bow | the finger stays, then rests on the string and silences it, then lifts (section 11) |
| deliberately damped | *Sympathetic strings* left of centre: each pass absorbs up to 97 % of the wave, as if a hand lay on the strings |

Right of centre, *Sympathetic strings* divides the losses of the strings the bow is not playing (by up
to 128 in ELEC) **[departure]**. A string under the bow is never affected; the setting fades in as
its share of the bow force falls below a quarter.

---

## 7. Bow inclination and force distribution

The hair is a straight line laid across the four strings and turned to the inclination *u* (in units
of strings: 0 = C, 1 = G, 2 = D, 3 = A; 19.8° apart). Measured from the top of the bridge curve, the
line meets string *j* at the height **[model]** (Schoonderwaldt & Demoucron 2012)

> *h*<sub>j</sub> = *R*<sub>b</sub> [cos((*j* − *u*) 19.8°) − 1] − *p*<sub>j</sub>

*p*<sub>j</sub> is how far a stopping finger has pushed the string down at the bow: fingerboard
clearance (0.6 to 7.6 mm along the board) times *y*/*L*. The hair sinks to a common height *H*:

> *F*<sub>j</sub> = max(0, *h*<sub>j</sub> − *H*) / *C*<sub>j</sub>, with Σ *F*<sub>j</sub> = *F*

*C*<sub>j</sub> = ½ [ *y*(1 − *y*/*L*)/*T* + *d*/(2 *T*<sub>hair</sub>) ] combines the compliance of string
and hair (hair tension 70 N **[measured]**, distance *d* between neighbouring strings). The factor ½
is **[calibrated]**. The equations are solved exactly by adding strings in order of height; no
iteration.

Consequences, none of them programmed:

- one bow, one total force, always (`inclination.csv`; contract `crossingsTransferTheBow`);
- a heavier bow touches two strings over a wider angle;
- **a very heavy bow touches the neighbours**: on the C string at the ordinary contact point from about 8.8 N. The musician's own accents stay 15 % below that;
- stopping high on a string lowers it under the bow and shifts the crossing angle.

*Bridge curve* scales *R*<sub>b</sub> towards zero. At 100 % all strings lie level and one bow can hold
all four **[departure]**.

---

## 8. Double contact

Two touched strings share the bow's speed, not its friction. Each solves

> *F*<sub>friction</sub> = μ(*v*<sub>slip</sub>) *F*<sub>j</sub>, *v*<sub>string</sub> = *v*<sub>history</sub> + *F*<sub>friction</sub> / (2*Z*<sub>j</sub>)

with its own waves, its own force *F*<sub>j</sub> and its own slip times. They influence each other
through the bridge, and only there.

**Friction [model]**, unchanged since R8: μ(*v*) = μ<sub>d</sub> + (μ<sub>s</sub> − μ<sub>d</sub>) *v*₀/(*v*₀ + |*v*|),
with the hysteresis rule of McIntyre, Schumacher & Woodhouse (the present state persists while it has
a solution), solved in closed form. ROSIN moves μ<sub>s</sub>, μ<sub>d</sub> and *v*₀ together.

**Hair of finite width:** three contact points with weights 0.22, 0.56, 0.22 across the ribbon. They lie
at least 21 µs of wave travel apart (two samples at 96 kHz), at every sample rate alike, so that the
string moves in the same way at 48 and at 192 kHz.

**Torsion:** each contact also turns the string, *Z*<sub>torsion</sub> = 2 *Z* (measured 2.1 for a steel
string to 3.3 for nylon, Woodhouse & Loach **[measured]**), active above 5.5 times the fundamental
**[approximation]**.

**Rosin grain:** friction fluctuates at random with a correlation time of 0.3 ms and a relative size

> *g*(ROSIN) · √(9 N / *F*), at most 0.3

because the number of asperities in contact grows with the load, so a light bow is rougher than a
heavy one. The square root is **[derived]** from that counting argument, the size is **[calibrated]**.

---

## 9. Extended bowing regimes

### 9.1 How many times a string slips

A string dragged at speed *v*<sub>b</sub> at a distance *y* from the bridge pulls back with a force growing
at the rate *T v*<sub>b</sub>/*y*. It breaks loose when the available friction (μ<sub>s</sub> − μ<sub>d</sub>)*F*
is used up. Slips therefore follow each other, in units of the period, at the rate **[derived]**

> *n* ≈ *F*<sub>max</sub> / *F*, *F*<sub>max</sub> = 2 *Z v*<sub>b</sub> / (β (μ<sub>s</sub> − μ<sub>d</sub>))

*F*<sub>max</sub> is Schelleng's maximum force **[model]**. *n* = 1 is ordinary Helmholtz motion. Below
a fraction of *F*<sub>max</sub> the string slips two, three, ten times per period, and the partials
near the *n*-th take over. This is sul ponticello: not a brighter Helmholtz motion but a different
one.

The regime map of the simulated instrument (`regime_map.csv`, four strings × distances × forces ×
speeds) follows this law with a string-dependent factor **[calibrated]**:

> *n*<sup>1.1</sup> ≈ *k*<sub>s</sub> *F*<sub>max</sub> / *F*, *k* = 0.9, 0.8, 0.62, 0.4 for C, G, D, A

### 9.2 The technique axis

POS asks for a technique *t*, not for a place. The musician coordinates:

| | towards the bridge, *t* > 0 | over the fingerboard, *t* < 0 |
|---|---|---|
| contact point | *y* = *y*₀ (6.5 mm/*y*₀)<sup>*t*</sup> | β = 0.1 · 2.35<sup>−*t*</sup> |
| slips aimed at | *n* = *N*<sup>q</sup>, *q* = (*t* − 0.28)/0.72, at most 1.35 | 1 |
| force | *k*<sub>s</sub> *F*<sub>max</sub>(*y*) / *n*<sup>1.1</sup> | lighter by up to 30 %, less again with the distance |
| speed | up to 42 % slower, recovering beyond *t* = 0.9 | up to 25 % faster |

*N* = *f*<sub>focus</sub>/*f* with *f*<sub>focus</sub> = 1800 Hz (*f*/150 Hz)<sup>0.4</sup>: the region of
partials the bow aims at for *t* = 1 **[calibrated]**. Below *t* = 0.28 the string stays in Helmholtz
motion and only becomes brighter, because the force grows with 1/*y*. That agrees with
Schoonderwaldt (2009): in ordinary motion force, not contact point, sets the brightness.

- **The transition is continuous for the player and abrupt for the string.** One slip per period turns into two in a bifurcation, over a few hundredths of *t*. The fundamental drops there by 10–20 dB. Everything else, the number of slips, the centroid, the upper partials, moves gradually on both sides of it.
- **Nothing else changes.** There is no equaliser, exciter, added noise or crossfade. On the C string, where it can be measured, the partials lie on the stiff string's own stretched frequencies. A waveshaper could only produce whole multiples.
- Beyond *t* = 1 (ELEC) the bow goes closer and the exponent *q* grows to 1.35. Beyond that the tone dies.
- FORCE and VEL act on top of all this, and a replaced FORCE, VEL or POS is left alone.

### 9.3 Overpressure

FORCE to the right passes *F*<sub>max</sub>. The string then sticks through more than one period and the
tone becomes raucous. The musician does not work against it (section 11).

### 9.4 The closest contact point

The bow must stay at least one internal sample from the bridge:

> *y*<sub>min</sub> = *c*/*R* = 0.94, 1.41, 2.11, 3.16 mm for C, G, D, A at 48 kHz

The musician does not aim beyond it, the POS output reports the point actually used, and the display
marks it. Within that limit the bridge-side section of the string is solved like any other part. Near
the bridge the contact is no longer resolved in every detail: at *t* = 1 the number of slips still
depends on the oversampling (25 per period at 2×, up to 80 at 4× for the lowest notes), while level,
centroid and balance change much less (`oversampling.csv`).

---

## 10. Range interpolation

With *u* the share of the knob's travel on one side of neutral, *e*<sub>C</sub> the reach of CLASS and *e*
that of the current range:

> value = neutral + *e*<sub>C</sub> *u*<sup>c</sup> + (*e* − *e*<sub>C</sub>) *u*³

*e* is interpolated between CLASS, CONT and ELEC, linearly in the parameter's own unit (octaves for
ratios), geometrically for vibrato. The master range moves with a 30 ms time constant. The result
is one physical value per parameter, applied every 16 samples; coefficients are ramped over 32
samples. All limits, units and CV rules are in [R82-PARAMETER-RANGES.md](R82-PARAMETER-RANGES.md).

---

## 11. The musician

The instrument above has no musical knowledge. The musician has no access to its internals beyond
what a player perceives: slip times, force and which string sounds.

**String choice.** One cost per string, in rough units of effort: nothing for a note under the hand,
1 plus 0.25 per centimetre for a shift, a growing amount above the fifth semitone, about 0.5 for moving
the bow to a neighbouring string (1.1 in legato), more for a leap, and a preference for staying
**[calibrated]**. An open string counts only for its own pitch, **within 1 cent** (0.02 in Direct).
Fourteen cents below an open string is another note and is stopped on the next lower string.
Continuous motion (glides, vibrato, CV noise) never triggers a choice.

**Crossing.** The hair rolls to the new string in about 32 ms at unbroken speed; for leaps it is
lifted over the strings between. The arm's weight changes from one string's to the other's between 30 and
80 % of the roll, so that the string being left gets no accent. The contact point slides to its new place
with a time constant of 30 ms, or within the flight on a leap. A silent string gets up to 60 % more weight
until it speaks; one left less than a second ago gets less.

**A pitch that comes late.** Every module in a cable adds one sample. When the pitch changes within 10 ms
after the gate, a bow that has begun to land on the previous string starts again on the right one.

**The finger left behind.** Once the bow has gone, it relaxes at once when the hand must shift, when the
same finger stops the new note, or when the player separated the notes. A free finger stays 0.15 s.
Going back and forth between two strings (returning within 0.35 s) both notes are held for another
0.35 s. Under a bow that stays on that string, in a double stop, the finger goes after a quarter of a
second and the string sounds open. Relaxed, a finger silences the string for at least 0.14 s or 18
periods, then lifts.

**Attack.** Bow acceleration 2.3 to 6.5 m/s² from C to A and 35 % extra force, held until the string
speaks (at most 0.15 s) **[calibrated]** on Guettler diagrams of this instrument (`start_map.csv`). An attack and a landing
on a new string want the same thing, so the larger of the two extra weights counts, not their sum.
All extra weight stays below 85 % of the force that would touch a neighbouring string.

**Listening to the tone.** In windows of at least 50 ms and eight periods, the slip rate and its
regularity show whether the tone splits or chokes. The force is corrected with bounded authority
(Adaptation) *towards the requested technique*: in sul ponticello a splitting tone is the goal and is
held near the intended *n*. While a string is still starting, nothing is concluded: every start is
irregular, and lasting pressure would flatten the note for seconds. Half of a correction is
forgotten with every new note, the rest within some seconds. A tone that still splits after a
quarter of a second is pressed until it grips, by up to 150 %, and only with Adaptation above zero.

**Two tones that split alike need opposite hands.** In a *double flyback* the string snaps back in two
steps instead of one, with intervals of about 0.87 and 0.13 periods. The pitch is right, the
motion is stable, and pressing harder locks it. It appeared on low open strings now that they ring freely. The
player recognises the uneven intervals and, when the string has not recovered by itself after 35 periods
(at least a quarter of a second), eases the bow by 75 % for a tenth of a second **[calibrated]**. The string
drops into ordinary motion and the weight returns.

**Listening to the pitch.** When every slip in 0.2 s is regular, the slip rate *is* the sounding pitch.
The finger moves to where the note is in tune, and the hand remembers the correction for that string
and region of three semitones. Deviations the Maestro caused on purpose (force, transformed
instruments with *Execution only*) are not corrected.

**Speed carries force.** A deliberate change of bow speed takes the force along in proportion, because
the playable range of force is proportional to speed. This also holds for a replaced speed.

---

## 12. Numerical approximations and safeguards

| Safeguard | What it does | How often it acts |
|---|---|---|
| Bridge matrix | implicit solution, no delay in the coupling | always |
| Four-point interpolation, coefficient ramps of 32 samples | motion without steps | always |
| Oversampling 2× at 44.1/48 kHz, 48-tap decimation filter | keeps slip events and dispersion accurate, suppresses aliasing | always |
| Loss beyond 40 m/s at the bridge end | an amplitude-dependent, purely dissipative loss. Waves are below 1 m/s in ordinary playing and about 5 m/s at full CONT speed | only at extreme ELEC speeds |
| Rest below −240 dB | a string whose energy is below 10⁻²² is set to exact zero, so hosts without flush-to-zero never compute denormals | some tens of seconds after the last note, per string |
| Recovery at 1000 m/s | clears a string state that has failed numerically, and counts it | **never** in any test, including eight 4-hour runs |
| Sanitised inputs | NaN or infinite CV cannot enter the musician's memory | only with broken CV |
| Output limit | transparent to 8 V, smooth to 10 V | extreme force, speed or resonance in CONT and ELEC |

**Known limits of accuracy**

- *One direction of vibration per string.* Mansour et al. simulate both. The second would double the cost of the strings.
- *One rotation centre per bridge mode*, no detail of the bridge above 1 kHz. Bridge and radiating body come from different cellos.
- *Radiating body synthetic above about 500 Hz:* plausible density, *Q* and level, not one measured cello. Above 3 kHz it falls by 10 dB per octave more, which limits the brilliance of extreme ponticello on the A string.
- *Friction without temperature.* A thermal model gives slightly different pitch flattening and attacks. The hyperbolic law is kept because its results are known and it is solved in closed form.
- *Torsion as a filter.* Real torsional waves are reflected at bridge and finger. Of all approximations tested, this one matters most for how quickly a string starts (`start_dependence.csv`).
- *Hair without mass or longitudinal motion*, stick without modes.
- *Dispersion fitted at the fundamental and one higher point per string.*

---

## Sources

- H. Mansour, J. Woodhouse, G. P. Scavone, *Enhanced wave-based modelling of musical strings. Part 1: Plucked strings*, Acta Acustica united with Acustica 102 (2016) 1082–1093; *Part 2: Bowed strings*, same volume, 1094–1107.
- A. Zhang, J. Woodhouse, G. Stoppani, *Motion of the cello bridge*, J. Acoust. Soc. Am. 140 (2016), no. 4.
- E. Schoonderwaldt, M. Demoucron, *An extended geometric model for analysis of string crossings in bowed-string instrument performance*, Proc. Acoustics 2012, Nantes.
- E. Schoonderwaldt, *The violinist's sound palette: spectral centroid, pitch flattening and anomalous low frequencies*, Acta Acustica united with Acustica 95 (2009).
- J. Woodhouse, A. R. Loach, *Torsional behaviour of cello strings*, Acta Acustica united with Acustica 85 (1999) 734–740.
- K. Guettler, *On the creation of the Helmholtz motion in bowed strings*, Acta Acustica united with Acustica 88 (2002).
- J. C. Schelleng, *The bowed string and the player*, J. Acoust. Soc. Am. 53 (1973).
- M. E. McIntyre, R. T. Schumacher, J. Woodhouse, *On the oscillations of musical instruments*, J. Acoust. Soc. Am. 74 (1983).
- BEAU (MIT licence, [thorinside/beau](https://github.com/thorinside/beau)): its experimental cello was read as an independent reference. It couples eight bridge ports with rank-one modal shapes and a Cholesky solution, and simulates the hair as 21 bundles at more than real-time cost. No code was used. Both designs arrived at a modal, reciprocal bridge.
