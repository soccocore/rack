# Bowed Strings R8.2: implementation report

26 December 2026. For the Maestro.

**Status.** All four milestones are implemented, tested, measured and installed. Four strings, their
player, the extended techniques and the three ranges work together in one engine that costs slightly
less than R8.1.1's single string.

**Nobody has listened to it yet.** This report was written by a program that cannot hear. Everything
below marked *measured* comes from the CSV files in the review package. Whether it is a convincing
cello, and whether the ponticello is one, are open questions. They are put to the Maestro in the
[listening guide](R82-LISTENING-GUIDE.md).

**The short version**

- **POSITION is now a continuous technique.** From *ordinario* to *molto sul ponticello* the string goes from 1 to 14–22 slips per vibration. The fundamental sinks by 18–35 dB and the partials take over, while the level stays within 7 dB of *ordinario*. Nothing but bow, string and body produces this.
- **The four strings are different instruments joined by one bridge.** D3 bowed on C, G and D has different weight, colour and ring. Open strings answer and ring on. C, D and A ring five to seven times longer than in R8.1.1.
- **The bridge passes a test it was not fitted to.** On a real cello every partial of a free string cuts a peak and a notch into the bridge. The model puts them in the same places. The lowest three are equally deep, the others shallower (section 6).
- **Settled intonation is better** than in R8.1.1: mean error 0.17 cents against 0.72. In the first fifth of a second it is worse: 2.3 cents against 0.6.
- **Cost:** 0.341 µs per sample against 0.358. Sixteen cellos use 28 % of one processor core.
- **Two results need ears first.** Notes that meet an open string swell and fade while bowed, and are softer when exactly in tune. This is real physics, but it may sound hollow. And there is 5–6 dB more bow noise between the partials.

Companion documents: [mathematics](R82-MATHEMATICS.md), [parameter ranges](R82-PARAMETER-RANGES.md),
[listening guide](R82-LISTENING-GUIDE.md).

---

## 1. What changed from R8.1.1

| | R8.1.1 | R8.2 |
|---|---|---|
| Strings | one, with properties guessed from the pitch | four, persistent, with measured properties |
| Bridge | one spring-like connection, about five times too rigid at 300–1000 Hz | 20 modes shared by all strings, reciprocal and passive, fitted to a measured cello |
| Ring of open strings, *Q* of the fundamental | C 108, D 75 | C 675, D 552 (measured on a cello: 563, 630) |
| String choice | a label for the display | the string that is really played, automatic or forced |
| Bow | force, speed, contact point | plus inclination, with force shared among the strings it touches |
| POSITION | moved the contact point after force and speed were set | a technique with force, speed, contact point and slip rate coordinated |
| Player's ear | always pulled back to a clean tone | supports the technique requested |
| Ranges | one fixed range per knob, CV could exceed it | CLASS, CONT, ELEC; knobs reach everything CV reaches |
| Tuning | fixed | standard, pure fifths, custom |

New source files: `src/strings_performer.*` (the player), `src/strings_ranges.*` (ranges, knob laws,
migration). Rewritten: `src/strings_dsp.*`, `src/StringsRack.cpp`, `src/StringsDisplay.hpp`,
`res/Strings.svg`. The complete list is in `CHANGED-FILES.md` of the review package.

## 2. What was preserved

- The radiating body and the friction law of R7–R8.1.1.
- Every existing parameter, input and output ID. New ones were appended.
- The behaviour of the left hand: prepared attacks, clean transitions, Direct mode, vibrato, portamento.
- The voltage conventions of all Replace inputs and outputs.
- R8.1.1 itself, frozen in `tests/reference/strings_r811_dsp.*`. The older null tests against R7, R8 and R8.1 now run on that copy and still pass.

Old patches keep the physical value of every knob ([migration](R82-PARAMETER-RANGES.md#8-patches-saved-with-r7-to-r811)).

## 3. Measured and estimated physical parameters

| Quantity | Standing |
|---|---|
| Tension, mass, bending stiffness of the four strings | measured (Mansour, Woodhouse & Scavone 2016) |
| String losses | fitted to the decays measured there. The coefficients printed in the paper give *Q* values 1.5 to 2 times larger than its own figures |
| Bridge admittance, 90 Hz to 6.5 kHz: frequencies, *Q*, level | measured on one cello, read from a figure, matched within 20 % rms in every band |
| Where the bridge rotates, in three frequency regions; notch positions | measured (Zhang, Woodhouse & Stoppani 2016) |
| Torsion of the string, hair tension | measured |
| Finger losses | "three times the open string", a rough rule quoted in the literature |
| Extra string loss 1/1200 | calibrated, so that open strings ring as long as measured |
| Exact rotation centre of each bridge mode | chosen inside measured regions |
| Body radiation above about 500 Hz | plausible, synthetic |
| Bow force, acceleration, crossing times of the player | calibrated on maps of this model |
| Slip law near the bridge | derived, with one calibrated factor per string |
| Friction law, rosin | published form, parameters since R7 |

## 4. Four-string implementation

All four strings are computed together, four at a time in one processor instruction. They keep their
waves when the bow leaves. A new note never resets a string.

**The same pitch on different strings** (`string_identity.csv`, same player, no variation):

| D3 (146.8 Hz) on | Length | Bow force | Output | Spectral centroid | Free decay (60 dB) |
|---|---|---|---|---|---|
| C, stopped | 307 mm | 7.6 N | 0.94 V | 807 Hz | 8.2 s |
| G, stopped | 461 mm | 4.7 N | 0.57 V | 848 Hz | 6.0 s |
| D, open | 690 mm | 3.0 N | 0.94 V | 383 Hz | 8.1 s |

On C and G the free open D string, which has the same pitch, takes part of the fundamental away (section
6). With the unplayed strings damped, the three levels are 1.98, 1.34 and 0.86 V. The default player's
intonation wanders by a cent or two, so a D3 forced onto the C string swells and fades strongly (B01).

**Measured decay of open strings** (`open_string_q.csv`, plot `strings_and_bridge.png`): the *Q* of the first
twelve partials of the C and D string lies mostly within 50 % of the values measured on a real cello. Partials
that meet a strong bridge resonance die up to three times too fast. Details are in the
[mathematics](R82-MATHEMATICS.md#4-string-specific-dispersion-and-damping).

A **forced string below its open pitch** is lengthened beyond the nut. The pitch stays exact.

## 5. Shared bridge behaviour

- One 4 × 4 symmetric system couples all strings and the body in the same sample. There is no delay and no feedback gain.
- **Energy never grows by itself** (`passivity.csv`): in eleven extreme cases, from ×16 bridge mobility to losses ÷128 combined with everything else, the stored energy fell in every window.
- **Reciprocity** is tested: what string A does to C equals what C does to A.
- With a rigid bridge the unplayed strings stay at exactly zero.
- **Notes that never settle are rare.** After two seconds 5 of 2080 notes (0.2 %) were still in a wrong motion, against 1.5 % in R8.1.1: two on the open G, one A2 on G, two G♯3 on D (`stuck_notes.csv`).

## 6. Sympathetic resonance

*Measured* (`sympathetic.csv`, `sympathetic_detuning.csv`):

| Bowed note | What the free open string does | Total level against damped strings |
|---|---|---|
| G3 on D, exact | fundamental −20 dB | −6.4 dB |
| D4 on A, exact | fundamental −12 dB | −7.0 dB |
| D4 on A, 7 cents low | fundamental **+8 dB** | **+7.1 dB** |
| C3 on G, exact | fundamental −7 dB, 2nd partial +4 dB | +0.6 dB |
| C3 on G, 3.5 cents low | fundamental **+12 dB** | **+7.9 dB** |
| A2 on G, exact | 2nd partial (the open A) −2 dB | −1.8 dB |
| A2 on G, 1.5 cents low | 2nd partial −9 dB | −4.2 dB |
| all of them, 30 cents away | −3 to +2 dB | −1 to +1 dB |
| G2 on C, exact (only *sul C*) | fundamental and partials of the open G | **−10.5 dB** |

After the bow leaves, the open string gives its energy back: G2 stopped on the C string has lost 17 dB
after one second with free strings, 34 dB with damped ones; after three seconds 32 against 90 dB.

**This surprised me and I checked it.** Musicians say that a note in tune with an open string *rings*. The
model says it also gets *softer while it is bowed*, and louder a few cents beside. The paper behind the
bridge data contains the answer: the same real cello, measured once with its strings damped and once with all
four free (Fig. 9a). Nothing in the model was fitted to that second measurement (`bridge_free_strings.csv`,
plot `open_strings_check.png`):

| Partial of an open string at | Real cello: notch / peak beside it | R8.2 |
|---|---|---|
| 131 Hz (C) | −10 / +12 dB | −11 / +11 dB |
| 147 Hz (D) | −11 / +10 dB | −12 / +10 dB |
| 196 Hz (C, G) | −23 / +6 dB | −22 / +1 dB |
| 220 Hz (A) | −17 / +8 dB | −8 / +3 dB |
| 294 Hz (D, G) | −16 / +14 dB | −13 / +8 dB |
| 392 Hz (C, G) | −21 / +11 dB | −16 / +1 dB |
| 440 Hz (D, A) | −26 / +8 dB | −21 / +4 dB |

Peaks and notches lie at the same places and on the same sides. The real ones are often *stronger*. **So the
effect is real and, if anything, understated.** What it does to the *sound* is for ears: A01–A04, C01 and
C02 play it with and without.

**One audible consequence** (`held_notes.csv`): the default player's finger wanders by a cent or two, and with
it a matching note passes in and out of the resonance. Over eight seconds D4 swells and fades by 7 dB, A2 and
C3 by 4 dB, and D2, D3, G3, C4, G4, A4, D5 and E5 by 2 to 3 dB. The other 30 notes from C2 to E5 are as steady
as in R8.1.1 (about 1.2 dB). Light vibrato does not remove this. *Sympathetic strings* to the left does.

No interval, ratio or pitch class appears anywhere in the code.

*Sympathetic strings* (ADV) damps the unplayed strings physically, left of centre, or lets them ring longer
than any real string, right of centre.

## 7. String selection

- One cost per string: shift distance, height on the string, crossing (more in legato), a preference for staying. The rule is some twenty lines of code.
- **An open string is used only for its own pitch, within 1 cent.** R8.1.1 accepted a much wider neighbourhood. A pitch 14 cents below an open string is stopped on the next lower string and sounds 14 cents below it (group *near open strings*: mean error 0.20 cents, R8.1.1 0.89).
- Pitch noise, vibrato and slow glides at a boundary cause no change of string (contract `stringChoiceIsStable`).
- A D major octave is played in one position with at most one shift.
- Glissandi stay on one string.

## 8. Legato and crossings

*Measured* over eight simulated players per crossing (`crossings.csv`):

| | Neighbouring strings | Leaps |
|---|---|---|
| Half of the force on the new string | 19–21 ms | 38–54 ms |
| New string at 80 % of its energy | 20–28 ms | 43–64 ms |
| Regular vibration begins (median) | 72–143 ms; G to open C 227 ms | 84–209 ms |
| Force on strings in between | | at most 0.01 N; A to C 0.3 N, when the heavy landing on C brushes the G |
| Old stopped note after 0.1 s | −11 to −33 dB | |
| Old open string after 0.1 s | rings on: −5 to +3 dB | rings on: −12 to +9 dB |

- No new stroke, no slide, no crossfade. The old string keeps its pitch until its finger lifts.
- **The bow changes weight and place with the string.** The arm's weight follows the hair as it rolls over. On a leap the bow lands where the new string wants it. The string it leaves gets no accent (contract: at most 1.15 times its force).
- **The finger left behind behaves like a hand.** It goes when the hand shifts, when it is needed for the new note or when notes are separated. It stays in fast alternation. Without this rule the old note could still be 5 dB *louder* than the new one after 0.1 s (E2 to B2).
- **Fast alternation is less clean than in R8.1.1.** At eight notes per second 64 % of the vibrations are regular, against 90 %. Each string really has to start.
- **Legato on one string** is as quick as in R8.1.1 (`legato.csv`, twelve players): regular at the new pitch after 3–18 ms (R8.1.1: 3–26 ms). Only the shift down a fifth takes 44 ms. Dips stay below 2.3 dB.

## 9. Double stops

- Half a string of inclination lays one bow on two strings. The force is shared and never duplicated (contract `crossingsTransferTheBow`: difference below 1 mN).
- The angle over which two strings sound grows with force: 2–3° at 1.5 N, about 5° at 3 N, 10–11° at 6 N, 19–21° at 12 N (`inclination.csv`). Strings are 19.8° apart. At 12 N the bow nearly always touches two.
- The player adds weight for two strings when contact is held.
- Open neighbours and pairs of open strings work. Two fingered notes are outside the scope.
- *Bridge curve* at 100 % (ELEC) lets one bow hold all four strings.

## 10. Sul ponticello

### 10.1 What was wrong

R8.1.1 moved the bow *after* force and speed had been fixed. *Measured* on its POSITION knob: to the
right the tone lost its fundamental at the very end but gained few high partials (share above the 8th partial
0.16–0.27). To the left it lost the fundamental as well (−15 to −23 dB), so there was no real *sul tasto*.
The player's ear then pulled the string back towards a clean tone.

### 10.2 What happens now

*Measured*, CONT, medians of three notes per string (`position_sweep.csv`, plot `position_continuum.png`):

| Technique *t* (knob) | Slips per vibration C / G / D / A | Fundamental re whole sound, dB | Share above the 8th partial | Level re ordinario, dB(A) |
|---|---|---|---|---|
| −1, extreme tasto (left end) | 1 / 1 / 1 / 1 | −6 / −2 / −3 / −3 | .17 / .07 / .04 / .01 | −6 / −7 / −5 / −8 |
| 0, ordinario | 1 / 1 / 1 / 1 | −6 / −3 / −4 / −4 | .24 / .12 / .04 / .01 | 0 |
| 0.28, brilliant (50 %) | 1 / 1 / 1 / 1 | −6 / −3 / −5 / −4 | .27 / .17 / .05 / .02 | +3 / +3 / +2 / +2 |
| 0.49 (70 %) | 2.0 / 2.2 / 2.2 / 2.0 | −22 / −3 / −9 / −7 | .36 / .13 / .07 / .03 | +2 / +2 / +2 / +1 |
| 0.63, sul ponticello (80 %) | 4.3 / 3.9 / 4.0 / 3.0 | −31 / −6 / −22 / −23 | .35 / .31 / .10 / .09 | +3 / +1 / +1 / 0 |
| 0.80 (90 %) | 9.4 / 10.3 / 6.8 / 4.5 | −28 / −20 / −24 / −25 | .73 / .40 / .16 / .13 | +2 / 0 / −1 / −1 |
| 1, molto (right end) | 22 / 16 / 15 / 14 | −41 / −27 / −22 / −24 | .98 / .81 / .66 / .24 | +2 / −2 / −4 / −6 |

- **Tasto is darker and softer, ordinario full, brilliant brighter.** Up to there the string stays in ordinary motion. This agrees with published findings that force, not contact point, makes ordinary bowing brighter.
- **Then the string starts to slip several times per vibration,** and the partials near that number take over.
- **How far the fundamental sinks depends on the note.** It is least on F3 (−13 dB in the median of 60 players), which sits on the body's strongest resonance, and most on A♯2 (−49 dB).
- **ELEC goes further:** up to 18–54 slips and a centroid 7–45 times the fundamental.
- FORCE and VEL still act: with 0.6 times the force the molto tone has 24 slips instead of 16.
- **The ear supports it.** From Adaptation 0 to 100 % the slip rate at *molto* moves from 17 to 14, not back to 1.
- With POSITION in Replace the contact point alone changes. The result is 10 dB louder at the bridge and splits less: this is what coordination is for (F11).

### 10.3 Bright, split or broken

| Regime | How it is told apart (`regime_map.csv`, 3744 points) |
|---|---|
| Bright ordinary motion | 1 slip per vibration, regular |
| Multiple slipping (ponticello) | several slips per vibration, partials of the string |
| Raucous, overpressure | fewer than 1 slip per vibration, irregular |
| Numerical artefact | would change with the internal sample rate |

**Are the partials real?** On the C string they lie on the stretched frequencies of a stiff string, 6 cents
off in the median, and 35 cents from whole multiples. On the other strings the stretch is too small to
tell. Doubling the internal rate changes level, centroid and balance little, but near the bridge the
*number* of slips still depends on it. The finest detail of extreme ponticello is therefore not
converged.

### 10.4 What is not solved

- **The tipping point is narrow.** Between *t* = 0.4 and 0.6, about a tenth of the knob's travel, the fundamental drops by 10–25 dB. The string really has two states there. The player holds the split tone near two slips, but no controller can make a bifurcation smooth.
- **The A string stays the tamest** (0.24 above the 8th partial). Its partials reach the region where the synthetic body radiates little.

## 11. CLASS / CONT / ELEC calibration

All limits, laws and reasons are in [R82-PARAMETER-RANGES.md](R82-PARAMETER-RANGES.md).

- At neutral knobs the three ranges are **identical, sample for sample**.
- *Measured* at the ends (`range_extremes.csv`), for example FORCE to the right: ×1.5, still clean (CLASS); overpressure with 0.3 slips per vibration and +12 dB (CONT); grinding with 0.2 slips and +13 dB (ELEC). DAMP to the right, ring one second after release: −29, −84 and −121 dB.
- **Some ends are alike on purpose.** HUMAN, Intonation and VIB have "off" at the left in every range. *Bow hair width* 0 mm is a physical end. STIFF to the left barely changes the tone in any range, because a real string is already nearly perfectly flexible.
- The master range moves continuously, by hand or CV, without clicks (contract `rangeMotionIsSmooth`).

## 12. Pitch and attack accuracy

**Settled notes**, *measured* acoustically, mean absolute error in cents (`tuning_summary.csv`):

| Group | Notes | R8.2 | R8.1.1 |
|---|---|---|---|
| Equal temperament C2–C6 | 49 | **0.17** | 0.72 |
| Otonal 8/8–15/8 on several fundamentals | 80 | **0.13** | 0.70 |
| The same in pure fifths tuning | 80 | **0.13** | 0.70 |
| Near open strings, from 50 to 2 cents apart | 44 | **0.20** | 0.89 |
| Scordatura B1 G2 C♯3 A3 | 9 | **0.13** | 0.82 |
| One pitch on every string | 14 | **0.37** | 1.00 |
| Humanized player | 49 | 1.32 | 1.38 |
| Direct pitch, no ear | 49 | 0.74 | 0.69 |

The improvement comes from the player, who tunes stopped notes by ear and remembers. The largest settled
error of the bowed string outside Humanized and Direct is 3 cents. In Direct mode nobody corrects: C♯2 and
D2 settle 3 to 4 cents sharp, C6 4 cents flat, most others within 1 cent.

**Attacks**, *measured* over 480 separately bowed notes (`onset.csv`):

| | R8.2 | R8.1.1 |
|---|---|---|
| Finger placement error, at most | 2.6 cents | 0 |
| Pitch of the bowed string at 60–210 ms, median / 90 % | **2.3 / 5.7 cents** | 0.6 / 1.5 |
| The same at 210–360 ms | 1.5 / 4.6 cents | 0.7 / 1.9 |
| Not yet regular throughout 60–210 ms | **273 of 480** | 309 of 480 |
| Regular vibration begins, median / 90 % | 62 / 198 ms | |
| Not in ordinary motion at 0.35–0.75 s | **2.8 %** | 4.9 % |
| Still not after 2 s | **0.2 %** | 1.5 % |

- **There are no slides.** The string has its final length from the first sample.
- **Early pitch is less exact than in R8.1.1.** Lighter damping and stronger coupling make the start longer and more alive. It is a physical consequence of bowing, but it is a regression in numbers.
- In 189 of 480 notes the first moment contains *several* pitches, because other strings still ring (78 in R8.1.1). The table uses the bowed string alone.

**How long a resting string needs** until it vibrates regularly, first octave of each string
(`note_starts.csv`, median / 90 %):

| String | R8.2 | R8.1.1 at the same pitches |
|---|---|---|
| C | 160 / 261 ms | 149 / 288 ms |
| G | 68 / 164 ms | 91 / 164 ms |
| D | 55 / 107 ms | 30 / 88 ms |
| A | 26 / 60 ms | 20 / 37 ms |

- That is 8 to 13 vibrations.
- **The player is close to the best this string allows.** A map over ten accelerations and eight forces (`start_map.csv`, plot `starts.png`) shows 10 to 20 vibrations over most of the useful region, 4 to 9 at single best points.
- Good cellists often need fewer. The limit lies in the model: friction without temperature, and torsion as a filter instead of real waves (section 18).

## 13. CPU and memory

*Measured* on this computer, 48 kHz, one core (`benchmark.csv`):

| | µs per sample | Share of one core |
|---|---|---|
| R8.1.1, sustained note | 0.358 | 1.7 % |
| **R8.2, sustained note** | **0.341** | 1.6 % |
| Rapid crossings, 8 per second | 0.369 | 1.8 % |
| Two strings bowed | 0.422 | 2.0 % |
| Molto sul ponticello | 0.306 | 1.5 % |
| All instrument parameters modulated | 0.836 | 4.0 % |
| All performance parameters modulated | 0.416 | 2.0 % |
| Range modulated | 0.947 | 4.5 % |
| Everything modulated, ELEC | 0.872 | 4.2 % |
| 4 / 8 / 16 sustained cellos | 0.349 / 0.357 / 0.362 each | 6.7 / 13.7 / 27.8 % |
| 16 cellos, everything modulated | 0.856 each | 65.7 % |

- This processor has fast and slow cores. The table is for a fast one. On a slow one R8.2 needs 0.548 µs (R8.1.1: 0.553), or 1.32 µs with everything modulated.
- For 64-sample blocks (deadline 1333 µs), one cello stays below 47 µs in 99 % of the blocks. Sixteen stay below 464 µs, or 1116 µs with everything modulated.
- At 96 kHz: 0.278 µs, 2.7 % of a core.
- Driver cost is excluded: the figures time the instrument and its player only.
- **Memory:** 879 kB per instance against 137 kB, because four strings need four long delay lines.
- Silence costs 0.305 µs, nearly as much as playing: all four strings always listen to the bridge.

Why four strings cost no more: they share one body, one bridge and one player, they are computed four at a
time, and friction is solved only where the hair touches.

## 14. Stability

- **Eight runs of four hours each**, accelerated (`soak.csv`): held notes, finite bow, otonal melody with rests, molto ponticello, double stop, every parameter wandering in CONT and in ELEC, and 96 kHz. No numerical failure, no non-finite sample, no drift of level. Memory after the runs was within 1 MB of memory before.
- The recovery safeguard has **never** acted in any test. The output limiter acts on 0.8 and 1.4 % of the samples in the two "everything wandering" runs. In the four-hour melody it touched one sample in a million.
- NaN or infinite CV does not poison the player.
- Silence returns to exact zero.
- **59 contracts** (`tests/test_strings.cpp`) cover the list in the brief: independent strings, passivity, retuning while playing, both directions of crossing, leaps, held double contact, force distribution, returning to a ringing string, pitches near open strings, gate timing, very short notes, ranges, overrides, extremes, sample rates 44.1–192 kHz.
- **Inside Rack's own engine** (`tests/test_strings_rack.cpp`): old presets, cables that arrive after loading, bypass, saving and loading again, FINE on a held note, one more module in the pitch cable.
- **In Rack 2 Free, headless,** two patches of 32 s with cables into ten inputs: no non-finite sample, all phases sound as intended, an R8.1.1 patch loads with converted knobs and CV amounts. In five repetitions, 64-sample blocks took 36–49 µs (median) and 75–118 µs (99 %) of the available 1333 µs, including Rack's engine and the test module. The slowest blocks (0.2–0.7 ms) came at different moments in every run, so they are interruptions by the operating system, not the instrument.

### Faults found in the final review, and fixed

A second AI program that had not taken part in the work reviewed the finished code and proved eight faults by
running it. None of my own tests had caught them. Each now has a test that fails without its repair.

1. **The bow could stay on the wrong string.** After a small step down from an open string (up to 35 cents), with FINE or by retuning, the finger moved to the next string and the bow did not. The note sounded up to 29 cents off.
2. **A pitch arriving one sample after its gate began on the previous string.** This happens with any module, such as a quantizer, in the pitch cable only. The old string was pressed with 2 to 6 N.
3. Very fast pitch modulation could freeze the pitch on an open string.
4. The finger of the last note stayed down for ever under a bow leaning on that string.
5. An old preset loaded into a module with its own group ranges changed its meaning.
6. A bypassed module could convert a CV amount long after loading.
7. A new player's first crossing depended on leftover memory.
8. A leap interrupted a double stop held by CV.

I found four more while checking the measurements: a low note after a leap from a high position began up to twice
too loud, because the bow was still near the bridge; the string being left was pressed with twice its force; the
bridge resonances sat exactly on three open strings and shortened their ring; and an open string could stay in a
double motion that pressing only fixed in place.

## 15. Panel and Advanced interface

- **Panel**, still 16 HP: FORCE VEL POS **INCL** HUMAN VIB V.RATE above, STIFF DAMP SIZE RESON ROSIN FINE LEVEL below, and one strip with **RANGE: CLASS | CONT | ELEC** and its CV input. Labels were shortened to keep clear space around every knob and jack.
- **STRING** shows four strings, fingers, bow, force per string, the hair on the bridge curve and the slips per period.
- **ADV** has ten pages. New: String (Auto, C, G, D, A), Tuning, custom tuning with typed entry (`D3+14`, `147.2`, `-14c`), Sympathetic strings, Bridge curve, Inclination mode and amount.
- **RANGE** sets the group and single overrides. Grey inherits, red is fixed, one click restores all.
- Tooltips give physical values and the reach in the current range.

*What was verified:* every page was rendered by Rack itself from a running module and inspected as an
image (`screenshots/`). Clicks were simulated on the display's own code. **Nobody has operated the
panel with a mouse.**

## 16. Known limitations

1. **Not listened to.**
2. Notes that meet an open string are up to 7 dB softer when exactly in tune, and swell and fade when the intonation wanders, D4 most of all (section 6). Real physics, open musical question.
3. More bow noise between the partials: median −23 dB against −29 dB in R8.1.1 (`register.csv`).
4. Early attack pitch 2 cents less exact than R8.1.1. **Low strings start slowly**, C in about 0.16 s, and D takes nearly twice as long as in R8.1.1 (section 12).
5. Fast alternation between strings is less regular than one string was.
6. The change from ordinary to split motion occupies a small part of the POS travel.
7. The A string gains few high partials at the bridge.
8. In Direct mode the lowest notes settle 2 to 4 cents sharp.
9. One direction of vibration per string, one rotation centre per bridge mode, no temperature in the friction, torsion as a filter, a synthetic body above 500 Hz. Bridge and radiating body come from different cellos.
10. Slip detail very near the bridge depends on the internal sample rate.
11. Small modulations of STIFF, DAMP, SIZE and RESON in old patches can be weaker (finer knob centre).
12. Strong modulation of the instrument costs about 2.5 times an ordinary note.
13. The loudest attacks on the low strings can reach the output limiter (8 V) with LEVEL at its default: 0.8 % of the notes in a restless melody over three octaves (`melody_peaks.csv`). In R8.1.1 it was 2.3 %, with peaks up to 16.3 V before the limiter; now they reach 10.6 V.

## 17. Approaches investigated or considered, and rejected

| Idea | Why not |
|---|---|
| Narrower or tilted hair for a brighter ponticello | no consistent effect on any string |
| More force for brightness | helps to about 0.8 of the maximum force, then only flattens the pitch |
| Aiming at still more slips beyond the ELEC end | the tone dies |
| Correcting pitch in advance for *sul tasto* | the ear does it already |
| Easing the bow at every crossing, or pressing before moving | audible gaps, slower starts |
| Extra pressure while a string is still starting | flattened the note for seconds (found in the final check, removed) |
| Letting the old finger stay a fixed time | the old note covered the new one (found in the final check, replaced by section 8) |
| Fitting stiffness at a whole-numbered partial | pitch jumps of 35–73 cents in narrow bands near 700 Hz |
| Bridge modes placed exactly on the body's resonances | three of them sat on the open G, D and A and made those strings ring far too short. Replaced by the measured curve |
| Pressing harder when an open string slips twice per vibration | locks it in that state. Easing the bow for a tenth of a second frees it |
| Starting low notes further from the bridge | 10 to 20 % quicker on C, more failed starts on the other strings |
| Half the torsional impedance for quicker starts | works on C, G and D, but contradicts the measured values and slows the A string |
| Adding weight only for a second string touched on purpose | correct in theory, no measurable difference |
| Thermal friction | no measured data for this instrument, higher cost, all calibration would start again |
| Second direction of vibration | doubles the cost of the strings; the first listening should show whether it is missed |
| Four separate bridge filters or bodies | not reciprocal, not passive, not one instrument |
| Copying from BEAU | not needed. Its source was read, see [mathematics](R82-MATHEMATICS.md#sources) |

R8.1's documents said that no local copy of BEAU existed. That was wrong and has been corrected there.

## 18. Recommendations

1. **Listen first**, in the order of the guide. Three answers would change the instrument: the natural default for the sympathetic strings, the tipping point of the ponticello, and the bow noise.
2. If matching notes sound hollow or restless, try a lower default before changing the physics. A player who also evens out the *loudness* by ear, as cellists do, would be the next step. The second direction of vibration would spread the resonance.
3. **For quicker, cleaner starts, give the strings real torsional waves.** Of everything tested (`start_dependence.csv`), torsion had the largest effect. Without it the C, G and D strings need two to three times as many vibrations. With half the torsional impedance they need 40 % fewer.
4. If the A string needs more brilliance at the bridge, measure or fit the body above 3 kHz.
5. For **R9**: the player already accepts an *intensity* and could use advance knowledge of the next note to prepare fingers, bow and strings. This would shorten crossings and legato.
6. For **R10**: violin, viola and bass need new tables of strings, bridge and body and new calibration maps. The engine itself does not depend on the cello.

---

## How to reproduce

```bash
make test                      # contracts and null tests, with all other modules
make strings-audit             # every CSV in build/r82/diagnostics
make test-strings-rack RACK_RUNTIME_DIR=...                # the module inside Rack's engine
build/strings-diagnostics build/r82/diagnostics listen     # the WAV files
STRINGS_SOAK_MINUTES=240 build/strings-diagnostics build/r82/diagnostics soak
python tests/strings_plots_r82.py build/r82/diagnostics build/r82/plots
python tests/strings_bridge_fit.py                         # repeats the fit of the bridge
```

All runs use fixed seeds. CPU times depend on the computer; everything else repeats exactly.
