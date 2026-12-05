# EMPRESS MEGAMIX

An unofficial PS2 IIDX fan project based on EMPRESS, with a multi-disc song
library, USB controller support and additional play/customization options.

## This software is entirely vibe-coded.

I built this by exclusively iterating with ChatGPT and Claude. I didn't write
any of the code myself. I did, however, do extensive hardware testing and
hand-pick the libraries and tools used for the workflow. I wrote and edited
the English user guide.

## Download

Get the [latest release](https://github.com/marysiamzawka/empress-megamix/releases/latest).

## How to use

[English](docs/guide.md) | [日本語](docs/guide-ja.md) | [한국어](docs/guide-ko.md)

Back up your original saves before using MEGAMIX. The download includes TXT
versions of these guides.

Known bugs are listed in the guide files.

Report bugs through [GitHub Issues](https://github.com/marysiamzawka/empress-megamix/issues). Include the information
listed under Reporting bugs in the user guide.

## Features

- **Works on a real PS2!**
- Play IIDX EMPRESS straight from a storage device (USB or MMCE) - no audio drifting
- Import and play every song from every IIDX PS2 game
- Support for USB controllers
- Native 480p
- Reduced audio delay (by 13ms)
- Music select
    - Songs without a chart in the selected difficulty stay listed with their closest chart
    - INFINITAS-style sort (current sort at the top right, SORT MENU while SELECT is held; key 2/4 next, key 6 previous; saved): DEFAULT, MUSIC NAME, DIFFICULTY, VERSION, MAX BPM, DIFFICULTY TYPE, CLEAR LAMP, SCORE RATE, MISS COUNT, MY BEST
    - Per-player difficulty in 2 PLAYERS BATTLE (always on, see below)
    - Modern option screen: TARGET SCORE list on the left (turntable scrolls, middle row selected) and option columns on the right, like the current release; values drawn with the game's own lettering at one size per screen; SP has STYLE / GAUGE / ASSIST / RANGE per player (keys 1/2, 3/4, 5/6, 7), DP one six-column screen (STYLE L/R, GAUGE, ASSIST, FLIP, RANGE); all loop; SELECT toggles DETAIL OPTION with ReMOD; can be turned off in MOD MENU
- Live play scene editor, per player in BATTLE
    - Lane light, keybeam height, note height, judgement height, explosion art and size
    - Frame, notes, turntable, lane cover, play layout
    - BPM notice
- MOD MENU on Music Select
    - Lane options: H-RAN, ALL-SCR, RANDOM+ / S-RAN+ / MIRROR+ and RANDOM trainer
    - Player options: Gauge Auto Shift
    - Game options: REGUL SPEED, GAMBOL timing, HAZARD and Quick Retry (with retained RANDOM)
    - Controller rebinding
- New savefile format to accomodate for expanded library (your original EMPRESS save is untouched)
- Optional ReMOD support (see below)

### ReMOD (not included)

MEGAMIX can import your own copy of R.G.Matsu's PS2 IIDX ReMOD 0.5 (EMPRESS):

```sh
python3 megamix.py remod "path/to/PS2 IIDX ReMOD Patcher" "path/to/MEGAMIX"
```

It adds EX-HARD and ASSIST EASY gauges, LIFT, R-RANDOM, DJ LEVEL VIEW and the DETAIL
OPTION page (FAST/SLOW, ghost score position, CLASSIC / FLOATING hi-speed, display area
lock and info, timing adjustment). **These features need ReMOD:** MEGAMIX's former
Floating Hi-Speed, Lock Cover, LIFT, R-RANDOM, Adjustment Timing, FAST/SLOW, F/S
Counters and Ghost menu items were removed in its favour. Timing is shared by both
players. EX-HARD clears get a yellow/red flashing lamp and an EX-HARD CLEAR folder
(between FULL COMBO and HARD CLEAR, added songs included). See the
[guide](docs/guide.md#remod-optional).

### Per-player difficulty in 2 PLAYERS BATTLE

Each player's SELECT moves their own difficulty (1P / 2P tags mark the diamonds).
Difficulties that use a different BGM or keysound bank cannot be mixed. When nothing
else can be mixed with 1P's difficulty, the cursors are linked and either SELECT moves
both. STANDARD follows its stage limits.

## Build the download

The maintainer/CI build requires Linux x86-64, Python 3.13 or later, Docker and
zstd. End users need only Python 3.10 or later for ISO generation and installation.
Cache generation is optional and additionally needs the documented Wasmtime
Python package.

```sh
docker pull ps2dev/ps2dev@sha256:5476fdfbf34d35eb644fde0a6f6533fb554a4a8171ce53dad7cd1df6077dfb05
python ci/build_builder.py --work-dir /tmp/megamix-build --output dist/megamix.zip
```

The GitHub Actions workflow runs the tests on Linux, Windows and macOS before
building the download on Linux. A successful manual run or `v*` tag build
publishes a GitHub Release named with its compile date (`DD-MM-YYYY`, Warsaw
time), containing `megamix.zip`. Each run has a unique release tag, including
reruns, so multiple builds on the same day can coexist. The ZIP and build
receipt are also retained as Actions artifacts.

The script downloads only the pinned open-source compiler/driver archives in
`ci/dependencies.json`. SHA256 and sizes are checked before use. Compilation runs
with networking disabled and only a new private source/build folder mounted in
the SDK container. Old object files, SDK installation paths, game ISOs, private
fonts and a previous release capsule are not build inputs.

For a fully cached build, add `--offline --dependencies /path/to/dependencies`.
Choose a new `--work-dir` for each build. The same entry point runs in Actions.
Generated ZIPs use fixed member order, timestamps and permissions.

## Notices

Third-party licenses are retained under `tools/release/licenses`,
`tools/release/cache-engine/licenses` and `tools/offdisc/licenses`; driver sources
come from pinned upstream archives. The unpacking stub's corresponding GPL
source is included in the generated install. Original MEGAMIX code is under the [MIT licence](LICENSE),
Copyright (c) 2026 MEGAMIX contributors. Third-party components retain their own
licences; see [NOTICE.txt](NOTICE.txt).
