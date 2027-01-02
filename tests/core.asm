; Link the same single assembly unit as a test DLL with no startup routine.
%include "taskmgr.asm"
global fixture, check_snapshot, sort_rows, proc_group, pages, g_procrows
global str_copy, fmt_bytes, fmt_bits, fmt_count, command_to_path, group_setopen, layout_info
section .rdata
layout_info: dq PG.count, PG.nrows, PR.pid, PR.members, PR.flags, PR.mem, PR.size, PR.grp

; Build N reversed rows. Group pairs among the first K processes.
proc fixture
    mov  [pages+PG.count], rcx
    mov  [pages+PG.nrows], rcx
    lea  rsi, [g_procs]
    lea  rdi, [g_procrows]
    xor  eax, eax
.next:
    cmp  rax, rcx
    jae  %$ret
    mov  r8, rcx
    sub  r8, rax
    mov  [rsi+PR.key], r8
    mov  [rsi+PR.pid], r8
    mov  [rsi+PR.ctime], r8
    mov  [rsi+PR.mem], r8
    mov  dword [rsi+PR.cpu], 0
    mov  dword [rsi+PR.flags], 0
    cmp  r8, rdx
    ja   .unique
    dec  r8
    or   r8, 1
.unique:
    bts  r8, 63
    mov  [rsi+PR.grp], r8
    mov  [rdi+rax*8], rsi
    add  rsi, PR.size
    inc  eax
    jmp  .next
endproc

proc check_snapshot
    api  QueryPerformanceFrequency, &g_qpf
    mov  qword [g_ncpu], 1
    inv  proc_refresh
    lea  rbx, [g_procs]
    mov  rsi, [pages+PG.count]
.loop:
    test rsi, rsi
    jz   .done
    inv  proc_bypid, [rbx+PR.pid]
    cmp  rax, rbx
    jne  .bad
    add  rbx, PR.size
    dec  rsi
    jmp  .loop
.done:
    mov  rax, [pages+PG.count]
    jmp  %$ret
.bad:
    xor  eax, eax
endproc

; Exercise action guards without invoking process or service mutations.
global check_identity, service_enabled
proc check_identity
    api  GetCurrentProcessId
    inv  proc_bypid, eax
    test rax, rax
    jz   %$ret
    inv  mcopy, &g_target, rax, PR.size
    inv  target_open, 0
    test rax, rax
    jz   %$ret
    api  CloseHandle, rax
    inc  qword [g_target+PR.ctime]
    inv  target_open, 0
    test rax, rax
    jz   .rejected
    api  CloseHandle, rax
    xor  eax, eax
    jmp  %$ret
.rejected:
    api  GetLastError
    cmp  eax, ERROR_NOT_FOUND
    sete al
    movzx eax, al
endproc

proc service_enabled
    mov  dword [g_page], PAGE_SVC
    mov  dword [g_svcs+SV.state], SERVICE_RUNNING
    mov  dword [g_svcs+SV.accept], SERVICE_ACCEPT_STOP
    mov  [g_svcs+SV.start], edx
    mov  qword [g_svcs+SV.key], 1
    lea  rax, [g_svcs]
    mov  [g_svcrows], rax
    mov  qword [pages+PAGE_SVC*PG.size+PG.nrows], 1
    mov  qword [pages+PAGE_SVC*PG.size+PG.selkey], 1
    inv  cmd_enabled, ecx
endproc

; Compile a filter and test it against the first record of the fixture.
global filter_set, filter_hit, amount, g_nterms
proc filter_set                 ; rcx = text  ->  eax = terms
    mov  rdx, rcx
    inv  str_copy, &g_filter, rdx, 120
    inv  filter_compile
    mov  eax, [g_nterms]
endproc

proc amount                     ; rcx = text, edx = type  ->  rax = value or -1
    inv  parse_amount, rcx, edx
    test edx, edx
    jnz  %$ret
    mov  rax, -1
endproc

proc filter_hit                 ; one known process: 12.5% cpu, 600 MB, 40 threads
    lea  rbx, [g_procs]
    inv  mzero, rbx, PR.size
    mov  qword [rbx+PR.pid], 4321
    mov  dword [rbx+PR.cpu], 125
    mov  qword [rbx+PR.mem], 600<<20
    mov  qword [rbx+PR.io], 2<<20
    mov  dword [rbx+PR.threads], 40
    mov  dword [rbx+PR.handles], 1500
    mov  dword [rbx+PR.flags], PF_WOW|PF_SUSPENDED
    inv  str_copy, &rbx+PR.name, "My Browser.exe", 100
    inv  str_copy, &rbx+PR.user, "SYSTEM", 64
    inv  str_copy, &rbx+PR.path, `C:\\Windows\\My Browser.exe`, 300
    inv  row_matches, &pages, rbx
endproc

; Give the fixture of N processes a family: the parent of p is p/2.
global family, proc_ptree, tree_expand
proc family                     ; rcx = N
    mov  r12, rcx
    inv  fixture, r12, 0
    inv  mzero, &g_pidheads, MAXPROC*8
    mov  dword [g_nopen], 0
    lea  rbx, [g_procs]
.next:
    test r12, r12
    jz   %$ret
    mov  rax, [rbx+PR.pid]
    mov  rcx, rax
    shr  rcx, 1
    mov  [rbx+PR.ppid], rcx
    shr  eax, 2
    and  eax, MAXPROC-1
    lea  rdx, [g_pidheads]
    mov  rcx, [rdx+rax*8]
    mov  [rbx+PR.nextpid], rcx
    mov  [rdx+rax*8], rbx
    add  rbx, PR.size
    dec  r12
    jmp  .next
endproc

global tree_close, orphan
proc tree_close                 ; ecx = pid
    inv  proc_bypid, rcx
    inv  group_setopen, [rax+PR.key], 1
endproc

proc orphan                     ; ecx = pid: make it older than its parent
    inv  proc_bypid, rcx
    mov  qword [rax+PR.ctime], 0
endproc

; Timeline: a full ring, and what a service change leaves behind.
global events_fill, event_at, svc_event, g_evseq
proc events_fill                ; rcx = how many
    mov  r12, rcx
    mov  qword [g_evseq], 0
.next:
    test r12, r12
    jz   .done
    inv  ev_add, EV_CPU, "x", 7, 0
    dec  r12
    jmp  .next
.done:
    inv  ev_refresh
    mov  rax, [pages+PAGE_LOG*PG.size+PG.count]
endproc

proc event_at                   ; ecx = slot  ->  rax = kind << 32 | key
    imul ecx, ecx, EV.size
    lea  rdx, [g_events]
    mov  eax, [rdx+rcx+EV.kind]
    shl  rax, 32
    or   rax, [rdx+rcx+EV.key]
endproc

proc svc_event                  ; ecx = state before, edx = state now
    mov  esi, ecx
    lea  rbx, [g_svcs]
    mov  [rbx+SV.state], edx
    mov  dword [rbx+SV.pid], 0
    lea  rax, [s_empty]
    mov  [rbx+SV.name], rax
    mov  [rbx+SV.display], rax
    mov  qword [g_evseq], 0
    inv  svc_changed, rbx, esi
    mov  rax, [g_evseq]
endproc

; ------------------------------------------------- after the audit ----
; What the checks below read and write directly.
global offsets, dnet_pick, g_dgone, g_dpr, g_procs, g_page, g_nowtick, g_ncpu
global tree_collect, g_tree, g_treetime, g_target, row_matches, num_test
global g_snap, g_threads, g_nthread, g_dttick, dth_refresh
global ev_scan, g_evlast, g_events, g_disktotal, g_diskhot, g_disksince
global ui_select, g_dpi, g_uidpi, g_uictx, f_ui, g_uifonts
section .rdata
offsets: dq PR.ppid, PR.ctime, PR.memtick, PR.cpu, PR.path, NC.pid, NC.ctime
         dq SPI.pid, SPI.created, SPI.threads, SPI.thr, TH.cpu, TH.size, EV.detail, EV.size

; Key by which a process is grouped.   rcx = pid, rdx = creation time
global groupkey
proc groupkey
    lea  rbx, [g_target]
    mov  [rbx+PR.pid], rcx
    mov  [rbx+PR.ctime], rdx
    shl  rdx, 32
    or   rdx, rcx
    mov  [rbx+PR.key], rdx
    inv  str_copy, &rbx+PR.name, "helper.exe", 100
    inv  proc_groupkey, rbx
    mov  rax, [rbx+PR.grp]
endproc

; Asks about a service without changing it.   rcx = service handle  ->  eax = error
global startable
proc startable
    mov  rbx, rcx
    api  GetProcessHeap
    mov  [g_heap], rax
    inv  svc_startable, rbx
endproc

; One look by the timeline.   rcx = tick, rdx = memory, r8d = cpu, r9d = disk
; rax = number of events so far
global look
proc look
    mov  [g_nowtick], rcx
    mov  [g_procs+PR.mem], rdx
    mov  [g_procs+PR.cpu], r8d
    mov  [g_disktotal], r9d
    mov  dword [g_page], PAGE_SVC ; keeps it from asking for the real services
    inv  ev_scan
    mov  rax, [g_evseq]
endproc

; ------------------------------------------------- notes and graphics ----
global str_fit, page_note, pg_info, g_heap, g_groupleft, g_ghostleft, g_ghosttick, g_nghost, g_startskip
global g_pileft, g_netleft, g_npi, g_ncores, proc_gone, group_find, g_nopen, set_tree, g_sorted
global gpu_start, gpu_stop, gpu_info, g_nga, g_gpustate, g_gpuquit, g_gpuleft, g_gputhread, g_gpuq, g_gpubuf
global g_pdhlib, g_ga, cz_open, cz_close, cz_add, cz_coll, cz_arr, cz_fact, imp_thread
extern __imp_CreateThread
section .rdata
align 8
pg_info:    dq PG.size, PG.count, PG.left, MAXGROUP, MAXOPEN, MAXGHOST, MAXEV
gpu_info:   dq GA.size, GA.kmt, GA.luid, MAXGPU
imp_thread: dq __imp_CreateThread

; Read the memory counters once, as gpu_sample does.   eax = items
global gpu_read
proc gpu_read
    inv  [p_pdhcoll], [g_gpuq]
    inv  gpu_array, [g_gpuded], PDH_LARGE
endproc
