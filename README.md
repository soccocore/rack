# soccocore Otonal Cantus

A locally built VCV Rack 2 module for generating an 8-15 otonal cantus
firmus. This is an **experimental, unreleased build**. Its plugin and module
slugs are provisional; changing them after saving a patch may break that patch.
The final visual branding remains undecided.

## License

The soccocore Rack plugin is licensed under the **GNU General Public License,
version 3 or (at your option) any later version**; see [LICENSE](LICENSE).
This choice applies to this plugin project, not automatically to the sibling
Python prototype or its source documents.

## Current validation status

The Windows plugin builds against the Rack 2.6.4 SDK and its native tests
passed when run during development. However, the installed Rack application
reports:

> Failed to load library ... plugin.dll: code 4551

Windows identifies error 4551 as an Application Control policy blocking the
file. Consequently the panel, patch serialization and operation **inside Rack
have not yet been verified**. A system administrator or device owner must
arrange an appropriate trusted/approved build under the existing policy; do not
disable or bypass security controls. After approval, restart Rack and check its
log before attempting the patch test below.

The local plugin was placed under
`%LOCALAPPDATA%\Rack2\plugins-win-x64\soccocore`.
The generated `.vcvplugin` is local development output, not a release.
Do not submit it until the remaining release details and in-Rack testing are
complete.
The documented `make test` target also encountered `Permission denied` when
executing its newly compiled test program from this project directory. A
Windows Code Integrity event shows that the same Smart App Control policy
blocked it. A trusted signed build is needed for testing with that policy on.

## Panel

- **Notes**: integer length from 3 to 64; default 12. Changes apply when the
  next melody is generated, not to the current melody.
- **Loop/New**: Loop repeats the existing melody. In New mode, a successor is
  generated ahead and begins on the clock after the final note.
- **Clock**: rising trigger advances exactly one note. Pitch holds between
  triggers. Triggers already high when first connected must fall and rise.
- **New**: rising trigger requests a replacement; the next clock after it is
  ready starts it at note 1. A simultaneous Clock still advances the current
  melody. If generation is slow, playback continues and loops as necessary.
- **Pitch CV**: monophonic held 1 V/octave pitch; h8 is 0 V, normally C4 on a
  VCO tuned to Rack's default reference. Exact pitch is `log2(h/8) + octave`,
  including the lower h15 with negative voltage. There is no gate output.
- **Status**: blue = generating, green = ready or playing, red = generation
  failure or invalid saved state. Send a New trigger to retry after an error.

Pitch and generation rules are adapted from the sibling Python prototype and
its frozen musical specifications. Melodies start and end on h8, use a
stepwise cadence, have no repeated adjacent pitches or leaps over 750 cents,
and have one interior peak. The three-note case is h8-h9-h8. The 10-14 note
length preference is relaxed outside that range; short melodies may also relax
stylistic preferences. A request for a new melody can produce the same result.

Generation runs on a worker; no search, waits or allocation are performed in
the audio callback. Requests are bounded and superseded; stale results are
ignored. Patch persistence is designed to restore the current melody and step
and to regenerate any pending next melody; actual Rack save/reopen testing is
still pending the Application Control approval.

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

Native tests cover all note counts with ten seeds, deterministic generation,
exact ratios, both cadences, Schmitt hysteresis, clock/loop/New behavior,
superseding requests, error reporting, and state restoration at engine level.
On this machine, 1,240 generations took about 6.4 seconds total and one million
engine clocks about 36 ms total; these are not real-time guarantees or in-Rack
measurements.

## Rack smoke test after policy approval

1. Restart Rack, add **soccocore Otonal Cantus**, and confirm the status light
   turns green once generation completes.
2. Connect a clock to Clock and Pitch CV to a VCO's 1 V/oct input and a scope.
   Verify stepped, held voltages and audible pitches. Connect an envelope/gate
   separately if desired; this module does not output a gate.
3. Check Loop and New modes, a New trigger during playback and fast clocks.
   Save and reopen the patch to verify the melody and position are restored.
4. Inspect the panel layout and labels at normal Rack zoom, and verify that
   deleting the module and closing Rack stop generation cleanly.

See the [Rack voltage standards](https://vcvrack.com/manual/VoltageStandards)
and [plugin build guide](https://vcvrack.com/manual/Building).
