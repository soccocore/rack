# Otonal Cantus

Otonal Cantus generates a melody and sends its pitches to a VCO as 1 V/octave
control voltage. An external clock advances the melody, one note at a time.
The module can repeat a melody, generate a new one each time through, or stop
at the end.

## About Otonal Music and Fuxian Counterpoint

*Otonality* is a just-intonation concept named by composer Harry Partch. An
otonal chord draws its pitches from harmonics (overtones) of a common
fundamental. This module uses harmonics 8 through 15 of that series as a
microtonal melodic scale:

![Treble-clef notation of harmonics 8 through 15 on C, followed by the octave C](res/otonal-scale.svg)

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

*Fuxian counterpoint* refers to principles of species counterpoint associated
with Austrian composer and theorist Johann Joseph Fux and his 1725 treatise
*Gradus ad Parnassum*. Rather than treating harmony as a sequence of vertical
chords (like modern Roman numeral analysis or functional harmony), Fuxian
harmony emerges from the horizontal interaction of independent melodic lines.
A *cantus firmus* is a foundational melody to which other lines can be added.

This generator adapts cantus firmus ideas to the 8–15 scale; it creates one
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

## Quick start

1. Add **soccocore Otonal Cantus**, a clock, a VCO, a VCA, and an audio output
   module to your Rack patch.
2. Connect the clock's trigger output to **CLOCK**.
3. Connect **OUT** to the VCO's **1 V/oct** input. Connect the VCO's audio
   output through the VCA to your audio output.
4. Connect **GATE** to the VCA's CV input. This keeps the VCA open while the
   cantus is playing and closes it when the cantus stops.
5. Set **STEPS** to 3 and the switch to **LOOP**. Start the clock. You should
   hear three pitches repeating: harmonic 8, harmonic 9, harmonic 8.

On a newly added module, OUT and GATE are 0 V and the bottom status light is
red. Once the first melody is ready, a clock starts playback; the light turns
green and GATE rises to 10 V. If an initial automatic generation is still in
progress, its first clock is remembered. If you have changed Steps or sent
RESET before starting, any remembered clock is cleared. Send a new clock after
the replacement is ready.

## Steps

The **STEPS** knob selects a melody length from **3 to 64 notes**. The red
display shows the selected length. If you change the length while playing,
the module generates a replacement and starts it on the next clock after it
is ready. Until then, the current melody continues.

The display shows the *selected* length, so it can temporarily differ from
the length of the melody currently playing.

### Steps CV

Patch a control voltage into the input below the Steps knob to select the
length externally. A connected cable overrides the knob:

| Input voltage | Selected steps |
| --- | ---: |
| 0 V or below | 3 |
| 5 V | 34 |
| 10 V or above | 64 |

Voltages between 0 and 10 V are mapped linearly and rounded to the nearest
whole step. The knob dims while the cable is connected, even if the voltage is
0 V. You can still adjust it; its setting takes over when you unplug the
cable. Changing Steps CV while End mode is stopped does not restart playback.

## Playback modes

The horizontal switch selects the behavior at the end of a melody:

- **LOOP** (left): repeat the current melody.
- **NEW** (center): prepare another melody and begin it on the clock after
  the last note. If the replacement is not ready yet, the current melody
  continues looping until a successor can start at a boundary.
- **END** (right): hold the final note until the following clock, then stop.
  OUT and GATE become 0 V and the status light turns red. Further clocks and
  mode changes do not restart the stopped melody; send RESET.

A Steps change or RESET can request a replacement in any mode. If that
replacement is ready at an End boundary, it starts on that clock rather than
stopping. If End stops while a replacement is still being prepared, send
another RESET to rearm it.

## Inputs and outputs

### CLOCK

Each rising trigger advances the melody by one note. OUT holds its pitch
between triggers. A connected signal that is already high must fall and rise
again to produce a new trigger.

### RESET

A rising trigger requests a freshly generated melody. While playing, the
current melody continues until the replacement is ready; the next clock then
starts the new melody at its first note.

When stopped, RESET rearms the module and requests a new melody, but does not
start playback by itself. Send a clock after the replacement is ready. If a
clock arrives before it is ready, send another clock afterward. If RESET and
CLOCK arrive together during playback, CLOCK advances the current melody.
Generating a new melody can produce the same result as before.

Saving a patch preserves the active melody and playback position. If you save
with a Steps change or RESET replacement still pending, the module generates
that replacement again when the patch reopens.

### OUT

OUT provides a held **1 V/octave pitch CV** for a VCO. Harmonic 8 is 0 V,
normally C4 with a VCO at Rack's default tuning. Some notes, including the
harmonic 15 below the root, use negative voltages.

OUT is also 0 V when stopped. Because 0 V is a valid pitch while playing,
use GATE or the status light to tell whether the module is running.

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

Otonal Quantizer snaps any 1 V/octave pitch to a subset of the 8–15 otonal
scale. The subset is chosen around a **root**, normally the *cantus firmus* from
Otonal Cantus: for each root pitch, a fixed harmony table lists the other pitches in the order they are enabled.

## Quick start

1. Add **soccocore Otonal Quantizer** next to an Otonal Cantus.
2. Connect Otonal Cantus **OUT** to **ROOT**.
3. Connect any pitch source, such as a random voltage or an LFO, to **IN**.
4. Connect **OUT** to a VCO's **1 V/oct** input.

With the default settings, an h8 root and a density of three, the output uses
h8, h12, h10, and h15: the tonic, fifth, major third, and major seventh.

## Controls

### DENSITY and CV

The **DENSITY** knob selects how many pitches besides the root to enable,
from **1 to 7**. They are taken in order from the root's row of the harmony
table below, so 1 adds only the first pitch in the row and 7 enables the whole
scale.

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
that harmonic is removed from the enabled pitches in every octave. DENSITY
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

Otonal Generator (previously Otonal Harmony) generates a polyphonic chord in the fixed C-based harmonic
series. It is a separate module from Otonal Quantizer. The former Otonal
Registers prototype is hidden from the module browser but remains available
to existing patches, without changing their cables.

Connect a 1 V/oct pitch to **IN**. Connect **OUT** to a polyphonic
oscillator, or pair **FIXED** and **GATE** with a polyphonic oscillator and
envelope or VCA. VCV Split separates a polyphonic cable into individual
channels; VCV Merge combines channels. The input uses its first
channel and snaps to the nearest harmonic from h1 (-3 V) to h15
(approximately 0.907 V). Voltages below -3 V select h1. Voltages above 1 V
are reduced by whole volts into the h8–15 octave before snapping; for example,
2 V selects h8. Exactly 1 V is not folded and selects h15. With no cable, the
root is h1. A connected 0 V selects h8. Output pitches use fixed C-based tuning.

**DENSITY** selects 1–15 active notes. By default, the selected root is the
first note, so density 1 outputs only that harmonic. There is no -4 V note.
The CV input below the knob overrides it: 0 V or below selects 1 note, 5 V
selects 8, and 10 V or above selects 15, with intermediate values rounded to
the nearest whole number. The knob dims while the input is connected.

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
The former ORDER switch has been removed; older Harmony patches now use
this single ordering regardless of their saved switch setting.

## Outputs

**FIXED** and **GATE** always have 15 channels in fixed h1-to-h15 order.
Every FIXED channel carries its harmonic's voltage. Each matching GATE channel
is 10 V for a selected note or 0 V for an inactive or excluded note. Use VCV
Split on each output to connect individual pitch/gate pairs.

**OUT** sends only the selected pitches, sorted from low to high. Adding
a lower pitch can move other notes to different channel numbers. The GATE
output matches FIXED channels, not OUT channels. Gates stay high while
notes are selected; they do not retrigger.

The former PITCH output is now OUT, and the VOICES switch has been removed.
In existing patches that used FIXED mode, move the PITCH cable to the new FIXED
output. GATE now uses fixed channel assignments even in patches that used
DYNAMIC mode; update those connections as needed. The module retains its
original identity in saved patches despite its new name.

In patches made with the earlier 16-channel version, the removed -4 V root
was channel 1, so fixed-channel pitch and gate assignments have shifted.
Saved density values also now select from 1–15 notes.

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

# Otonal Registers (legacy)

Otonal Registers is a separate, experimental module. Otonal Quantizer remains
available unchanged, including in existing patches.

The module uses the same fixed C-based tuning as Otonal Quantizer. ROOT selects
the current harmony; it does not transpose the fundamental. Connect Otonal
Cantus OUT to ROOT, connect a pitch source to each desired IN, and connect the
corresponding OUT to a VCO. Each active register has its own polyphonic input
and output and polyphonic OMIT input. The middle and upper registers also have
DENSITY knobs and CV inputs.

| Output | Harmonics | Voltages |
| --- | --- | --- |
| h1 OUT | 1 | -3 V, always |
| Low | 2, 3 | -2 V, approximately -1.415 V |
| Middle | 4, 5, 6, 7 | -1 V to approximately -0.193 V |
| Upper | 8 through 15 | 0 V to approximately +0.907 V |

Unlike Otonal Quantizer, each active output is limited to its own register:
each input voltage is shifted by whole volts into that register's octave
before quantization. For example, 0.585 V, 1.585 V, and -0.415 V all become
approximately -1.415 V in the low register. Octave boundaries wrap: 0.999 V
maps near the top of a register, while 1 V maps to its bottom.
The h1 output is constant and does not have an input or OMIT control.

## ROOT and DENSITY

The shared ROOT input snaps to the nearest 8–15 harmonic in any octave.
The switch includes the root's octave-equivalent pitch in each register when
one exists: up is ON, down is OFF. For example, h9 has no octave-equivalent
in the h2–3 or h4–7 register, so the switch does not remove a pitch there.
The h1 output is unaffected.

The low register always selects one pitch besides the root. The DENSITY knobs
select 1–3 pitches besides the root in the middle register and 1–7 in the
upper register. Where the root belongs to the register, it is selected
separately when ROOT is on. A connected density CV input overrides its knob,
mapping 0–10 V across the control's range.

The upper register uses the harmony table from Otonal Quantizer. The low and
middle registers rank their candidates against the upper register's **enabled**
pitches after OMIT, rather than its currently sounding pitches. For each
candidate, each upper pitch's table row gives a rank for the candidate's
octave-equivalent harmonic; the ranks are summed, with lower totals preferred.
Ties favor the lower harmonic. If upper OMIT removes every upper choice, the
ranking uses the upper selection from before omission, just as the upper
output falls back to that selection.

## OMIT and fallback

Each OMIT input works whenever connected, independently of the ROOT switch.
Its channels are snapped to the nearest 8–15 pitch class, and matching
pitches are removed from that register in every octave. Use VCV Merge to
combine separate mono pitch sources into a polyphonic cable; stacking cables
on the input adds voltages rather than supplying separate pitches.

If OMIT removes every selected pitch, each output channel holds its last pitch
if it belongs to that register's selection before omission; otherwise it
moves to the nearest pitch in that selection. Thus a pitch removed by OMIT can
still sound as a fallback. Once a pitch is available, the output follows IN.

The displays show harmonics 2–3, 4–7, and 8–15 from left to right, spaced by
their harmonic pitch intervals. Yellow shows enabled or playing pitches, dark
red shows pitches removed by OMIT, and the red outline marks the root wherever
it exists in a register.
