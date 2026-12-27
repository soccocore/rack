# Bowed Strings R8.2: listening guide

72 files in eight folders, 36 minutes. This guide says what each file contains and what to listen
for. The questions come first, because only listening can answer them.

**Nobody has listened to these files yet.** They were made and measured by a program that cannot
hear. It checked levels, clicks, pitch and spectra. Whether this is a convincing cello, and whether
the ponticello is one, is for the Maestro to decide.

## How the files were made

- The module's own code played everything, through its normal knobs, ranges and voltages. R8.1.1 examples come from the frozen previous version.
- Dry: no reverberation, equaliser, compression or other effect. Mono, 48 kHz, 24 bit.
- **One gain for each folder**, set from its loudest moment. Levels can be compared inside a folder, not between folders. No file was normalised by itself.
- The only editing is a 50 ms fade where an example is cut while strings still ring.
- All material is original and purely diagnostic.

**Start with the volume low** for G03 and G04. Their last thirds are far louder than their beginnings.

LEVEL is turned down in folders B, C, E, F and H and in those two files, so that the module's output
limiter is never reached.

## What to listen to first

### 1. Sul ponticello: F01 to F04, then F13 and H4

One held note per string travels from *sul tasto* through *ordinario* to the bridge, beyond it, and back.

- Is this *sul ponticello*, or only a thinner tone?
- Around 0:24 to 0:26 the string tips from one slip per vibration to several (F03: more slowly, until about 0:32). **Is that moment a musical turning point, or a switch?**
- Does the A string (F04) stay too tame at the bridge? Its upper partials are measurably weaker than on the other strings.
- F13: at which second does it stop being a cello?

### 2. Resonant, hollow or restless: C01, C02, B01, A01 to A04

Each of A01 to A04 plays R8.1.1, then R8.2, then R8.2 with the unplayed strings damped. C01 plays each note
twice: strings free, then damped.

- Notes that match an open string swell and fade while they are held, because the player's finger moves by a cent or two. Exactly in tune they are softer. After the bow, they ring on. The bridge of a real cello shows the same peaks and notches, but **does it sound like resonance here, like a hole, or like unrest?**
- C01 (a player with a steady finger): compare G3 and D4 with free and with damped strings. These two are the extreme cases.
- B01: D3 on the C and on the G string surges by more than 10 dB, because the free open D has the same pitch. The open D itself is steady. A living instrument, or too much?
- If the damped version is better, how far left of centre should *Sympathetic strings* stand by default?

### 3. Legato and crossings: A08, D03, D06, H3

- Does the line stay connected across strings?
- D03: R8.1.1 is measurably smoother in this very fast alternation, because it had only one string. Is R8.2 clear enough?
- Does the old note leave at the right moment?
- **Low strings start slowly**: C needs about 0.16 s, G about 0.07 s to vibrate regularly (A01, A02, H3). Does the start sound like a bow taking hold, or late?

### 4. The cello itself: H1, A07, B05

- Would you accept H1 as the cello of the quartet?
- A07: does a held note stay interesting for 24 seconds?
- B05: is *sul C* recognisable against the automatic choice?

### 5. High register: A05, A06

- There is 5 to 6 dB more bow noise between the partials than in R8.1.1. Breath, or dirt?

### 6. The ranges: G01, G13, H6, H7

- G01 must sound three times the same.
- G13 and H6: one instrument changing, or several sounds?

A short note is enough, for example "F03, 0:24, too abrupt" or "C01, G3 free: hollow".

## What the measurements can and cannot tell

They can say that notes are in tune, that nothing clicks, that partials belong to the string and that the
level stays even. They cannot say that a sound is beautiful, credible or worth keeping.

---

# The files

## A. Regression comparisons, R8.1.1 against R8.2

Folder `A-regression`. Common gain: 0 dBFS = 6.77 V at the AUDIO output.

**A01-open-low-C.wav** (33 s)  
Varies: engine. Settings: C2 on the open C string, defaults, CLASS.  
Listen for: attack, body of the tone, evolution while held, release.

- 0:00.4 R8.1.1
- 0:11.4 R8.2
- 0:22.4 R8.2, unplayed strings damped

**A02-G2.wav** (27 s)  
Varies: engine. Settings: G2, defaults.  
Listen for: attack, body of the tone, evolution while held, release.

- 0:00.4 R8.1.1
- 0:09.4 R8.2
- 0:18.4 R8.2, unplayed strings damped

**A03-D3.wav** (27 s)  
Varies: engine. Settings: D3, defaults.  
Listen for: attack, body of the tone, evolution while held, release.

- 0:00.4 R8.1.1
- 0:09.4 R8.2
- 0:18.4 R8.2, unplayed strings damped

**A04-A3.wav** (27 s)  
Varies: engine. Settings: A3, defaults.  
Listen for: attack, body of the tone, evolution while held, release.

- 0:00.4 R8.1.1
- 0:09.4 R8.2
- 0:18.4 R8.2, unplayed strings damped

**A05-A4.wav** (16 s)  
Varies: engine. Settings: A4 (stopped A string), defaults.  
Listen for: attack, body of the tone, evolution while held, release.

- 0:00.4 R8.1.1
- 0:08.4 R8.2

**A06-high-register-E5-A5-C6.wav** (19 s)  
Varies: engine. Settings: E5, A5, C6 separately bowed, vibrato about 12 cents.  
Listen for: whether high notes sound bowed and alive rather than static.

- 0:00.4 R8.1.1
- 0:10.1 R8.2

**A07-long-evolving-sustain-E3.wav** (56 s)  
Varies: engine. Settings: E3 held for 24 s, infinite bow, defaults.  
Listen for: attack, body of the tone, evolution while held, release.

- 0:00.4 R8.1.1
- 0:28.4 R8.2

**A08-legato-phrase.wav** (24 s)  
Varies: engine. Settings: original legato phrase in D minor, automatic string choice, light vibrato.  
Listen for: connection between notes; string changes; no slides, no re-attacks.

- 0:00.4 R8.1.1
- 0:12.3 R8.2

**A09-bow-reversals-A2.wav** (38 s)  
Varies: engine. Settings: A2 held 16 s, finite bow, bow speed x1.5: the bow turns by itself.  
Listen for: whether bow changes are smooth and natural.

- 0:00.4 R8.1.1
- 0:19.4 R8.2

**A10-rosin-rich-attacks.wav** (12 s)  
Varies: engine. Settings: detached notes, Rosin raised by the same friction amount in both engines.  
Listen for: grain and bite of each attack.

- 0:00.4 R8.1.1
- 0:06.5 R8.2

## B. String identity

Folder `B-string-identity`. Common gain: 0 dBFS = 5.46 V at the AUDIO output. LEVEL is at -6 dB throughout this group.

**B01-D3-on-C-G-D.wav** (20 s)  
Varies: the string. Settings: D3, same musician and dynamics, STRING forced.  
Listen for: one pitch, but a different vibrating system each time: weight, colour, ring.

- 0:00.4 D3 on C
- 0:07.0 D3 on G
- 0:13.6 D3 on D (open)

**B02-A3-on-C-G-D-A.wav** (27 s)  
Varies: the string. Settings: A3, same musician and dynamics, STRING forced.  
Listen for: one pitch, but a different vibrating system each time: weight, colour, ring.

- 0:00.4 A3 on C
- 0:07.0 A3 on G
- 0:13.6 A3 on D
- 0:20.2 A3 on A (open)

**B03-D4-on-D-A.wav** (14 s)  
Varies: the string. Settings: D4, same musician and dynamics, STRING forced.  
Listen for: one pitch, but a different vibrating system each time: weight, colour, ring.

- 0:00.4 D4 on D
- 0:07.0 D4 on A

**B04-open-versus-stopped.wav** (39 s)  
Varies: open or stopped. Settings: G2, D3 and A3, each open and then stopped on the string below.  
Listen for: brilliance and length of ring of the open string.

- 0:00.4 G2 open G
- 0:06.8 G2 stopped on C
- 0:13.2 D3 open D
- 0:19.6 D3 stopped on G
- 0:26.0 A3 open A
- 0:32.4 A3 stopped on D

**B05-phrase-sul-C-auto-damped.wav** (40 s)  
Varies: string choice and sympathetic strings. Settings: original phrase between C2 and C3, light vibrato.  
Listen for: sul C against automatic choice; what the free strings add.

- 0:00.4 entirely on the C string
- 0:13.6 automatic string choice
- 0:26.8 automatic, unplayed strings damped

## C. Sympathetic resonance

Folder `C-sympathetic-resonance`. Common gain: 0 dBFS = 4.51 V at the AUDIO output. LEVEL is at -6 dB throughout this group.

**C01-harmonic-relationships.wav** (46 s)  
Varies: sympathetic strings free or damped. Settings: A2, G3 and D4, which share partials with open strings; Intonation spread 0; 3 s bowed, 4 s of ring.  
Listen for: while bowed: the shared partial moves into the open string; after the bow: the open string goes on singing.

- 0:00.4 A2, strings free
- 0:07.9 A2, strings damped
- 0:15.4 G3, strings free
- 0:22.9 G3, strings damped
- 0:30.4 D4, strings free
- 0:37.9 D4, strings damped

**C02-slightly-detuned.wav** (26 s)  
Varies: distance from the open A. Settings: A2 (its second partial is the open A) at 0, +7, +14 and +30 cents, Direct pitch.  
Listen for: resonance fades within about ten cents: it depends on frequency, not on note names.

- 0:00.4 A2 +0 cents
- 0:06.8 A2 +7 cents
- 0:13.2 A2 +14 cents
- 0:19.6 A2 +30 cents

**C03-otonal-series.wav** (28 s)  
Varies: sympathetic strings free or damped. Settings: harmonics 8 to 16 of C1 (C3 to C4), pure fifths tuning, detached.  
Listen for: which harmonics wake the open strings, and how they colour the rests.

- 0:00.4 8 9 10 11 12 13 14 15 16, strings free
- 0:13.8 8 9 10 11 12 13 14 15 16, strings damped

**C04-sustain-and-release.wav** (38 s)  
Varies: Sympathetic strings. Settings: G2 bowed on the stopped C string for 4 s, then 8 s of release.  
Listen for: length and colour of the ring.

- 0:00.4 natural
- 0:12.8 damped
- 0:25.2 ELEC: open strings lose energy far more slowly

**C05-a-string-left-ringing.wav** (16 s)  
Varies: nothing: one natural instrument. Settings: open G bowed 2 s, crossing to B3 on the A string for 1.2 s, bow off; then the same with open D and stopped C.  
Listen for: the string the bow has left goes on under the new note.

- 0:00.4 open G, then B3
- 0:08.0 open D, then E2 on C

**C06-standard-versus-pure-fifths.wav** (45 s)  
Varies: tuning of the open strings. Settings: double stops C-G, G-D, D-A, then harmonics 9, 12, 13.5 and 18 of C1.  
Listen for: beating of equal-tempered fifths against still pure fifths; ring of the harmonics.

- 0:00.4 standard
- 0:22.6 pure fifths from C

**C07-otonal-scordatura.wav** (35 s)  
Varies: sympathetic strings free or damped. Settings: custom tuning C2 G2 Bb2-31 E3-14: harmonics 4 6 7 10; melody on harmonics 8 to 20.  
Listen for: an instrument whose open strings are a harmonic chord.

- 0:00.4 4:6:7:10, strings free
- 0:17.8 4:6:7:10, strings damped

## D. Legato and crossings

Folder `D-legato-and-crossings`. Common gain: 0 dBFS = 6.48 V at the AUDIO output.

**D01-same-string-legato.wav** (16 s)  
Varies: engine. Settings: E3 F#3 G3 A3 G3 F#3 E3 slurred, then the open D.  
Listen for: fingers falling and lifting on one string.

- 0:00.4 R8.1.1
- 0:08.7 R8.2

**D02-slow-crossings.wav** (18 s)  
Varies: engine. Settings: slurred F#3 (D) and B3 (A), one second each.  
Listen for: the bow rolling to the next string, the old one fading.

- 0:00.4 R8.1.1
- 0:09.5 R8.2

**D03-fast-crossings.wav** (13 s)  
Varies: engine. Settings: the same two notes, eight per second.  
Listen for: clarity without clicks or gaps.

- 0:00.4 R8.1.1
- 0:07.1 R8.2

**D04-crossings-with-bow-changes.wav** (10 s)  
Varies: nothing. Settings: G2 D3 B3 D3 pattern, every note a new stroke in the opposite direction.  
Listen for: crossing and change of direction as one movement.


**D05-leaps.wav** (20 s)  
Varies: engine. Settings: C2 to A3 and back, G2 to E4 and back.  
Listen for: strings in between stay silent.

- 0:00.4 R8.1.1
- 0:10.5 R8.2

**D06-bariolage.wav** (9 s)  
Varies: nothing. Settings: stopped notes on the A string against the open D, six per second, slurred.  
Listen for: two strings ringing into each other.


**D07-return-to-a-ringing-string.wav** (17 s)  
Varies: time away from the string. Settings: open G, a short note on D or A, back to the open G; away 0.25 s, 0.5 s, 1 s.  
Listen for: the string is taken up again while it still vibrates: no fresh attack.

- 0:00.4 away 0.25 s
- 0:05.5 away 0.50 s
- 0:10.8 away 1.00 s

**D08-glissando.wav** (13 s)  
Varies: nothing. Settings: D3 to E4 and back in 9 s through V/OCT, past the open A; Portamento 0.  
Listen for: one continuous pitch on one string, no steps and no string change.


**D09-open-and-stopped.wav** (11 s)  
Varies: nothing. Settings: legato line alternating open strings and fingers, no vibrato.  
Listen for: open strings do not stick out; fingers do not dull the line.


## E. Double stops and inclination

Folder `E-double-stops-and-inclination`. Common gain: 0 dBFS = 4.65 V at the AUDIO output. LEVEL is at -6 dB throughout this group.

**E01-two-open-strings.wav** (21 s)  
Varies: the pair of strings. Settings: INCL half a string away from the played string, CONT.  
Listen for: two strings, one bow: balance and breathing.

- 0:00.4 open C and G
- 0:07.3 open G and D
- 0:14.2 open D and A

**E02-stopped-with-open-neighbour.wav** (26 s)  
Varies: note and neighbour. Settings: a fingered note with the open string above or below.  
Listen for: a drone that belongs to the same instrument.

- 0:00.4 E3 on D, open A
- 0:06.6 E3 on D, open G
- 0:12.8 B3 on A, open D
- 0:19.0 C#3 on G, open D

**E03-slow-roll-through-both-strings.wav** (19 s)  
Varies: bow inclination. Settings: INCL knob turned slowly from the D string to the A string and back in 16 s, open strings.  
Listen for: one string, both, the other: a continuous change of balance.

- 0:00.4 D string, slowly over to A, and back

**E04-rocking.wav** (20 s)  
Varies: speed of the rocking. Settings: INCL modulated by a sine around the middle of D and A: 0.7 Hz, then 3 Hz.  
Listen for: a rocking bow, not a tremolo of volume.

- 0:00.4 0.7 Hz
- 0:09.8 3 Hz

**E05-inclination-replaced-by-CV.wav** (21 s)  
Varies: nothing. Settings: INCL in Replace: a slow wandering voltage (0 V C, 1 V G, 2 V D, 3 V A) over four open strings.  
Listen for: the bow goes where the voltage says; strings left behind ring on.


**E06-experimental-inclination.wav** (26 s)  
Varies: bridge curve and speed of the bow's rotation. Settings: ELEC: bridge flattened until the bow holds four strings; then inclination at 12 Hz.  
Listen for: beyond the real instrument: a bowed four-note chord, and fast strumming with the bow.

- 0:00.4 bridge curve from real to level
- 0:13.9 inclination swinging over all strings, 1 to 12 Hz

## F. Sul ponticello (priority)

Folder `F-sul-ponticello`. Common gain: 0 dBFS = 6.92 V at the AUDIO output. LEVEL is at -6 dB throughout this group.

**F01-continuum-C-string.wav** (60 s)  
Varies: POSITION only, continuously. Settings: one held note, ELEC range so that the whole path lies on one knob; force, speed and slip rate are the musician's.  
Listen for: a gradual path: the fundamental recedes, partials take over, and it all comes back.

- 0:00.4 sul tasto
- 0:08.9 ordinario
- 0:17.4 bright ordinario
- 0:25.9 sul ponticello
- 0:34.4 molto sul ponticello
- 0:42.9 extreme (ELEC)
- 0:53.4 ordinario again

**F02-continuum-G-string.wav** (60 s)  
Varies: POSITION only, continuously. Settings: one held note, ELEC range so that the whole path lies on one knob; force, speed and slip rate are the musician's.  
Listen for: a gradual path: the fundamental recedes, partials take over, and it all comes back.

- 0:00.4 sul tasto
- 0:08.9 ordinario
- 0:17.4 bright ordinario
- 0:25.9 sul ponticello
- 0:34.4 molto sul ponticello
- 0:42.9 extreme (ELEC)
- 0:53.4 ordinario again

**F03-continuum-D-string.wav** (60 s)  
Varies: POSITION only, continuously. Settings: one held note, ELEC range so that the whole path lies on one knob; force, speed and slip rate are the musician's.  
Listen for: a gradual path: the fundamental recedes, partials take over, and it all comes back.

- 0:00.4 sul tasto
- 0:08.9 ordinario
- 0:17.4 bright ordinario
- 0:25.9 sul ponticello
- 0:34.4 molto sul ponticello
- 0:42.9 extreme (ELEC)
- 0:53.4 ordinario again

**F04-continuum-A-string.wav** (60 s)  
Varies: POSITION only, continuously. Settings: one held note, ELEC range so that the whole path lies on one knob; force, speed and slip rate are the musician's.  
Listen for: a gradual path: the fundamental recedes, partials take over, and it all comes back.

- 0:00.4 sul tasto
- 0:08.9 ordinario
- 0:17.4 bright ordinario
- 0:25.9 sul ponticello
- 0:34.4 molto sul ponticello
- 0:42.9 extreme (ELEC)
- 0:53.4 ordinario again

**F05-held-techniques-C.wav** (30 s)  
Varies: technique, separately attacked. Settings: each technique as its own note with its own attack.  
Listen for: whether each technique speaks and is recognisable by itself.

- 0:00.4 sul tasto
- 0:05.3 ordinario
- 0:10.2 bright ordinario
- 0:15.1 sul ponticello
- 0:20.0 molto sul ponticello
- 0:24.9 extreme (ELEC)

**F06-held-techniques-G.wav** (30 s)  
Varies: technique, separately attacked. Settings: each technique as its own note with its own attack.  
Listen for: whether each technique speaks and is recognisable by itself.

- 0:00.4 sul tasto
- 0:05.3 ordinario
- 0:10.2 bright ordinario
- 0:15.1 sul ponticello
- 0:20.0 molto sul ponticello
- 0:24.9 extreme (ELEC)

**F07-held-techniques-D.wav** (30 s)  
Varies: technique, separately attacked. Settings: each technique as its own note with its own attack.  
Listen for: whether each technique speaks and is recognisable by itself.

- 0:00.4 sul tasto
- 0:05.3 ordinario
- 0:10.2 bright ordinario
- 0:15.1 sul ponticello
- 0:20.0 molto sul ponticello
- 0:24.9 extreme (ELEC)

**F08-held-techniques-A.wav** (30 s)  
Varies: technique, separately attacked. Settings: each technique as its own note with its own attack.  
Listen for: whether each technique speaks and is recognisable by itself.

- 0:00.4 sul tasto
- 0:05.3 ordinario
- 0:10.2 bright ordinario
- 0:15.1 sul ponticello
- 0:20.0 molto sul ponticello
- 0:24.9 extreme (ELEC)

**F09-registers.wav** (50 s)  
Varies: register. Settings: ordinario to sul ponticello (+0.8) and back on C2, A2, E3, C4, A4 and E5, CONT.  
Listen for: the technique in low, middle and high registers.

- 0:00.4 C2
- 0:08.7 A2
- 0:17.0 E3
- 0:25.3 C4
- 0:33.6 A4
- 0:41.9 E5

**F10-adaptation.wav** (41 s)  
Varies: Adaptation 35 %, 100 %, 0 %. Settings: E3, ordinario to molto sul ponticello and back, CONT.  
Listen for: the musician must support the technique, not correct it away.

- 0:00.4 Adaptation 35 %
- 0:13.8 Adaptation 100 %
- 0:27.2 Adaptation 0 %

**F11-coordinated-versus-direct.wav** (40 s)  
Varies: who controls the bow. Settings: E3: POSITION as technique; POSITION in Replace over the same contact points; R8.1.1's POSITION knob.  
Listen for: coordination of force and speed with the contact point.

- 0:00.4 R8.2, coordinated technique
- 0:13.8 R8.2, contact point set directly, nothing else changes
- 0:27.2 R8.1.1, POSITION knob to its end and back

**F12-force-and-velocity.wav** (26 s)  
Varies: FORCE and VEL at a fixed sul ponticello. Settings: C3 at +0.7: light and fast, light and slow, heavy and fast, heavy and slow.  
Listen for: the Maestro's own FORCE and VEL still shape the technique.

- 0:00.4 as the musician plays it
- 0:05.5 light and fast
- 0:10.6 light and slow
- 0:15.7 heavy and fast
- 0:20.8 heavy and slow

**F13-from-cello-to-partials.wav** (44 s)  
Varies: POSITION, then range, vibrato and force together. Settings: D3 on the G string: a cello note with vibrato becomes a cloud of partials (40 s).  
Listen for: one unbroken musical gesture from recognisable cello to electronic sound.

- 0:00.4 vibrato cello tone
- 0:12.0 towards the bridge, vibrato fading
- 0:24.0 partials
- 0:32.0 ELEC, lighter and faster

## G. CLASS, CONT, ELEC

Folder `G-ranges`. Common gain: 0 dBFS = 8.68 V at the AUDIO output.

**G01-neutral-in-three-ranges.wav** (21 s)  
Varies: range at neutral settings. Settings: all knobs at their defaults, same seed.  
Listen for: three times the same cello: a range never changes the sound by itself.

- 0:00.4 CLASS
- 0:07.1 CONT
- 0:13.8 ELEC

**G02-position.wav** (34 s)  
Varies: POS. Settings: knob to the left end, to the right end and home, 9 s per range.  
Listen for: tasto to ponticello: colour in CLASS, techniques in CONT, beyond in ELEC.

- 0:00.4 CLASS: -0.45, sul tasto to +0.42, poco sul ponticello
- 0:11.5 CONT: -1.00, extreme sul tasto to +1.00, molto sul ponticello
- 0:22.6 ELEC: -1.88, extreme sul tasto to +1.40, beyond the bridge edge

**G03-force.wav** (34 s)  
Varies: FORCE. Settings: knob to the left end, to the right end and home, 9 s per range; LEVEL at -8 dB in this file, CLASS is therefore quiet and ELEC becomes MUCH louder: start with the volume low.  
Listen for: clean dynamics; air to overpressure; dust to grinding.

- 0:00.4 CLASS: x0.59 force to x1.52 force
- 0:11.5 CONT: x0.12 force to x4.92 force
- 0:22.6 ELEC: x0.02 force to x22.63 force

**G04-velocity.wav** (34 s)  
Varies: VEL. Settings: knob to the left end, to the right end and home, 9 s per range; LEVEL at -20 dB in this file, CLASS is therefore quiet and ELEC becomes MUCH louder: start with the volume low.  
Listen for: ordinary strokes; very slow to very fast; almost standing still to superhuman.

- 0:00.4 CLASS: x0.50 speed (0.075 m/s) to x2.00 speed (0.300 m/s)
- 0:11.5 CONT: x0.12 speed (0.019 m/s) to x6.50 speed (0.975 m/s)
- 0:22.6 ELEC: x0.02 speed (0.002 m/s) to x25.99 speed (3.899 m/s)

**G05-vibrato-depth.wav** (28 s)  
Varies: VIB depth, Continuous mode. Settings: knob from its default to the right end and back, 7 s per range.  
Listen for: expression; wide oscillation; pitch as a gesture.

- 0:00.4 CLASS: off to +-35.0 cents
- 0:09.5 CONT: off to +-120.0 cents
- 0:18.6 ELEC: off to +-1200.0 cents

**G06-vibrato-rate.wav** (34 s)  
Varies: V.RATE at 20 cents. Settings: knob to the left end, to the right end and home, 9 s per range.  
Listen for: human; extreme human; modulation that becomes timbre.

- 0:00.4 CLASS: 3.20 Hz to 7.50 Hz
- 0:11.5 CONT: 0.50 Hz to 12.00 Hz
- 0:22.6 ELEC: 0.00 Hz to 60.00 Hz

**G07-stiffness.wav** (34 s)  
Varies: STIFF. Settings: knob to the left end, to the right end and home, 9 s per range.  
Listen for: gut to steel; unusual strings; bars and bells under a bow.

- 0:00.4 CLASS: x0.354 bending stiffness to x2.83 bending stiffness
- 0:11.5 CONT: x0.0625 bending stiffness to x64 bending stiffness
- 0:22.6 ELEC: x0.0024 bending stiffness to x4.1e+03 bending stiffness

**G08-damping.wav** (34 s)  
Varies: DAMP. Settings: knob to the left end, to the right end and home, 9 s per range.  
Listen for: a little drier or livelier; prepared strings; endless or dead.

- 0:00.4 CLASS: x0.5 string losses to x2 string losses
- 0:11.5 CONT: x0.125 string losses to x11.3 string losses
- 0:22.6 ELEC: x0.00781 string losses to x128 string losses

**G09-body-size.wav** (34 s)  
Varies: SIZE. Settings: knob to the left end, to the right end and home, 9 s per range.  
Listen for: neighbouring cellos; viola to bass; a box to a room.

- 0:00.4 CLASS: x0.87 cello dimensions to x1.15 cello dimensions
- 0:11.5 CONT: x0.50 cello dimensions to x2.00 cello dimensions
- 0:22.6 ELEC: x0.12 cello dimensions to x8.00 cello dimensions

**G10-body-resonance.wav** (34 s)  
Varies: RESON. Settings: knob to the left end, to the right end and home, 9 s per range.  
Listen for: wood; strongly coloured resonators; ringing metal.

- 0:00.4 CLASS: x0.62 modal Q to x1.62 modal Q
- 0:11.5 CONT: x0.18 modal Q to x5.66 modal Q
- 0:22.6 ELEC: x0.06 modal Q to x32.00 modal Q

**G11-rosin.wav** (34 s)  
Varies: ROSIN. Settings: knob to the left end, to the right end and home, 9 s per range.  
Listen for: ordinary rosin; glassy to gritty; invented friction.

- 0:00.4 CLASS: mu 0.69 / 0.33, v0 158 mm/s to mu 0.97 / 0.27, v0 63 mm/s
- 0:11.5 CONT: mu 0.60 / 0.37, v0 291 mm/s to mu 1.32 / 0.23, v0 34 mm/s
- 0:22.6 ELEC: mu 0.55 / 0.44, v0 846 mm/s to mu 2.52 / 0.16, v0 12 mm/s

**G12-coupling.wav** (34 s)  
Varies: Body coupling. Settings: knob to the left end, to the right end and home, 9 s per range.  
Listen for: bridge mobility on F#3, where this cello has its wolf: how much mobility until the tone begins to fight.

- 0:00.4 CLASS: x0.35 mobility to x2.00 mobility
- 0:11.5 CONT: rigid bridge to x5.66 mobility
- 0:22.6 ELEC: rigid bridge to x16.00 mobility

**G13-continuous-range-CV.wav** (23 s)  
Varies: the range CV only. Settings: several knobs away from neutral, range voltage 0 to 10 V and back in 20 s.  
Listen for: one instrument changing, not three sounds crossfading.

- 0:00.4 CLASS
- 0:10.4 ELEC
- 0:19.0 CLASS again

**G14-performer-and-instrument-groups.wav** (35 s)  
Varies: Performance range and Instrument range. Settings: the same phrase and the same knobs (away from neutral) under four pairs of group overrides.  
Listen for: who becomes strange: the player, the instrument, or both.

- 0:00.4 CLASS performer, ELEC instrument
- 0:08.9 CONT performer, CLASS instrument
- 0:17.4 ELEC performer, CLASS instrument
- 0:25.9 ELEC performer, ELEC instrument

**G15-single-override.wav** (18 s)  
Varies: one parameter override. Settings: everything inherits CLASS; then Stiffness alone fixed at ELEC.  
Listen for: a classical cello and player with an impossible string.

- 0:00.4 all inherit CLASS
- 0:08.9 Stiffness ELEC

## H. Integrated musical evaluation

Folder `H-performances`. Common gain: 0 dBFS = 7.20 V at the AUDIO output. LEVEL is at -8 dB throughout this group.

**H1-lyrical.wav** (23 s)  
Varies: a performance. Settings: CLASS, finite bow, vibrato, gentle FORCE and VEL shaping.  
Listen for: would you accept this as a cello in a quartet.


**H2-ambient.wav** (57 s)  
Varies: a performance. Settings: CONT, infinite bow, long notes on harmonics of C, slow wandering of force, position and resonance.  
Listen for: long tones that keep moving from inside.


**H3-string-crossings.wav** (20 s)  
Varies: a performance. Settings: CLASS, slurred arpeggios over four strings, finite bow.  
Listen for: flowing crossings and the harmony left ringing behind the bow.


**H4-extended-techniques.wav** (26 s)  
Varies: a performance. Settings: CONT: tremolo at the bridge, flautando, overpressure, glissando with moving contact point, double stops.  
Listen for: a contemporary player on a real instrument.

- 0:00.4 ponticello tremolo
- 0:03.7 flautando
- 0:08.6 overpressure
- 0:12.4 glissando with moving contact
- 0:19.2 double stop rolled into noise

**H5-otonal-and-sympathetic.wav** (33 s)  
Varies: a performance. Settings: CLASS, pure fifths, melody on harmonics 6 to 16 of C1 with rests.  
Listen for: just intonation carried by the open strings.


**H6-cello-to-electroacoustic.wav** (42 s)  
Varies: range and instrument together. Settings: a slow line while the instrument leaves the wood behind (about 40 s).  
Listen for: a continuous path from acoustic realism to abstraction.


**H7-return-to-cello.wav** (42 s)  
Varies: range and instrument together. Settings: the same line while the instrument comes home.  
Listen for: recognition: when does it become a cello again.
