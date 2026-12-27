# Bowed Strings R8.2: parameter ranges

CLASS, CONT and ELEC decide **how far a control can reach**. They never play anything by
themselves. With every knob at its centre the three ranges are the same instrument, sample for
sample.

- **CLASS** (Classical): ordinary construction, ordinary skilled playing.
- **CONT** (Contemporary): what is physically plausible on an acoustic instrument, including extended techniques.
- **ELEC** (Electroacoustic): beyond human hands and buildable instruments.

All numbers here come from [strings_ranges.cpp](../../src/strings_ranges.cpp). The table of
limits was printed by the program, not typed. The measured effect of every range is in
`range_mapping.csv` (knob law) and `range_extremes.csv` (sound at each setting).

## 1. Which range applies

For each parameter, the first of these that is set decides:

1. its own override (RANGE page);
2. the override of its group, *Performance* or *Instrument* (RANGE page);
3. the master range: the panel switch or, when a cable is connected, the RANGE input.

A fixed parameter stays where it was put while everything else follows the master.
**ALL TO INHERIT** on the RANGE page clears every override.

**RANGE input:** 0 V = CLASS, 5 V = CONT, 10 V = ELEC, at 100 % CV amount. In between, the limits
move continuously. The voltage is clamped to 0–10 V, replaces the switch, and is smoothed with a
time constant of 30 ms. The limits of the parameters move; nothing is crossfaded, no string
restarts and no filter is reset.

## 2. Limits

FORCE and VEL are relative to what the musician would do at that moment. The speeds in brackets
are for the ordinary 0.15 m/s.

### Performance group

| Control | Neutral | CLASS | CONT | ELEC |
|---|---|---|---|---|
| **FORCE** | ×1 | ×0.59 to ×1.52 | ×0.125 to ×4.9 | ×0.016 to ×22.6 |
| **VEL** | ×1 (0.15 m/s) | ×0.5 to ×2 (0.075–0.30) | ×0.125 to ×6.5 (0.019–0.98) | ×0.016 to ×26 (0.002–3.9) |
| **POS** (technique *t*, section 4) | 0, ordinario | −0.45 to +0.42 | −1 to +1 | −1.88 to +1.4 |
| **INCL** | the string being played | ±1 string | ±2 strings | ±3 strings |
| **HUMAN** | ×1, an ordinary player | off to ×1.8 | off to ×3 | off to ×8 |
| **VIB** (one-sided) | off | to ±35 cents | to ±120 cents | to ±1200 cents |
| **V.RATE** | 5.2 Hz | 3.2 to 7.5 Hz | 0.5 to 12 Hz | 0 to 60 Hz |
| Bow hair width | 8 mm | 4 to 12 mm | 0 to 16 mm | 0 to 32 mm |
| Intonation humanization | ×1 | off to ×2 | off to ×3 | off to ×6 |
| Portamento | clean | to 100 % | to 200 % | to 400 % |

### Instrument group

| Control | Neutral | CLASS | CONT | ELEC |
|---|---|---|---|---|
| **STIFF** (bending stiffness) | ×1 | ×0.35 to ×2.8 | ×0.063 to ×64 | ×0.0024 to ×4096 |
| **DAMP** (string losses) | ×1 | ×0.5 to ×2 | ×0.125 to ×11.3 | ×0.0078 to ×128 |
| **SIZE** (linear dimensions) | ×1 | ×0.87 to ×1.15 | ×0.5 to ×2 | ×0.125 to ×8 |
| **RESON** (modal Q) | ×1 | ×0.62 to ×1.62 | ×0.18 to ×5.7 | ×0.063 to ×32 |
| **ROSIN** μ static / dynamic, v₀ | 0.80 / 0.30, 100 mm/s | 0.69 / 0.33, 158 to 0.97 / 0.27, 63 | 0.60 / 0.37, 291 to 1.32 / 0.23, 34 | 0.55 / 0.44, 846 to 2.52 / 0.16, 12 |
| Body coupling (bridge mobility) | ×1 | ×0.35 to ×2 | rigid to ×5.7 | rigid to ×16 |
| Sympathetic strings | natural | 100 % damped to losses ÷1.6 | 100 % damped to losses ÷4 | 100 % damped to losses ÷128 |
| Bridge curve | the real curve | to 25 % flatter | to 75 % flatter | to level |

"Rigid" is −12 octaves of bridge mobility, where the bridge is switched to exactly rigid.

## 3. The knob law

Let *u* (0 to 1) be the distance of the knob from its neutral position as a share of the travel
on that side, *e*<sub>C</sub> the reach of CLASS on that side and *e* the reach of the range in use.

> value = neutral + e<sub>C</sub> · u<sup>c</sup> + (e − e<sub>C</sub>) · u³

*c* is 1 for everything except VIB (1.5, finer for small depths).

- Near the centre every range behaves like CLASS, so ordinary playing keeps its resolution in ELEC. At 10 % of the travel the ranges differ by at most a third.
- The outer part of the travel opens up to the extended territory.
- Between two ranges, *e* is interpolated linearly in the units below. VIB and V.RATE are interpolated geometrically, because cents and hertz there span more than a decade.
- The law is monotonic and has an exact inverse, which is used for the migration of old patches.

The units of the law are octaves (log₂ of the factor) for force, speed and all instrument factors,
so equal movements are equal ratios.

| Parameter | Knob, neutral at | Neutral value | Reach left C / C / E | Reach right C / C / E | Unit |
|---|---|---|---|---|---|
| FORCE | −1…1, 0 | 0 | −0.75 / −3 / −6 | 0.6 / 2.3 / 4.5 | octaves |
| VEL | −1…1, 0 | 0 | −1 / −3 / −6 | 1 / 2.7 / 4.7 | octaves |
| POS | −1…1, 0 | 0 | −0.45 / −1 / −1.88 | 0.42 / 1 / 1.4 | technique |
| INCL | −1…1, 0 | 0 | −1 / −2 / −3 | 1 / 2 / 3 | strings |
| HUMAN | 0…1, 0.5 | 1 | −1 / −1 / −1 | 0.8 / 2 / 7 | × ordinary |
| VIB | 0…1, 0 | 0 | | 35 / 120 / 1200 | cents |
| V.RATE | 0…1, 0.431 | 5.2 | −2 / −4.7 / −5.2 | 2.3 / 6.8 / 54.8 | Hz |
| Bow hair width | 0…1, 0.5 | 8 | −4 / −8 / −8 | 4 / 8 / 24 | mm |
| Intonation | 0…1, 0.5 | 1 | −1 / −1 / −1 | 1 / 2 / 5 | × ordinary |
| Portamento | 0…1, 0 | 0 | | 1 / 2 / 4 | × 100 % |
| STIFF | 0…1, 0.5 | 0 | −1.5 / −4 / −8.7 | 1.5 / 6 / 12 | octaves |
| DAMP | 0…1, 0.5 | 0 | −1 / −3 / −7 | 1 / 3.5 / 7 | octaves |
| SIZE | 0…1, 0.5 | 0 | −0.2 / −1 / −3 | 0.2 / 1 / 3 | octaves |
| RESON | 0…1, 0.5 | 0 | −0.7 / −2.5 / −4 | 0.7 / 2.5 / 5 | octaves |
| ROSIN | 0…1, 0.5 | 0 | −0.3 / −0.7 / −1.4 | 0.3 / 0.7 / 1.4 | friction character *e* |
| Body coupling | 0…1, 0.3 | 0 | −1.5 / −12 / −12 | 1 / 2.5 / 4 | octaves |
| Sympathetic strings | 0…1, 0.5 | 0 | −1 / −1 / −1 | 0.7 / 2 / 7 | left: absorption, right: octaves |
| Bridge curve | 0…1, 0 | 0 | | 0.25 / 0.75 / 1 | share flattened |

What a few settings give, turning right from the centre:

| Travel | FORCE CLASS / CONT / ELEC | POS CLASS / CONT / ELEC | STIFF CLASS / CONT / ELEC |
|---|---|---|---|
| 25 % | ×1.11 / 1.13 / 1.16 | 0.10 / 0.11 / 0.12 | ×1.3 / 1.4 / 1.5 |
| 50 % | ×1.23 / 1.43 / 1.73 | 0.21 / 0.28 / 0.33 | ×1.7 / 2.5 / 4.2 |
| 75 % | ×1.37 / 2.25 / 4.27 | 0.32 / 0.56 / 0.73 | ×2.2 / 8.1 / 47 |
| 100 % | ×1.52 / 4.92 / 22.6 | 0.42 / 1.00 / 1.40 | ×2.8 / 64 / 4096 |

Tooltips show the value in physical terms for the range that applies, and how far that range reaches.

## 4. POSITION in millimetres

POS is a technique, not only a place. *t* sets the contact point, and the musician coordinates
force, speed and the number of slips it aims at
(see [the mathematics](R82-MATHEMATICS.md#9-extended-bowing-regimes)).

| *t* | Name | Contact point |
|---|---|---|
| −1.88 | extreme sul tasto, ELEC end | middle of the string |
| −1 | extreme sul tasto, CONT end | β = 0.235 (162 mm on an open string) |
| −0.45 | sul tasto, CLASS end | β = 0.147 (101 mm) |
| 0 | ordinario | β = 0.10 (69 mm) |
| 0.42 | poco sul ponticello, CLASS end | 26 mm on an open string |
| 1 | molto sul ponticello, CONT end | 6.5 mm from the bridge on every string and note |
| 1.4 | beyond, ELEC end | 2.5 mm, or the closest point the simulation resolves |

β is the distance from the bridge divided by the vibrating length. For *t* > 0 the distance is
*y* = *y*₀ (6.5 mm / *y*₀)<sup>*t*</sup> with *y*₀ = 0.1 × vibrating length. For *t* < 0 it is
β = 0.1 · 2.35<sup>−*t*</sup>.

**Closest contact point the simulation resolves** (one internal sample from the bridge):

| Rack sample rate | C | G | D | A |
|---|---|---|---|---|
| 44.1 / 88.2 kHz | 1.02 mm | 1.53 mm | 2.30 mm | 3.44 mm |
| 48 / 96 kHz | 0.94 mm | 1.41 mm | 2.11 mm | 3.16 mm |

It does not depend on the note. The musician knows this limit and does not aim beyond it. When a
Replace voltage asks for a closer point, the string is bowed at the limit, the POS output reports
the point really used, and the display shows "limit".

## 5. Control voltages

**Modulate** (default) adds the voltage to the knob:

- FORCE, VEL, POS, INCL: ±5 V at 100 % = the knob's full travel.
- HUMAN, VIB, V.RATE, STIFF, DAMP, SIZE, RESON, ROSIN: 10 V at 100 % = the knob's full travel, so ±5 V around a centred knob also reaches both ends.
- The sum of knob and CV is clamped to the knob's travel. **There is no territory that only a cable can reach.** (In R8.1.1, CV could push force, speed and position beyond the knobs. The wider ranges replace that.)

**Replace** (Force, Velocity, Position, Inclination; ADV > Bow inputs) hands the parameter over.
These are absolute conventions and **do not depend on the range**:

| Input | Voltage |
|---|---|
| FORCE | 1 V = 1 N; 0 V or less lifts the bow |
| VEL | 1 V = 0.1 m/s, signed |
| POS | 0 V = middle of the string, each +2 V halves the distance to the bridge |
| INCL | 0 V = C string, 1 V = G, 2 V = D, 3 V = A; halfway between two of them touches both |

This is the one documented exception to "the range limits everything". A Replace cable is explicit
direct control, and patches that use it must keep their meaning. The same territory is reachable
from the knobs: any force up to 12 N in CONT, speeds beyond 1.2 m/s (12 V) in ELEC, and every
resolvable contact point in ELEC.

The CV amount of a Replace input scales the voltage.

## 6. What is not ranged, and why

| Setting | Reason |
|---|---|
| V/OCT, FINE, Tuning, custom tuning | The musical material and the scordatura belong to the Maestro. No range changes a pitch. |
| GATE, LEVEL, Bow length, String, Pitch interpretation, all mode switches | Choices, not quantities. |
| Adaptation | It is already complete at 0–100 %. "More than full correction" has no meaning. |
| Finger technique | 0–100 % covers none to twice the ordinary finger absorption and landing noise. |
| Vibrato delay, development, variability | Times and shares that are already free (0 to 5 s, 0 to 100 %). |

## 7. Where the numbers come from

- **CLASS** limits stay inside clean playing on the regime map of this instrument (`regime_map.csv`) for bowing, and inside the spread between real strings and real cellos for construction. They are judgements guided by published values (string sets, [Mansour et al. 2016](R82-MATHEMATICS.md#sources); vibrato and bow speeds of trained players), not a survey.
- **CONT** ends where a regime is complete: force from surface sound to raucous overpressure; position from mid-fingerboard to 6.5 mm from the bridge, where the bow hair touches it; vibrato as wide as a hand can rock and shift; bodies between a small viola and a double bass.
- **ELEC** ends where more travel no longer changes the sound, or where the simulation reaches a stated limit. Every end point is tested for finite, bounded output (contract `extremesStayFinite`).
- Neighbouring ranges sound different at their ends. `range_extremes.csv` lists level, centroid, balance, slips per period and decay for each.

## 8. Patches saved with R7 to R8.1.1

Their knobs had one fixed law each. When such a patch loads:

1. **The range switch is set to CONT**, whose territory covers what those knobs reached.
2. **Each knob moves to the position that gives the same physical value.** The new law has an exact inverse, so the value is the same to better than one part in a million.
3. **A value outside CONT sets ELEC for that parameter alone**, visible in red on the RANGE page. This concerns only outer knob positions: stiffness, body size and body resonance near their ends, POSITION far over the fingerboard, wide vibrato above ±120 cents and rates above 12 Hz.
4. **CV amounts are converted for inputs that have a cable** in Modulate mode. The new amount makes ±5 V (10 V for a knob at its end) reach what it reached before.
   - The sound without CV is exactly the old one.
   - For a centred knob the sweep is matched within 3–16 % of its old reach (rms).
   - In between, the new law is finer around the centre, so **a small modulation of STIFF, DAMP, SIZE or RESON can now sound weaker**. Raise its amount.
5. **Replace inputs, unpatched attenuverters and all other settings stay as they were.** New controls load at their defaults, also when an old preset is loaded into a module that is in use.

The new musician and the four strings still make an old patch sound different: that is the purpose
of R8.2. The migration only guarantees that no control silently means something else.

The conversion was checked in Rack with a patch in the format of R8.1.1
([strings-r811.vcv](../../tests/rack_probe_strings/strings-r811.vcv)), in Rack's engine with old presets
([test_strings_rack.cpp](../../tests/test_strings_rack.cpp)), and in the contract
`migrationKeepsPhysicalValues`.
