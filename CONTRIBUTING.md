# Contributing

Thanks for taking a look. This is a small, dependency-free Windows app; keeping it that
way is the main design constraint.

## Getting set up

1. Install Visual Studio 2022 Build Tools with **Desktop development with C++**.
2. Build:

   ```powershell
   .\build.ps1
   ```

   Full details and troubleshooting: [docs/BUILDING.md](docs/BUILDING.md).

## Guidelines

- **No new dependencies.** No NuGet, vcpkg, frameworks or network libraries. JSON, MIME,
  base64 and the UI are intentionally in-tree.
- **Stay offline.** No telemetry, update checks, HTTP calls or remote assets.
- **C++20, 4-space indent, braces on the same line.** Follow the style of the surrounding
  file; keep Win32 types explicit (`std::wstring` for text, `int64_t` Unix seconds for
  time).
- **Warnings are errors.** The build should be clean at `/W4`.
- **64-bit.** Builds target x64 only.
- **Don't break the drop pipeline.** If you touch `drop.cpp`, run
  `tests/drop_test.cpp` and check `drop.log` with a real drag.

## Testing

Automated harnesses live in `tests/` (see [docs/BUILDING.md](docs/BUILDING.md#tests)):

- `eml_test` — `.eml` header parsing (RFC 2047 B/Q, folding, encodings).
- `drop_test` — OLE payload extraction for Classic Outlook, Chromium per-index virtual
  files, and the New Outlook JSON container.
- `picker_preview` — opens the calendar on its own for visual checks.

Manual checklist before a PR:

- [ ] Create, edit, complete and restore a task.
- [ ] Set a deadline via the calendar, change month, adjust time, clear it.
- [ ] Pick a repeat interval from the menu; verify a repeating task re-fires.
- [ ] Drop a `.eml` from Explorer; confirm the prefilled form and cached copy.
- [ ] Drop from Outlook if available (Classic and New).
- [ ] Check the edge tab colour/badge and the popup for a due task.
- [ ] Toggle *Start with Windows* and confirm the registry entry.

## Commits and pull requests

- Small, focused commits with a clear subject line (`drop: read FileContents per lindex`).
- Describe *why* in the body when behaviour changes.
- Mention testing done (harnesses, manual steps, OS build).
- Do not commit build output (`build/`, `*.exe`, `*.obj`) — `.gitignore` covers it.

## Reporting bugs

Include:

- Windows version/build and display scaling,
- what you did, what you expected, what happened,
- for drag-and-drop issues, the contents of `%LocalAppData%\PersistentReminder\drop.log`,
- a screenshot if the UI looks wrong.
