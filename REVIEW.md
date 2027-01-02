# Review notes

How the app is checked, and what it is known not to do.

## Tests

Run from the project root, with NASM, MinGW-w64 ld and 64-bit Python on the PATH. The windows open on a hidden desktop. No test changes your saved preferences.

| Test | What it covers |
| --- | --- |
| `tests/core.py` | Links the app's own code as a DLL and checks it directly: process snapshots, sorting, groups and tree, filters, formatting, timeline, startup commands and full lists |
| `tests/smoke.py` | Opens every page, filters, switches options and exits |
| `tests/window.py` | Focus, saving settings, refreshing, the device list, and processes and disks that go away |
| `tests/limits.py` | Builds copies with tiny tables and checks what they say about what did not fit |

## Known limits

- Disks connected while the app is open appear after a restart.
- A graphics card that restarts while the app is open, after a driver update for example, shows no load until the app is restarted.
- The CPU graphs and totals cover one processor group, so at most 64 logical processors.
- The list holds 4,096 processes. The page says so when something does not fit.
- The executable is not code-signed.
- The tests do not cover running as administrator, or ending, suspending and changing processes and services that belong to Windows.
