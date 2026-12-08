# Persistent Reminder

A lightweight, **100% offline** Windows reminder utility. It lives as a small tab docked to
the right edge of your screen, turns redder the longer something is left undone, and
nudges you with borderless popups and a once-a-day briefing.

Built as a **single native `.exe`** (~560 KB) in C++20 with Win32 + Direct2D — no .NET,
no Visual C++ redistributable, no installer, no network calls, no telemetry.

![Dashboard](docs/images/dashboard.png)

---

## Features

**Right-edge tab**
- Compact pill pinned to the screen edge, always on top, click-through outside the pill.
- Badge with the active task count; colour = urgency of the highest-priority task.
- Drag it up/down along the edge (position remembered). Click to open the dashboard.
- Expands into a “Drop email to track” target while you drag a mail over it.

**Capture**
- **Drag & drop** an email from Classic Outlook (`.eml`/`.msg` cached locally), from New
  Outlook (subject via its drag metadata), a file, a link, or text.
- A drop **opens the form prefilled** — subject, suggested deadline, priority — so you set
  the details before it becomes a reminder. Multi-select drags queue up.
- Manual quick add, or `Ctrl + Alt + R` from anywhere.

**Organise**
- Priorities: Low / Normal / High / Urgent.
- Deadlines with a **month calendar** picker (plus “In 1 hour”, “Today 17:00”,
  “Tomorrow 09:00” shortcuts and a ±15 min time stepper).
- Repeat intervals from 5 minutes to weekly (see [the user guide](docs/USER-GUIDE.md)).
- **Strict** flag for hard deadlines: pinned to the top, crimson, “MUST DO TODAY”.
- Edit in place, duplicate, snooze 1 h or until tomorrow 09:00, restore completed tasks.

**Interrupt gently**
- Layered popups for due tasks, colour-coded, with `Open` / `Snooze 15m` / `Snooze 1h` /
  `Done`; never steal keyboard focus.
- Daily briefing on first sign-in/unlock/resume of the day: counts, ranked list, quick
  actions.
- Time-driven escalation: slate → amber → orange → crimson as a deadline approaches,
  and remains in the tray with an accurate tooltip.

**System integration**
- Tray icon and menu; global hotkey; single instance.
- Starts with Windows by default (per-user), toggleable in the ☰ menu, the tab/tray menu,
  or Windows *Settings → Apps → Startup*. `--no-startup` skips it on first launch.

---

## Quick start

**Use it:** grab `PersistentReminder.exe` from a release/build and run it. There is nothing
to install. It appears as a tab on the right edge and an icon in the tray.

> Windows SmartScreen may warn the first time because the binary is unsigned:
> **More info → Run anyway**.

**Build it:**

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
# -> build\Release\PersistentReminder.exe
```

or simply `.\build.ps1`. Details and troubleshooting: [docs/BUILDING.md](docs/BUILDING.md).

**Requirements:** Windows 10 1607+ or Windows 11, x64. (x64 emulation works on ARM64.)

---

## Using it

| I want to… | Do this |
|---|---|
| Open the dashboard | Click the edge tab, the tray icon, or press `Ctrl + Alt + R` |
| Add a reminder | Type in the form, choose repeat/priority/deadline, press `Add task` |
| Choose a deadline | Click the deadline chip → calendar, presets, or `±15 min` |
| Change how often it repeats | Click the repeat chip → pick an interval |
| Make it non-negotiable | Toggle **Strict** (hard deadline) |
| Track an email | Drag it onto the edge tab, then confirm the prefilled form |
| Edit / duplicate / delete | Double-click a row, or right-click it |
| Review finished work | `Completed · N` chip at the top right, then `Restore` |
| Pause a reminder | `Snooze` on the row/popup, or right-click → snooze until tomorrow 09:00 |
| Change escalation speed | ☰ menu → *Escalation window* (8/12/24/48/72 h) |
| Start with Windows | ☰ menu → *Start with Windows* |
| See where data lives | ☰ menu → *Open data folder* |

Full walkthrough: **[docs/USER-GUIDE.md](docs/USER-GUIDE.md)**.

---

## Data & privacy

Everything is local to your Windows user:

```
%LocalAppData%\PersistentReminder\
├─ state.json    tasks, settings, window positions
├─ Emails\       cached .eml/.msg copies for Classic Outlook drops
└─ drop.log      diagnostics for drag & drop (safe to delete)
```

The app makes **no network requests**: no sync, no updates, no telemetry, no external
assets. The only registry write is the optional per-user startup entry under
`HKCU\Software\Microsoft\Windows\CurrentVersion\Run`.

---

## How it works

Short version: one Win32 process owns a hidden message window (timers, tray, hotkey,
session/power notifications), a layered Direct2D edge tab, a Direct2D dashboard, and
layered popups/briefing. A 10-second tick evaluates deadlines, repeats and the daily
briefing. See **[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md)** for the data model, urgency
math, rendering approach and the OLE drag-and-drop pipeline (including the New Outlook
quirk).

---

## Project layout

```
src/
  main.cpp          entry point, single instance, OLE/DPI
  app.cpp/.h        controller: scheduling, tray, task operations, drops
  model.h           ReminderItem / AppState
  store.cpp         JSON persistence + email cache
  json.cpp          dependency-free JSON
  urgency.cpp       escalation curve, colours, ranking
  eml.cpp           .eml header parsing (RFC 2047)
  drop.cpp          IDropTarget: files, virtual files, Chromium payloads
  ui.cpp            Direct2D/DirectWrite helpers, palette
  layered.cpp       per-pixel-alpha window base class
  edge_tab.cpp      the docked pill
  dashboard.cpp     form, task list, editing, menus
  deadline_picker.cpp  calendar + time stepper
  popups.cpp        due-task popups + daily briefing
res/app.manifest    PerMonitorV2 DPI, supported OS
tests/              standalone harnesses (eml parsing, drop extraction, picker preview)
docs/               user guide, build guide, architecture
```

---

## Limitations

- Windows 10 1607+ / 11, x64 only.
- The edge tab docks to the **primary** monitor.
- **New Outlook** only exposes list-row metadata during a drag, so those reminders get the
  real subject but no local `.eml` copy (Classic Outlook and Explorer drops do).
- At most 5 popups stack at once; further due tasks appear as others are closed.
- Text fields are single-line (typing, arrows, Home/End, Backspace/Delete, Ctrl+V/Ctrl+A).
- No cloud sync — by design.

---

## Contributing

Bug reports and PRs are welcome. See [CONTRIBUTING.md](CONTRIBUTING.md) for the build,
style and testing expectations.

## License

MIT — see [LICENSE](LICENSE).
