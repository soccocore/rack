# Note: Otonal Quantizer and Otonal Generator are in development and are not yet published to the VCV Library.

# soccocore Otonal Cantus and Otonal Quantizer

Otonal Cantus is a VCV Rack 2 module that generates melodies using harmonics
8 through 15 of an overtone series. Clock it to send a held 1 V/octave pitch
to a VCO, and choose whether to loop, generate a new melody, or stop at the
end.

Otonal Quantizer quantizes a polyphonic 1 V/octave input to the cantus pitch
plus 1–7 other 8–15 harmonics, chosen in order from a harmony table for each
cantus pitch.

Otonal Generator generates a 1–15-note chord from a pitch input and the
harmonic series. Otonal Registers remains available in existing patches as a
hidden legacy module.

The modules are in early testing; feedback and bug reports are welcome.

## Features

- Generate melodies of 3-64 notes, with optional CV control of the length.
- Use Loop, New, or End playback modes and request a new melody with Reset.
- Send pitch CV to a VCO and a running gate to a VCA or other module.
- Use exact harmonic ratios rather than rounding pitches to 12-tone equal
  temperament.

See the [manual](MANUAL.md) for quick-start patches, controls,
tuning, and musical background.

## Testing status

Otonal Cantus version 2.0.15 has been tested in Rack on Windows, including
save/reopen and duplication. Otonal Quantizer, added in 2.1.0, has passed
native tests and a Linux x64 build but has not yet been tested in Rack.
Native tests and plugin builds have passed on Linux x64, macOS
Apple Silicon, and macOS Intel in
[GitHub Actions](https://github.com/soccocore/rack/actions). Live Rack testing
on Linux and macOS is still needed.

To report a problem, open an [issue](https://github.com/soccocore/rack/issues)
and include your operating system, Rack version, steps to reproduce it, and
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
tests and package the plugin; they do not launch Rack or publish a release.

On Windows systems using Smart App Control, unsigned plugin DLLs and test
executables may be blocked. `make test` and `make dist` accept the Rack SDK's
`CODESIGN` variable to sign the test executable and the packaged DLL. The
SDK strips the DLL during packaging, so it must be signed after stripping.
VCV Library's Windows signing policy has not yet been confirmed.

## License

This plugin is licensed under the **GNU General Public License, version 3 or
later**; see [LICENSE](LICENSE).
