; ============================================================================
;  Task Manager for Windows 10/11 in pure x64 assembly (NASM)
; ----------------------------------------------------------------------------
;  No C runtime, no libraries beyond the DLLs that ship with Windows.
;  Assembled as one unit; see build.bat.
; ============================================================================

%include "macros.inc"           ; calling convention and frames
%include "win32.inc"            ; constants and structure offsets
%include "defs.inc"             ; pages, commands, messages
%include "list.inc"             ; virtual list engine (defines PG, COL)
%include "util.inc"             ; strings, formatting, shell helpers
%include "theme.inc"            ; palettes, fonts, drawing primitives
%include "process.inc"          ; Processes page
%include "network.inc"          ; open connections
%include "timeline.inc"         ; what happened, and when
%include "tree.inc"             ; highlighting, parent/child view
%include "filter.inc"           ; search box conditions
%include "apps.inc"             ; Apps page
%include "startup.inc"          ; Startup apps page
%include "users.inc"            ; Users page
%include "services.inc"         ; Services page
%include "perf.inc"             ; Performance page and sampling
%include "gpu.inc"              ; graphics cards
%include "notes.inc"            ; what did not fit
%include "window.inc"           ; main window, menus, entry point
%include "details.inc"          ; window of a single process
%include "resource.inc"         ; icon, version, manifest
