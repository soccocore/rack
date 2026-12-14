# soccocore Otonal Modules

Three complementary modules explore melodies and harmonies drawn from a
shared harmonic series:

- **Otonal Cantus** creates a clocked foundational melody, or *cantus firmus*.
- **Otonal Quantizer** snaps incoming pitches to selected notes of the
  otonal h8–h15 scale, enabling additional melodic voices inspired by species
  counterpoint.
- **Otonal Generator** creates polyphonic chords directly from selected
  harmonics, extending the available range down to h1.

Together, they provide a way to build harmonies from different selected
pitches of the otonal h8–h15 scale and its lower-register relatives. The
harmonic-selection approach favors low summed Tenney harmonic distances:
simple frequency relationships rather than equal-tempered chord shapes.
The modules' roles and selection methods differ, as explained below.

# Music theory

## The overtone scale

*Otonality* is a just-intonation concept named by composer Harry Partch. An
otonal chord draws its pitches from harmonics (overtones) of a common
fundamental. The fundamental is **h1**.
If its frequency is `f`, harmonic `hN` has frequency `N * f`.

Harmonics **8 through 15** form an eight-note scale within one octave;
**h16** is the octave above h8. Relative to h8, their frequency ratios are
`8/8`, `9/8`, `10/8`, through `15/8`. These are exact harmonic ratios, not
approximations to the twelve notes of an equal-tempered keyboard.

![Treble-clef notation of harmonics 8 through 15 on C, followed by the octave C](res/otonal-scale.svg)

With a VCO at Rack's default tuning, h8 is C4 at 0 V.

| Harmonic | Approximate written note | Frequency (Hz) | Pitch CV (V/oct) |
| --- | --- | ---: | ---: |
| 8 | C4 | 261.63 | 0.000000 |
| 9 | D4 | 294.33 | 0.169925 |
| 10 | E4 | 327.03 | 0.321928 |
| 11 | F quarter-sharp 4 | 359.74 | 0.459432 |
| 12 | G4 | 392.44 | 0.584963 |
| 13 | A quarter-flat 4 | 425.14 | 0.700440 |
| 14 | B three-quarter-flat 4 | 457.84 | 0.807355 |
| 15 | B4 | 490.55 | 0.906891 |

The pitch voltage of harmonic `hN` is `log2(N / 8)` volts. Thus h1 is
-3 V, h8 is 0 V, and h16 is 1 V. Otonal Cantus and Otonal Quantizer use the
h8–h15 scale with octave copies. Otonal Generator can select the actual
harmonics h1–h15, including notes below that scale.

## Tenney's harmonic distance and our selection method

James Tenney developed a model of *harmonic space*, in which pitches are
related through the prime factors of their frequency ratios. In
[*John Cage and the Theory of Harmony* (1983)](https://www.plainsound.org/pdfs/JC&ToH.pdf),
he describes *harmonic distance* as a shortest-path distance in that space.
It is distinct from the ordinary pitch-height distance measured in cents.
For a frequency ratio reduced to relatively prime positive integers `a/b`,
the distance can be expressed, using base-two logarithms, as:

`D = log2(a * b)`

A lower value means a simpler ratio. For example, h8 and h12 have the
frequency ratio `12/8 = 3/2`, so their distance is `log2(3 * 2)`, about
2.585. For h8 and h11, the ratio is `11/8`, giving `log2(11 * 8)`, about
6.459. The h8–h12 relationship therefore has a smaller harmonic distance.
We use smaller distances as a consonance-oriented selection preference.

For this module's chord score, we sum the distances of every distinct pair,
counting each pair once according to the procedure developed by Tenney in 
[*On "Crystal Growth" in Harmonic Space*]
(https://www.plainsound.org/pdfs/CrystalGrowthJTeng.pdf):

`S = D(p1, p2) + D(p1, p3) + D(p2, p3) + ...`

When adding a pitch to an existing group, only its distances to the existing
pitches change the total. Selecting the candidate with the lowest sum gives
the **lowest possible total for that next addition**, with the existing group
held fixed. This is a greedy procedure, not a guarantee of the lowest score
among all possible chords of the final size. This can favor an odd
harmonic over an even one: h15, for example, forms simple ratios with h10 and
h12, so harmonic number or even/odd status alone does not determine the order.

Tenney connected harmonic relations with questions of musical perception;
we should not reduce his broader ideas to a universal "consonance calculator."
The distance formula used here measures ratio complexity, not acoustic
roughness or a guarantee of how consonant a sound will seem. Sine waves
make the selected frequency relationships easy to hear; richer oscillator
spectra introduce additional relationships between their own partials.

## Species counterpoint and cantus firmus

These modules apply these rules for measuring consonance to a compositional 
system inspired by *species counterpoint*. Species counterpoint is a pedagogical 
approach to combining independent melodic lines, using progressively different 
rhythmic relationships against a foundational melody called a *cantus firmus*. 
It considers both the shape of each line and the intervals formed between lines. 
Rather than organizing music chiefly as a succession of chord labels, as in 
modern Roman-numeral or functional-harmony analysis, it emphasizes the 
interaction of melodic voices.

Otonal Cantus supplies one foundational line. Otonal Quantizer can help shape
additional voices around it, and Otonal Generator provides another way to
explore vertical combinations. The modules do not enforce the full rhythmic,
voice-leading, and inter-voice rules of any particular species by themelves, but
combined with generative melody generator modules or sequencer modules, something
similar can be achieved.

# Otonal Cantus

Otonal Cantus generates a melody and sends its pitches to a VCO as 1 V/octave
control voltage. An external clock advances the melody, one note at a time.
The module can repeat a melody, generate a new one each time through, or stop
at the end.

## Melodic rules and preferences

Otonal Cantus adapts cantus firmus ideas to the 8–15 scale; it creates one
melodic line, not a complete counterpoint. Its required rules are:

- Use 3–64 notes from the 8–15 scale, including octave copies where needed.
  The available range runs from h15 below the tonic through h9 above its octave.
- Start and end on the same h8 tonic.
- Approach the final h8 by one scale step: from h9 above or h15 below.
- Do not repeat a pitch immediately. Limit each move to four scale steps and
  no more than 750 cents.
- Have exactly one highest note, occurring between the first and last notes.
  The generator places it roughly in the middle third of the melody.

The generator also **prefers**, rather than guarantees, these characteristics:

- About 55–65% of moves are steps.
- After a leap of three or more scale steps, move one step in the opposite
  direction. Avoid consecutive leaps in the same direction.
- Avoid excessive zigzags, repeated mechanical patterns, and a monotonic
  three-note outline of h8, h10, and h12.

A length of about 10–14 notes is a useful starting point,
but the module allows shorter and longer melodies. For short *cantus firmi*,
the step proportion, leap recovery, and contour or pattern preferences may
be especially difficult to satisfy. These are preferences at every length, not
strict rules that suddenly switch off for short melodies; the required rules
above still apply. The three-note result is h8–h9–h8.

## Quick start - Creating a cantus firmus

1. Add **soccocore Otonal Cantus**, a clock, a VCO, a VCA, and an audio output
   module to your Rack patch.
2. Set **STEPS** to between 10 and 14 and the switch to **END**.
3. Connect **GATE** to the VCA's CV input. This keeps the VCA open while the
   cantus is playing and closes it when the cantus stops.
4. Connect **OUT** to the VCO's **1 V/oct** input. Connect the VCO's audio
   output through the VCA to your audio output.
5. Connect the clock's trigger output to **CLOCK**. Start the clock. You should
   hear a melody of the length selected, beginning and ending on the h1 pitch.

To play a new cantus, send a trigger signal to the **RESET** input.

## Steps

The **STEPS** knob selects a melody length from **3 to 64 notes**. The red
display shows the current step / selected length, for example ` 4/32`.
The current step reads `-` before playback and when stopped and the status 
light at the bottom of the module turns red.

If you change the length while playing, the module generates a replacement 
cantus and starts it on the next clock.

### Steps CV

Patch a control voltage into the input below the Steps knob to select the
length externally. A connected cable overrides the knob:

| Input voltage | Selected steps |
| --- | ---: |
| 0 V or below | 3 |
| 10 V or above | 64 |

Voltages between 0 and 10 V are mapped linearly and rounded to the nearest
whole step. The knob dims while the cable is connected. Changing Steps CV 
in **END** mode after the cantus finishes does not restart playback.

## Playback modes

The horizontal switch selects the behavior at the end of a melody:

- **LOOP** (left): repeat the current melody.
- **NEW** (center): prepare another melody and begin it on the clock after
  the last note.
- **END** (right): hold the final note until the following clock, then stop.
  OUT and GATE become 0 V and the status light turns red. Further clocks and
  mode changes do not restart the stopped melody; send RESET.

## Inputs and outputs

### CLOCK

Each rising trigger advances the melody by one note. A connected signal that 
is already high must fall and rise again to produce a new trigger.

### RESET

A rising trigger requests a freshly generated melody and rearms playback.
RESET alone does not change the current pitch. The first following CLOCK begins
a new cantus.

Saving a patch preserves the active melody and playback position. If you save
with a Steps change or RESET replacement still pending, the module generates
that replacement again when the patch reopens. A pending RESET also preserves
its clock count and begins a new cantus on the next clock.

### OUT

OUT provides a held **1 V/octave pitch CV** for a VCO. Harmonic 8 is 0 V,
normally C4 with a VCO at Rack's default tuning. Some notes, including the
harmonic 15 below the root, use negative voltages.

OUT holds a 0 V when stopped. Because 0 V is a valid pitch while playing,
use GATE to end a cantus.

### GATE and status light

GATE is a steady **10 V** while a cantus is playing and **0 V** when stopped.
The unlabeled light below GATE is **green** while running and **red** while
stopped. GATE does not pulse for individual notes.

## Troubleshooting

- **No sound:** Check the clock is running, OUT is connected to the VCO's
  pitch input, and the VCO's audio reaches an open VCA and audio output.
- **The melody stopped:** In END mode, send RESET and then CLOCK after the new
  melody is ready.
- **Changing the knob has no effect:** A cable in the Steps CV input overrides
  it. Unplug the cable to use the knob.
- **The new melody has not started yet:** Generation runs in the background;
  wait briefly and send another clock.
- **A generation or saved-state error occurred:** Send RESET to retry. Details
  are written to Rack's log.

# Otonal Quantizer

With **DENSITY** turned fully clockwise, the module works as a quantizer,
quantizing incoming 1 V/octave signal to the nearest otonal pitch. 

When **DENSITY** is set to a lower number, the module quantizes the incoming
1 V/octave signal to the pitches most consonant to the root input, using 
the Tenney formula. If the output of a **Otonal Cantus** module is connected
to the **ROOT** input, and the output of a melody generating module triggered
by the same clock is connected to the **IN**, the outputted melody will be 
similar to first species counterpoint.

By connecting a second **Otonal Quantizer** in this manner and connecting the
**OUT** output of the first quantizer to the **OMIT** input of the second 
quantizer, a three part harmony with independent voices similar to species
counterpoint harmony can be created.

## Quick start - Creating a 3 part harmony

1. Add three **Otonal Cantus** modules, two **Otonal Quantizers**, three
   VCOs, three VCAs, and an audio mixer. Choose different VCOs or waveforms to give
   each voice its own timbre.
2. Set all three Cantus modules to the same number of **STEPS** and to
   **END** mode. Connect the same clock to all three **CLOCK** inputs.
   Send a shared reset trigger to their **RESET** inputs before starting
   the clock to align their first steps.
3. Use the first Cantus as the reference voice: connect its **OUT** to
   both quantizers' **ROOT** inputs and to the first VCO's **1 V/oct** input.
4. Connect the second Cantus **OUT** to the first quantizer's **IN**, and
   the third Cantus **OUT** to the second quantizer's **IN**.
5. Set both quantizers' **DENSITY** knobs to **3**.
6. Set both quantizers' **OMIT** switches to **ON** to exclude the cantus
   pitch from the added voices.
7. Connect the first quantizer's **OUT** to the second quantizer's **OMIT**
   input to also exclude the first added voice's pitch class.
8. Connect the first quantizer's **OUT** to the second VCO's **1 V/oct**
   input and the second quantizer's **OUT** to the third VCO's **1 V/oct**
   input.
9. Connect each VCO's audio output to its own VCA's audio input. Connect
   the first, second, and third Cantus **GATE** outputs to the CV inputs
   of the corresponding VCAs.
10. Connect the VCA audio outputs to separate mixer channels and adjust
    their levels to balance the three voices.

This creates a three-part harmony with a cantus and two added melodic voices.
The three voices can have different timbres, making each melodic line easier
to hear; try a sine wave for one voice, a triangle for another, and a saw for
the third.

## Controls

### DENSITY and CV

The **DENSITY** knob selects how many pitches besides the root to enable,
from **1 to 7**. They are taken in order from Tenney's sum of harmonic distance
method as described in the table below, so 1 adds only the first pitch in the 
row and 7 enables the whole scale.

A cable in the CV input under the knob overrides the knob: 0 V or below selects 1, 5 V
selects 4, and 10 V or above selects 7, rounded to the nearest whole number.
The knob dims while a cable is connected.

With no ROOT cable, the h8 table row supplies the selection order, beginning
with h8 itself. Density 1 enables h8 and h12, and density 7 enables all eight
pitches. There is no root pitch to remove in this mode.

### Harmony table

| Root | 1 | 2 | 3 | 4 | 5 | 6 | 7 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| h8 | 12 | 10 | 15 | 9 | 14 | 11 | 13 |
| h9 | 12 | 15 | 10 | 8 | 14 | 11 | 13 |
| h10 | 15 | 12 | 8 | 9 | 14 | 11 | 13 |
| h11 | 8 | 12 | 10 | 15 | 9 | 14 | 13 |
| h12 | 8 | 10 | 15 | 9 | 14 | 11 | 13 |
| h13 | 8 | 12 | 10 | 15 | 9 | 14 | 11 |
| h14 | 8 | 12 | 10 | 15 | 9 | 11 | 13 |
| h15 | 10 | 12 | 8 | 9 | 14 | 11 | 13 |

For example, with an h12 root and DENSITY at 4, the enabled pitches are
h8, h10, h15, and h9, plus h12 unless OMIT is on. The table applies in every octave.

### OMIT switch and input

With the **OMIT** switch **OFF** (up), the root pitch itself is enabled. With
it **ON** (down), the root is removed, and the OMIT input below the switch
takes effect.

The OMIT input takes a polyphonic 1 V/octave signal, such as other voices in
the patch. While the switch is on, each channel is snapped to its nearest 8–15 harmonic, and
that harmonic is removed from the enabled pitches in every octave. The intended purpose
of the omit input is to ensure that separate voices do not overlap. DENSITY
still selects from the start of the table row first, so removals can leave
fewer pitches than the knob shows. The input has no effect while the switch is off.
With no ROOT cable, the switch removes only pitches supplied to OMIT; if OMIT
is also unconnected, the switch has no effect.

If the OMIT input removes every enabled pitch, each OUT channel holds its last pitch,
provided that pitch is among the table pitches DENSITY selects. Otherwise, it
moves to the nearest of those pitches. The output follows IN again as soon as
a pitch becomes available.

### Manual exclusions

Click a harmonic in the display to exclude it in every octave; click it again
to restore it. Exclusions apply after DENSITY chooses pitches, so they do not
cause replacement pitches to be selected. They also apply to the root, even
when OMIT is off. At least one harmonic must remain available. Your exclusions
are saved with the patch and reset when the module is reset.

If manual exclusions and OMIT leave no selected pitch, OUT holds the nearest
manually available pitch to its previous output. It prefers pitches selected by
DENSITY, but if none are manually available it uses another manually available
pitch, temporarily overriding DENSITY or OMIT.

## Inputs and outputs

### ROOT

A 1 V/octave root, normally the cantus firmus from Otonal Cantus OUT. The voltage is
snapped to the nearest 8–15 harmonic in any octave; that pitch becomes the
root, and the enabled pitches are updated whenever it changes. With no cable,
there is no root; the h8 table row is used for the selection order instead.
Note that Otonal Cantus outputs 0 V when stopped.

### IN and OUT

IN is the 1 V/octave pitch to quantize. OUT is the nearest enabled pitch in
any octave, measured in log pitch, using the exact harmonic ratio; an exact
midpoint resolves downward. IN is polyphonic, and OUT has the same number of
channels. When the module is bypassed, IN passes straight to OUT.

## Display

The display shows one octave of the scale, from h8 at the bottom to h16 at the
top. Unlike a keyboard, the rows are spaced by pitch: each cell's height is
the interval to the next harmonic, so h8–h9 (204 cents) is about twice as tall
as h15–h16 (112 cents).

The harmonic number is at the left. The root cell has a red outline when a
ROOT cable is connected; there is no outline when ROOT is unconnected. As on
Rack's Fundamental Quantizer:

- **Bright yellow**: a pitch an input channel is currently quantized to.
- **Dark yellow**: enabled.
- **Dark red**: manually excluded, or selected by DENSITY but removed by the OMIT input.
- **Gray**: disabled.

# Otonal Generator

Otonal Generator generates a polyphonic chord in the fixed C-based harmonic
series.

Connect a 1 V/oct pitch to **ROOT**. Connect **OUT** to a polyphonic
oscillator, or pair **FIXED** and **GATE** with a polyphonic oscillator and
envelope or VCA. VCV Split separates a polyphonic cable into individual
channels; VCV Merge combines channels. The ROOT input uses its first
channel and snaps to the nearest harmonic from h1 (-3 V) to h15
(approximately 0.907 V). Voltages below -3 V select h1. Voltages above 1 V
are reduced by whole volts into the h8–15 octave before snapping; for example,
2 V selects h8. Exactly 1 V is not folded and selects h15. With no cable, the
root is h1. A connected 0 V selects h8. Output pitches use fixed C-based tuning.

**DENSITY** selects 1–15 active notes. By default, the selected root is the
first note, so density 1 outputs only that harmonic.
The CV input below the knob overrides it: 0 V or below selects 1 note, 5 V
selects 8, and 10 V or above selects 15, with intermediate values rounded to
the nearest whole number. The knob dims while the input is connected.

## Quick start

1. Connect an **Otonal Cantus** module's **OUT** to Otonal Generator **ROOT**.
2. Connect a clock to Cantus **CLOCK** and send a trigger to **RESET** to
   prepare a melody.
3. Set the Generator's **DENSITY** to **9**, leaving its density CV input
   unpatched.
4. Connect Generator **OUT** to a polyphonic VCO's **1 V/oct** input.
5. Connect the VCO's polyphonic audio output directly to **Audio-2's** left
   input and select your audio device.
6. Start the clock with Audio-2's level low and bring it up gradually: summing nine
   voices can produce a loud signal.

Each cantus note becomes the root reference for a nine-note harmonic chord.
Try different VCO waveforms and adjust **DENSITY** to explore the sound.

## Note order

Starting with the root, each additional note is chosen from the available
h1–h15 harmonics, including notes below the root. For each candidate, the
module sums its Tenney harmonic distance to every note already selected.
For a reduced frequency ratio `a/b`, the distance is `log2(a*b)`. The note
with the lowest sum is added; ties favor the lower harmonic number. The
actual octaves are used, not octave-equivalent pitch classes.

For example, with no input, the first notes are h1, h2, h4, h8, h6, and
h12. Increasing density adds one note without removing any existing note
while the input stays the same. The order is greedy: it minimizes the score
at each step, not necessarily the total score among all possible chords.
It is a harmonic-ratio measure, not a physical roughness measurement.

## Outputs

**FIXED** and **GATE** always have 15 channels in fixed h1-to-h15 order.
Every FIXED channel carries its harmonic's voltage. Each matching GATE channel
is 10 V for a selected note or 0 V for an inactive or excluded note. Use VCV
Split on each output to connect individual pitch/gate pairs.

**OUT** sends only the selected pitches, sorted from low to high. Adding
a lower pitch can move other notes to different channel numbers. The GATE
output matches FIXED channels, not OUT channels.

## Harmonic selection

Click a harmonic on the display to exclude or re-enable it; Shift-click to
select only that harmonic. The module's right-click menu can enable all,
h8–h15, odd, or even harmonics. At least one harmonic must remain enabled.
Selections are saved with the patch.

Exclusions apply before note selection. Density counts only enabled pitches,
up to the number available. If the root is excluded, it remains a virtual
reference for the Tenney calculation but is not output. For example, with
h8–h15 enabled and no input, density 8 selects all eight upper harmonics.
Excluded harmonics are absent from OUT and their FIXED gates are low.

The display shows harmonics 1–15 from bottom to top. Yellow cells are active,
gray cells are enabled but inactive, and dark red cells are excluded.
The red outline marks the root, even if it is excluded.