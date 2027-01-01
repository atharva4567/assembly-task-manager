; ============================================================================
;  timeline.inc - what happened while we were running, and when
; ----------------------------------------------------------------------------
;  Built by comparing each snapshot with the one before, so it needs no special
;  rights.  A process that starts and ends between two snapshots is not seen.
;  The newest MAXEV events are kept in a ring, in memory only.
; ============================================================================

struc EV
    .key    resq 1              ; running number, from 1
    .icon   resd 1
    .kind   resd 1
    .time   resq 1              ; UTC FILETIME
    .ctime  resq 1              ; creation time of the process, tells reused pids apart
    .pid    resd 1
            resd 1
    .name   resw 64
    .detail resw 200
    .size:
endstruc
MAXEV equ 2048                  ; a power of two

EV_STARTED equ 0
EV_ENDED   equ 1
EV_HUNG    equ 2
EV_BACK    equ 3
EV_CPU     equ 4
EV_MEM     equ 5
EV_DISK    equ 6
EV_SVCUP   equ 7
EV_SVCDOWN equ 8
EV_NETUP   equ 9
EV_NETDOWN equ 10

HOT_MS     equ 5000             ; this long above the limit is "sustained"
GROW_MS    equ 10000            ; window in which memory growth is measured
GROW_MIN   equ 100<<20          ; growth below this is never remarkable
DISK_HIGH  equ 900              ; tenths of a percent
DISK_LOW   equ 500
LOCALE_USER_DEFAULT equ 0x400
SVC_MS     equ 4000             ; services are looked at this often

section .bss
alignb 16
g_events   resb MAXEV*EV.size
g_evrows   resq MAXROWS
g_evtgt    resb EV.size
g_evseq    resq 1
g_disksince resq 1
g_svcnext  resq 1
g_evlast   resq 1               ; tick of the previous look
g_diskhot  resd 1

section .rdata
align 8
ev_cols:
    dqstr "Time"
    dd 110, 0
    dqstr "Event"
    dd 170, 0
    dqstr "Name"
    dd 210, 0
    dqstr "PID"
    dd 66, 1
    dqstr "Details"
    dd 390, 0
align 8
ev_names:
    dqstr "Started"
    dqstr "Ended"
    dqstr "Stopped responding"
    dqstr "Responding again"
    dqstr "High CPU"
    dqstr "Memory jump"
    dqstr "Disk busy"
    dqstr "Service started"
    dqstr "Service stopped"
    dqstr "Network connected"
    dqstr "Network disconnected"

; ecx = kind, rdx = name, r8d = pid, r9d = icon  ->  rax = EV*, details still empty
proc ev_add
    mov  esi, ecx
    mov  rdi, rdx
    mov  r12d, r8d
    mov  r13d, r9d
    mov  rax, [g_evseq]
    inc  qword [g_evseq]
    and  eax, MAXEV-1
    imul eax, eax, EV.size
    lea  rbx, [g_events]
    add  rbx, rax
    mov  rax, [g_evseq]
    mov  [rbx+EV.key], rax
    mov  [rbx+EV.kind], esi
    mov  [rbx+EV.pid], r12d
    mov  [rbx+EV.icon], r13d
    mov  qword [rbx+EV.ctime], 0
    mov  word [rbx+EV.detail], 0
    inv  str_fit, &rbx+EV.name, rdi, 64
    api  GetSystemTimeAsFileTime, &rbx+EV.time
    mov  rax, rbx
endproc

; An event of a process.   ecx = kind, rdx = PR*  ->  rax = EV*
proc ev_process
    local %$text, 2100
    local %$run, 64
    mov  esi, ecx
    mov  rbx, rdx
    ; its start may still be waiting for the details to be looked up
    test dword [rbx+PR.flags], PF_STARTED
    jz   .add
    and  dword [rbx+PR.flags], ~PF_STARTED
    cmp  esi, EV_STARTED
    je   .add
    inv  ev_process, EV_STARTED, rbx
.add:
    inv  ev_add, esi, &rbx+PR.name, dword [rbx+PR.pid], dword [rbx+PR.icon]
    mov  rdi, rax
    mov  rax, [rbx+PR.ctime]
    mov  [rdi+EV.ctime], rax
    on   esi, EV_STARTED, .started
    cmp  esi, EV_ENDED
    jne  .done
    mov  rax, [rdi+EV.time]
    sub  rax, [rbx+PR.ctime]
    js   .done
    xor  edx, edx
    mov  ecx, 10000             ; to milliseconds
    div  rcx
    inv  fmt_uptime, &%$run, rax
    api  wsprintfW, &%$text, "Ran for %s", &%$run
    jmp  .store
.started:
    mov  rax, [rbx+PR.ctime]
    test rax, rax
    jz   .parent
    mov  [rdi+EV.time], rax     ; the real moment, not when we noticed
.parent:
    inv  proc_bypid, [rbx+PR.ppid]
    lea  r9, [rbx+PR.path]
    test rax, rax
    jz   .orphan
    mov  rcx, [rax+PR.ctime]
    cmp  rcx, [rbx+PR.ctime]
    ja   .orphan
    mov  r12, rax
    api  wsprintfW, &%$text, "By %s. %s", &r12+PR.name, r9
    jmp  .store
.orphan:
    inv  str_copy, &%$text, r9, 1024
.store:
    inv  str_fit, &rdi+EV.detail, &%$text, 200
.done:
    mov  rax, rdi
endproc

; Look for things worth noting in the current snapshot.  Runs after the list of
; windows was read, which is where "not responding" comes from.
proc ev_scan
    local %$a, 64
    local %$b, 64
    local %$top, 8
    local %$prev, 8
    local %$gap, 8
    mov  qword [%$top], 0
    mov  rax, [g_nowtick]       ; time since the previous look: long after a pause,
    mov  rcx, [g_evlast]        ; or when the computer was asleep
    mov  [g_evlast], rax
    mov  [%$prev], rcx
    sub  rax, rcx
    mov  [%$gap], rax
    mov  eax, 900               ; high = 90% of one processor, in tenths of the total
    xor  edx, edx
    div  dword [g_ncpu]
    mov  r15d, eax
    lea  rbx, [g_procs]
    mov  r12, [pages+PG.count]
.next:
    test r12, r12
    jz   .disk
    dec  r12
    mov  rax, [%$top]           ; most active on disk, in case that is news
    test rax, rax
    jz   .top
    mov  rax, [rax+PR.io]
    cmp  [rbx+PR.io], rax
    jbe  .start
.top:
    mov  [%$top], rbx
.start:
    test dword [rbx+PR.flags], PF_STARTED
    jz   .hung
    test dword [rbx+PR.flags], PF_RESOLVED
    jnz  .tell
    mov  rax, [g_nowtick]
    sub  rax, [rbx+PR.born]
    cmp  rax, 3000              ; could not be looked up
    jb   .hung
.tell:
    inv  ev_process, EV_STARTED, rbx
.hung:
    mov  eax, [rbx+PR.flags]
    test eax, PF_HUNG
    jz   .nothung
    test eax, PF_WASHUNG
    jnz  .cpu
    or   dword [rbx+PR.flags], PF_WASHUNG
    inv  ev_process, EV_HUNG, rbx
    jmp  .cpu
.nothung:
    test eax, PF_WASHUNG
    jz   .cpu
    and  dword [rbx+PR.flags], ~PF_WASHUNG
    inv  ev_process, EV_BACK, rbx
.cpu:
    mov  eax, [rbx+PR.cpu]
    test dword [rbx+PR.flags], PF_HOT
    jnz  .ishot
    cmp  eax, r15d
    jae  .busy
    mov  qword [rbx+PR.hotsince], 0
    jmp  .mem
.busy:
    mov  rax, [g_nowtick]
    cmp  qword [%$gap], HOT_MS  ; not watched for so long: count from now
    jae  .fresh
    cmp  qword [rbx+PR.hotsince], 0
    jne  .since
.fresh:
    mov  [rbx+PR.hotsince], rax
.since:
    sub  rax, [rbx+PR.hotsince]
    cmp  rax, HOT_MS
    jb   .mem
    or   dword [rbx+PR.flags], PF_HOT
    inv  ev_process, EV_CPU, rbx
    lea  rdi, [rax+EV.detail]
    mov  eax, [rbx+PR.cpu]
    xor  edx, edx
    mov  ecx, 10
    div  ecx
    mov  esi, eax
    mov  r13d, edx
    api  wsprintfW, rdi, "%u.%u%% of all processors, for %u seconds so far", esi, r13d, HOT_MS/1000
    jmp  .mem
.ishot:                         ; ends well below the limit, so that it does not flicker
    mov  ecx, r15d
    shr  ecx, 1
    cmp  eax, ecx
    ja   .mem
    and  dword [rbx+PR.flags], ~PF_HOT
    mov  qword [rbx+PR.hotsince], 0
.mem:
    mov  rax, [g_nowtick]
    cmp  qword [rbx+PR.memtick], 0
    jne  .window
    mov  [rbx+PR.memtick], rax
    mov  qword [rbx+PR.membase], -1 ; growing right after the start is normal
.window:
    sub  rax, [rbx+PR.memtick]
    cmp  rax, GROW_MS
    jb   .growth
    ; the window is over.  The next one starts at the previous look, so that a jump
    ; in between counts, unless that is too long ago itself
    and  dword [rbx+PR.flags], ~PF_GROW
    mov  rax, [g_nowtick]
    mov  rcx, [rbx+PR.mem]
    cmp  qword [%$gap], GROW_MS
    jae  .restart
    mov  rax, [%$prev]
    mov  rcx, [rbx+PR.memlast]
.restart:
    mov  [rbx+PR.memtick], rax
    mov  [rbx+PR.membase], rcx
.growth:
    mov  rdi, [rbx+PR.membase]
    cmp  rdi, -1
    je   .advance
    mov  rsi, [rbx+PR.mem]
    sub  rsi, rdi
    jbe  .advance
    cmp  rsi, GROW_MIN
    jb   .advance
    shr  rdi, 2                 ; and at least a quarter
    cmp  rsi, rdi
    jb   .advance
    or   dword [rbx+PR.flags], PF_GROW
    inv  fmt_mb, &%$a, [rbx+PR.mem]
    inv  fmt_mb, &%$b, rsi
    inv  ev_process, EV_MEM, rbx
    mov  rdi, rax
    api  wsprintfW, &rdi+EV.detail, "Now %s, up %s within %u seconds", &%$a, &%$b, GROW_MS/1000
    mov  rax, [g_nowtick]       ; told: measure the next jump from here
    mov  [rbx+PR.memtick], rax
    mov  rax, [rbx+PR.mem]
    mov  [rbx+PR.membase], rax
.advance:
    mov  rax, [rbx+PR.mem]
    mov  [rbx+PR.memlast], rax
    add  rbx, PR.size
    jmp  .next

.disk:
    mov  eax, [g_disktotal]
    cmp  dword [g_diskhot], 0
    jne  .diskhot
    cmp  eax, DISK_HIGH
    jae  .diskbusy
    mov  qword [g_disksince], 0
    jmp  .services
.diskbusy:
    mov  rax, [g_nowtick]
    cmp  qword [%$gap], HOT_MS
    jae  .diskfresh
    cmp  qword [g_disksince], 0
    jne  .disksince
.diskfresh:
    mov  [g_disksince], rax
.disksince:
    sub  rax, [g_disksince]
    cmp  rax, HOT_MS
    jb   .services
    mov  rbx, [%$top]
    test rbx, rbx
    jz   .services
    mov  dword [g_diskhot], 1
    inv  fmt_bytes, &%$a, [rbx+PR.io], "/s"
    inv  ev_process, EV_DISK, rbx
    mov  rdi, rax
    api  wsprintfW, &rdi+EV.detail, "Most active at this moment, with %s", &%$a
    jmp  .services
.diskhot:
    cmp  eax, DISK_LOW
    ja   .services
    mov  dword [g_diskhot], 0
    mov  qword [g_disksince], 0

.services:                      ; svc_refresh reports what changed
    cmp  dword [g_page], PAGE_SVC ; does so already
    je   %$ret
    mov  rax, [g_nowtick]
    cmp  rax, [g_svcnext]
    jb   %$ret
    add  rax, SVC_MS
    mov  [g_svcnext], rax
    inv  svc_refresh
endproc

proc ev_refresh                 ; PG.refresh
    mov  rax, [g_evseq]
    mov  ecx, MAXEV
    cmp  rax, rcx
    cmova rax, rcx
    mov  [pages+PAGE_LOG*PG.size+PG.count], rax
endproc

proc ev_text                    ; rcx = EV*, edx = col, r8 = buf
    local %$ut, 16
    local %$st, 16
    local %$now, 16
    local %$date, 128
    mov  rbx, rcx
    mov  rdi, r8
    lea  rcx, [rbx+EV.name]
    on   edx, 2, .copy
    lea  rcx, [rbx+EV.detail]
    on   edx, 4, .copy
    on   edx, 0, .time
    on   edx, 3, .pid
    mov  eax, [rbx+EV.kind]
    lea  rcx, [ev_names]
    mov  rcx, [rcx+rax*8]
.copy:
    mov  rdx, rcx
    inv  str_copy, rdi, rdx, 256
    jmp  %$ret
.pid:
    mov  r8d, [rbx+EV.pid]
    test r8d, r8d
    jz   %$ret
    api  wsprintfW, rdi, "%u", r8d
    jmp  %$ret
.time:
    api  FileTimeToSystemTime, &rbx+EV.time, &%$ut
    api  SystemTimeToTzSpecificLocalTime, 0, &%$ut, &%$st
    api  GetLocalTime, &%$now
    mov  esi, [%$now+4]         ; day of the week and day of the month
    cmp  esi, [%$st+4]
    je   .clock
    api  GetDateFormatW, LOCALE_USER_DEFAULT, 0, &%$st, "d MMM ", &%$date, 60
    inv  str_copy, rdi, &%$date, 60
    api  lstrlenW, rdi
    lea  rdi, [rdi+rax*2]
.clock:
    api  GetTimeFormatW, LOCALE_USER_DEFAULT, 0, &%$st, 0, rdi, 60
endproc

proc ev_compare                 ; rcx = a, rdx = b, r8d = col  ->  eax
    mov  rsi, rcx
    mov  rdi, rdx
    on   r8d, 1, .kind
    on   r8d, 2, .name
    on   r8d, 3, .pid
    on   r8d, 4, .detail
.time:
    mov  rax, [rsi+EV.time]
    mov  rcx, [rdi+EV.time]
    cmp  rax, rcx
    jne  .order
    mov  rax, [rsi+EV.key]
    mov  rcx, [rdi+EV.key]
    jmp  .order
.kind:
    mov  eax, [rsi+EV.kind]
    mov  ecx, [rdi+EV.kind]
    jmp  .orderortime
.pid:
    mov  eax, [rsi+EV.pid]
    mov  ecx, [rdi+EV.pid]
.orderortime:
    cmp  eax, ecx
    je   .time
.order:
    xor  edx, edx
    cmp  rax, rcx
    seta dl
    sbb  edx, 0
    mov  eax, edx
    jmp  %$ret
.name:
    api  lstrcmpiW, &rsi+EV.name, &rdi+EV.name
    test eax, eax
    jz   .time
    jmp  %$ret
.detail:
    api  lstrcmpiW, &rsi+EV.detail, &rdi+EV.detail
endproc

proc ev_tint                    ; rcx = EV*, edx = background  ->  eax
    mov  r9d, edx
    cmp  dword [set_hilite], 0
    je   .none
    mov  eax, [rcx+EV.kind]
    mov  edx, TINT_YELLOW
    on   eax, EV_HUNG, .mix
    mov  edx, TINT_ORANGE
    on   eax, EV_CPU, .mix
    on   eax, EV_DISK, .mix
    mov  edx, TINT_PURPLE
    on   eax, EV_MEM, .mix
    mov  edx, TINT_RED
    on   eax, EV_NETDOWN, .mix
.none:
    mov  eax, r9d
    jmp  %$ret
.mix:
    inv  blend, r9d, edx, 44
endproc

proc ev_match                   ; rcx = EV*, rdx = FT*  ->  eax = 1 / 0 / -1
    mov  eax, [rdx+FT.kind]
    on   eax, FK_PID, .pid
    on   eax, FK_NAME, .name
    mov  eax, -1
    jmp  %$ret
.pid:
    mov  ecx, [rcx+EV.pid]
    inv  num_test, rcx, rdx
    jmp  %$ret
.name:
    api  StrStrIW, &rcx+EV.name, &rdx+FT.text
    test rax, rax
    setnz al
    movzx eax, al
endproc

proc ev_alive                   ; rcx = EV*  ->  eax = 1 while its process runs
    mov  rbx, rcx
    mov  ecx, [rbx+EV.pid]
    test ecx, ecx
    jz   .no
    inv  proc_bypid, rcx
    test rax, rax
    jz   .no
    mov  rcx, [rax+PR.ctime]
    cmp  rcx, [rbx+EV.ctime]
    jne  .no
    mov  eax, 1
    jmp  %$ret
.no:
    xor  eax, eax
endproc

proc ev_target                  ; eax = 1 when an event is selected
    inv  page_selected, &pages+PAGE_LOG*PG.size
    test rax, rax
    jz   %$ret
    inv  mcopy, &g_evtgt, rax, EV.size
    mov  eax, 1
endproc

proc ev_menu
    inv  ev_target
    test eax, eax
    jz   %$ret
    api  CreatePopupMenu
    mov  rbx, rax
    inv  ev_alive, &g_evtgt
    xor  eax, 1
    lea  r9d, [rax*MI_GRAY]
    inv  menu_add, rbx, ID_GOTOPROC, "Go to process", r9d
    inv  menu_add, rbx, ID_COPY, `Copy row\tCtrl+C`, 0
    inv  menu_add, rbx, 0, 0, 0
    inv  menu_add, rbx, ID_EV_CLEAR, "Clear timeline", 0
    inv  menu_track, rbx
endproc

proc act_event                  ; ecx = command, on g_evtgt
    cmp  ecx, ID_GOTOPROC
    jne  %$ret
    inv  ev_alive, &g_evtgt
    test eax, eax
    jz   %$ret
    mov  ecx, [g_evtgt+EV.pid]
    inv  goto_process, rcx
endproc
