# soccocore

Three VCV Rack 2 modules for creating melodies and harmonies from the
harmonic series:

- **Otonal Cantus** generates clocked melodies using the octave-equivalent
  h8-15 overtone scale. Choose 3-64 steps, control the length with CV, and
  select LOOP, NEW, or END playback. Its pitch output drives a VCO, while
  its running gate can control a VCA.
- **Otonal Quantizer** quantizes polyphonic pitch CV to selected h8-15
  pitches. ROOT and DENSITY determine the available harmony-table pitches;
  OMIT and clickable exclusions let you restrict the selection further.
- **Otonal Generator** builds chords from the actual h1-15 harmonics,
  using a root reference and a greedy summed Tenney harmonic-distance
  calculation. DENSITY selects up to 15 notes. Packed OUT, fixed pitch
  channels, and matching fixed gates support different patching approaches.

The modules use harmonic-ratio tuning rather than 12-tone equal temperament.
They are inspired by species counterpoint and Tenney's harmonic-space ideas,
but do not enforce traditional counterpoint or voice-leading rules.

See the [manual](MANUAL.md) for the musical background, controls, and
quick-start patches, including three-part harmony with different timbres
and polyphonic chords driven by a cantus.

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
