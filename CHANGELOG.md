# Changelog

All notable changes to this project are documented here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and the project uses
[Semantic Versioning](https://semver.org/).

## [Unreleased]

### Added
- The window is pcrecomp's shared presenter (`runtime/present`, pcrecomp#213) in place of a
  plain GDI one: Direct3D 11 with five scalings (F12), vivid color (F9), borderless fullscreen
  (F11, Alt+Enter), the F10 settings menu and `gk1.ini`, the picture at 4:3, and an Xbox pad
  whose left stick is the mouse (`controller.ini`, pcrecomp#219). `--scale`, `--look`,
  `--fullscreen`, `--windowed`, `--gdi` and `--no-pad`.
- Sound: Sierra's AdLib music driver (`ADL.DRV`) and Sound Blaster digital driver
  (`DACBLAST.DRV`, speech and effects) are lifted with the interpreter and play on pcrecomp's
  emulated Sound Blaster at 220h, IRQ 5, DMA 1, its FM chip on ymfm's OPL3 (pcrecomp#220, and
  #221 for the driver's interrupt handler). `Setup.cmd`'s `RESOURCE.CFG` names them (a copy
  set up before is moved over); the silent drivers are still lifted. `--mute` (or
  `PCRECOMP_MUTE=1`) keeps the sound device closed, `--wav FILE` writes the mix.

### Fixed
- The interpreter crashed at start-up whenever the mouse moved over the window before it had
  set up; dos32 no longer hands a new mouse handler what happened before it (pcrecomp#218).

## [0.1.0] - 2026-11-20

### Added
- `CONTRIBUTING.md`, `CONTRIBUTORS.md`, `docs/building.md`, `docs/testing.md`.
- `setup.sh`, which says there is no Linux or macOS build yet and stops.
- An `installer` workflow for recomp-launcher, run by hand only.

### Changed
- Builds against pcrecomp main; the `pcrecomp-gk1` branch is merged.
- README in the house order (Getting Started, Status, Screenshots,
  Documentation, Contributors, License); the step-by-step build and the
  command line moved to `docs/building.md` and `docs/testing.md`.
- `NOTICE` is now `NOTICE.md`, saying what the MIT license covers and what it
  does not.

### Fixed
- `LICENSE` is plain MIT again: another project's notice had been appended to
  it.

## [0.1.0] - 2026-11-12

### Added
- `run_lift.py`: `SIERRA.EXE` (the DOS CD's SCI interpreter, Watcom, DOS/4GW)
  lifted with pcrecomp's LE front end, plus the silent sound and DAC drivers
  it loads at run time (`MIDNONE.DRV`, `DACNONE.DRV`), the function in its
  data object, and the kernel callbacks named only by instruction operands.
  3,772 functions, 0 errors.
- Host (`src/runtime/main.c`, from Wacky Wheels) on pcrecomp's `dos32`
  (branch `pcrecomp-gk1`): window with mouse, `--headless`, `--shot`, and
  `--keys` with mouse clicks (`click@X;Y`, `rclick@X;Y`, `move@X;Y`).
- It runs the title, the day 1 opening and the bookshop, where Gabriel walks
  and looks where you click.
- `Setup.cmd` (`tools/setup.ps1`), `launcher/launcher.json`, a netlab recipe
  (`gk1-recomp`), `tools/disas.py`, `docs/bringup.md`.
