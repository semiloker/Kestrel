<div align="center">

<img src="assets/logo.png" alt="Kestrel" width="120">

# Kestrel

**Battery, system and frame-time overlay for Windows.**

One portable executable that shows what your machine is actually doing: battery
health, CPU and GPU load, package power, and real per-application frame timing,
in an always-on-top overlay you can keep open while you play.

[![CI](https://github.com/semiloker/Kestrel/actions/workflows/ci.yml/badge.svg)](https://github.com/semiloker/Kestrel/actions/workflows/ci.yml)
[![Release](https://img.shields.io/github/v/release/semiloker/Kestrel?sort=semver)](https://github.com/semiloker/Kestrel/releases/latest)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)

<br>

<img src="assets/overlay-preview.png" alt="Kestrel's overlay editor with the Gaming preset" width="820">

<sub>The editor previews the same panel you see in a game. The example uses simulated readings.</sub>

</div>

---

## Why Kestrel

Most Windows monitoring tools fall into one of two camps. Either they are heavy
suites that install a kernel driver and a background service, or they are simple
gadgets that only show what `GlobalMemoryStatusEx` hands them.

Kestrel sits between the two on purpose:

- **No kernel driver, no installer, no service.** A single portable executable.
  CPU package power is read through the Windows Energy Meter counter set rather
  than a ring-0 MSR driver. The same rule sets the ceiling on what Kestrel can
  tell you about CPU temperature — see [Temperatures](#temperatures), which is
  honest about it.
- **Per-process frame timing.** Kestrel uses ETW present events for frame rate
  and intervals. It estimates GPU time per frame from the process's GPU engine
  counters over the measured sampling interval.
- **Honest about missing data.** When a value cannot be measured, Kestrel shows a
  dash. It never prints a plausible-looking zero in place of a number it does not
  have, and it writes the reason to a log you can read.
- **Small footprint.** The overlay redraw rate is yours to pick, and performance
  counters are sampled on a background thread so neither the window nor the
  overlay ever waits on them.
- **Built for laptops.** Compare the frames delivered per watt-hour of CPU
  package energy across two runs. The overlay also warns when your charger
  cannot keep up with the load.

### What Kestrel deliberately will not do

RTSS and MSI Afterburner hook into the game's own present chain to draw inside
it and to cap the frame rate. That means injecting a DLL into the game process.
Kestrel does not do this, and will not:

- anti-cheat systems treat injection as an attack, and users get banned for it
- it contradicts the whole point of a portable executable with no installer

The cost of that choice is honest: **there is no frame limiter, and the overlay
cannot draw over exclusive-fullscreen games.** Most modern titles run borderless
or flip-model, where the overlay works fine. If you need a frame cap, use RTSS
alongside Kestrel.

---

## Features

### Overlay

- The window and the per-pixel alpha overlay use [Areole](https://github.com/semiloker/areole).
  Try the black or white theme under **Settings**.
- Stays above composited fullscreen and borderless windowed games
- Use a corner and margin, or drag the overlay to a custom position.
  Relative positions adapt to the available space on the game monitor.
- Rolling graphs cover 24 seconds at every refresh interval. Missing samples
  leave gaps. Each group shares a scale and a unit.
- Choose **FPS only** for a compact number. Open **Overlay > Choose metrics**
  to switch rows on or off. Expand a row for its label, min/max range, graph
  and order controls where available. The preview uses the overlay's scales.
- Refresh every 50, 100, 250 or 500 ms. Hidden panels skip rendering. Unchanged
  frames skip presentation. Recording continues when the overlay is hidden.
- Global hotkeys: `Ctrl+Alt+H` to show and hide, `Ctrl+Alt+1/2/3` to switch
  preset, `Ctrl+Alt+B` to start and stop a recording

### Frame timing

- Frames per second and frame interval in milliseconds
- **1% low and 0.1% low computed from individual frame intervals**, not from
  averaged samples. `1% low = 1000 / P99(frame time)`, the same definition
  MangoHud and CapFrameX use, so the numbers are comparable between tools.
  Each figure stays a dash until enough frames exist to mean anything: 100
  frames for the 1% low, 1000 for the 0.1%
- A CPU/GPU bottleneck indicator compares estimated GPU time to the frame
  interval. This is a sampling-based hint. It cannot identify the duration
  of any individual GPU job.
- Graphics API detection: D3D9, D3D11, D3D12, OpenGL, Vulkan
- Automatically follows the process that is presenting frames, so the reading
  survives alt-tabbing out of the game

### System

- CPU total and per-core utilisation
- CPU package power in watts, read from hardware RAPL counters
- **Frames per watt**, the number that tells you whether raising the power limit
  actually bought you anything
- GPU utilisation and estimated GPU time per frame for the measured process
- **Video memory in use against the adapter's capacity**
- GPU fan speed in RPM, read from the same driver block as the temperature
- CPU and GPU temperature. Every reading is labelled by the chip it came from,
  so `GPU:` covers load, watts, temperature and fan, told apart by their units.
  Read [Temperatures](#temperatures) before trusting the CPU figure
- Physical memory and commit charge
- Display resolution, render scale, refresh rate and composition state

### Temperatures

Temperature is the one reading Windows does not hand out evenly, so it is worth
knowing where each number comes from.

**GPU** needs nothing extra. Kestrel asks the display driver through the
WDDM adapter interface, the same source Task Manager reads, so the value is the
die temperature the card itself reports and it works on any vendor. Integrated
graphics normally expose no sensor, and the row stays a dash.

**CPU** is the hard one. The digital thermal sensor on an Intel or AMD
package sits behind a model-specific register that only kernel-mode code can
read. Every tool that shows a true core temperature ships a signed kernel driver
to get at it. Kestrel does not ship one, for the same reason it does not inject
into games.

That leaves two sources. Kestrel picks the better one automatically:

| Source | What you get | Requirement |
| --- | --- | --- |
| MSI Afterburner shared memory | The real package temperature | Afterburner running |
| ACPI thermal zone | An approximation, often a board sensor | None |

If MSI Afterburner is running — many people already keep it resident for fan
curves — Kestrel reads the package temperature it publishes. Nothing has to be
configured in either program, and Kestrel neither launches nor talks to
Afterburner; it only reads the block Afterburner shares while it is up.

Otherwise Kestrel falls back to the ACPI thermal zone exposed by your firmware.
On laptops that zone usually tracks the CPU closely enough to be useful. **On
desktops it frequently does not.** Many boards publish only a chipset or chassis
zone, which will sit near 28 °C whether the machine is idle or pinned at 100%.

So if your CPU temperature never moves, it is not a bug in the reading, it is the
wrong sensor being the only one available. The tooltip on the setting tells you
which case you are in, and the log names the exact source:

```
temps: gpu from d3dkmt on 'NVIDIA GeForce RTX 2070 SUPER', 32.8 C (limit 88 C)
temps: cpu from MSI Afterburner shared memory, 58.0 C
```

against the fallback:

```
temps: cpu from ACPI zone '\_tz.tz00' via pdh, 27.9 C
```

If no source answers, the row shows a dash and the sensor name is dimmed.
You can still configure the row before connecting a supported device.

### Battery

- Charge level, voltage, current rate and remaining capacity
- Estimated time to empty and time to full
- Charge cycle count and wear against the design capacity
- Designed and full-charge capacity, chemistry, manufacturer
- Pack temperature, where the firmware reports one
- Manufacturer, model, serial and manufacture date, with the pack's age worked
  out from it, so a wear figure has some context
- **Charger deficit warning** — plugged in and still draining, because the load
  exceeds what the power supply delivers
- A slow background log of charge, wear, cycles and temperature to
  `battery-history.csv`, so ageing is visible over months rather than only
  right now. Turn it off with `battery.history=false`

### Recording a run

- `Ctrl+Alt+B` starts and stops a capture, with a `REC` row in the overlay so
  you always know it is running. The overlay does not have to be visible
- The measured process, overlay monitor and per-game profile stay pinned for
  the entire run, even if you alt-tab while recording
- In **Recordings**, choose **Manual**, **30 s**, **60 s** or **120 s** before
  recording. The hotkey uses this duration and can also stop a run early.
- Filter saved runs by game. When two or more runs are listed, choose **Compare runs**
  and select **A** and **B** beside different runs. The last column shows B minus A.
  Check the duration warning before comparing totals. Dashes indicate missing or insufficient samples.
- Compare average FPS, 1% and 0.1% lows, stutters per minute, CPU package watts,
  CPU energy in Wh and frames per CPU Wh. Battery draw measures the whole
  device during discharge. A run's details also include median and worst
  frame intervals and projected battery life when available.
- One CSV row per frame in `%APPDATA%\Kestrel\captures\`, plus an `index.csv`
  of every run, both readable by Excel or a script
- Capture finalization runs in the background. A run stops automatically at
  240,000 frames or six hours, and power samples are downsampled to one per
  second so an unattended capture cannot grow memory indefinitely

### Updating

- Checks GitHub for a newer release only when you ask it to, never on its own
- Downloads the exact `kestrel.exe` and matching SHA-256 checksum asset over an
  allowlisted HTTPS redirect chain. Authenticode is also verified when the
  release is signed
- Installs in place and keeps the previous build as `kestrel.old.exe`, with a
  roll-back button if the new one misbehaves. Both update and rollback verify
  the executable again immediately before the replacement process starts
- An elevated process updates only from an administrator-protected directory,
  preventing a writable parent directory from swapping the verified launch path

### Application

- Settings persisted to `%APPDATA%\Kestrel\settings.ini`
- Per-game profiles that remember the selected metrics and appearance for each
  executable
- JSON settings export and import for backups or deployment
- Diagnostic log at `%APPDATA%\Kestrel\kestrel.log`
- Start with Windows, optionally elevated through a scheduled task so that no UAC
  prompt appears on every login
- Per-monitor DPI aware
- Monochrome light and dark themes. Existing themes retain their light or
  dark setting. The old accent colour no longer affects the UI.
- Minimise to tray

---

## Requirements

- Windows 10 version 1607 or newer, 64-bit
- Administrator rights **only** for frame-timing metrics. Everything else works
  as a normal user.
- MSI Afterburner, optional and only for the CPU package temperature. Without it
  that row falls back to an ACPI thermal zone, which is approximate on most
  desktops. See [Temperatures](#temperatures).

---

## Installation

Download `kestrel.exe` from the [latest release](https://github.com/semiloker/Kestrel/releases/latest)
and run it. There is no installer. Runtime settings, logs and captures stay in
`%APPDATA%\Kestrel`; enabling autostart additionally creates the documented
Task Scheduler entry or `Run` registry value.

---

## Usage

### Showing the overlay

**Overview** shows CPU, GPU and RAM usage and links to the editor and recordings.
On a laptop, battery details appear below. Narrow windows move the navigation
from the side to the top.

1. Open **Overlay** and choose **FPS only**, **Minimal**, **Gaming**, **Everything**,
   **Esports**, **Laptop**, **Benchmark** or **Streamer**.
2. If the preview is too small, click **Enlarge**. Use **Choose metrics** to
   adjust the layout or **My presets** to save it. **Esc** returns to the editor.
3. Turn on **Show overlay** at the top of any page. Press `Ctrl+Alt+H` to
   toggle it in a game.

### Enabling frame metrics

Real-time ETW tracing requires administrator rights. **About** shows the frame
source, target process and whether Kestrel needs elevation, cannot start the
trace or is waiting for frames. The live lows use a 20-second window. Each
saved run uses the full recording.

Open **Settings > Behavior** and turn on **Run as administrator**. This registers a Windows
scheduled task that starts Kestrel at logon with elevated rights. You will see one
UAC prompt when the task is created and none afterwards, including when you start
Kestrel manually, because it relaunches itself through that task.

### Configuration

Choose the language, theme, position, size and refresh interval in **Settings**. The resulting
`%APPDATA%\Kestrel\settings.ini` is plain `key=value` text and can be edited by
hand while Kestrel is closed. Profile section names are encoded so arbitrary
executable names cannot alter the INI structure. Deleting the file resets
everything.

Choose **Use Windows language** or search by name or language code at
first launch or under **Settings**. The interface switches immediately.
The portable EXE includes English, Ukrainian, Polish, German, Spanish,
Brazilian Portuguese, French, Turkish, Italian, Japanese, Korean, Russian
and Simplified Chinese. The compact HUD keeps the same units and abbreviations.
See the [translation guide](lang/README.md) for language codes, overrides
and adding a pack.

### Overlay Editor 2.0

Open **Overlay > Style and order**. Drag a metric row onto another row.
Each shared graph follows the last visible metric with that unit. Choose a
color swatch to customize a trace, and enable its graph under **Choose metrics**.
Change font size and spacing independently of the overall overlay scale.

Select **Move overlay**, drag the on-screen panel and release to save.
This turns the overlay on and temporarily allows mouse input. **Esc** in
Kestrel or a right-click on the panel ends positioning. Choose a corner in
**Settings** to remove the custom position.

Under **Overlay > My presets**, export the current layout as a `.kestrel`
file or import one to apply it. Files contain metric switches, graph flags,
labels, ranges, row order, colors, font size and spacing. They leave other
preferences, profiles, recordings and display position alone. Save to a
slot to keep a second layout before importing.

Open **Overlay > Profiles** to see the current editing scope. Focus a game
and return to Kestrel to create a profile for its executable. Select a saved
layout or global settings, then copy it to the game. Resetting a profile
restores inheritance. Language, startup behaviour and recording duration
stay global. The measured game and its profile stay pinned during a capture.

Settings can also be backed up in a bounded JSON format. Close the running
instance before importing:

```powershell
kestrel.exe --export-settings kestrel-settings.json
kestrel.exe --import-settings kestrel-settings.json
```

Three keys have no user interface, because they exist for diagnosing games whose
present events Kestrel does not recognise yet:

| Key | Meaning |
| --- | --- |
| `etw.fallbackProvider` | Provider index: `0` DXGI, `1` D3D9, `2` DxgKrnl |
| `etw.fallbackEventId` | Event ID within that provider to treat as a presented frame |
| `etw.deepCensus` | `1` enables an unfiltered DxgKrnl event census. Expensive, diagnostics only |

---

## Troubleshooting

Kestrel writes a diagnostic log to `%APPDATA%\Kestrel\kestrel.log`, truncated on
every start. It is the first place to look.

**No frame rate, frame interval or GPU milliseconds.** The log will say
`etw: not elevated`. Enable **Run as administrator** in **Settings > Behavior**.

**Frame metrics work in some games but not others.** Kestrel recognises the
common present events of DXGI, D3D9 and the DirectX graphics kernel. If a game
uses a path outside that list, Kestrel runs an event census and writes a table:

```
etw census for pid 8108 (game.exe) over 8.0s:
  provider=0 (DXGI    ) id=178   count=470     rate=58.7/s
  provider=0 (DXGI    ) id=186   count=990     rate=123.6/s
```

Find the row whose rate matches the frame rate the game reports, then put its
provider and ID into `settings.ini` as `etw.fallbackProvider` and
`etw.fallbackEventId`. Ignore rows at a multiple of your frame rate. Please also
open an issue with the table so the ID can be recognised for everyone.

**The overlay is invisible in a game.** Kestrel draws into a layered window, which
the desktop compositor places above composited and borderless windowed games. A
game in true exclusive fullscreen bypasses the compositor entirely and cannot be
overlaid without injecting code into its process, which Kestrel does not do.
Switch the game to borderless windowed mode.

**CPU package power shows a dash.** The machine does not expose a package rail
through the Windows Energy Meter counter set. The log lists the instances that
were found.

**CPU temperature is stuck near room temperature.** You are reading an ACPI
thermal zone that measures the board rather than the processor, which is what
most desktop firmware exposes. Start MSI Afterburner and the row switches to the
real package temperature by itself. The background is in
[Temperatures](#temperatures).

**The temperature label is dimmed.** Windows may have no thermal zone for
the CPU, or the driver may report no sensor for the GPU. The log says
which. Integrated graphics commonly have no GPU sensor.

**GPU temperature is missing on a laptop with two GPUs.** Kestrel polls adapters
in order of dedicated video memory and takes the first one that answers, so the
discrete card wins. If only the integrated GPU is present, there is usually
nothing to report.

---

## Building from source

### Prerequisites

- MSYS2 with the MinGW-w64 toolchain, or any GCC 13 or newer targeting
  `x86_64-w64-mingw32`
- GNU Make
- Python 3 with Pillow, only to regenerate the icon

```bash
pacman -S mingw-w64-x86_64-gcc mingw-w64-x86_64-make
```

### Build

```bash
git clone https://github.com/semiloker/Kestrel.git
cd Kestrel
mingw32-make
```

The result is `bin/kestrel.exe`, statically linked so it runs without MinGW
runtime DLLs beside it.

```bash
mingw32-make clean
```

Header dependencies are tracked, so editing a header rebuilds everything that
includes it. A plain `mingw32-make` after any change is always correct.

To build and run the regression tests with CMake:

```bash
cmake -S . -B build -G "MinGW Makefiles" -DKESTREL_BUILD_TESTS=ON
cmake --build build
ctest --test-dir build --output-on-failure
python tools/check_languages.py
```

### Regenerating the logo

The icon is generated from code so that it stays reproducible:

```bash
python tools/make_logo.py assets
```

This writes `assets/kestrel.ico` containing every size from 16 to 256 pixels,
plus the PNG and SVG variants used by this document.

### Project layout

| Path | Contents |
| --- | --- |
| `src/`, `include/` | Application source |
| `assets/` | Logo and icon, generated by `tools/make_logo.py` |
| `third_party/areole/` | Pinned Areole sources and MIT licence |
| `tools/` | Helper scripts |
| `app.rc`, `app.manifest` | Icon, version block, DPI awareness declaration |
| `.github/workflows/` | Continuous integration and release automation |

Key modules:

| File | Responsibility |
| --- | --- |
| `etw_bi.*` | ETW session, present-event tracking, per-process frame timing |
| `canvas_bi.*` | Areole rasterization, font fallback, clipping and DPI scaling |
| `overlay_bi.*` | Shared preview and layered-window overlay renderer |
| `hud_bi.*` | Overlay data model, series history, layout |
| `resource_usage_bi.*` | Shared PDH query for CPU, GPU, power and memory |
| `gpu_sensor_bi.*` | GPU temperature via the WDDM adapter block, NVML fallback |
| `mahm_sensor_bi.*` | Optional CPU package temperature from MSI Afterburner |
| `battery_history_bi.*` | Slow background log of battery state to CSV |
| `autostart_bi.*` | Registry and Task Scheduler autostart |
| `settings_bi.*` | INI persistence |

---

## Roadmap

Ordered roughly by priority. Suggestions are welcome, open an issue.

- **Overlay performance.** Measure additional GPUs, mixed-DPI displays and
  power profiles in borderless games.
- **Wider frame-source coverage.** Recognise more present events so that OpenGL
  and Vulkan titles work without manual configuration.
- **Multi-GPU awareness.** Report each adapter separately instead of summing.
- **Signed distribution.** Publish an Authenticode-signed binary whenever the
  project signing secrets are available.
- **More translations.** The language-file mechanism is ready; additional
  reviewed translations are welcome.

---

## Contributing

Bug reports and feature requests belong in
[GitHub Issues](https://github.com/semiloker/Kestrel/issues).

A useful bug report contains:

1. Windows version, CPU and GPU model
2. What you expected and what happened instead
3. The contents of `%APPDATA%\Kestrel\kestrel.log` from the run that showed the
   problem
4. For overlay problems, the game and whether it runs fullscreen, borderless or
   windowed

The log is the single most useful thing to attach. It records why a metric was
unavailable, which process is being measured and which event source supplies the
frame timing.

Pull requests are welcome. Please match the existing style: comments are sparse
and explain why a thing is done rather than restate what the code says, headers
are included as `#include "name.h"` with no relative paths, and the build must
stay warning-free under `-Wall`.

---

## License

[MIT](LICENSE)
