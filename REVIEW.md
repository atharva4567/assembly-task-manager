# Assembly Task Manager review

The workspace had no Git history. The original executable, build script and source are in [build/baseline](build/baseline). Keep that directory for comparisons. The new Windows x64 executable is 107,520 bytes. The application still builds from NASM alone with the MinGW linker and Windows import libraries. Python is used only by the tests.

## Changes

- Process refresh builds a chained PID index while compacting live records. It still compares creation times before carrying counters across snapshots. Actions fail if process times cannot be queried, and termination stops or skips the candidate if checking critical status fails.
- App commands check the owning PID again. The hung-window termination path also checks the creation time captured at enumeration.
- The service worker receives a stable copy of the selected name. The UI disables restart for a running service marked disabled, which could previously stop and then fail to start. Thread creation errors and partial efficiency-mode failures are reported.
- Group lookup uses a bounded open-addressed table with full group-key comparisons. Merge sort alternates its two buffers. Expanded headers have extra row capacity and tree/group actions now have room for the full process table.
- The Performance page runs the clock measurement only while selected. Basic status updates skip formatting hidden totals. Firmware, disk descriptor and large counter handling have additional bounds checks.
- Clipboard preparation precedes emptying the clipboard. Allocation, lock and transfer failures release caller-owned memory. Startup folder names have more space, command expansion rejects oversized results, and zero-capacity string copies avoid writing.

## Verification

Run from the project root in PowerShell with NASM, MinGW-w64 ld and 64-bit Python on PATH. The tested tools were NASM 2.16.01 and GNU ld 2.40.

~~~powershell
.\build.bat
python tests/core.py
python tests/core.py --baseline
python tests/smoke.py
~~~

The core test links the application assembly with a test harness and treats NASM warnings as errors. It checks snapshot lookups, matching and mismatched process timestamps, ordering at 12 list sizes, group totals and expansion. The revised build also checks a group-table collision, 4,097 output rows, service command availability, command parsing, string bounds and formatting up to the maximum unsigned 64-bit input.

The smoke test builds a temporary copy with a unique window class, default settings, no preference writes and no debug privilege request. It exercises six pages and refreshes, checks filtering and restoration, sends advanced-column, timer and theme commands, and verifies clean exit. The last run showed 111 process rows, 9 app rows, 9 startup entries, 1 user and 308 services. Counts depend on the host.

## Local timings

Median time per call across nine batches, five calls per synthetic batch and ten per live batch. Lower is faster.

| Workload | Original | Revised |
| --- | ---: | ---: |
| Synthetic 4,096 unique groups including fixture setup and sorting | 3.282 ms | 0.230 ms |
| Live process snapshot and lookup of every returned PID | 3.656 ms | 3.607 ms |

The synthetic test stresses the old linear group search with distinct keys. Its roughly 14.3x speedup applies only to that workload. The live difference is small enough to be sensitive to system load. No end-to-end CPU or memory reduction was measured. The new indexes and larger buffers use additional static memory.

## Limits

No real processes were terminated or suspended by Task Manager, services changed, sessions disconnected, startup values edited or clipboard contents replaced for testing. Failure handling for those operations was reviewed in source. The smoke test does not assess visual layout or elevated operation. The process table still caps at 4,096 records and the service enumeration still uses a single 256 KiB buffer.

SHA-256 of the delivered executable is 1D0174545584AC6CE9ED7A7A6F0D1177AF565F5F3821D44BBC8051D382AD6CF7.
