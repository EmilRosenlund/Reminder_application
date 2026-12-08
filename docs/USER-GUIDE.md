# User guide

This is the long version. If you just want to start, see the “Using it” table in the
[README](../README.md).

- [First run](#first-run)
- [The edge tab](#the-edge-tab)
- [The dashboard](#the-dashboard)
- [Creating a reminder](#creating-a-reminder)
- [Dropping emails and files](#dropping-emails-and-files)
- [Managing tasks](#managing-tasks)
- [Popups](#popups)
- [Daily briefing](#daily-briefing)
- [Tray, hotkey and autostart](#tray-hotkey-and-autostart)
- [Where your data lives](#where-your-data-lives)
- [How urgency colours work](#how-urgency-colours-work)
- [Tips](#tips)
- [Troubleshooting](#troubleshooting)
- [Keyboard and mouse reference](#keyboard-and-mouse-reference)

---

## First run

Start `PersistentReminder.exe`. There is no main window at startup — the app lives in two
places:

1. a **tab on the right edge** of the primary monitor,
2. a **tray icon** (possibly in the hidden-icons overflow; drag it out to keep it visible).

On the very first launch the app also registers itself to start with Windows (per-user,
visible in *Settings → Apps → Startup*). Turn that off from the ☰ menu, the tab menu, or
Windows Settings — the choice is remembered.

If you received the exe from someone else, run it once as
`PersistentReminder.exe --no-startup` to skip that registration on your machine.

---

## The edge tab

| State | What it looks like |
|---|---|
| No active tasks | Muted slate pill with a grip of three dots |
| Active tasks | Takes the colour of the most urgent task |
| Strict / overdue | Crimson with a soft pulsing halo |
| Hover | Slightly wider, fully opaque |
| Drag over | Expands into a “Drop email to track” panel |

- **Click** → opens the dashboard.
- **Drag up/down** → moves it along the edge; the position is remembered.
- **Right-click** → quick menu: open dashboard, quick add (`Ctrl+Alt+R`), daily briefing,
  start with Windows, escalation window, exit.
- **Drop** a mail/file/link/text on it → see [Dropping emails](#dropping-emails-and-files).

The badge in the corner shows how many tasks are active (`9+` above nine).

---

## The dashboard

```
┌──────────────────────────────────────────────────────────────────────┐
│ Persistent Reminder                       Completed · 7  Briefing  ☰ │
│ 3 active · 1 overdue · 1 strict                                      │
│ ┌──────────────────────────────────────────────────────────────────┐ │
│ │ NEW REMINDER                                                     │ │
│ │ [ title                                        ]  [  Add task  ] │ │
│ │ [ notes / sender                                                ] │ │
│ │ [Repeat · 1 hour] [Priority · High] [Due Fri 14:30] [Strict]     │ │
│ └──────────────────────────────────────────────────────────────────┘ │
│ TASKS                                                   3 open       │
│ ┌──────────────────────────────────────────────────────────────────┐ │
│ │▌ Send Q4 report to finance        URGENT  Due in 2h 58m          │ │
│ │  finance@company.com · In schedule for 2h 1m · No further …      │ │
│ │                                    MUST DO TODAY  [Done][Snooze] │ │
│ └──────────────────────────────────────────────────────────────────┘ │
└──────────────────────────────────────────────────────────────────────┘
```

- **Completed · N** — shows finished tasks inline with a `Restore` button (undo a
  mis-click on Done).
- **Daily briefing** — opens the briefing popup for today.
- **☰** — settings: start with Windows, escalation window (8/12/24/48/72 h), show daily
  briefing, open data folder, exit.
- **TASKS … N open** — the count of active tasks; “N shown” while completed are visible.

The list scrolls with the mouse wheel and shows a slim scrollbar when it overflows.

---

## Creating a reminder

The form has four parts:

1. **Title** — required. `Enter` saves, `Tab` moves to notes.
2. **Notes / sender** — optional free text. For email drops this holds the sender.
3. **Repeat** — click the chip to pick from:

   | | | |
   |---|---|---|
   | 5 min | 10 min | 15 min |
   | 30 min | 1 hour | 2 hours |
   | 3 hours | 4 hours | 8 hours |
   | 12 hours | Daily | Weekly |
   | No repeat | | |

   The chosen interval becomes the delay before the first popup and between repeats.
   “No repeat” fires once.

4. **Priority** — click to cycle Low → Normal → High → Urgent. Urgent tasks are never
   shown as calm and sort above normal tasks.

5. **Deadline** — click the chip to open the calendar:

   ![Deadline calendar](images/deadline-calendar.png)

   - Month navigation with `‹` / `›`.
   - Click any day; the selected day is highlighted, today is outlined.
   - Time stepper `−` / `+` in 15-minute steps.
   - Shortcuts: `In 1 hour`, `Today 17:00`, `Tomorrow 09:00`.
   - `Clear` removes the deadline, `Set deadline` applies it to the form.

6. **Strict** — marks the deadline as non-negotiable (see [urgency](#how-urgency-colours-work)).
   For email drops the app suggests a deadline automatically (today 17:00, or tomorrow
   09:00 after 16:00) so you only need to confirm or adjust it.

Press **Add task** (or `Enter`) to save. `Esc` or **Cancel** (in edit mode) discards.

---

## Dropping emails and files

Drop onto the **edge tab** (or the dashboard). The tab expands while you drag.

**What happens next:** the dashboard opens with the form prefilled — subject as title,
sender as notes, a suggested deadline, priority Normal, repeat “No repeat”. Adjust and
press `Add task`; nothing is created until you confirm. Drop several mails at once and they
queue: after saving one, the next is prefilled automatically.

| Source | Result |
|---|---|
| **Classic Outlook** | `.eml`/`.msg` is cached in `Emails\`; subject + sender parsed; `Open` works later |
| **New Outlook** | Subject is taken from the drag metadata; Outlook does not expose the message bytes, so there is no local copy to open |
| **Explorer files** | `.eml`/`.msg` are cached; other files become a task named after the file |
| **Links / text** | Becomes a task with the link text or first line as the title |

If a drag is rejected, the reason is written to `drop.log` (see
[Troubleshooting](#troubleshooting)).

---

## Managing tasks

Each row shows: urgency stripe, title, tags (priority, deadline), notes/sender, age, next
trigger, snooze count, and buttons.

| Action | How |
|---|---|
| **Done** | Row button (task moves to the Completed view) |
| **Snooze 1 h** | Row button |
| **Open** | Row button for cached email tasks |
| **Edit** | Double-click the row, or right-click → *Edit…* |
| **Duplicate** | Right-click → *Duplicate* |
| **Toggle strict** | Right-click → *Mark strict* / *Clear strict flag* |
| **Snooze until tomorrow 09:00** | Right-click |
| **Delete** | Right-click → *Delete task* (asks first) |
| **Restore completed** | `Completed · N` → `Restore` on the row |

While editing, the card is labelled `EDIT REMINDER` and offers **Save** / **Cancel**.
Editing resets the snooze counter.

---

## Popups

When a task is due (or repeats), a borderless popup appears at the top right:

- colour and border reflect urgency; strict tasks pulse and carry a `MUST DO TODAY` pill;
- `Open email` (cached mails only), `Snooze 15m`, `Snooze 1h`, `Done`;
- right-click for: open dashboard, edit, snooze until tomorrow 09:00, dismiss.

Up to five popups stack at once; further due tasks appear as earlier ones are closed.
Popups never take keyboard focus, so you can keep typing elsewhere.

---

## Daily briefing

The first time you unlock or resume the PC each calendar day (and on the first start of the
day), a briefing appears if there is at least one active task:

- greeting and date,
- counts: how many tasks, how many are high-importance, how many must be done today,
- a ranked list (strict → priority → soonest deadline) with `Done` / `Snooze 1h` / `Open`,
- `Start my day` to dismiss.

You can open it any time from **Daily briefing** or the ☰ menu.

---

## Tray, hotkey and autostart

**Tray menu:** open dashboard, quick add, show briefing, start with Windows, escalation
window, exit.

**Global hotkey:** `Ctrl + Alt + R` opens the dashboard with the title field focused.

**Autostart:** enabled on first run; toggle it in the ☰ menu or in Windows
*Settings → Apps → Startup*. If the exe is moved, the startup entry is updated on the next
launch. `--no-startup` on first run opts out permanently.

---

## Where your data lives

```
%LocalAppData%\PersistentReminder\state.json   tasks + settings
%LocalAppData%\PersistentReminder\Emails\      cached .eml/.msg copies
%LocalAppData%\PersistentReminder\drop.log     drag & drop diagnostics
```

Use **☰ → Open data folder** to get there. The app stores nothing elsewhere except the
optional startup value in `HKCU`.

**Backup / move:** copy `state.json` and the `Emails\` folder. Cached email paths are
absolute, so on another PC the task list comes across but the “Open” button may not find
the cached mail until it is re-dropped.

**Uninstall:** exit from the menu, delete the exe and the folder above, and untick
*Start with Windows*.

---

## How urgency colours work

Without a deadline, a task escalates over the configured window (default 24 h) since it was
created. With a deadline, it escalates over the window *before* the deadline:

```
p = clamp(1 - remaining / window, 0, 1)     or     p = clamp(age / window, 0, 1)
```

| p | Colour |
|---|---|
| 0.00 | Slate blue `#2B6CB0` |
| 0.33 | Amber `#ECC94B` |
| 0.66 | Orange `#DD6B20` |
| 1.00 | Crimson `#C53030` |

Strict tasks are always crimson. Urgent priority has a floor so it never looks calm.
The same colour drives the tab, rows, popups and briefing. Change the window in the ☰ menu.

**Ranking** in the list and briefing: strict first, then priority, then soonest deadline,
then urgency, then next trigger.

---

## Tips

- Use **Strict** for things that genuinely must not slip (it pins the task and forces
  crimson); use **Urgent** for “do this before anything else” without the hard deadline.
- Give emails a deadline during the prefilled form — it drives the escalation colour.
- Use **Daily** for stand-ups and **Weekly** for reviews instead of creating new tasks.
- Snooze 15m for “in a moment”, snooze until tomorrow 09:00 for “not today”.
- Keep the tab low on the edge if it covers a scrollbar; drag it to taste.

---

## Troubleshooting

**The tab is missing**
The app may not be running, or it is behind a fullscreen app. Start it from the Desktop
shortcut or the exe; the tab re-asserts itself on top every 10 s. If it is idle with no
tasks it is muted slate by design.

**No popups**
Check the task has `nextTriggerAt` in the future (a one-shot task fires once): open the
task and look at “No further reminder”. Repeat tasks re-arm automatically.

**Dropping an email does nothing**
Open `drop.log`; it lists the formats the source offered and whether content was readable.
Classic Outlook and Explorer provide real files; New Outlook provides only row metadata.

**Windows SmartScreen blocks it**
Expected for an unsigned exe downloaded from the internet: *More info → Run anyway*. Use
the `--no-startup` flag if you do not want it to autostart.

**Start with Windows did nothing**
Check *Settings → Apps → Startup*; the entry is per-user. If you moved the exe, run it once
from the new location so the path is refreshed.

---

## Keyboard and mouse reference

| Where | Action |
|---|---|
| Anywhere | `Ctrl + Alt + R` — open dashboard, focus title |
| Form | `Enter` — add/save · `Tab` — title ↔ notes · `Esc` — cancel edit |
| Form | `Ctrl + V` paste (single line) · `Ctrl + A` clear field |
| Title/notes | `←` `→` `Home` `End` `Backspace` `Delete` |
| Task list | Mouse wheel scroll · double-click row to edit · right-click for menu |
| Calendar | Click a day · `‹` `›` change month · `−` `+` adjust time |
| Edge tab | Click to open · drag to move · right-click for menu |

