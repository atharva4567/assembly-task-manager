; ============================================================================
;  apps.inc - open windows: switch to, minimize, close
; ============================================================================

struc AP
    .key    resq 1              ; HWND
    .icon   resd 1
    .hung   resd 1
    .pid    resq 1
    .ctime  resq 1              ; process identity at enumeration
    .mem    resq 1
    .cpu    resd 1
            resd 1
    .title  resw 200
    .pname  resw 100
    .size:
endstruc
MAXAPPS equ 512

section .bss
alignb 16
g_apps    resb (MAXAPPS+1)*AP.size ; one more to look at those that do not fit
g_approws resq MAXROWS
g_apptgt  resb AP.size

proc apps_refresh
    mov  qword [pages+2*PG.size+PG.count], 0
    mov  qword [pages+2*PG.size+PG.left], 0
    api  EnumWindows, &apps_enum, 0
endproc

proc apps_enum                  ; rcx = hwnd  ->  eax = TRUE to continue
    local %$cloaked, 8
    local %$pid, 8
    local %$cls, 32
    local %$title, 800
    mov  rbx, rcx
    api  IsWindowVisible, rbx
    test eax, eax
    jz   .continue
    api  GetWindowLongPtrW, rbx, GWL_EXSTYLE
    mov  esi, eax
    test esi, WS_EX_TOOLWINDOW
    jnz  .continue
    test esi, WS_EX_APPWINDOW
    jnz  .candidate
    api  GetWindow, rbx, GW_OWNER
    test rax, rax
    jnz  .continue
.candidate:
    ; Windows covers a hung window with a "Ghost" one that belongs to dwm.exe.
    ; Listing it would aim End task at the desktop compositor; the real window
    ; is still enumerated on its own.
    mov  dword [%$cls], 0
    api  GetClassNameW, rbx, &%$cls, 16
    api  lstrcmpiW, &%$cls, "Ghost"
    test eax, eax
    jz   .continue
    mov  dword [%$cloaked], 0   ; suspended store apps and other desktops
    api  DwmGetWindowAttribute, rbx, 14, &%$cloaked, 4
    cmp  dword [%$cloaked], 0
    jne  .continue
    imul rdi, [pages+2*PG.size+PG.count], AP.size
    lea  rax, [g_apps]
    add  rdi, rax
    ; for windows of other processes this reads the cached caption and never
    ; blocks on a hung application
    api  GetWindowTextW, rbx, &%$title, 400
    test eax, eax
    jz   .continue
    inv  str_fit, &rdi+AP.title, &%$title, 200
    mov  [rdi+AP.key], rbx
    mov  qword [%$pid], 0
    api  GetWindowThreadProcessId, rbx, &%$pid
    mov  rax, [%$pid]
    test rax, rax
    jz   .continue
    mov  [rdi+AP.pid], rax
    mov  qword [rdi+AP.ctime], 0
    mov  qword [rdi+AP.mem], 0
    mov  dword [rdi+AP.cpu], 0
    mov  word [rdi+AP.pname], 0
    mov  eax, [g_deficon]
    mov  [rdi+AP.icon], eax
    api  IsHungAppWindow, rbx
    mov  [rdi+AP.hung], eax
    inv  proc_bypid, [rdi+AP.pid]
    test rax, rax
    jz   .added
    mov  rsi, rax
    mov  rax, [rsi+PR.ctime]
    mov  [rdi+AP.ctime], rax
    mov  eax, [rsi+PR.icon]
    mov  [rdi+AP.icon], eax
    mov  eax, [rsi+PR.cpu]
    mov  [rdi+AP.cpu], eax
    mov  rax, [rsi+PR.mem]
    mov  [rdi+AP.mem], rax
    inv  str_copy, &rdi+AP.pname, &rsi+PR.name, 100
    cmp  dword [rdi+AP.hung], 0
    je   .added
    or   dword [rsi+PR.flags], PF_HUNG
.added:
    cmp  qword [pages+2*PG.size+PG.count], MAXAPPS
    jae  .full
    inc  qword [pages+2*PG.size+PG.count]
    jmp  .continue
.full:
    inc  qword [pages+2*PG.size+PG.left]
.continue:
    mov  eax, 1
endproc

section .rdata
align 8
apps_cols:
    dqstr "Window"
    dd 420, 0
    dqstr "Status"
    dd 120, 0
    dqstr "CPU"
    dd 72, 1
    dqstr "Memory"
    dd 92, 1
    dqstr "PID"
    dd 66, 1
    dqstr "Process"
    dd 200, 0

proc apps_text                  ; rcx = AP*, edx = col, r8 = buf
    mov  rbx, rcx
    mov  rdi, r8
    on   edx, 1, .status
    on   edx, 2, .cpu
    on   edx, 3, .mem
    on   edx, 4, .pid
    lea  rcx, [rbx+AP.title]
    on   edx, 0, .copy
    lea  rcx, [rbx+AP.pname]
.copy:
    mov  rdx, rcx
    inv  str_copy, rdi, rdx, 1024
    jmp  %$ret
.status:
    lstr rcx, "Running"
    cmp  dword [rbx+AP.hung], 0
    je   .copy
    lstr rcx, "Not responding"
    jmp  .copy
.cpu:
    inv  fmt_permille, rdi, dword [rbx+AP.cpu]
    jmp  %$ret
.mem:
    inv  fmt_mb, rdi, [rbx+AP.mem]
    jmp  %$ret
.pid:
    api  wsprintfW, rdi, "%u", dword [rbx+AP.pid]
endproc

proc apps_compare               ; rcx = a, rdx = b, r8d = col  ->  eax
    mov  rsi, rcx
    mov  rdi, rdx
    on   r8d, 1, .status
    on   r8d, 2, .cpu
    on   r8d, 3, .mem
    on   r8d, 4, .pid
    mov  ebx, AP.title
    on   r8d, 0, .string
    mov  ebx, AP.pname
.string:
    api  lstrcmpiW, &rsi+rbx, &rdi+rbx
    jmp  %$ret
.status:
    mov  eax, [rsi+AP.hung]
    mov  ecx, [rdi+AP.hung]
    jmp  .number
.cpu:
    mov  eax, [rsi+AP.cpu]
    mov  ecx, [rdi+AP.cpu]
    jmp  .number
.mem:
    mov  rax, [rsi+AP.mem]
    mov  rcx, [rdi+AP.mem]
    jmp  .number
.pid:
    mov  rax, [rsi+AP.pid]
    mov  rcx, [rdi+AP.pid]
.number:
    xor  edx, edx
    cmp  rax, rcx
    seta dl
    sbb  edx, 0
    mov  eax, edx
endproc

proc apps_heat                  ; rcx = AP*, edx = col
    on   edx, 2, .cpu
    on   edx, 3, .mem
    xor  eax, eax
    jmp  %$ret
.cpu:
    mov  eax, [rcx+AP.cpu]
    imul eax, eax, 3
    jmp  .scale
.mem:
    mov  rax, [rcx+AP.mem]
    shr  rax, 23
.scale:
    mov  ecx, 170
    cmp  rax, rcx
    cmova rax, rcx
    test eax, eax
    jz   %$ret                  ; nothing used, no colour
    add  eax, 18
endproc

proc apps_target                ; eax = 1 when a window is selected
    inv  page_selected, &pages+2*PG.size
    test rax, rax
    jz   %$ret
    inv  mcopy, &g_apptgt, rax, AP.size
    mov  eax, 1
endproc

proc apps_menu
    inv  apps_target
    test eax, eax
    jz   %$ret
    api  CreatePopupMenu
    mov  rbx, rax
    inv  menu_add, rbx, ID_SWITCHTO, `Switch to\tEnter`, 0
    inv  menu_add, rbx, ID_MINIMIZE, "Minimize", 0
    inv  menu_add, rbx, 0, 0, 0
    inv  menu_add, rbx, ID_ENDTASK, `End task\tDel`, 0
    inv  menu_add, rbx, ID_GOTOPROC, "Go to process", 0
    inv  menu_add, rbx, 0, 0, 0
    inv  menu_add, rbx, ID_COPY, `Copy row\tCtrl+C`, 0
    inv  menu_track, rbx
endproc

; A menu can stay open while the window disappears or its handle is reused.
proc app_still_owned
    local %$pid, 8
    api  GetWindowThreadProcessId, [g_apptgt+AP.key], &%$pid
    test eax, eax
    jz   %$ret
    mov  eax, [%$pid]
    cmp  eax, [g_apptgt+AP.pid]
    sete al
    movzx eax, al
endproc

proc act_switch_to
    mov  rbx, [g_apptgt+AP.key]
    api  IsIconic, rbx
    test eax, eax
    jz   .front
    api  ShowWindowAsync, rbx, SW_RESTORE
.front:
    api  SetForegroundWindow, rbx
endproc

CLOSE_WAIT equ 40               ; times 50 ms for a program to close by itself

; eax = how many other windows of the process of g_apptgt are listed and open
proc app_others
    lea  rsi, [g_apps]
    mov  rdi, [pages+2*PG.size+PG.count]
    xor  r12d, r12d
.next:
    test rdi, rdi
    jz   .done
    mov  rax, [rsi+AP.pid]
    cmp  rax, [g_apptgt+AP.pid]
    jne  .skip
    mov  rax, [rsi+AP.key]
    cmp  rax, [g_apptgt+AP.key]
    je   .skip
    api  IsWindowVisible, rax
    test eax, eax
    jz   .skip
    inc  r12d
.skip:
    add  rsi, AP.size
    dec  rdi
    jmp  .next
.done:
    mov  eax, r12d
endproc

; End the program behind the window.  It gets a moment to close in the regular
; way; if it stays, for whatever reason, it is ended.  Only the window counts for
; the Windows shell, and for a program that has more windows open.
proc act_close_app
    local %$pid, 8
    local %$cls, 64
    local %$buf, 2400
    local %$store, 8
    mov  dword [%$store], 0
    mov  rax, [g_apptgt+AP.pid]
    mov  [%$pid], rax
    ; the window of a store app belongs to a host; the app is inside
    mov  dword [%$cls], 0
    api  GetClassNameW, [g_apptgt+AP.key], &%$cls, 30
    api  lstrcmpiW, &%$cls, "ApplicationFrameWindow"
    test eax, eax
    jnz  .known
    mov  dword [%$store], 1
    mov  qword [%$pid], 0
    api  FindWindowExW, [g_apptgt+AP.key], 0, "Windows.UI.Core.CoreWindow", 0
    test rax, rax
    jz   .known
    api  GetWindowThreadProcessId, rax, &%$pid
.known:
    xor  ebx, ebx               ; the process to wait for, when there is one
    xor  r13d, r13d             ; 1 = it may be ended
    inv  proc_bypid, [%$pid]
    test rax, rax
    jz   .started
    cmp  dword [%$store], 0
    jne  .same
    mov  rcx, [rax+PR.ctime]
    cmp  rcx, [g_apptgt+AP.ctime]
    jne  %$ret
.same:
    inv  mcopy, &g_target, rax, PR.size
    mov  r13d, 1
    api  IsHungAppWindow, [g_apptgt+AP.key]
    test eax, eax
    jnz  .end                   ; would not even notice the request
    api  GetShellWindow
    test rax, rax
    jz   .open
    mov  dword [%$cls], 0
    api  GetWindowThreadProcessId, rax, &%$cls
    mov  eax, [%$cls]
    cmp  eax, [%$pid]
    jne  .open
    xor  r13d, r13d             ; taskbar and desktop stay
    jmp  .started
.open:
    inv  target_open, SYNCHRONIZE
    mov  rbx, rax
.started:
    api  PostMessageW, [g_apptgt+AP.key], WM_CLOSE, 0, 0
    test eax, eax
    jnz  .posted
    api  GetLastError
    mov  esi, eax
    api  IsWindow, [g_apptgt+AP.key]
    test eax, eax
    jz   .posted                ; closed in the meantime
    test rbx, rbx
    jz   .notopen
    api  CloseHandle, rbx
.notopen:
    inv  show_error, "Unable to close the window.", esi
    jmp  %$ret
.posted:
    mov  r14d, CLOSE_WAIT
.wait:
    test rbx, rbx
    jz   .nap
    api  WaitForSingleObject, rbx, 50
    test eax, eax
    jz   .closed
    cmp  eax, WAIT_TIMEOUT
    je   .look
.nap:
    api  Sleep, 50
.look:
    api  IsWindowVisible, [g_apptgt+AP.key]
    test eax, eax
    jnz  .again
    test r13d, r13d
    jz   .closed
    cmp  dword [%$store], 0
    jne  .again
    inv  app_others
    test eax, eax
    jnz  .closed
.again:
    dec  r14d
    jnz  .wait
    ; still there
    test rbx, rbx
    jz   .released
    api  CloseHandle, rbx
.released:
    test r13d, r13d
    jz   .refresh
    cmp  dword [%$store], 0
    jne  .end
    inv  app_others
    test eax, eax
    jz   .end
    mov  r12d, eax              ; this would take away what was not selected
    api  wsprintfW, &%$buf, `This window of "%s" did not close.\n\nEnding the program also closes its other open windows (%u), and unsaved data in them will be lost. End it?`, &g_target+PR.name, r12d
    api  MessageBoxW, [g_owner], &%$buf, "Task Manager", MB_YESNO|MB_ICONWARNING|MB_DEFBUTTON2
    cmp  eax, IDYES
    jne  .refresh
.end:
    inv  act_end_task
    jmp  %$ret
.closed:
    test rbx, rbx
    jz   .refresh
    api  CloseHandle, rbx
    inv  ghosts_quiet
.refresh:
    inv  tick
endproc
