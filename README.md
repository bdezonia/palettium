# Palettium

Palettium is a C89 graphics driver framework for legacy Windows. Its first
release target is a self-contained **Windows 3.1 driver for the Tseng ET4000AX**.
The shared renderer supplies software drawing operations. Each chipset backend
handles mode setup, video memory and palettes, and can accelerate individual
operations.

## What works today

| Component | Status |
| --- | --- |
| Shared renderer | Pixels, lines, fills, text, cursors, clipping, raster operations and blits across ten pixel formats. |
| ET4000AX display driver | Native banked 256-color desktop tested in Windows 3.1 Standard and 386 Enhanced modes. Uses original resources and requires no VESA BIOS. |
| DOS windows | The experimental PALPM VxD captured all three text changes in order in 86Box. PALDISP supplied the initial frame. PALGRAB displayed the updates in a separate Windows application. |
| Other targets | S3 Trio64 development is deferred. Windows for Workgroups 3.11, Windows 95 and Windows 98 remain future release targets. |

The current DOS experiment still uses the stock Windows virtual display driver
(VDD) and grabber. The next steps are to remove the initial DOS snapshot
requirement and integrate the capture code into Palettium's VDD and grabber.
Graphics-mode DOS windows, reliable switching and desktop responsiveness
remain open work.

## Build from the repository root

Use GNU Make, a C compiler and Python 3 on the build host. For Windows and
DOS binaries, configure Open Watcom with `WATCOM` set and its tools on `PATH`.

**Build the Windows 3.1 ET4000AX display driver**

```sh
sh tools/build-palwin31-complete.sh ET4K
```

The script builds `tests/exes/PET4K31.DRV` and checks its resources, imports
and resident code. See the [Windows 3.1 guide](windows/win31/README.md) and
[ET4000AX hardware notes](docs/et4000ax.md).

**Choose a verification target**

| Command | Purpose |
| --- | --- |
| `make test` | Run the main host tests. |
| `make test-all` | Include the standalone host suites. |
| `make native-list` | List native build jobs without running them. |
| `make native-all` | Build native targets and record results in `build/native-check/NATIVE.LOG`. |
| `make check-all` | Run the host suites, then the native builds if the suites pass. |

These commands run on the host. See the [native build guide](docs/v0240-native-master-build.md)
for prerequisites and logs. Test experimental drivers in a disposable VM.
Never install raw VxD link outputs.

## Find your way around

- [Shared code](common/) and [interfaces](include/) implement drawing, pixel formats
  and video state. See the [hardware API](docs/hardware-api.md) for backend integration.
- [Hardware backends](hardware/) contain chipset-specific code.
- [Windows 3.1](windows/win31/) contains the display driver, grabber work and
  [virtual display driver](windows/win31/vxd/). [DOS tools](dos/) exercise hardware and VM behavior.
- [Makefiles](makefiles/), [build tools](tools/) and [tests](tests/) support development.
- [Engineering notes](docs/) explain design decisions. [Handoffs](handoff/) record
  tested configurations and next steps. [Patch notes](patch-notes/) describe individual changes.

## Development records

See the [v0370 capture setup](handoff/HANDOFF-v0370.md) for the experimental
DOS window build and VM instructions. The [archived README](docs/history/root-readme-through-v0370.md)
preserves earlier milestone notes and links.

Keep release-by-release changes in `patch-notes/` and test evidence in `handoff/`.
Update this page only when the project's current capabilities, build instructions
or structure change.

## License and attribution

Copyright (c) 2026 Barry DeZonia.
Palettium is licensed under the [Apache License, Version 2.0](LICENSE)
(`Apache-2.0`). See [NOTICE](NOTICE) for project attribution. When
redistributing Palettium or derivative works, comply with the license,
including its applicable attribution and notice requirements.

If you build a driver or other project based on Palettium, please also
acknowledge Palettium in your README or documentation. This is a request,
not an additional license condition.

Third-party software, firmware, OEM drivers and locally supplied Windows
resources are not covered by Palettium's license grant; their respective
terms still apply. Releases previously made available under MIT retain
those permissions. The [historical MIT license](docs/history/LICENSE-MIT-through-v0083.txt)
is preserved for reference. New work uses Apache-2.0.
