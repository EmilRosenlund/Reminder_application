# Changelog

All notable changes to this project. Format loosely follows
[Keep a Changelog](https://keepachangelog.com/).

## [1.0.0] — 2026-12-08

First public release.

### Added
- Right-edge docked tab with urgency colour, task-count badge, drag-to-move, hover
  expansion as a drop target and a re-asserted topmost position.
- Dashboard with a custom-painted form and task list (no native controls): quick add,
  inline editing, completed view with restore, duplicate, delete, snooze.
- Priorities (Low / Normal / High / Urgent) and a **Strict** hard-deadline flag.
- Deadlines via a **month calendar** with presets, month navigation and a ±15 min time
  stepper.
- Repeat intervals: 5/10/15/30 min, 1/2/3/4/8/12 h, Daily, Weekly, or none — chosen from
  a menu.
- Time-driven escalation (age- or deadline-based), ranking and colour interpolation, with
  a switchable escalation window (8/12/24/48/72 h).
- Due-task popups with snooze 15m/1h, done, open email, dismiss and a right-click menu.
- Once-a-day briefing on startup, unlock or resume, with a ranked action list.
- Drag & drop: Classic Outlook virtual files, Explorer files, text/HTML/link drags, and
  **New Outlook** list-row metadata (prefilled subject).
- Drops open the form prefilled with a suggested deadline and priority; multi-drops queue.
- Tray icon and menu, `Ctrl + Alt + R` global hotkey, single-instance activation.
- **Start with Windows** on first run (per-user), toggleable in the app or Windows
  Settings, plus a `--no-startup` switch for portable/gift use.
- Per-pixel-alpha Direct2D rendering, dark immersive dashboard, window placement memory,
  DPI-aware layout.
- Diagnostics: `drop.log` records offered drag formats and extraction results.

### Fixed
- Clicks on the edge tab were swallowed because `ReleaseCapture` fired before `OnMouseUp`.
- Chromium/New Outlook virtual files exposed `FileContents` per `lindex`; only `-1` was
  requested, so drops looked empty.
- New Outlook “monarch” drags expose no file at all; the custom MIME payload is now decoded.
- `.eml` files saved with a UTF-8 BOM no longer hide the `From:` header.
- The dashboard could restore partially off-screen after a resolution or taskbar change.
- Idle edge tab at 45 % opacity disappeared on busy wallpapers; it is now legible, with a
  fully opaque hover state.

### Known limitations
- Windows 10 1607+ / 11, x64.
- New Outlook drags cannot provide a local `.eml` copy (subject only).
- Primary monitor only for the edge tab; at most five stacked popups.
