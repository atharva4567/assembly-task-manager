; ============================================================================
;  details.inc - the window of a single process: graphs, memory, threads, ...
; ----------------------------------------------------------------------------
;  There is one such window; opening another process reuses it.  History is only
;  kept for that process and only while the window is open.
; ============================================================================

WS_EX_TOPMOST equ 8
WM_NCDESTROY  equ 0x82
DT_WORDBREAK  equ 0x10
DT_EDITCONTROL equ 0x2000
VK_SHIFT      equ 0x10

DT_GENERAL equ 0
DT_PERF    equ 1
DT_MEMORY  equ 2
DT_THREADS equ 3
DT_NET     equ 4
DT_MODULES equ 5
DT_COUNT   equ 6
DT_LISTS   equ DT_THREADS       ; the first tab that is a list

DH_TAB     equ 1                ; hit codes
DH_BUTTON  equ 20

MAXTHREAD  equ 4096
MAXMODULE  equ 1024

struc TH                        ; one thread
    .key      resq 1            ; thread id
    .icon     resd 1
    .cpu      resd 1            ; tenths of a percent of all processors
    .time     resq 1            ; kernel + user time
    .ctime    resq 1
    .prio     resd 1
    .state    resd 1
    .wait     resd 1
    .switches resd 1
    .size:
endstruc

struc MD                        ; one module
    .key      resq 1            ; base address
    .icon     resd 1
    .bytes    resd 1
    .name     resw 128
    .path     resw 260
    .size:
endstruc

section .data
align 16
dpages:                         ; the list tabs, in tab order
    page_rec "Threads", 0, dth_cols, 7, g_threads, TH.size, g_throws, dth_text, dth_compare, 0, 0, 0, 0, 0, 0, 1, -1, 0, 0, 0, 0, 0, -1
    page_rec "Network", 0, dnet_cols, 5, g_conns, NC.size, g_dnetrows, dnet_text, dnet_compare, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, net_tint, 0, -1
    page_rec "Modules", 0, dmd_cols, 4, g_modules, MD.size, g_mdrows, dmd_text, dmd_compare, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, -1

section .rdata
align 8
dth_cols:
    dqstr "Thread ID"
    dd 90, 1
    dqstr "CPU"
    dd 70, 1
    dqstr "CPU time"
    dd 110, 1
    dqstr "Priority"
    dd 70, 1
    dqstr "State"
    dd 110, 0
    dqstr "Context switches"
    dd 130, 1
    dqstr "Started"
    dd 170, 0
dnet_cols:
    dqstr "Protocol"
    dd 90, 0
    dqstr "Local address"
    dd 220, 0
    dqstr "Remote address"
    dd 220, 0
    dqstr "State"
    dd 110, 0
    dqstr "Seen for"
    dd 100, 1
dmd_cols:
    dqstr "Name"
    dd 200, 0
    dqstr "Base address"
    dd 140, 1
    dqstr "Size"
    dd 90, 1
    dqstr "Path"
    dd 420, 0
align 8
dt_tabs:
    dqstr "General"
    dqstr "Performance"
    dqstr "Memory"
    dqstr "Threads"
    dqstr "Network"
    dqstr "Modules"
dt_buttons:                     ; text, command
    dqstr "End task"
    dq ID_ENDTASK
    dqstr "Suspend"             ; "Resume" while it is suspended
    dq ID_SUSPEND
    dqstr "Efficiency mode"
    dq ID_EFFICIENCY
    dqstr "Show in list"
    dq ID_GOTOPROC
    dqstr "Properties"
    dq ID_PROPS
DT_BUTTONS equ ($-dt_buttons)/16
th_states:
    dqstr "New"
    dqstr "Ready"
    dqstr "Running"
    dqstr "Standby"
    dqstr "Ended"
    dqstr "Waiting"
    dqstr "Transition"
    dqstr "Ready"
scale_pct:                      ; limits in tenths of a percent
    dq 50
    dqstr "5%"
    dq 100
    dqstr "10%"
    dq 250
    dqstr "25%"
    dq 500
    dqstr "50%"
    dq 1000
    dqstr "100%"
    dq 4000000000
    dqstr "100%"
scale_mem:                      ; in KB
    dq 10<<10
    dqstr "10 MB"
    dq 50<<10
    dqstr "50 MB"
    dq 100<<10
    dqstr "100 MB"
    dq 250<<10
    dqstr "250 MB"
    dq 500<<10
    dqstr "500 MB"
    dq 1<<20
    dqstr "1 GB"
    dq 2<<20
    dqstr "2 GB"
    dq 5<<20
    dqstr "5 GB"
    dq 10<<20
    dqstr "10 GB"
    dq 50<<20
    dqstr "50 GB"
    dq 200<<20
    dqstr "200 GB"
    dq 4000000000
    dqstr "3.7 TB"
ustr s_dclass, "AsmTaskManagerDetails"

section .bss
alignb 16
g_dtl      resq 1               ; window, 0 = not open
g_owner    resq 1               ; window that message boxes belong to
g_dpr      resb PR.size         ; last known record of the process
g_dspi     resb SPI.thr        ; and its raw counters
g_threads  resb MAXTHREAD*TH.size
g_thold    resb MAXTHREAD*TH.size
g_throws   resq MAXROWS
g_dnetrows resq MAXROWS
g_modules  resb MAXMODULE*MD.size
g_mdrows   resq MAXROWS
g_dparent  resw 128
g_dcmd     resw 4096            ; whole command line, the list keeps the start only
g_daff     resq 1               ; affinity masks
g_dsys     resq 1
g_dread    resq 1               ; bytes per second
g_dwrite   resq 1
g_dfaults  resq 1               ; per second
g_dprev    resq 5               ; kernel, user, read, write, faults
g_dtick    resq 1
g_dttick   resq 1               ; of the thread list
g_dkids    resd 1
g_dclass   resd 1               ; priority class
g_dtab     resd 1
g_dgone    resd 1
g_dhot     resd 1
g_dtrack   resd 1
g_dreg     resd 1
g_dmdfail  resd 1
g_dnote    resw 200             ; shown below the list when it is not complete
g_nthread  resd 1
g_dy       resd 1               ; next line of text
g_dtabx    resd DT_COUNT*2      ; left and right of each tab
g_dbtnx    resd DT_BUTTONS*2
alignb 16
h_cpu      resd HIST            ; tenths of a percent
h_kernel   resd HIST
h_mem      resd HIST            ; KB
h_commit   resd HIST
h_read     resd HIST            ; KB/s
h_write    resd HIST
h_gpu      resd HIST
DHISTS     equ 7

; ------------------------------------------------------------- opening ----

proc dtl_open                   ; rcx = PR*, may be g_target
    local %$wc, WNDCLASSEXW.size
    mov  rbx, rcx
    inv  proc_bypid, [rbx+PR.pid]
    test rax, rax
    jz   .gone
    mov  rax, [rax+PR.ctime]
    cmp  rax, [rbx+PR.ctime]
    jne  .gone
    inv  mcopy, &g_dpr, rbx, PR.size
    inv  hist_init, &h_cpu, HIST*DHISTS
    xor  eax, eax
    mov  [g_dtick], rax
    mov  [g_dttick], rax
    mov  [g_dread], rax
    mov  [g_dwrite], rax
    mov  [g_dfaults], rax
    mov  [g_dgone], eax
    mov  [g_nthread], eax
    mov  [dpages+PG.selkey], rax
    mov  [dpages+PG.size+PG.selkey], rax
    mov  [dpages+2*PG.size+PG.selkey], rax
    cmp  qword [g_dtl], 0
    jne  .show
    cmp  dword [g_dreg], 0
    jne  .create
    inv  mzero, &%$wc, WNDCLASSEXW.size
    mov  dword [%$wc+WNDCLASSEXW.cbSize], WNDCLASSEXW.size
    lea  rax, [dtl_wndproc]
    mov  [%$wc+WNDCLASSEXW.lpfnWndProc], rax
    mov  rax, [g_inst]
    mov  [%$wc+WNDCLASSEXW.hInstance], rax
    mov  rax, [g_icon]
    mov  [%$wc+WNDCLASSEXW.hIcon], rax
    api  LoadCursorW, 0, IDC_ARROW
    mov  [%$wc+WNDCLASSEXW.hCursor], rax
    lea  rax, [s_dclass]
    mov  [%$wc+WNDCLASSEXW.lpszClassName], rax
    api  RegisterClassExW, &%$wc
    mov  dword [g_dreg], 1
.create:
    xor  ebx, ebx
    cmp  dword [set_ontop], 0
    je   .ex
    mov  ebx, WS_EX_TOPMOST
.ex:
    mov  eax, [g_dpi]           ; until it knows its monitor
    mov  [g_uidpi+UI_DETAILS*4], eax
    sc   esi, 860
    sc   edi, 580
    api  CreateWindowExW, ebx, &s_dclass, &g_dpr+PR.name, WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN, CW_USEDEFAULT, 0, esi, edi, 0, 0, [g_inst], 0
    test rax, rax
    jz   %$ret
.show:
    api  SetWindowTextW, [g_dtl], &g_dpr+PR.name
    inv  dtl_cmdline
    inv  dtl_update
    inv  dtl_sample
    inv  dtl_settab, dword [g_dtab]
    mov  ebx, SW_SHOWNORMAL
    api  IsIconic, [g_dtl]
    test eax, eax
    jnz  .restore
    mov  ebx, SW_SHOW
    jmp  .front
.restore:
    mov  ebx, SW_RESTORE
.front:
    api  ShowWindow, [g_dtl], ebx
    api  SetForegroundWindow, [g_dtl]
    jmp  %$ret
.gone:
    api  MessageBoxW, [g_owner], "That process is no longer running.", "Task Manager", MB_OK|MB_ICONINFORMATION
endproc

proc dtl_cmdline
    inv  str_copy, &g_dcmd, &g_dpr+PR.cmd, 320
    api  OpenProcess, PROCESS_QUERY_LIMITED_INFORMATION, 0, dword [g_dpr+PR.pid]
    test rax, rax
    jz   %$ret
    mov  rbx, rax
    inv  cmdline_get, rbx, &g_dcmd, 4096
    api  CloseHandle, rbx
endproc

proc dtl_settab                 ; ecx = tab
    mov  [g_dtab], ecx
    inv  dtl_reload, 1
    lea  rbx, [dpages]
    mov  esi, DT_LISTS
    xor  r12d, r12d
.next:
    mov  edi, SW_HIDE
    cmp  esi, [g_dtab]
    jne  .set
    mov  edi, SW_SHOWNA
    mov  r12, [rbx+PG.hList]
    cmp  esi, DT_MODULES
    jne  .set
    cmp  dword [g_dmdfail], 0   ; an explanation goes there instead
    je   .set
    mov  edi, SW_HIDE
    xor  r12d, r12d
.set:
    api  ShowWindow, [rbx+PG.hList], edi
    add  rbx, PG.size
    inc  esi
    cmp  esi, DT_COUNT
    jb   .next
    test r12, r12
    jnz  .focus
    mov  r12, [g_dtl]
.focus:
    api  SetFocus, r12
    api  InvalidateRect, [g_dtl], 0, 0
endproc

; Bring the list of the current tab up to date.   ecx = 1 when it just opened
proc dtl_reload
    mov  eax, [g_dtab]
    on   eax, DT_THREADS, .threads
    on   eax, DT_NET, .net
    cmp  eax, DT_MODULES
    jne  .note
    test ecx, ecx               ; read once per visit, they hardly change
    jz   %$ret
    inv  dmd_refresh
    inv  list_rebuild, &dpages+2*PG.size
    jmp  .note
.threads:
    inv  dth_refresh
    inv  list_rebuild, &dpages
.note:
    inv  dtl_note
    jmp  %$ret
.net:                           ; once per snapshot, the Network page may have been first
    mov  rax, [g_nowtick]
    cmp  rax, [g_netsnap]
    jne  .fetch
    inv  dtl_netsync
    jmp  %$ret
.fetch:
    inv  net_refresh            ; brings the list here up to date as well
    cmp  dword [g_page], PAGE_NET
    jne  %$ret
    inv  list_rebuild, &pages+PAGE_NET*PG.size
endproc

; The connections were read again.  Both windows list the same records, so this
; one has to follow whoever asked for it, also when its process has ended.
proc dtl_netsync
    cmp  qword [g_dtl], 0
    je   %$ret
    cmp  dword [g_dtab], DT_NET ; otherwise done when that tab is opened
    jne  %$ret
    mov  eax, [g_nconn]
    mov  [dpages+PG.size+PG.count], rax
    inv  list_rebuild, &dpages+PG.size
    inv  dtl_note
endproc

; Say what is missing in the list of the current tab, and make room for that.
proc dtl_note
    local %$held, 64
    local %$all, 64
    movzx r12d, word [g_dnote]
    mov  word [g_dnote], 0
    mov  eax, [g_dtab]
    lea  rsi, [dpages]
    lstr r8, "threads"
    on   eax, DT_THREADS, .list
    add  rsi, 2*PG.size
    lstr r8, "modules"
    on   eax, DT_MODULES, .list
    cmp  eax, DT_NET
    jne  .show
    cmp  dword [g_dgone], 0     ; has none any more
    jne  .show
    lea  rsi, [pages+PAGE_NET*PG.size]
    mov  rdi, [rsi+PG.left]
    test rdi, rdi
    jz   .show
    add  rdi, [rsi+PG.count]
    inv  fmt_count, &%$held, [rsi+PG.count]
    inv  fmt_count, &%$all, rdi
    api  wsprintfW, &g_dnote, "Only %s of all %s connections were read, so some may be missing here", &%$held, &%$all
    jmp  .show
.list:
    mov  rdx, [rsi+PG.left]
    test rdx, rdx
    jz   .show
    mov  rcx, [rsi+PG.count]
    add  rdx, rcx
    inv  note_full, rcx, rdx, r8, &g_dnote
.show:
    movzx eax, word [g_dnote]
    test eax, eax
    setnz al
    test r12d, r12d
    setnz cl
    cmp  al, cl
    je   .same
    inv  ui_select, UI_DETAILS  ; the main window may be the one that is refreshing
    mov  ebx, eax
    inv  dtl_layout
    inv  ui_select, ebx
    jmp  %$ret
.same:
    test al, al
    jz   %$ret
    api  InvalidateRect, [g_dtl], 0, 0
endproc

; ------------------------------------------------------------ sampling ----

proc dtl_find                   ; rax = PR* of the process while it is running, or 0
    inv  proc_bypid, [g_dpr+PR.pid]
    test rax, rax
    jz   %$ret
    mov  rcx, [rax+PR.ctime]
    cmp  rcx, [g_dpr+PR.ctime]
    je   %$ret
    xor  eax, eax
endproc

; Copy what the last snapshot says.  Runs after every refresh.
proc dtl_update
    cmp  qword [g_dtl], 0
    je   %$ret
    cmp  dword [g_dgone], 0
    jne  %$ret
    inv  dtl_find
    test rax, rax
    jnz  .alive
    mov  dword [g_dgone], 1
    mov  dword [g_nthread], 0
    mov  dword [g_dpr+PR.cpu], 0
    and  dword [g_dpr+PR.flags], ~(PF_SUSPENDED|PF_HUNG|PF_ECO)
    jmp  .paint
.alive:
    inv  mcopy, &g_dpr, rax, PR.size
    inv  dtl_spi
    test rax, rax
    jz   .parent
    inv  mcopy, &g_dspi, rax, SPI.thr
.parent:
    inv  str_copy, &g_dparent, "None, or it has ended", 128
    inv  proc_bypid, [g_dpr+PR.ppid]
    test rax, rax
    jz   .kids
    mov  rcx, [rax+PR.ctime]
    cmp  rcx, [g_dpr+PR.ctime]
    ja   .kids
    api  wsprintfW, &g_dparent, "%s  (PID %u)", &rax+PR.name, dword [rax+PR.pid]
.kids:
    xor  esi, esi
    lea  rbx, [g_procs]
    mov  rdi, [pages+PG.count]
    mov  rcx, [g_dpr+PR.pid]
    mov  rdx, [g_dpr+PR.ctime]
.kid:
    test rdi, rdi
    jz   .counted
    cmp  [rbx+PR.ppid], rcx
    jne  .nokid
    cmp  [rbx+PR.ctime], rdx
    jb   .nokid
    cmp  [rbx+PR.pid], rcx
    je   .nokid
    inc  esi
.nokid:
    add  rbx, PR.size
    dec  rdi
    jmp  .kid
.counted:
    mov  [g_dkids], esi
    xor  eax, eax
    mov  [g_daff], rax
    mov  [g_dclass], eax
    api  OpenProcess, PROCESS_QUERY_LIMITED_INFORMATION, 0, dword [g_dpr+PR.pid]
    test rax, rax
    jz   .paint
    mov  rbx, rax
    api  GetProcessAffinityMask, rbx, &g_daff, &g_dsys
    api  GetPriorityClass, rbx
    mov  [g_dclass], eax
    api  CloseHandle, rbx
.paint:
    cmp  dword [g_dtab], DT_LISTS
    jb   .all
    inv  dtl_reload, 0
.all:
    api  InvalidateRect, [g_dtl], 0, 0
endproc

proc dtl_spi                    ; rax = SPI* of the process in the last snapshot, or 0
    mov  rax, [g_snap]
    test rax, rax
    jz   %$ret
    mov  rcx, [g_dpr+PR.pid]
    mov  rdx, [g_dpr+PR.ctime]
.next:
    cmp  [rax+SPI.pid], rcx
    jne  .skip
    cmp  [rax+SPI.created], rdx
    je   %$ret
.skip:
    mov  r8d, [rax+SPI.next]
    test r8d, r8d
    jz   .none
    add  rax, r8
    jmp  .next
.none:
    xor  eax, eax
endproc

; Add one point to the graphs.  Runs with the refresh timer, after dtl_update.
proc dtl_sample
    cmp  qword [g_dtl], 0
    je   %$ret
    cmp  dword [g_dgone], 0
    jne  %$ret
    mov  rax, [g_nowtick]
    mov  r15, rax
    sub  r15, [g_dtick]
    cmp  qword [g_dtick], 0
    je   .first
    cmp  r15, 200               ; too soon, as in proc_refresh
    jb   %$ret
    jmp  .elapsed
.first:
    xor  r15d, r15d
.elapsed:
    mov  [g_dtick], rax
    imul r15, r15, 10000        ; ms to 100 ns
    ; share of the kernel in the time used
    mov  rax, [g_dspi+SPI.ktime]
    mov  rcx, rax
    sub  rax, [g_dprev]
    mov  [g_dprev], rcx
    mov  rdx, [g_dspi+SPI.utime]
    mov  rcx, rdx
    sub  rdx, [g_dprev+8]
    mov  [g_dprev+8], rcx
    add  rdx, rax
    mov  rcx, rdx
    mov  esi, [g_dpr+PR.cpu]
    xor  edi, edi
    test rcx, rcx
    jle  .rates
    imul rax, rsi
    xor  edx, edx
    div  rcx
    mov  edi, eax
.rates:
    inv  rate_update, [g_dspi+SPI.rbytes], &g_dprev+16, r15
    mov  [g_dread], rax
    inv  rate_update, [g_dspi+SPI.wbytes], &g_dprev+24, r15
    mov  [g_dwrite], rax
    mov  ecx, [g_dspi+SPI.pgfaults]
    inv  rate_update, rcx, &g_dprev+32, r15
    mov  [g_dfaults], rax
    test r15, r15               ; the first look has nothing to compare with
    jz   %$ret
    inv  hist_push, &h_cpu, esi
    inv  hist_push, &h_kernel, edi
    mov  rdx, [g_dpr+PR.mem]
    shr  rdx, 10
    inv  hist_push, &h_mem, edx
    mov  rdx, [g_dspi+SPI.commit]
    shr  rdx, 10
    inv  hist_push, &h_commit, edx
    mov  rdx, [g_dread]
    shr  rdx, 10
    inv  hist_push, &h_read, edx
    mov  rdx, [g_dwrite]
    shr  rdx, 10
    inv  hist_push, &h_write, edx
    inv  hist_push, &h_gpu, dword [g_dpr+PR.gpu]
endproc

; ------------------------------------------------------------- threads ----

proc dth_refresh
    local %$elapsed, 8
    local %$nold, 8
    mov  rax, [g_nowtick]       ; nothing new since the last time
    cmp  rax, [g_dttick]
    je   %$ret
    mov  eax, [g_nthread]
    mov  [%$nold], eax
    imul r8d, eax, TH.size
    inv  mcopy, &g_thold, &g_threads, r8
    mov  rax, [g_nowtick]
    mov  rcx, rax
    sub  rcx, [g_dttick]
    cmp  qword [g_dttick], 0
    jne  .timed
    xor  ecx, ecx
.timed:
    mov  [g_dttick], rax
    imul rcx, rcx, 10000
    imul rcx, [g_ncpu]
    mov  [%$elapsed], rcx
    xor  r12d, r12d             ; threads
    xor  r13d, r13d             ; and how many there are
    cmp  dword [g_dgone], 0
    jne  .done
    inv  dtl_spi
    test rax, rax
    jz   .done
    mov  r13d, [rax+SPI.threads]
    lea  rsi, [rax+SPI.thr]
    lea  rdi, [g_threads]
    xor  r14d, r14d             ; where the last one was found
.thread:
    cmp  r12d, r13d
    jae  .done
    cmp  r12d, MAXTHREAD
    jae  .done
    mov  rax, [rsi+0x30]        ; SYSTEM_THREAD_INFORMATION
    mov  [rdi+TH.key], rax
    mov  rax, [rsi]
    add  rax, [rsi+8]
    mov  [rdi+TH.time], rax
    mov  rax, [rsi+0x10]
    mov  [rdi+TH.ctime], rax
    mov  eax, [rsi+0x38]
    mov  [rdi+TH.prio], eax
    mov  eax, [rsi+0x40]
    mov  [rdi+TH.switches], eax
    mov  eax, [rsi+STI_STATE]
    mov  [rdi+TH.state], eax
    mov  eax, [rsi+STI_WAIT]
    mov  [rdi+TH.wait], eax
    mov  dword [rdi+TH.cpu], 0
    ; same thread at the last look: the order rarely changes, so go on from there
    mov  ecx, [%$nold]
    mov  r8, [rdi+TH.key]
    lea  r9, [g_thold]
.old:
    test ecx, ecx
    jz   .next
    dec  ecx
    cmp  r14d, [%$nold]
    jb   .within
    xor  r14d, r14d
.within:
    imul eax, r14d, TH.size
    inc  r14d
    cmp  [r9+rax+TH.key], r8
    jne  .old
    mov  rcx, [rdi+TH.ctime]
    cmp  [r9+rax+TH.ctime], rcx
    jne  .next                  ; another thread that got the same id
    mov  rcx, [%$elapsed]
    test rcx, rcx
    jz   .next
    mov  rdx, [rdi+TH.time]
    sub  rdx, [r9+rax+TH.time]
    jle  .next
    imul rax, rdx, 1000
    xor  edx, edx
    div  rcx
    mov  ecx, 1000
    cmp  rax, rcx
    cmova rax, rcx
    mov  [rdi+TH.cpu], eax
.next:
    add  rsi, STI_SIZE
    add  rdi, TH.size
    inc  r12d
    jmp  .thread
.done:
    mov  [g_nthread], r12d
    mov  [dpages+PG.count], r12
    sub  r13d, r12d
    mov  [dpages+PG.left], r13
endproc

proc dth_text                   ; rcx = TH*, edx = col, r8 = buf
    mov  rbx, rcx
    mov  rdi, r8
    on   edx, 1, .cpu
    on   edx, 2, .time
    on   edx, 4, .state
    on   edx, 6, .started
    mov  r8d, [rbx+TH.key]
    on   edx, 0, .number
    mov  r8d, [rbx+TH.prio]
    on   edx, 3, .number
    mov  edx, [rbx+TH.switches]
    inv  fmt_count, rdi, rdx
    jmp  %$ret
.number:
    api  wsprintfW, rdi, "%u", r8d
    jmp  %$ret
.cpu:
    mov  eax, [rbx+TH.cpu]
    inv  fmt_permille, rdi, eax
    jmp  %$ret
.time:
    inv  fmt_cputime, rdi, [rbx+TH.time]
    jmp  %$ret
.started:
    inv  fmt_when, rdi, &rbx+TH.ctime
    jmp  %$ret
.state:
    mov  eax, [rbx+TH.state]
    cmp  eax, 7
    ja   %$ret
    lea  rcx, [th_states]
    mov  rdx, [rcx+rax*8]
    cmp  eax, 5
    jne  .copy
    mov  eax, [rbx+TH.wait]
    lstr rcx, "Suspended"
    cmp  eax, 5
    cmove rdx, rcx
    cmp  eax, 12
    cmove rdx, rcx
    lstr rcx, "Sleeping"
    cmp  eax, 4
    cmove rdx, rcx
    cmp  eax, 11
    cmove rdx, rcx
.copy:
    inv  str_copy, rdi, rdx, 64
endproc

proc dth_compare                ; rcx = a, rdx = b, r8d = col  ->  eax
    mov  rsi, rcx
    mov  rdi, rdx
    mov  rax, [rsi+TH.key]
    mov  rcx, [rdi+TH.key]
    on   r8d, 0, .order
    mov  rax, [rsi+TH.time]
    mov  rcx, [rdi+TH.time]
    on   r8d, 2, .order
    mov  rax, [rsi+TH.ctime]
    mov  rcx, [rdi+TH.ctime]
    on   r8d, 6, .order
    mov  eax, [rsi+TH.cpu]
    mov  ecx, [rdi+TH.cpu]
    on   r8d, 1, .cpu
    mov  eax, [rsi+TH.prio]
    mov  ecx, [rdi+TH.prio]
    on   r8d, 3, .order
    mov  eax, [rsi+TH.switches]
    mov  ecx, [rdi+TH.switches]
    on   r8d, 5, .order
    mov  eax, [rsi+TH.state]
    mov  ecx, [rdi+TH.state]
    shl  eax, 8
    shl  ecx, 8
    add  eax, [rsi+TH.wait]
    add  ecx, [rdi+TH.wait]
    jmp  .order
.cpu:                           ; idle ones by what they used in total
    cmp  eax, ecx
    jne  .order
    mov  rax, [rsi+TH.time]
    mov  rcx, [rdi+TH.time]
.order:
    order rax, rcx
endproc

; ------------------------------------------------------------- network ----

; rcx = NC*  ->  eax = 1 if it belongs to the process.  The pid alone does not
; tell: once the process has ended, the next one can get the same.
proc dnet_pick
    xor  eax, eax
    cmp  dword [g_dgone], 0
    jne  %$ret
    mov  edx, [rcx+NC.pid]
    cmp  rdx, [g_dpr+PR.pid]
    jne  %$ret
    mov  rdx, [rcx+NC.ctime]
    cmp  rdx, [g_dpr+PR.ctime]
    sete al
endproc

proc dnet_text                  ; the columns of the Network page from the third on
    lea  eax, [rdx+2]
    inv  net_text, rcx, eax, r8
endproc

proc dnet_compare
    lea  eax, [r8+2]
    inv  net_compare, rcx, rdx, eax
endproc

; ------------------------------------------------------------- modules ----

ME_SIZE  equ 1080               ; MODULEENTRY32W
ME_BASE  equ 24
ME_BYTES equ 32
ME_NAME  equ 48
ME_PATH  equ 560

proc dmd_refresh
    local %$me, ME_SIZE
    xor  r12d, r12d
    xor  r13d, r13d             ; those there is no room for
    mov  dword [g_dmdfail], 1
    cmp  dword [g_dgone], 0
    jne  .done
    mov  esi, 5
.snap:
    api  CreateToolhelp32Snapshot, 0x18, dword [g_dpr+PR.pid] ; modules, 32-bit ones too
    mov  rbx, rax
    cmp  rax, -1
    jne  .have
    api  GetLastError
    cmp  eax, 24                ; ERROR_BAD_LENGTH: the list was changing
    jne  .done
    dec  esi
    jnz  .snap
    jmp  .done
.have:
    mov  dword [%$me], ME_SIZE
    api  Module32FirstW, rbx, &%$me
    test eax, eax
    jz   .close
    mov  dword [g_dmdfail], 0
    lea  rdi, [g_modules]
.module:
    mov  rax, [%$me+ME_BASE]
    mov  [rdi+MD.key], rax
    mov  eax, [%$me+ME_BYTES]
    mov  [rdi+MD.bytes], eax
    inv  str_fit, &rdi+MD.name, &%$me+ME_NAME, 128
    inv  str_copy, &rdi+MD.path, &%$me+ME_PATH, 260
    add  rdi, MD.size
    inc  r12d
.next:
    api  Module32NextW, rbx, &%$me
    test eax, eax
    jz   .close
    cmp  r12d, MAXMODULE
    jb   .module
    inc  r13d
    jmp  .next
.close:
    api  CloseHandle, rbx
.done:
    mov  [dpages+2*PG.size+PG.count], r12
    mov  [dpages+2*PG.size+PG.left], r13
endproc

proc dmd_text                   ; rcx = MD*, edx = col, r8 = buf
    mov  rbx, rcx
    mov  rdi, r8
    lea  rcx, [rbx+MD.name]
    on   edx, 0, .copy
    lea  rcx, [rbx+MD.path]
    on   edx, 3, .copy
    on   edx, 1, .base
    mov  edx, [rbx+MD.bytes]
    inv  fmt_bytes, rdi, rdx, &s_empty
    jmp  %$ret
.base:
    mov  r8d, [rbx+MD.key+4]
    mov  r9d, [rbx+MD.key]
    api  wsprintfW, rdi, "0x%X%08X", r8d, r9d
    jmp  %$ret
.copy:
    mov  rdx, rcx
    inv  str_copy, rdi, rdx, 260
endproc

proc dmd_compare                ; rcx = a, rdx = b, r8d = col  ->  eax
    mov  rsi, rcx
    mov  rdi, rdx
    mov  ebx, MD.name
    on   r8d, 0, .string
    mov  ebx, MD.path
    on   r8d, 3, .string
    mov  rax, [rsi+MD.key]
    mov  rcx, [rdi+MD.key]
    on   r8d, 1, .order
    mov  eax, [rsi+MD.bytes]
    mov  ecx, [rdi+MD.bytes]
.order:
    order rax, rcx
    jmp  %$ret
.string:
    api  lstrcmpiW, &rsi+rbx, &rdi+rbx
endproc

; ------------------------------------------------------------- figures ----

; Date and time in the user's format.   rcx = buf, rdx = FILETIME*
proc fmt_when
    local %$ut, 16
    local %$st, 16
    mov  rdi, rcx
    mov  word [rdi], 0
    cmp  qword [rdx], 0
    je   %$ret
    api  FileTimeToSystemTime, rdx, &%$ut
    api  SystemTimeToTzSpecificLocalTime, 0, &%$ut, &%$st
    api  GetDateFormatW, LOCALE_USER_DEFAULT, 1, &%$st, 0, rdi, 40 ; short date
    api  lstrlenW, rdi
    lea  rdi, [rdi+rax*2]
    mov  dword [rdi], ' ' | (' '<<16)
    api  GetTimeFormatW, LOCALE_USER_DEFAULT, 0, &%$st, 0, &rdi+4, 40
endproc

proc fmt_cputime                ; rcx = buf, rdx = 100 ns units: h:mm:ss.t
    mov  rbx, rcx
    mov  rax, rdx
    xor  edx, edx
    mov  ecx, 1000000
    div  rcx
    xor  edx, edx
    mov  ecx, 10
    div  rcx
    mov  r12d, edx              ; tenths
    xor  edx, edx
    mov  ecx, 60
    div  rcx
    mov  esi, edx               ; seconds
    xor  edx, edx
    div  rcx
    mov  edi, edx               ; minutes
    api  wsprintfW, rbx, "%u:%02u:%02u.%u", eax, edi, esi, r12d
endproc

; ------------------------------------------------------------ painting ----

; "label   value" at g_dy.   rcx = hdc, rdx = label, r8 = value, r9d = left
proc dtl_line
    local %$rc, 16
    mov  rbx, rcx
    mov  rsi, rdx
    mov  rdi, r8
    mov  r12d, r9d
    cmp  word [rdi], 0
    jne  .known
    lstr rdi, "Not available"
.known:
    api  GetClientRect, [g_dtl], &%$rc
    mov  [%$rc], r12d
    mov  eax, [g_dy]
    mov  [%$rc+4], eax
    sc   ecx, 22
    add  ecx, [%$rc+4]
    mov  [%$rc+12], ecx
    mov  [g_dy], ecx
    inv  dtext, rbx, rsi, &%$rc, DT_SINGLELINE|DT_NOPREFIX, dword [c_dim], [f_ui]
    sc   ecx, 150
    add  [%$rc], ecx
    sc   ecx, 20
    sub  [%$rc+8], ecx
    inv  dtext, rbx, rdi, &%$rc, DT_SINGLELINE|DT_NOPREFIX|DT_END_ELLIPSIS, dword [c_text], [f_ui]
endproc

; A graph in the rectangle of g_gd, with a limit that suits the data.
; rcx = hdc, rdx = solid, r8 = dashed or 0, r9 = limits, [5] = caption, [6] = colour
proc dtl_graph
    mov  rbx, rcx
    mov  rsi, rdx
    mov  rdi, r8
    mov  r12, r9
    mov  [g_gd+GD.ha], rsi
    mov  [g_gd+GD.hb], rdi
    mov  dword [g_gd+GD.grid], 1
    mov  eax, [SARG6]
    lea  rcx, [c_series]
    mov  eax, [rcx+rax*4]
    mov  [g_gd+GD.color], eax
    inv  hist_max, rsi, 0
    test rdi, rdi
    jz   .scale
    inv  hist_max, rdi, eax
.scale:
    inv  pick_scale, r12, eax
    mov  [g_gd+GD.max], eax
    mov  r13, rdx
    mov  r14, [SARG5]
    inv  graph_caption, rbx, r14, r13
    inv  graph_draw, rbx
endproc

; Label above a value in one of five columns.   rcx = hdc, rdx = label,
; r8d = column, r9d = y, value in g_num
proc dtl_figure
    local %$rc, 16
    mov  rbx, rcx
    mov  rsi, rdx
    mov  edi, r8d
    mov  r12d, r9d
    api  GetClientRect, [g_dtl], &%$rc
    sc   ecx, 20
    mov  r13d, ecx
    mov  eax, [%$rc+8]
    sub  eax, r13d
    imul eax, edi
    xor  edx, edx
    mov  ecx, 5
    div  ecx
    add  r13d, eax
    inv  stat_big, rbx, rsi, r13d, r12d
endproc

proc dtl_paint
    local %$ps, PAINTSTRUCT.size
    local %$rc, 16
    local %$cr, 16              ; client rectangle
    local %$bmp, 8
    local %$old, 8
    local %$sz, 8
    local %$w, 8
    local %$h, 8
    local %$text, 1100
    api  BeginPaint, [g_dtl], &%$ps
    api  GetClientRect, [g_dtl], &%$cr
    api  CreateCompatibleDC, [%$ps+PAINTSTRUCT.hdc]
    mov  rbx, rax
    api  CreateCompatibleBitmap, [%$ps+PAINTSTRUCT.hdc], dword [%$cr+8], dword [%$cr+12]
    mov  [%$bmp], rax
    api  SelectObject, rbx, rax
    mov  [%$old], rax
    api  SetBkMode, rbx, TRANSPARENT
    inv  fill, rbx, &%$cr, dword [c_surface]

    ; ---- name, state, buttons
    sc   esi, 20
    sc   edi, 18
    api  ImageList_Draw, [g_sysimg], dword [g_dpr+PR.icon], rbx, esi, edi, ILD_TRANSPARENT
    sc   ecx, 30
    add  ecx, esi
    mov  [%$rc], ecx
    sc   ecx, 10
    mov  [%$rc+4], ecx
    sc   ecx, 38
    mov  [%$rc+12], ecx
    mov  eax, [%$cr+8]
    mov  [%$rc+8], eax
    inv  dtext, rbx, &g_dpr+PR.name, &%$rc, DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX|DT_END_ELLIPSIS, dword [c_text], [f_title]
    inv  dtl_state
    api  wsprintfW, &%$text, "PID %u     %s", dword [g_dpr+PR.pid], rax
    sc   ecx, 38
    mov  [%$rc+4], ecx
    sc   ecx, 56
    mov  [%$rc+12], ecx
    inv  dtext, rbx, &%$text, &%$rc, DT_SINGLELINE|DT_NOPREFIX|DT_END_ELLIPSIS, dword [c_dim], [f_small]

    api  SelectObject, rbx, [f_ui]
    lea  rsi, [dt_buttons]
    xor  r12d, r12d
    sc   ecx, 20
    mov  r13d, ecx              ; x
.button:
    mov  rdi, [rsi]
    cmp  dword [rsi+8], ID_SUSPEND
    jne  .caption
    test dword [g_dpr+PR.flags], PF_SUSPENDED
    jz   .caption
    lstr rdi, "Resume"
.caption:
    api  lstrlenW, rdi
    api  GetTextExtentPoint32W, rbx, rdi, eax, &%$sz
    sc   ecx, 26
    add  ecx, [%$sz]
    lea  rax, [g_dbtnx]
    mov  [rax+r12*8], r13d
    mov  [%$rc], r13d
    add  ecx, r13d
    mov  [rax+r12*8+4], ecx
    mov  [%$rc+8], ecx
    mov  r13d, ecx
    sc   ecx, 66
    mov  [%$rc+4], ecx
    sc   ecx, 94
    mov  [%$rc+12], ecx
    mov  r14d, [c_edit]
    lea  eax, [r12+DH_BUTTON]
    cmp  eax, [g_dhot]
    jne  .box
    mov  r14d, [c_hover]
.box:
    mov  r15d, [c_text]
    inv  dtl_enabled, dword [rsi+8]
    test eax, eax
    jnz  .allowed
    mov  r15d, [c_off]
    mov  r14d, [c_edit]
    jmp  .drawbutton
.allowed:
    cmp  dword [rsi+8], ID_ENDTASK
    jne  .drawbutton
    mov  r15d, [c_danger]
.drawbutton:
    sc   ecx, 8
    mov  [%$w], ecx
    inv  round_box, rbx, &%$rc, r14d, dword [c_border], dword [%$w]
    inv  dtext, rbx, rdi, &%$rc, DT_SINGLELINE|DT_VCENTER|DT_CENTER|DT_NOPREFIX, r15d, [f_ui]
    sc   ecx, 8
    add  r13d, ecx
    add  rsi, 16
    inc  r12d
    cmp  r12d, DT_BUTTONS
    jb   .button

    ; ---- tabs
    api  SelectObject, rbx, [f_ui]
    lea  rsi, [dt_tabs]
    xor  r12d, r12d
    sc   ecx, 12
    mov  r13d, ecx
.tab:
    mov  rdi, [rsi+r12*8]
    api  lstrlenW, rdi
    api  GetTextExtentPoint32W, rbx, rdi, eax, &%$sz
    sc   ecx, 24
    add  ecx, [%$sz]
    lea  rax, [g_dtabx]
    mov  [rax+r12*8], r13d
    mov  [%$rc], r13d
    add  ecx, r13d
    mov  [rax+r12*8+4], ecx
    mov  [%$rc+8], ecx
    mov  r13d, ecx
    sc   ecx, 102
    mov  [%$rc+4], ecx
    sc   ecx, 132
    mov  [%$rc+12], ecx
    mov  r15d, [c_text]
    cmp  r12d, [g_dtab]
    je   .tabtext
    mov  r15d, [c_dim]
    lea  eax, [r12+DH_TAB]
    cmp  eax, [g_dhot]
    jne  .tabtext
    mov  r15d, [c_accent]
.tabtext:
    inv  dtext, rbx, rdi, &%$rc, DT_SINGLELINE|DT_VCENTER|DT_CENTER|DT_NOPREFIX, r15d, [f_ui]
    cmp  r12d, [g_dtab]
    jne  .nexttab
    sc   ecx, 10                ; underline
    add  [%$rc], ecx
    sub  [%$rc+8], ecx
    sc   ecx, 3
    mov  eax, [%$rc+12]
    sub  eax, ecx
    mov  [%$rc+4], eax
    sc   r9d, 3
    inv  round_fill, rbx, &%$rc, dword [c_accent], r9d
.nexttab:
    inc  r12d
    cmp  r12d, DT_COUNT
    jb   .tab
    mov  dword [%$rc], 0
    mov  eax, [%$cr+8]
    mov  [%$rc+8], eax
    sc   ecx, 132
    mov  [%$rc+4], ecx
    inc  ecx
    mov  [%$rc+12], ecx
    inv  fill, rbx, &%$rc, dword [c_border]

    mov  eax, [g_dtab]
    on   eax, DT_GENERAL, .general
    on   eax, DT_PERF, .perf
    on   eax, DT_MEMORY, .memory
    cmp  eax, DT_MODULES
    jne  .blit
    cmp  dword [g_dmdfail], 0
    je   .blit
    lstr rdi, "The process has ended."
    cmp  dword [g_dgone], 0
    jne  .explain
    lstr rdi, "Windows does not let this program read the modules of that process. Restarting as administrator helps with most, but not with protected ones."
.explain:
    sc   ecx, 20
    mov  [%$rc], ecx
    sub  [%$rc+8], ecx
    sc   ecx, 150
    mov  [%$rc+4], ecx
    mov  eax, [%$cr+12]
    mov  [%$rc+12], eax
    inv  dtext, rbx, rdi, &%$rc, DT_NOPREFIX|DT_WORDBREAK, dword [c_dim], [f_ui]
    jmp  .blit

    ; ---- General
.general:
    sc   ecx, 148
    mov  [g_dy], ecx
    sc   ecx, 20
    mov  r12d, ecx
    inv  dtl_line, rbx, "Description", &g_dpr+PR.desc, r12d
    inv  dtl_line, rbx, "User", &g_dpr+PR.user, r12d
    inv  fmt_when, &%$text, &g_dpr+PR.ctime
    inv  dtl_line, rbx, "Started", &%$text, r12d
    cmp  dword [g_dgone], 0
    jne  .noruntime
    api  GetSystemTimeAsFileTime, &%$sz
    mov  rax, [%$sz]
    sub  rax, [g_dpr+PR.ctime]
    js   .noruntime
    cmp  qword [g_dpr+PR.ctime], 0
    je   .noruntime
    xor  edx, edx
    mov  ecx, 10000
    div  rcx
    inv  fmt_uptime, &%$text, rax
    inv  dtl_line, rbx, "Running for", &%$text, r12d
.noruntime:
    inv  dtl_line, rbx, "Started by", &g_dparent, r12d
    api  wsprintfW, &%$text, "%u", dword [g_dkids]
    inv  dtl_line, rbx, "Child processes", &%$text, r12d
    inv  dtl_priority
    inv  dtl_line, rbx, "Priority", rax, r12d
    inv  dtl_affinity, &%$text
    inv  dtl_line, rbx, "Processors", &%$text, r12d
    lstr rdi, "32-bit"
    test dword [g_dpr+PR.flags], PF_WOW
    jnz  .platform
    lstr rdi, "64-bit"
    test dword [g_dpr+PR.flags], PF_X64
    jnz  .platform
    lstr rdi, "Not available"
.platform:
    inv  dtl_line, rbx, "Platform", rdi, r12d
    api  wsprintfW, &%$text, "%u", dword [g_dpr+PR.session]
    inv  dtl_line, rbx, "Session", &%$text, r12d
    inv  dtl_line, rbx, "File", &g_dpr+PR.path, r12d
    ; the command line may need several lines
    mov  [%$rc], r12d
    mov  eax, [g_dy]
    mov  [%$rc+4], eax
    mov  eax, [%$cr+12]
    mov  [%$rc+12], eax
    inv  dtext, rbx, "Command line", &%$rc, DT_SINGLELINE|DT_NOPREFIX, dword [c_dim], [f_ui]
    sc   ecx, 150
    add  [%$rc], ecx
    sc   ecx, 20
    mov  eax, [%$cr+8]
    sub  eax, ecx
    mov  [%$rc+8], eax
    inv  dtext, rbx, &g_dcmd, &%$rc, DT_NOPREFIX|DT_WORDBREAK|DT_EDITCONTROL|DT_END_ELLIPSIS, dword [c_text], [f_ui]
    jmp  .blit

    ; ---- Performance: two by two graphs, figures below
.perf:
    inv  dtl_gfx, rbx
    sc   ecx, 20
    mov  [g_gd+GD.x], ecx
    mov  eax, [%$cr+8]
    sub  eax, ecx
    sub  eax, ecx
    sub  eax, ecx
    sar  eax, 1
    mov  [g_gd+GD.w], eax
    sc   ecx, 162
    mov  [g_gd+GD.y], ecx
    mov  esi, ecx
    sc   ecx, 134               ; two rows of figures and the caption between
    mov  eax, [%$cr+12]
    sub  eax, esi
    sub  eax, ecx
    sar  eax, 1
    mov  [%$h], eax
    sc   ecx, 20
    cmp  [%$h], ecx
    jl   .perffigures
    mov  eax, [%$h]
    mov  [g_gd+GD.h], eax
    inv  dtl_graph, rbx, &h_cpu, &h_kernel, &scale_pct, "CPU (dashed: kernel)", PT_CPU
    sc   ecx, 20
    add  ecx, [g_gd+GD.w]
    add  [g_gd+GD.x], ecx
    inv  dtl_graph, rbx, &h_mem, &h_commit, &scale_mem, "Memory (dashed: committed)", PT_MEM
    sc   ecx, 26
    add  ecx, [g_gd+GD.h]
    add  [g_gd+GD.y], ecx
    inv  dtl_graph, rbx, &h_gpu, 0, &scale_pct, "GPU (busiest engine)", PT_GPU
    sc   ecx, 20
    mov  [g_gd+GD.x], ecx
    inv  dtl_graph, rbx, &h_read, &h_write, &scale_disk, "I/O (solid: read, dashed: write)", PT_DISK
.perffigures:
    api  GdipDeleteGraphics, [g_gfx]
    sc   ecx, 94
    mov  esi, [%$cr+12]
    sub  esi, ecx
    inv  fmt_permille, &g_num, dword [g_dpr+PR.cpu]
    inv  dtl_figure, rbx, "CPU", 0, esi
    inv  fmt_mb, &g_num, [g_dpr+PR.mem]
    inv  dtl_figure, rbx, "Memory", 1, esi
    inv  fmt_bytes, &g_num, [g_dread], &s_per_s
    inv  dtl_figure, rbx, "Read", 2, esi
    inv  fmt_bytes, &g_num, [g_dwrite], &s_per_s
    inv  dtl_figure, rbx, "Write", 3, esi
    inv  fmt_permille, &g_num, dword [g_dpr+PR.gpu]
    inv  dtl_figure, rbx, "GPU", 4, esi
    sc   ecx, 45
    add  esi, ecx
    mov  rdx, [g_dspi+SPI.utime]
    add  rdx, [g_dspi+SPI.ktime]
    inv  fmt_cputime, &g_num, rdx
    inv  dtl_figure, rbx, "CPU time", 0, esi
    mov  edx, [g_dpr+PR.threads]
    inv  fmt_count, &g_num, rdx
    inv  dtl_figure, rbx, "Threads", 1, esi
    mov  edx, [g_dpr+PR.handles]
    inv  fmt_count, &g_num, rdx
    inv  dtl_figure, rbx, "Handles", 2, esi
    inv  fmt_count, &g_num, [g_dfaults]
    inv  dtl_figure, rbx, "Page faults/s", 3, esi
    jmp  .blit

    ; ---- Memory
.memory:
    inv  dtl_gfx, rbx
    sc   ecx, 20
    mov  [g_gd+GD.x], ecx
    mov  eax, [%$cr+8]
    sub  eax, ecx
    sub  eax, ecx
    mov  [g_gd+GD.w], eax
    sc   ecx, 162
    mov  [g_gd+GD.y], ecx
    mov  esi, ecx
    mov  eax, [%$cr+12]
    sub  eax, esi
    mov  [%$h], eax
    sc   ecx, 236               ; the lines below
    sub  [%$h], ecx
    sc   ecx, 20
    cmp  [%$h], ecx
    jl   .memlines
    mov  eax, [%$h]
    mov  [g_gd+GD.h], eax
    inv  dtl_graph, rbx, &h_mem, &h_commit, &scale_mem, "Private memory (solid: in RAM, dashed: committed)", PT_MEM
.memlines:
    api  GdipDeleteGraphics, [g_gfx]
    sc   ecx, 220
    mov  eax, [%$cr+12]
    sub  eax, ecx
    mov  [g_dy], eax
    sc   ecx, 20
    mov  r12d, ecx
    lea  rsi, [dt_memlines]
.memline:
    mov  rdi, [rsi]
    test rdi, rdi
    jz   .faults
    mov  eax, [rsi+8]
    lea  r8, [g_dspi]
    mov  rdx, [r8+rax]
    inv  fmt_bytes, &%$text, rdx, &s_empty
    inv  dtl_line, rbx, rdi, &%$text, r12d
    add  rsi, 16
    jmp  .memline
.faults:
    mov  edx, [g_dspi+SPI.pgfaults]
    inv  fmt_count, &%$text, rdx
    inv  dtl_line, rbx, "Page faults", &%$text, r12d

.blit:
    cmp  word [g_dnote], 0
    je   .copy
    sc   ecx, 26                ; as high as dtl_layout keeps free
    mov  eax, [%$cr+12]
    mov  [%$rc+12], eax
    sub  eax, ecx
    mov  [%$rc+4], eax
    mov  eax, [%$cr+8]
    mov  [%$rc+8], eax
    mov  dword [%$rc], 0
    inv  fill, rbx, &%$rc, dword [c_bg]
    sc   ecx, 20
    mov  [%$rc], ecx
    inv  dtext, rbx, &g_dnote, &%$rc, DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX|DT_END_ELLIPSIS, dword [c_accent], [f_small]
.copy:
    api  BitBlt, [%$ps+PAINTSTRUCT.hdc], 0, 0, dword [%$cr+8], dword [%$cr+12], rbx, 0, 0, SRCCOPY
    api  SelectObject, rbx, [%$old]
    api  DeleteObject, [%$bmp]
    api  DeleteDC, rbx
    api  EndPaint, [g_dtl], &%$ps
endproc

section .rdata
align 8
dt_memlines:                    ; label, offset in SPI
    dqstr "Private in RAM"
    dq SPI.wspriv
    dqstr "Working set"
    dq SPI.wset
    dqstr "Peak working set"
    dq SPI.peakws
    dqstr "Private commit"
    dq SPI.commit
    dqstr "Peak commit"
    dq SPI.peakcommit
    dqstr "Address space"
    dq SPI.vsize
    dqstr "Paged pool"
    dq SPI.pagedpool
    dqstr "Non-paged pool"
    dq SPI.npagedpool
    dq 0

proc dtl_gfx                    ; rcx = hdc: g_gfx for it
    mov  qword [g_gfx], 0
    api  GdipCreateFromHDC, rcx, &g_gfx
    api  GdipSetSmoothingMode, [g_gfx], 4
endproc

proc dtl_state                  ; rax = text
    lstr rax, "Ended"
    cmp  dword [g_dgone], 0
    jne  %$ret
    mov  ecx, [g_dpr+PR.flags]
    lstr rax, "Not responding"
    test ecx, PF_HUNG
    jnz  %$ret
    lstr rax, "Suspended"
    test ecx, PF_SUSPENDED
    jnz  %$ret
    lstr rax, "Running in efficiency mode"
    test ecx, PF_ECO
    jnz  %$ret
    lstr rax, "Running"
endproc

proc dtl_priority               ; rax = text
    mov  eax, [g_dclass]
    lea  rcx, [prio_classes]
    lea  rdx, [prio_names]
    xor  r8d, r8d
.next:
    cmp  [rcx+r8*4], eax
    je   .found
    inc  r8d
    cmp  r8d, 6
    jb   .next
    lstr rax, "Not available"
    jmp  %$ret
.found:
    mov  rax, [rdx+r8*8]
endproc

proc dtl_affinity               ; rcx = buf
    mov  rbx, rcx
    mov  rax, [g_daff]
    test rax, rax
    jz   .unknown
    xor  esi, esi
    xor  edi, edi
    mov  rdx, [g_dsys]
    mov  ecx, 64
.bit:
    shr  rax, 1
    adc  esi, 0
    shr  rdx, 1
    adc  edi, 0
    dec  ecx
    jnz  .bit
    api  wsprintfW, rbx, "May use %u of %u", esi, edi
    jmp  %$ret
.unknown:
    inv  str_copy, rbx, "Not available", 40
endproc

; ----------------------------------------------------------- commands ----

proc dtl_enabled                ; ecx = command  ->  eax
    mov  eax, 1
    cmp  ecx, ID_PROPS
    jne  .alive
    cmp  word [g_dpr+PR.path], 0
    jne  %$ret
    xor  eax, eax
    jmp  %$ret
.alive:
    cmp  dword [g_dgone], 0
    je   %$ret
    xor  eax, eax
endproc

proc dtl_command                ; ecx = one of the buttons
    mov  ebx, ecx
    inv  dtl_enabled, ebx
    test eax, eax
    jz   %$ret
    ; the actions share g_target with the main window: one question at a time
    api  IsWindowEnabled, [g_hwnd]
    test eax, eax
    jz   %$ret
    cmp  ebx, ID_PROPS
    je   .props
    inv  dtl_find
    test rax, rax
    jz   %$ret
    inv  mcopy, &g_target, rax, PR.size
    cmp  ebx, ID_GOTOPROC
    je   .goto
    mov  rax, [g_dtl]
    mov  [g_owner], rax
    api  EnableWindow, [g_hwnd], 0
    on   ebx, ID_ENDTASK, .end
    on   ebx, ID_EFFICIENCY, .eco
    xor  ecx, ecx
    test dword [g_target+PR.flags], PF_SUSPENDED
    jnz  .suspend
    inc  ecx
.suspend:
    inv  act_suspend, ecx
    jmp  .done
.end:
    inv  act_end_task
    jmp  .done
.eco:
    inv  act_efficiency
.done:
    api  EnableWindow, [g_hwnd], 1
    mov  rax, [g_hwnd]
    mov  [g_owner], rax
    jmp  %$ret
.props:
    inv  open_properties, &g_dpr+PR.path
    jmp  %$ret
.goto:
    inv  on_command, ID_TRAYSHOW ; bring the main window up
    inv  goto_process, [g_target+PR.pid]
endproc

; -------------------------------------------------------------- window ----

proc dtl_hit                    ; ecx = x, edx = y  ->  eax = DH_ code or 0
    mov  esi, ecx
    mov  edi, edx
    sc   ecx, 66
    cmp  edi, ecx
    jl   .none
    sc   ecx, 94
    cmp  edi, ecx
    jge  .tabs
    lea  rdx, [g_dbtnx]
    mov  ebx, DH_BUTTON
    mov  ecx, DT_BUTTONS
    jmp  .next
.tabs:
    sc   ecx, 102
    cmp  edi, ecx
    jl   .none
    sc   ecx, 132
    cmp  edi, ecx
    jge  .none
    lea  rdx, [g_dtabx]
    mov  ebx, DH_TAB
    mov  ecx, DT_COUNT
.next:
    mov  eax, ebx
    cmp  esi, [rdx]
    jl   .skip
    cmp  esi, [rdx+4]
    jl   %$ret
.skip:
    add  rdx, 8
    inc  ebx
    dec  ecx
    jnz  .next
.none:
    xor  eax, eax
endproc

proc dtl_layout
    local %$rc, 16
    api  GetClientRect, [g_dtl], &%$rc
    lea  rbx, [dpages]
    mov  esi, 3
    sc   edi, 133
    mov  r12d, [%$rc+12]
    sub  r12d, edi
    cmp  word [g_dnote], 0
    je   .height
    sc   ecx, 26
    sub  r12d, ecx
.height:
    test r12d, r12d
    jns  .next
    xor  r12d, r12d
.next:
    api  MoveWindow, [rbx+PG.hList], 0, edi, dword [%$rc+8], r12d, 1
    add  rbx, PG.size
    dec  esi
    jnz  .next
    api  InvalidateRect, [g_dtl], 0, 0
endproc

proc dtl_theme                  ; the colours have changed
    cmp  qword [g_dtl], 0
    je   %$ret
    inv  theme_window, [g_dtl]
    lea  rbx, [dpages]
    mov  esi, 3
.next:
    inv  list_theme, rbx
    add  rbx, PG.size
    dec  esi
    jnz  .next
    api  RedrawWindow, [g_dtl], 0, 0, RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN|RDW_FRAME
endproc

; Messages of this window, before the main window's keys see them.
; rcx = MSG* { window, message, wParam, ... }  ->  eax = 1 when it is dealt with
proc dtl_message
    mov  rbx, rcx
    cmp  qword [g_dtl], 0
    je   .no
    api  GetAncestor, [rbx], 2 ; GA_ROOT
    cmp  rax, [g_dtl]
    jne  .no
    cmp  dword [rbx+8], WM_KEYDOWN
    jne  .dialog
    cmp  qword [rbx+16], VK_F5
    je   .refresh
    cmp  qword [rbx+16], VK_TAB
    jne  .dialog
    api  GetKeyState, VK_CONTROL
    test ax, ax
    jns  .dialog
    api  GetKeyState, VK_SHIFT
    mov  ecx, [g_dtab]
    test ax, ax
    js   .back
    inc  ecx
    cmp  ecx, DT_COUNT
    jb   .tab
    xor  ecx, ecx
    jmp  .tab
.back:
    dec  ecx
    jns  .tab
    mov  ecx, DT_COUNT-1
.tab:
    inv  dtl_settab, ecx
    jmp  .yes
.refresh:
    inv  timer_tick
    inv  dtl_settab, dword [g_dtab]
    jmp  .yes
.dialog:
    api  IsDialogMessageW, [g_dtl], rbx
    test eax, eax
    jnz  .yes
    api  TranslateMessage, rbx
    api  DispatchMessageW, rbx
.yes:
    mov  eax, 1
    jmp  %$ret
.no:
    xor  eax, eax
endproc

proc dtl_wndproc                ; rcx = hwnd, edx = msg, r8 = wp, r9 = lp
    mov  rbx, rcx
    mov  esi, edx
    mov  r12, r8
    mov  r13, r9
    inv  ui_select, UI_DETAILS
    mov  edi, eax
    inv  dtl_handle, rbx, esi, r12, r13
    mov  rbx, rax
    inv  ui_select, edi
    mov  rax, rbx
endproc

proc dtl_handle
    local %$tme, 24
    mov  rbx, rcx
    mov  esi, edx
    mov  r12, r8
    mov  r13, r9
    on   esi, WM_CREATE, .create
    on   esi, WM_SIZE, .size
    on   esi, WM_PAINT, .paint
    on   esi, WM_ERASEBKGND, .one
    on   esi, WM_NOTIFY, .notify
    on   esi, WM_COMMAND, .command
    on   esi, WM_MOUSEMOVE, .mousemove
    on   esi, WM_MOUSELEAVE, .mouseleave
    on   esi, WM_LBUTTONDOWN, .lbutton
    on   esi, WM_GETMINMAXINFO, .minmax
    on   esi, WM_SETFOCUS, .setfocus
    on   esi, WM_DPICHANGED, .dpichanged
    on   esi, WM_DESTROY, .destroy
    cmp  esi, WM_NCDESTROY      ; the lists are gone, so nothing uses the fonts
    jne  .default
    inv  fonts_free
.default:
    api  DefWindowProcW, rbx, esi, r12, r13
    jmp  %$ret
.zero:
    xor  eax, eax
    jmp  %$ret
.one:
    mov  eax, 1
    jmp  %$ret

.create:
    mov  [g_dtl], rbx
    mov  r14d, [g_dpi]          ; the size was meant for this
    api  GetDpiForWindow, rbx
    test eax, eax
    jz   .fonts
    mov  [g_dpi], eax
.fonts:
    inv  fonts_create
    inv  theme_window, rbx
    lea  rax, [dnet_pick]
    mov  [dpages+PG.size+PG.pick], rax
    lea  rsi, [dpages]
    mov  edi, 3
.list:
    mov  [rsi+PG.parent], rbx
    inv  list_create, rsi
    add  rsi, PG.size
    dec  edi
    jnz  .list
    cmp  r14d, [g_dpi]
    je   .zero
    sc   esi, 860
    sc   edi, 580
    api  SetWindowPos, rbx, 0, 0, 0, esi, edi, SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE
    jmp  .zero
.dpichanged:                    ; wp = new dpi, lp = where Windows wants the window
    mov  r14d, [g_dpi]
    movzx eax, r12w
    mov  [g_dpi], eax
    inv  fonts_create
    lea  rsi, [dpages]
    mov  edi, 3
.rescale:
    inv  list_rescale, rsi, r14d, dword [g_dpi]
    add  rsi, PG.size
    dec  edi
    jnz  .rescale
    mov  r14d, [r13+8]
    sub  r14d, [r13]
    mov  r15d, [r13+12]
    sub  r15d, [r13+4]
    api  SetWindowPos, rbx, 0, dword [r13], dword [r13+4], r14d, r15d, SWP_NOZORDER|SWP_NOACTIVATE
    inv  dtl_layout
    jmp  .zero
.size:
    cmp  r12d, SIZE_MINIMIZED
    je   .zero
    inv  dtl_layout
    jmp  .zero
.paint:
    inv  dtl_paint
    jmp  .zero
.minmax:
    sc   ecx, 640
    mov  [r13+MINMAXINFO.ptMinTrackSize], ecx
    sc   ecx, 480
    mov  [r13+MINMAXINFO.ptMinTrackSize+4], ecx
    jmp  .zero
.notify:
    mov  rax, [r13+NMHDR.hwndFrom]
    lea  rcx, [dpages]
    mov  edx, 3
.which:
    cmp  [rcx+PG.hList], rax
    je   .thislist
    add  rcx, PG.size
    dec  edx
    jnz  .which
    jmp  .default
.thislist:
    inv  list_notify, rcx, r13
    jmp  %$ret
.command:                       ; Esc comes through IsDialogMessage
    movzx eax, r12w
    cmp  eax, IDCANCEL
    jne  .zero
    api  DestroyWindow, rbx
    jmp  .zero
.setfocus:
    mov  eax, [g_dtab]
    sub  eax, DT_LISTS
    jb   .zero
    imul eax, eax, PG.size
    lea  rcx, [dpages]
    mov  rcx, [rcx+rax+PG.hList]
    api  SetFocus, rcx
    jmp  .zero

.mousemove:
    cmp  dword [g_dtrack], 0
    jne  .tracked
    mov  dword [g_dtrack], 1
    mov  dword [%$tme], 24
    mov  dword [%$tme+4], TME_LEAVE
    mov  [%$tme+8], rbx
    mov  dword [%$tme+16], 0
    api  TrackMouseEvent, &%$tme
.tracked:
    movsx ecx, r13w
    mov  edx, r13d
    sar  edx, 16
    inv  dtl_hit, ecx, edx
    jmp  .hot
.mouseleave:
    mov  dword [g_dtrack], 0
    xor  eax, eax
.hot:
    cmp  eax, [g_dhot]
    je   .zero
    mov  [g_dhot], eax
    api  InvalidateRect, rbx, 0, 0
    jmp  .zero
.lbutton:
    movsx ecx, r13w
    mov  edx, r13d
    sar  edx, 16
    inv  dtl_hit, ecx, edx
    test eax, eax
    jz   .zero
    cmp  eax, DH_BUTTON
    jae  .button
    lea  ecx, [rax-DH_TAB]
    inv  dtl_settab, ecx
    jmp  .zero
.button:
    sub  eax, DH_BUTTON
    shl  eax, 4
    lea  rcx, [dt_buttons]
    mov  edi, [rcx+rax+8]
    inv  ui_select, UI_MAIN     ; this can go on to lay out the main window
    inv  dtl_command, edi
    inv  ui_select, UI_DETAILS
    jmp  .zero

.destroy:                       ; its lists go with it, but not their images
    lea  rsi, [dpages]
    mov  edi, 3
.image:
    api  SendMessageW, [rsi+PG.hList], LVM_SETIMAGELIST, LVSIL_SMALL, 0
    test rax, rax
    jz   .noimage
    api  ImageList_Destroy, rax
.noimage:
    add  rsi, PG.size
    dec  edi
    jnz  .image
    xor  eax, eax
    mov  [g_dtl], rax
    mov  [g_dhot], eax
    mov  [g_dtrack], eax
    mov  [dpages+PG.hList], rax
    mov  [dpages+PG.size+PG.hList], rax
    mov  [dpages+2*PG.size+PG.hList], rax
    jmp  .zero
endproc
