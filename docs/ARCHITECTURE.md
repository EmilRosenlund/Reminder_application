# Architecture

## Goals and constraints

- **Offline by construction** — no HTTP client, no telemetry, no external assets.
- **One portable binary** — static CRT, only Windows system DLLs, no installer, no admin.
- **Always available but unobtrusive** — an edge tab, tray icon and non-focus-stealing
  popups; the dashboard only opens when asked.
- **Native and light** — Win32 + Direct2D/DirectWrite, no UI framework, no third-party
  libraries (even JSON and MIME decoding are in-tree).

## Process and windows

One process, one UI thread, five window classes:

```
                    ┌───────────────────────────────┐
                    │  PRController (hidden)        │
                    │  • 10 s scheduler timer       │
                    │  • tray icon + menu           │
                    │  • Ctrl+Alt+R hotkey          │
                    │  • WTS unlock / power resume  │
                    └───────────────┬───────────────┘
                                    │ owns
      ┌──────────────┬──────────────┼───────────────┬────────────────┐
      │              │              │               │                │
 PRLayeredWindow  PRLayeredWindow  PRDashboard   PRLayeredWindow  PRLayeredWindow
 (edge tab)       (deadline        Window        (popups, 1..5)   (briefing)
                    picker)        (Direct2D
                                   HwndRT)
```

`App` (singleton) owns the state and the windows. The controller window receives timers,
tray callbacks (`WM_APP+1`), the “show dashboard” message from a second instance
(`WM_APP+2`), `WM_HOTKEY`, `WM_WTSSESSION_CHANGE` (unlock/logon) and `WM_POWERBROADCAST`
(resume), and drives everything through `App::OnTick()`.

## Rendering

Two techniques, chosen per window:

- **Edge tab, popups, briefing, deadline picker** use per-pixel alpha:
  `WS_EX_LAYERED` + a top-down 32-bit DIB + `ID2D1DCRenderTarget` bound to its memory DC,
  then `UpdateLayeredWindow(..., ULW_ALPHA)`. This gives real rounded corners, soft
  transparency and true shadows without a white flash on show. Text antialiasing is
  grayscale because ClearType does not compose over alpha.
- **Dashboard** is an ordinary window with an `ID2D1HwndRenderTarget`, ClearType text and a
  dark immersive title bar.

All sizes are in DIPs; each window tracks its monitor DPI (`GetDpiForWindow`) and sets the
render target DPI, so drawing code never multiplies by scale. The manifest declares
PerMonitorV2.

Repainting is explicit (`Repaint()`), not `WM_PAINT`-driven: layered windows re-upload
their surface when state changes, on a 10 s tick, and during animations (30–45 ms timers).

## Data model

```cpp
struct ReminderItem {
    std::wstring id;            // GUID
    SourceType   source;        // Manual | Email
    std::wstring title, notes;  // notes = sender for email tasks
    std::wstring emailPath;     // cached .eml/.msg (may be empty)
    bool  strict;               // hard deadline
    bool  completed;
    int   priority;             // 0 Low … 3 Urgent
    int64_t createdAt;
    int64_t deadlineAt;         // 0 = none
    int64_t nextTriggerAt;      // 0 = no further automatic popup
    int   repeatMinutes;        // 0 = one-shot
    int   escalationHours;      // 24 default
    int   snoozeCount;
};

struct AppState {
    std::wstring lastBriefingDate;   // "YYYY-MM-DD" local
    double edgeTabTop;               // px from work-area top
    int    escalationHours;
    int    winX, winY, winW, winH;   // dashboard placement
    bool   startupConfigured;
    std::vector<ReminderItem> tasks;
};
```

Persisted as UTF-8 JSON with ISO-8601 UTC timestamps. Unknown/missing fields fall back to
defaults, so older state files keep working.

## Scheduling

A 10-second timer calls `App::OnTick()`:

1. For every task with `nextTriggerAt != 0 && nextTriggerAt <= now`:
   - open a popup (idempotent per task),
   - if `repeatMinutes > 0`, advance `nextTriggerAt` by whole intervals until it is in the
     future (no burst of popups after sleep),
   - otherwise set `nextTriggerAt = 0` (one-shot fired).
2. Drop popups whose task was completed/deleted elsewhere.
3. Re-assert the edge tab's topmost position, refresh its colour, refresh the dashboard if
   visible, and update the tray tooltip.
4. Run the daily-briefing check (date rollover, at least one active task).

Snoozing sets `nextTriggerAt = now + minutes` and increments `snoozeCount`. Completing
clears the trigger and closes the popup. Popups stack top-right; at most five are shown.

## Urgency and ranking

```
window = escalationHours * 3600
if strict            p = 1
else if deadline     p = clamp(1 - (deadline - now) / window, 0, 1)   // 1 when overdue
else                 p = clamp((now - createdAt) / window, 0, 1)
if priority == Urgent  p = max(p, 0.86)
```

Colour interpolates slate `#2B6CB0` → amber `#ECC94B` → orange `#DD6B20` → crimson
`#C53030` at p = 0, 0.33, 0.66, 1. Strict tasks are forced crimson.

Sort order: **strict → priority → soonest deadline (tasks without one last) → urgency →
next trigger → creation time**. The same order drives the dashboard, briefing and the edge
tab's colour (top task).

## Drag and drop

`DropTarget` implements `IDropTarget` and is registered on the edge tab and the dashboard.
`DragEnter` enumerates the data object (`EnumFormatEtc`) and logs what it finds; the tab
expands on the first `DragOver` (after OLE latches the target, so sources do not re-target).

`Extract()` handles, in order:

1. **`CF_HDROP`** — real paths (Explorer, saved `.eml`, some Chromium cases). Tries the
   advertised `FORMATETC`, then `-1`/`0` with `TYMED_HGLOBAL`, with a short settle-and-retry
   for download-backed drags.
2. **`FileGroupDescriptorW/A` + `FileContents`** — virtual files.
   - *Classic Outlook*: one concatenated stream at `lindex = -1`, sliced by declared size.
   - *Chromium / New Outlook*: one stream (or `HGLOBAL`) per file at `lindex = i`.
   - A consumed stream is rewound so a repeated drop works.
3. **Chromium custom payload** — New Outlook's “monarch” drags offer no file at all
   (`CF_HDROP` is advertised but `GetData` returns `DV_E_FORMATETC`). The useful data is a
   `Chromium Web Custom MIME Data Format` blob with this layout:

   ```
   u32 totalSize
   u32 count
   repeat count:
     u32 nameChars
     WCHAR name[nameChars + NUL]
     u32 dataLen            (characters or bytes; detected by content)
     data                   (UTF-16 JSON here)
   ```

   New Outlook sends `{"itemType":"maillistrow","subjects":[…],"itemIds":[…]}`. Subjects
   become prefilled reminders (one per dragged mail). No sender and no `.eml` bytes exist in
   this shape.
4. **Text / HTML / `text/x-moz-url`** fallbacks for web drags.
5. Unrecognised formats are hex-dumped (160 bytes) to `drop.log` when nothing was extracted.

A drop never creates a task silently: `App::HandleDrop` caches files, then queues
`(title, notes, emailPath)` on the dashboard, which opens with the form prefilled, a
suggested deadline (today 17:00 / tomorrow 09:00) and the “Set a deadline and priority”
hint. Multi-drops queue; saving one prefills the next.

## Persistence and startup

`store::Save` writes `state.json.tmp` and atomically replaces the real file
(`MoveFileEx` with `MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH`).

Email drops are copied into `%LocalAppData%\PersistentReminder\Emails\<guid>.eml|.msg`
(with a ~2.5 s retry for sources that materialise the file around drop time).

Autostart uses `HKCU\Software\Microsoft\Windows\CurrentVersion\Run` (per-user, no admin).
On first run the app writes it and sets `startupConfigured`; afterwards the user's choice is
respected. `--no-startup` on first run opts out without writing the registry. When enabled,
the value is refreshed on each launch so moving the exe does not leave a stale path.

## Single instance

`CreateMutexW("Local\\PersistentReminder.SingleInstance")`; a second launch finds the
controller window by class and posts `WM_APP+2`, which brings up the dashboard, then exits.

## Decisions and trade-offs

| Decision | Why |
|---|---|
| C++20 + Win32 instead of C#/WPF | no .NET runtime, ~560 KB exe, native OLE drop, instant start |
| Per-pixel-alpha layered windows | true rounded corners/shadows without framework dependencies |
| Hand-written JSON, MIME and base64 | zero third-party code; the whole app stays auditable |
| Render text in DIPs via D2D DPI | correct on 100–200 % scaling without manual math |
| Global 10 s tick | cheap, robust across sleep/session changes; UI updates are event-driven |
| Prefilled form on drop | forces a deliberate priority/deadline choice instead of blind capture |

## Known gaps

- `.msg` sender is not parsed (OLE compound file); the subject comes from the filename.
- New Outlook cannot provide the message body (Outlook-side limitation).
- The tab anchors to the primary monitor's work area only.
- Five popups maximum; the rest wait.
- Cached email paths are absolute, so backups moved between machines may need re-dropping.
- Text fields are single-line; no mouse selection.

## Possible extensions

- IDropTargetHelper for a proper drag image.
- Relative email paths for portable backups.
- Per-task custom repeat entry in the UI (the model already supports arbitrary minutes).
- Multi-monitor tab, per-task escalation overrides.
