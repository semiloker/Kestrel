# Changelog

Notable changes per release. Dates are the release tag dates; before 1.5.0 the
commit messages were the only release notes, so those entries are summaries
rather than complete lists.

## 1.7.1 - 2027-01-02

### Added

- Overlay Editor 2.0 with draggable metric rows, on-screen placement, per-trace
  colors, font sizing, row spacing, live preview and individual preset files.
- Esports, Laptop, Benchmark and Streamer presets alongside the original four.
- Ten additional interface languages and a searchable language chooser with
  Windows language matching and discovery of local translation files.

### Changed

- The background sampler follows visible metrics and pauses unused sources.
  Recording keeps the full sampler active even when the overlay is hidden.
- Optimized x64 panel composition and cached text measurements. Brief UI
  transitions follow the Windows animation setting.
- Clamp overlay placement to the active monitor and remember relative positions.
  Older preset slots remain readable.

## 1.7.0 - 2026-12-30

### Added

- Built-in Russian, English and Simplified Chinese with a first-run picker
  and live language switching in Settings. The Chinese pack builds on
  @Discover999's translation. Custom language files remain supported.
- FPS-only preset, per-row label and range controls, and a profile menu for
  selecting, copying and resetting per-game layouts.
- Manual or timed recording for 30, 60 or 120 seconds. Compare two runs
  from the local history, including stutters per minute, CPU energy,
  frames per CPU Wh and battery draw. Existing CSV files stay unchanged.

### Changed

- HUD graphs use timestamped 24-second windows with gaps for missing data.
  The live frame statistics window remains 20 seconds.
- Redesigned the desktop window around Overview, Overlay, Recordings and
  Settings. The editor opens with four presets and a live preview. Expand
  a metric to see advanced options. Saved runs have a separate comparison mode.
- Replaced Direct2D and DirectWrite with Areole 0.10.1 for the desktop UI
  and HUD. The new light and dark themes ignore older accent colours.
- The overlay skips hidden and identical frames and reuses graph buffers.
  A long capture's live low updates at most once a second while visible.
- About identifies the measured process and ETW status. The GPU time estimate
  uses the actual GPU sampling interval and checks the process ID.
- ZIP and MSIX packages now use the translations inside the executable.

### Fixed

- Large fan and network readings, missing fan samples, duplicate battery
  and network rows, and stale per-process extrema when switching games.
- The preview and HUD now share graph scales, line order and column widths.
- Starting a recording with the overlay off refreshes the target first.

## 1.6.0 - 2026-10-30

### Added

- Simplified Chinese translation (`lang/zh.lang`), included in the release ZIP
  and MSIX. Enable it with `ui.language=zh` in `settings.ini`. Contributed by
  @Discover999.

### Changed

- The main window, tray menu and dialogs now go through the language files
  instead of only the first-run wizard. Contributed by @Discover999.

### Security

- A translated format string is ignored unless its conversions match the
  English original, so a language file cannot make the formatter misread its
  arguments.

## 1.5.0 - 2026-08-16

### Added

- Battery temperature, read from the pack's own sensor, in the Battery tab and
  as a `BAT:` overlay metric sharing the temperature axis with CPU and GPU.
  Firmware that does not implement the sensor reports it as unavailable rather
  than showing a number.
- Battery identity: manufacturer, model, serial and manufacture date, with the
  pack's age derived from the date, in a new BATTERY card.
- GPU fan speed as a `GPU: RPM` overlay metric and a Fan speed toggle. The
  driver was already returning this on every poll and it was being discarded.
- `battery-history.csv` in the data directory: charge, capacity, wear, cycle
  count, temperature and rate appended every few minutes, so battery ageing has
  a record. Controlled by `battery.history` and `battery.historyMinutes`.

### Changed

- Overlay labels name the chip instead of abbreviating the quantity: GPU watts
  and GPU temperature are both `GPU:`, CPU temperature is `CPU:`. The unit
  already distinguishes them, and `GPU:` was in use for frame time.
- Thermal and fan data is read from every physical adapter behind a LUID rather
  than index 0 only, so linked and hybrid adapters report.

### Fixed

- A saved overlay metric order is no longer discarded when a new metric is
  added, which silently reset every custom arrangement on upgrade.
- Capture finalization failures are logged and shown instead of the run
  vanishing from history with nothing to explain it.
- Battery readings show a dash instead of freezing on their last values when a
  query fails permanently. 1.4.4 fixed the retry but the caller ignored it.
- Network speeds no longer publish a measured-looking 0.0 KB/s for an interface
  that has no previous sample to compare against.
- Optional battery info levels no longer drive the device-tag recovery path,
  which put firmware without a temperature sensor into a permanent 5 second
  re-enumeration loop.
- Two WMI cycle-count failures now log, like the others already did.

### Removed

- The disabled settings search bar and the five orphaned sites it stranded.
- Dead battery cycle-count declarations left over from an IOCTL approach that
  WMI replaced, including a macro that shadowed a real SDK info level.

## 1.4.4 - 2026-08-05

Fixed stalled battery readings after suspend or resume, and an elevated restart
that fell back to a UAC prompt. Fixed Open Folder pointing at an empty path
under MSIX.

## 1.4.3 - 2026-07-28

Fixed captures silently producing nothing without elevation. Added MSIX
packaging for the Microsoft Store.

## 1.4.2 - 2026-07-26

Fixed release gate failures surfaced by the security hardening merge.

## 1.4.1 - 2026-07-26

Tray icon recovery after an Explorer restart, real temperature sources, and
overlay fixes.

## 1.4.0 - 2026-07-23

Architecture refactor, additional sensors, i18n string tables, the first-run
wizard, distribution packaging, and UI fixes.

## 1.3.6 - 2026-07-23

Relaunch through the scheduled task only when it points at this executable.

## 1.3.5 - 2026-07-23

Earlier releases are recorded in the git history and the GitHub releases page.
