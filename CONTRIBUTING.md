# Contributing to Tire Wear

Thanks for helping! Bug reports, wheel reports, logs from setups we cannot reproduce (other GPUs, graphics mods,
tire mods, D3D11 wrappers) and pull requests are all welcome. Issues and pull requests may be written in English or
Portuguese.

## Reporting a bug

Use the **Bug report** template and attach, from `Documents\<game>\TireWear\`:

- `present_probe.log` (what the plugin saw on the GPU) and `hooks.log`; `blowout.log` for a blowout problem;
- your `ets2_tire_wear.ini` if you changed it;
- the list of `.dll` files in `<game folder>\bin\win_x64\` and `bin\win_x64\plugins\` (ReShade, graphics mods
  and other plugins hook the same functions).

The logs list file paths on your PC, which may include your Windows user name: check them before posting.

For force feedback on a wheel other than the Logitech G923, the **Wheel compatibility report** template is the most
useful thing you can send.

## Building

See [Building](README.md#building). Everything needed is in the repository, including the SCS Telemetry SDK 1.16
headers. Two offline tests run anywhere with a C++17 compiler:

```bash
c++ -std=c++17 -I src tools/trackertest/foottest.cpp src/player_tracker.cpp -o foottest
for s in "" moving ats ambiguous; do ./foottest $s || echo "foottest $s FAILED"; done
c++ -std=c++17 -O2 -I src tools/ptrmaptest/ptrmaptest.cpp -o ptrmaptest && ./ptrmaptest
```

## Code rules

These come from problems we already hit; please keep them:

- **Never change your truck's tires by guesswork.** Telling the player's wheels from traffic
  (`src/player_tracker.cpp`) must stay conservative: when in doubt, leave the tire as the game draws it.
- **Wear follows the game's own telemetry**, never a per-frame counter: the result must not depend on the FPS.
- **Keep the per-frame hooks cheap.** The game creates and destroys textures for hours; lookups go through
  `src/ptr_map.h`, never a scan of everything seen.
- Code and comments in English.
- Never commit files extracted from the game (models, textures, `.scs` archives, the executable) or binaries.

## Pull requests

- One topic per pull request, based on `main`.
- Say how you tested: offline tests and in game (ETS2 or ATS, version, truck, trailer, tire).
- CI (offline tests on gcc/clang, MSVC build of the DLL) must pass.
- Releases (the DLL and the zip) are published only by the maintainer, from this repository.

## License

By contributing you agree that your contribution is licensed under the
[GNU General Public License v3.0 or later](LICENSE), like the rest of the project.
