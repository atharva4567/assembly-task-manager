# Assembly Task Manager

A Windows task manager written entirely in x64 assembly (NASM). One small
executable, no C runtime.

[![Watch the launch video](media/launch.png)](https://github.com/atharva4567/assembly-task-manager/blob/main/media/launch.mp4)

*Watch the launch video (67 seconds, with sound). The programs shown in it are made up.*

- Processes grouped by program or shown as a tree, with live tiles, filtering and sorting
- Performance graphs for CPU, memory, disk, network and GPU
- Apps, startup apps, users, services, network connections and a timeline
- Process details: threads, modules, memory and network
- Light and dark theme, per-monitor scaling

## Build

Needs NASM and GNU ld (MinGW-w64) on the PATH.

```powershell
.\build.bat
```

## Install

Installs for the current user only and adds a Start menu entry.

```powershell
.\install.bat
```

Remove it in Settings > Apps, or with `.\install.bat /uninstall`.

## Test

Needs 64-bit Python. The tests open their windows on a hidden desktop.

```powershell
python tests/core.py
python tests/smoke.py
python tests/limits.py
```

`REVIEW.md` holds notes from an earlier review.
