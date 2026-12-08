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

> **Pitch CV is not audio.** A VCO continues sounding at its 0 V pitch when
> OUT is 0 V. Use GATE with a VCA if you want silence when the cantus stops.
> GATE stays high between notes; use a separate clock or trigger-driven envelope
> if you want a separate articulation for each note.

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
