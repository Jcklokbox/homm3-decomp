# Heroes of Might and Magic III: New World

Heroes III Complete 4.0 for Windows, Linux, the Mac and the browser: one
program over SDL3 and FFmpeg, built from the reconstructed C++ source. The game
plays the same as the original and uses the same maps and saved games. You can
switch between ten languages while playing. Network games do not work yet.

You need your own copy of Heroes III Complete, from GOG or Steam. The maps,
graphics and sound come from there.

## Branches

```text
decomp-complete-4.0 - - + - -> decomp-sod-chs-3.1
    |                   :
    | export            + - -> decomp-loki-1.0
    v
source-complete-4.0
    |
    | merge
    v
engine-complete-4.0
    |
    | merge
    v
new-world (you are here)
```

An **export** generates the whole branch from the one above it, so nobody edits
it by hand. A **merge** brings the new commits over. A dashed arrow shows where a
branch began; nothing is carried along it any more.

| Branch | Contents |
| --- | --- |
| [`decomp-complete-4.0`](https://github.com/sushi-shi/homm3-decomp/tree/decomp-complete-4.0) | The reconstruction of Complete 4.0, the English version that GOG sells, with its evidence and tools. The game is identical to the original. |
| [`source-complete-4.0`](https://github.com/sushi-shi/homm3-decomp/tree/source-complete-4.0) | The same source without the tools. It still builds the identical game. It is the repository's default branch. |
| [`engine-complete-4.0`](https://github.com/sushi-shi/homm3-decomp/tree/engine-complete-4.0) | Small C++ improvements and optional bug fixes. The game plays the same, and saves and maps stay compatible. |
| `new-world` | Large refactors and the port to Windows, Linux, the Mac and the browser |
| [`decomp-sod-chs-3.1`](https://github.com/sushi-shi/homm3-decomp/tree/decomp-sod-chs-3.1) | The reconstruction of Shadow of Death 3.1, the Simplified Chinese version from July 2000. It helped to find the source of Complete. The work on it has ended. |
| [`decomp-loki-1.0`](https://github.com/sushi-shi/homm3-decomp/tree/decomp-loki-1.0) | The reconstruction of the map editor in Loki's Linux version. It is identical to the original. |

A change starts on the branch that owns it and follows the solid arrows from there.
[How changes move between branches](https://github.com/sushi-shi/homm3-decomp/blob/decomp-complete-4.0/docs/tooling/ripple.md)

## Adventure-map zoom (this branch)

With the pointer over the adventure map, scroll up to zoom in or down to
zoom out: 50%, 75%, **100%** (initial), 125%, 150%, 200%. Zoom uses discrete
steps with area averaging when reducing and sharp interpolation when enlarging;
it is not a camera animation. Set `HOMM3_MAP_FILTER=nearest` for the old map
resampler. It tries to keep the
world pixel under the pointer in place, limited at the map edges. The zoomed-out
view draws more terrain tiles rather than shrinking a screenshot of the old view.

Only the adventure viewport changes; the HUD, dialogs, towns and battles keep
their normal size. The minimap outline follows the visible area. Zoom does not
expand spell range, alter movement rules or change the save format. The wheel
does nothing over the HUD or a dialog, while a hero is moving, or outside your
turn. The separate View World window retains its original controls.

## Graphics settings (Linux)

Use **System Options → Graphics** during the game to select FSR 1, Pixel Art,
Linear or Nearest. FSR 1 uses AMD's EASU reconstruction and RCAS sharpening on
a compatible OpenGL ES renderer; it is a spatial upscaler, not a change to the
game's artwork. If a GPU rejects the shader, the dialog reports the actual
fallback filter. The renderer and map still draw the original RGB565 game
frame; FSR cannot restore colors or detail absent from it.

The same menu selects the source screen width (Auto, 800, 960 or 1060 pixels).
The height remains 600; source-size changes take effect after the option window
closes and the game can safely resize. Settings are stored in the player's
folder. Existing towns, battles, dialogs and saves are unchanged. Environment
overrides for one launch: `HOMM3_SCALE=fsr|pixelart|linear|nearest`,
`HOMM3_MAP_FILTER=nearest`, `HOMM3_SCREEN_WIDTH=960`.

## Smooth pan (Linux)

This branch enables the source engine's smooth pixel camera and free stopping
as the Linux defaults. Edge and directional controls move the existing
camera rather than jumping tile-to-tile. It keeps elapsed-time motion with
fractional pixel/frame remainders and paces camera steps to the desktop's
reported display refresh (or a suitable integer divisor on very fast displays).
The period is saved with new input recordings; older scripts keep their
original cadence. Cursor and FSR quality are unchanged. At all zoom levels the off-screen native
map can reuse the previous drawing and refresh exposed strips; the existing
quality filter is applied after that, not to an incorrectly shifted upscaled
image. The minimap and map are posted coherently.

Build with both `HOMM3_SMOOTH_MAP=OFF` and `HOMM3_FREE_MAP_SCROLL=OFF` to restore
original square-jump behavior. Adventure spell ranges, game movement rules,
HUD geometry and save format are not enlarged by the smooth view.

## Rendering performance

On Linux the software mouse image updates on an 8 ms schedule instead of the
original 33 ms schedule. Hit testing keeps the original coordinates. FSR now
caches its EASU and RCAS results and recomputes only changed source regions with
the full filter support around them; moving the pointer preserves the same
upscaled pixels as a full-frame render. Scrolling a full map can still need
full reconstruction. Use Pixel Art to compare renderer cost.

For an opt-in timing report set `HOMM3_PERF_REPORT=/path/to/report.txt` before
launch. It reports driver/GPU, size, filter, refresh/VSync, game map draw,
render submission/present intervals, motion queue and software-cursor
presentation latency. Aggregates only (up to 24 five-second buckets); no
coordinates, key presses or game data. CPU-observed timings are not GPU
hardware timestamps or measurement of the display's own latency.

## Play on Linux

With [Nix](https://nixos.org/download):

```sh
nix run github:sushi-shi/homm3-decomp/new-world#play -- /path/to/Heroes3
```

The path is the installed game's folder, the one with `Data`, `Maps` and `MP3`.
It is remembered, so the next time you can leave it out. In a checkout of this
branch, `nix run .#play` does the same. The first start builds the game.

Saved games and settings are in `~/.local/share/homm3`. When something goes
wrong, the newest folder in `~/.local/share/homm3/sessions` has a log, a
recording of what you did and, after a crash, the last picture. Please attach it
to your report. `--replay <that folder>` in place of the path plays it again.

If Nix says that `nix-command` or `flakes` is disabled, add
`--extra-experimental-features 'nix-command flakes'` after `nix`.

## Play on Windows

This version is new and has hardly been played on Windows yet.

Build the program on Linux or in WSL, with Nix:

```sh
nix build github:sushi-shi/homm3-decomp/new-world#windows
```

Copy `result/bin/Heroes III.exe` to your computer with Windows, for example into
the folder of your game, and start it. It needs Windows 10 (version 1903) or
newer and no other file. It does not replace the original `HEROES3.EXE`. If it
does not find your game, it asks for the folder. Saved games, settings and
recorded sessions are in `%APPDATA%\homm3`.
[More about the Windows version](docs/porting.md#windows)

## Play on a Mac

This version is new. It builds and passes its tests, but nobody has played it on
a Mac yet.

You need Apple's command line tools (`xcode-select --install`),
[CMake](https://cmake.org) and [Ninja](https://ninja-build.org):

```sh
git clone --branch new-world https://github.com/sushi-shi/homm3-decomp
cd homm3-decomp
tools/mac/build.sh
open "build/mac/Game/Heroes III.app"
```

The first start asks for the installed game's folder, the one with `Data`,
`Maps` and `MP3`. You can copy it from a Windows computer. Saved games,
settings and recorded sessions are in `~/Library/Application Support/homm3`.
[More about the Mac version](docs/porting.md#the-mac)

## Play in the browser

On Linux or in WSL, with Nix:

```sh
git clone --branch new-world https://github.com/sushi-shi/homm3-decomp
cd homm3-decomp
HOMM3_DATA=/path/to/Heroes3 nix run .#wasm
nix develop .#wasm -c node web/serve.mjs build/wasm/Game
```

Then open `http://127.0.0.1:8080/heroes3.html` and choose the folder of your
game. The page reads the files on your computer and uploads nothing. The map
editor and the campaign editor are pages beside it, with links under the Start
button. The game lists the maps that you save there.
[More about the browser version](docs/porting.md#the-browser)

## Controls

The game is played with the mouse, as the original was. These keys work on the
adventure map:

| Action | Keyboard / mouse |
| --- | --- |
| Select, move, confirm | Left mouse button |
| Information about anything | Hold the right mouse button |
| Move the selected hero one step | Arrow keys or keypad |
| Scroll the map | Ctrl + arrow keys |
| Next hero / next town | H / T |
| Open the selected hero or town | Enter |
| Cast an adventure spell | C |
| Dig for the Grail / view the puzzle | D / P |
| View the world | V |
| Change between the surface and the underground | U |
| Kingdom overview / quest log | K / Q |
| Scenario or campaign information | I |
| End the turn | E |
| Save / load / new game / main menu | S / L / N / Escape |
| Full screen or a window | F4 |

## Gamepad

Connect one at any time. The left stick moves the pointer, A clicks and B goes
back. [What each button does](docs/porting.md#gamepads)

## Languages

Besides English, the game can switch to Czech, French, German, Italian, Polish,
Russian, Spanish, and Simplified and Traditional Chinese in System Options. The
translations come from the official releases, so you need a copy of the release
in that language. [How to make a language pack](docs/localization.md#language-packs)

A map can carry its texts in several languages.
[How to translate a map](docs/map-texts.md#translate-a-map)

## Build

| Command | Result |
| --- | --- |
| `HOMM3_DATA=/path/to/Heroes3 nix run .#linux` | Linux: `build/linux/Game/heroes3`, and its tests |
| `tools/mac/build.sh` | Mac: `build/mac/Game/Heroes III.app` |
| `HOMM3_DATA=/path/to/Heroes3 nix run .#wasm` | Browser: `build/wasm/Game/heroes3.html` with the editors' pages, and their tests |
| `tools/switch/build.sh` | [Nintendo Switch](docs/switch.md): `build/switch/Game/homm3.nro` |
| `nix build .#windows` | Windows, 64-bit, built on Linux: `result/bin/Heroes III.exe`, which needs no other file |
| `nix run .#map-editor` | Linux: builds and starts the [map editor](docs/editors.md#the-map-editor) |
| `nix run .#campaign-editor` | Linux: builds and starts the [campaign editor](docs/editors.md#the-campaign-editor) |
| `nix run .` or `nix run . -- all` | The game and the editors for Linux, in the Nix store (it prints the paths), and for Windows, in `build/windows` |

The game and its [two editors](docs/editors.md) are the same code on every
system. The original editors for Windows build on the
[engine branch](https://github.com/sushi-shi/homm3-decomp/tree/engine-complete-4.0#build).

`-DHOMM3_FIX_BUGS=ON` fixes [some bugs of the original](docs/optional-fixes.md).
Every build corrects the original's
[drawing mistakes](docs/porting.md#corrected-drawing).

### Build without Nix

See [Build and run on Linux](docs/porting.md#build-and-run-on-linux),
[Windows](docs/porting.md#windows) and
[in the browser](docs/porting.md#build-and-run-in-the-browser). The
[engine branch](https://github.com/sushi-shi/homm3-decomp/tree/engine-complete-4.0#build-without-nix)
says how to build the original editors.

## Reading the source

| Folder | Contents |
| --- | --- |
| [src/Game](src/Game) | The game: adventure map, towns, combat, computer players, campaigns, network play |
| [src/Platform](src/Platform) | Window, sound, movies and files through SDL3 and FFmpeg, with a small folder for each of Windows, Linux, the Mac and the browser |
| [src/Editor](src/Editor) | The [map editor](docs/editors.md#the-map-editor) and the [random map generator](src/Editor/rmg.cpp) of the game |
| [src/CampaignEditor](src/CampaignEditor) | The [campaign editor](docs/editors.md#the-campaign-editor) |
| [src/Dialogs](src/Dialogs) | The [dialogs](docs/dialogs.md) of the two editors, on every system |
| [src/ResourceManager](src/ResourceManager) | Archives, sprites, bitmaps, fonts and sounds |
| [include](include) | Headers |
| [vendor](vendor) | zlib |
| [maps](maps) | The events, quests and texts of the original maps and campaigns, as text |

- [How the port works](docs/porting.md)
- [Bugs in the original game](docs/bugs.md)
- [Dead code](docs/dead-code/README.md)
- [What came from Heroes II](docs/heroes2.md)
- [What changed since Shadow of Death](docs/versions.md)
- [Limits on map size, heroes and armies](docs/engine-limits.md)
- [File formats](docs/formats/README.md)

## Contributing

Send large refactors and work on the platforms to `new-world`
(`gh pr create --base new-world`). Say which systems you tested and how you
checked that the game still behaves the same. [AGENTS.md](AGENTS.md) has the
rules.

| Branch | What to send there |
| --- | --- |
| [`decomp-complete-4.0`](https://github.com/sushi-shi/homm3-decomp/tree/decomp-complete-4.0) | Mistakes in the reconstruction |
| [`engine-complete-4.0`](https://github.com/sushi-shi/homm3-decomp/tree/engine-complete-4.0) | Small C++ improvements and optional bug fixes |

Both reach this branch by merges.
