# soccocore

Five VCV Rack 2 modules for creating melodies and harmonies from the
harmonic series and performing them on a physically modelled cello:

## Repository and release status

The [VCV Library](https://library.vcvrack.com/soccocore) provides Otonal
Cantus, Otonal Quantizer and Otonal Motive. This repository contains the
latest development source, which can differ from the Library release. It
also includes Otonal Generator and the work-in-progress Bowed Strings R8.2
module; neither is currently available through the Library. Strings has not
yet completed listening review. A GitHub push or build does not submit a
Library update.

The published [manual](MANUAL.md) is unchanged: it currently covers Cantus,
Quantizer and Generator, but does not yet include Motive or Strings. Motive
and Strings development documentation is linked below.

## Modules in this repository

- **Otonal Cantus** generates clocked melodies using the octave-equivalent
  h8-15 overtone scale. Choose 3-64 steps, control the length with CV, and
  select LOOP, NEW, or END playback. Its pitch output drives a VCO, while
  its running gate can control a VCA.
- **Otonal Motive** stores a monophonic motive.
  Press PLAY or send a trigger to start one internally timed performance. The touchscreen-style
  display has **NEXT**, **PLAY** and **CURRENT** tabs. CURRENT is the
  committed motive that PLAY performs and varies; NEXT is the upcoming
  composition, previewed silently and edited by Length, Density, Complexity,
  Range and Mode. PLAY shows the actual performance, including its variation
  and playhead. COMMIT stops playback, makes the displayed NEXT the new
  CURRENT exactly, and composes a fresh NEXT with the same settings, so
  repeated COMMITs give new motives without touching a knob. COMMIT and PLAY
  arriving together play the newly committed motive. Every PLAY applies
  Variation; minimum Variation recalls the committed phrase exactly.
  The R5b development build adds Metric Attachment and Space controls,
  generated metrical and gestural hierarchies, exact written-time subdivision
  and Space-driven written rests. R5c makes Variation hierarchical. Each PLAY
  develops the committed motive through interpretation, articulation, melodic,
  rhythmic, silence, elaboration, reduction or combined transformations,
  chosen to reach a distance that rises with VAR. Throughout, it keeps the
  committed meter, length, settings and Density budget, and tracks which
  varied note came from which committed note. +10 V recomposes independently
  within the same meter. Notation adds tuplets, nested tuplets and exact
  local proportional segments. **R6** replaces the composer:
  - the meter comes first;
  - a germ cell of pitch and rhythm is restated and transformed;
  - structural pitches follow one contour and a harmonic-distance path;
  - Complexity selects a rhythmic and melodic vocabulary instead of the number
    of notes.

  **R6.1** extends tempo down to 1 BPM, removes written rests at low
  Complexity, renames the display states and simplifies rhythmic spelling.

  See the [R6.1 implementation report](docs/Motive/R6.1-IMPLEMENTATION-REPORT.md),
  the [R6 implementation report](docs/Motive/R6-IMPLEMENTATION-REPORT.md),
  the [R6 design rationale](docs/Motive/R6-DESIGN.md) and the earlier [R5c
  implementation report](docs/Motive/R5C-IMPLEMENTATION-REPORT.md).

- **Bowed Strings** (R8.2, development build) is a physically modelled cello
  with four strings and a built-in cellist.
  - A gate draws the bow. V/OCT is continuous, so glides and legato never
    restart the stroke, and nothing quantizes it.
  - Four persistent strings with measured properties meet in one bridge and
    one body. They set each other ringing. Scordatura and pure fifths are in
    ADV.
  - The cellist chooses strings, shifts, crosses, plays vibrato, corrects
    intonation by ear and supports the tone. **Direct** pitch interpretation
    follows V/OCT exactly.
  - **FORCE**, **VEL**, **POS** and **INCL** (bow inclination) adjust the
    player or replace it by CV. POS moves continuously from extreme *sul tasto*
    to *molto sul ponticello* and beyond. INCL gives crossings and double
    stops.
  - Stiffness, damping, body size, body resonance and rosin rebuild the
    instrument.
  - One switch with CV input, **CLASS / CONT / ELEC**, sets how far all
    controls reach: conventional cello, contemporary techniques, or beyond the
    physical. Single groups and parameters can be given their own range.

  Development documentation:

  - [R8.2 implementation report](docs/Strings/R82-IMPLEMENTATION-REPORT.md):
    what changed, measurements, limitations;
  - [parameter ranges](docs/Strings/R82-PARAMETER-RANGES.md): exact limits,
    equations and CV mappings;
  - [mathematics](docs/Strings/R82-MATHEMATICS.md);
  - [listening guide](docs/Strings/R82-LISTENING-GUIDE.md);
  - earlier reports: [R8.1.1](docs/Strings/R811-IMPLEMENTATION-REPORT.md),
    [R8.1](docs/Strings/R81-IMPLEMENTATION-REPORT.md),
    [R8](docs/Strings/R8-IMPLEMENTATION-REPORT.md) and
    [R7](docs/Strings/R7-IMPLEMENTATION-REPORT.md).

  `make test-strings` runs the contract tests of R8.2 and three null tests,
  which compare the frozen R8.1.1 engine with frozen R7, R8 and R8.1. They are
  also part of `make test`. The frozen copies are in `tests/reference`.
  `make test-strings-rack RACK_RUNTIME_DIR=<Rack folder>` (Windows) tests the
  module inside Rack's own engine: old presets, cables, bypass.

  `make strings-audit` runs the offline diagnostics on the same DSP code and
  writes CSV files, benchmarks and the listening package to
  `build/r82/diagnostics` (`STRINGS_OUT` changes the folder). Single sections
  run with `build/strings-diagnostics <folder> <section,section>`:

  - `regimes`, `position`: slip regimes and the POSITION continuum;
  - `tuning`, `onset`, `starts`: settled and early pitch, attacks, stuck notes,
    how quickly a resting string starts and why;
  - `identity`, `decay`, `registers`, `held`, `sympathetic`, `crossings`,
    `inclination`: the four strings, their bridge and the bow across them;
  - `ranges`: knob laws and the sound at the ends of every range;
  - `energy`, `numerics`: passivity, contact limits, oversampling;
  - `bench`: CPU and memory;
  - `soak` (long runs, `STRINGS_SOAK_MINUTES`) and `listen` only by name.

  `python tests/strings_plots_r82.py <csv folder> <plot folder>` draws the
  plots (numpy, matplotlib). `python tests/strings_bridge_fit.py` (numpy,
  scipy) repeats the fit of the bridge to the measurements in
  `docs/Strings/data`. `make strings-diagnostics-r811` builds the earlier audit
  of the frozen R8.1.1 engine.
- **Otonal Quantizer** quantizes polyphonic pitch CV to selected h8-15
  pitches. ROOT and DENSITY determine the available harmony-table pitches;
  OMIT and clickable exclusions let you restrict the selection further.
- **Otonal Generator** builds chords from the actual h1-15 harmonics,
  using a root reference and a greedy summed Tenney harmonic-distance
  calculation. DENSITY selects up to 15 notes. Packed OUT, fixed pitch
  channels, and matching fixed gates support different patching approaches.

Turning any of Motive's seven knobs selects NEXT; COMMIT by button or
trigger selects PLAY. CURRENT is selected only by clicking its tab. Ordinary
CV modulation and PLAY triggers do not change the selected screen.

To get started, connect V/OCT to an oscillator and GATE to an envelope or
VCA. Adjust the composition controls until NEXT shows a motive you like,
press COMMIT to make it CURRENT, and press PLAY. Turn VAR to change how each
performance develops from the committed motive.

Motive composes the meter first, then a germ: a short melodic cell bound to a
rhythmic cell. Later gestures restate it in sequence, inversion, retrograde,
augmentation or fragmentation, or contrast with it. A single contour places
the gesture beginnings, the climax and the ending (complete, open, motivic,
liquidating or abrupt). Complexity selects the rhythmic vocabulary, from even
values through dotted and additive patterns to triplets, quintuplets,
septuplets and nested tuplets. It also widens the intervals and moves the
harmonic colour from the even toward the odd harmonics, but it does not change
the attack count. Density sets a preferred attack count, with a small permitted
range at intermediate voltages. The endpoints remain one sustained note and
four attacks per beat. Space sets written silence, mostly between gestures.
Complexity scales Space's influence: there are no written rests at or below
-6 V, where lower Density gives longer notes instead; Space's influence returns
gradually (25% at -4 V, 50% at -2 V, 75% at 0 V) and is complete from +2 V.
Articulation is unaffected, and saved motives keep their rests.
Minimum Variation recalls the written score and hierarchies exactly; maximum
Variation composes anew within the committed meter and Density budget.

`make diagnostics` builds the standalone `build/motive-diagnostics` program
(`.exe` on Windows). Run it to print seeded distributions, example scores,
plan-realization comparisons and timing measurements. `make r5b-audit` runs
the bounded R5b population and historical comparisons and writes machine-
readable CSVs under `build/r5b-audit`. `make r5c-audit` runs the R5c Variation
audit:
- a voltage sweep;
- skeleton, correspondence, silence, independence, engraving and performance
  checks.

It writes CSVs, SVG notation and an `index.html` summary under
`build/r5c-audit`, and lists each check's result in `verification.csv`. The
command exits nonzero on failed checks. Run `make r5b-benchmark`
first to include the R5b timing comparison. It compiles the shared PLAY
benchmark against archived R5b sources in `build/probe/r5b/src`; set
`R5B_SRC` to use another copy. These archived sources are not included in
the repository. `make test-motive-r5c`,
`make test-motive-engraving` and `make engraving-diagnostics` cover Variation
and notation separately. `make test-motive-r6` checks the R6 composer's
contracts and is also part of `make test`. `make r6-comparison` compares
matched seeds of the R5c baseline (`R6_BASELINE_SRC`, default
`build/r6/r5c-baseline/src`) and R6, and writes
`build/r6/comparison/summary.md`. `make r61-engraving` lays out the same grid
with the archived R6 sources (`R61_BASELINE_SRC`, default
`build/r61/r6-baseline/src`) and with R6.1 and writes
`build/r61/summary.md` and side-by-side SVGs in `build/r61/index.html`.
Set `PYTHON` if `python` is not on the
shell's PATH. `make r6-examples` writes listings, scores and WAV files for
listening to both revisions under `build/r6/`. Both targets require archived
R5c sources, which are not included in the repository.

### Rack signal test (Windows)

The separately distributed R5c review ZIP includes a nine-second loopback in
`diagnostics/rack-host`; this recording is not included in the repository.
Run `.\tests\rack_probe\verify.ps1 -CaptureDir .\diagnostics\rack-host` in
PowerShell after extraction to check the captured signals and regenerate the WAV.
The recording is a free-running Fundamental VCO controlled by V/OCT and a VCA
controlled by GATE, not a synthesized approximation of the score.

To capture a fresh run, use a **separate** Rack user directory with 48 kHz,
one engine thread, Fundamental and the signed Soccocore release. Set `$probe`
to its `plugins-win-x64\MotiveProbe` directory and `$sdk` to the SDK directory.
With MinGW on PATH, from the source root:

```powershell
New-Item -ItemType Directory -Path $probe
Copy-Item .\tests\rack_probe\plugin.json $probe
g++ -D_USE_MATH_DEFINES -std=c++11 -O2 -shared "-I$sdk\include" "-I$sdk\dep\include" .\tests\rack_probe\probe.cpp "-L$sdk" -lRack -static-libstdc++ -static-libgcc '-Wl,-Bstatic' -lwinpthread '-Wl,-Bdynamic' -o "$probe\plugin.dll"
```

Sign the test DLL if required by local policy. Set `$rack` to the Rack executable
and `$testDir` to that isolated user directory. Use a fresh directory without
an old capture. Optionally put a **copy** of a plain JSON v6 patch there as
`legacy.vcv` for the migration check. Do not distribute that patch.

```powershell
$patch = (Resolve-Path .\tests\rack_probe\signal-test.vcv).Path
$run = Start-Process $rack -ArgumentList "--headless -u `"$testDir`" `"$patch`"" -Wait -PassThru
if ($run.ExitCode) { throw "Rack exited with $($run.ExitCode)" }
.\tests\rack_probe\verify.ps1 -CaptureDir $testDir
```

The test-only probe steps Rack's engine in 64-frame blocks without opening a
hardware output. New sessions generate different motives; the checks compare
recalls within a session. Neither the probe nor its data ships in the plugin.

Motive's display uses logarithmically spaced harmonic staves and the
StringClef. Scores fit on one or two systems at a shared proportional scale.
Exact rational durations are spelled as simply as possible: one plain, dotted
or double-dotted value wherever the note begins, then tuplets, and ties only
when no single value fits. Implied beats and bar lines never split a note. A duration
with no exact conventional spelling is drawn as an exact proportional segment,
and the heading counts these. Since R6 they are rare in new motives.
The Play cursor follows the steady beat clock independently of expressive
timing. Space generates exact written rests on the rhythm's own subdivision. GATE and TRIG stay low during rests;
V/OCT and VEL hold the previous note's values, and DYN can continue moving.
On sounding notes, articulation can shorten GATE and TRIG marks each attack.
Hover a note to see beat values. Motive is 16 HP, with each CV input directly beneath
its knob. Existing jack and parameter IDs are retained.

Tempo runs from 1 to 480 BPM, always in whole BPM for knob edits, typed
values and CV. The BPM CV keeps the earlier mapping (0 V = 15 BPM, 46.5 BPM
per volt, 10 V = 480 BPM) and continues below 0 V, reaching 1 BPM at -0.3 V.
Note durations follow tempo; gate gaps, minimum gaps and accent shapes keep
their physical times. Older saved motives migrate
to exact written time while preserving pitches, attack count and total length.
See [Motive decisions](docs/Motive/DECISIONS.md) for R5a timing, persistence,
the R5c Variation design and the remaining R5 roadmap.
The former EOC
jack is removed; its old output ID is reserved and silent.

The modules use harmonic-ratio tuning rather than 12-tone equal temperament.
They are inspired by species counterpoint and Tenney's harmonic-space ideas,
but do not enforce traditional counterpoint or voice-leading rules.

The [manual](MANUAL.md) covers Cantus, Quantizer and Generator, including
their musical background and quick-start patches; Motive documentation is
provided above and in the linked design and implementation reports.

## Version 2.1.1

- Adds Otonal Quantizer and Otonal Generator.
- Cantus RESET prepares a new melody whose first following clock outputs
  C immediately. While generation is pending, subsequent clocks hold C
  and count toward the melody's playback position.
- The Cantus display shows the current step and selected length, with a
  fixed separator and a dash when stopped.
- The Generator's root input is labeled **ROOT**, matching the Quantizer.
- The manual covers all three modules, their harmonic framework, and
  practical quick-start patches.

The version number applies to the whole plugin, not just Otonal Cantus.

## Availability and feedback

See the [VCV Library](https://library.vcvrack.com/soccocore) for available
modules and versions. Pushing this repository does not submit a Library
update.

Feedback and bug reports are welcome. Open an
[issue](https://github.com/soccocore/rack/issues) and include your operating
system, Rack version, plugin version, steps to reproduce the problem, and
any relevant Rack log messages.

## Building and testing

Install the matching [VCV Rack SDK and build tools](https://vcvrack.com/manual/Building)
for your platform. From the repository directory, set `RACK_DIR` to the SDK
directory, then run:

```bash
export RACK_DIR="/path/to/Rack-SDK"
make
make test
make dist
```

On Windows, use the MSYS2 MinGW64 shell and convert Windows paths with
`cygpath -u`. `make dist` replaces the project's generated `dist` directory.

The [platform checks](.github/workflows/rack-platform-checks.yml) run native
tests and build Linux x64, macOS Apple Silicon, and macOS Intel packages on
pushes to `main`. Download the matching `.vcvplugin` from the completed
[GitHub Actions run](https://github.com/soccocore/rack/actions). These checks
do not launch Rack, build a Windows package, or publish a Library release.

Windows systems using Smart App Control may block unsigned plugin DLLs and
test executables. `make test` and `make dist` accept the Rack SDK's `CODESIGN`
variable. The packaged DLL must be signed after the SDK strips it.

## License

Licensed under the **GNU General Public License, version 3 or later**;
see [LICENSE](LICENSE).
