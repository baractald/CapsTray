# CapsTray

A small, zero-dependency Windows tray indicator for **Caps Lock** state.

- Single-file x64 `.exe` (pure Win32 C, no .NET / VC++ runtime / WebView2)
- Polls `GetKeyState(VK_CAPITAL)` every 100 ms (no keyboard hook)
- Per-monitor DPI aware (PMv2) with DPI-sized tray icons
- Theme-aware icon selection (light/dark taskbar) with manual override
- UI language: Auto (system) / English / 中文 / 日本語
- Single instance

## Behavior

- Tray icon shows Caps Lock state (`ON` / `OFF`).
- Tooltip: `Caps Lock: ON` / `Caps Lock: OFF` (localized).
- Left click: no action.
- Right-click menu:
  - `Start with Windows` / `开机自启` (toggle)
  - `Icon color` submenu: Auto (follow system) / Light taskbar / Dark taskbar
  - `Language` submenu: Auto (follow system) / English / 中文 / 日本語
  - `About...` (shows version)
  - `Exit`

The tray icon is restored automatically after Explorer restarts (`TaskbarCreated`).

## Build

Requires MinGW-w64 (`windres`, `gcc`) on Windows.

```powershell
windres res/app.rc -O coff -o app.res
gcc -O2 -Os -s -Wall -Wextra -municode -DUNICODE -D_UNICODE `
  src/main.c app.res -o capstray-x64.exe `
  -mwindows -luser32 -lshell32 -lgdi32 -ladvapi32
```

Or run `build.sh` in a MinGW shell.

## Settings

Stored under `HKCU\Software\CapsTray`:

- `ThemeOverride` (DWORD): `0` = Auto (follow system), `1` = Light taskbar icon, `2` = Dark taskbar icon
- `LangOverride` (DWORD): `3` = Auto (follow system), `0` = English, `1` = 中文, `2` = 日本語

Autostart entry (when enabled):

- `HKCU\Software\Microsoft\Windows\CurrentVersion\Run\CapsTray`

## Notes

- Move the exe to its final location before enabling autostart (the autostart entry stores the current exe path).
- Taskbar tray-icon visibility is controlled by Windows taskbar settings.
