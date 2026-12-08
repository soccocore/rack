# soccocore Otonal Cantus

A VCV Rack 2 module for generating an 8-15 otonal cantus firmus.
This project is in early testing; feedback and bug reports are welcome.

For usage, controls, patching, and tuning, see the [Otonal Cantus manual](MANUAL.md).

## License

The soccocore Rack plugin is licensed under the **GNU General Public License,
version 3 or (at your option) any later version**; see [LICENSE](LICENSE).
This choice applies to this plugin project, not automatically to the sibling
Python prototype or its source documents.

## Current validation status

Windows builds against the Rack 2.6.4 SDK and the native test suite passes.
Earlier Windows builds were tested in Rack, including playback. Version 2.0.15
passed live save/reopen and duplication checks in Rack. Linux and macOS builds
and native tests are configured in GitHub Actions but have not yet been run.

Unsigned plugin DLLs and native test executables can be blocked by Windows
Smart App Control (error 4551). Sign and timestamp freshly built binaries before
executing them under that policy; do not disable or bypass security controls.
Rebuilding replaces the signature. The SDK strips the packaged DLL during
`make dist`, so use its `CODESIGN` hook to sign **after stripping**, or sign the
staged DLL and recreate the archive afterward. Verify the installed signature
as well. VCV Library Windows signing policy remains unconfirmed.

## Panel

See the [user manual](MANUAL.md) for panel controls and patching.

Pitch and generation rules are adapted from the sibling Python prototype and
its frozen musical specifications. Melodies start and end on h8, use a
stepwise cadence, have no repeated adjacent pitches or leaps over 750 cents,
and have one interior peak. The three-note case is h8-h9-h8. The 10-14 note
length preference is relaxed outside that range; short melodies may also relax
stylistic preferences. A request for a new melody can produce the same result.

Generation and generation-error logging run on a worker; the audio callback
does not search, wait or allocate. Requests are bounded and superseded; stale
results are ignored. Saving reads a synchronized snapshot of the active melody,
step, running/ended state, and pending manual replacement intent. On reopen,
pending Steps and Reset requests are regenerated at the selected length; New
mode precomputes its successor as usual. Older
patches retain the original parameter, clock, reset and pitch-output IDs;
legacy saved positions are treated as running. Steps CV and Gate are appended
ports.

## Build and test on this computer

The official MSYS2 MinGW64 toolchain and Rack 2.6.4 SDK were installed for
this project. Open the **MSYS2 MinGW 64-bit** shell, then run:

```bash
cd "$(cygpath -u 'C:\path\to\soccocore_rack')"
export RACK_DIR="$(cygpath -u 'C:\path\to\Rack-SDK')"
make
make test
make dist
```

`make dist` replaces this project's generated `dist` directory. Only install a
build after checking that no unrelated plugin occupies the target slug. The
SDK and Rack versions should match.
Both `make test` and `make dist` accept the SDK's `CODESIGN` variable as a
signing command, allowing fresh test executables and stripped packaged DLLs
to be signed before use.
The Makefile applies MinGW link flags only to Windows targets; use the
matching platform's Rack SDK and toolchain on macOS and Linux.

The [Rack platform checks](.github/workflows/rack-platform-checks.yml)
workflow runs native tests and packages the plugin with the Rack 2.6.4 SDK on
Linux x64 and both Apple Silicon and Intel macOS. It runs on pushes to `main`,
pull requests, or via **Run workflow** in the repository's Actions tab.
Download the `.vcvplugin` packages from the workflow run for live Rack smoke
tests; the workflow does not launch Rack or publish a release.

Native tests cover all note counts with ten seeds, deterministic generation,
exact ratios, both cadences, Schmitt hysteresis, clock/loop/New behavior,
superseding requests, error reporting, and state restoration at engine level.
The revised tests also cover idle startup, the remembered first clock, End's
last-note interval and stopped latch, Reset waiting for a clock, stopped-state
restoration, live step-count replacement in Loop, Steps CV mapping, concurrent snapshot
reads, and restoration of pending Steps and Reset requests at engine level.
On this machine, 1,240 generations took about 6.4 seconds total and one million
engine clocks about 36 ms total; these are not real-time guarantees or in-Rack
measurements.

## Rack smoke test

1. Restart Rack, add **soccocore Otonal Cantus**, and confirm Out and Gate stay
   at 0 V and Status stays red until a clock. Reset alone must not start playback.
2. Connect a clock to Clock and Out to a VCO's 1 V/oct input and a scope.
   With three steps, verify h8-h9-h8 and held voltages. Gate must stay at 10 V
   and Status must stay green even when the playing pitch is 0 V.
3. Check Loop and New modes, Reset during playback and fast clocks. In End,
   verify the last note is held for one clock interval, then Out/Gate drop to
   0 V and Status turns red. Further clocks cannot restart it; Reset then Clock can.
4. Patch 0 V, 5 V and 10 V to Steps CV and check replacement lengths 3, 34
   and 64. Confirm the readout shows 3, 34 and 64 and the knob dims even at
   0 V. Disconnect it and confirm the knob brightens and the readout follows
   the Steps knob again.
   Save/reopen and duplicate both running and ended modules to verify state
   restoration. In Loop, also save or duplicate after changing Steps or sending
   RESET with CLOCK stopped; the replacement should start on the next clock
   after it is ready.
5. Inspect the panel layout and labels at normal Rack zoom, and verify that
   deleting the module and closing Rack stop generation cleanly.

See the [Rack voltage standards](https://vcvrack.com/manual/VoltageStandards)
and [plugin build guide](https://vcvrack.com/manual/Building).
