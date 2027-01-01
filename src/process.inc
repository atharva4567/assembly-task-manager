; ============================================================================
;  process.inc - process table, columns and process actions
; ----------------------------------------------------------------------------
;  One NtQuerySystemInformation call per tick supplies every number shown, so
;  no process has to be opened just to be measured.  Details that do need a
;  handle (user, path, icon, description, command line) are looked up once per
;  process, a few at a time on an idle timer.
; ============================================================================

struc SPI                       ; SYSTEM_PROCESS_INFORMATION, x64
    .next     resd 1
    .threads  resd 1
    .wspriv   resq 1
    .faults   resd 1
    .thrpeak  resd 1
    .cycles   resq 1
    .created  resq 1
    .utime    resq 1
    .ktime    resq 1
    .namelen  resw 1
    .namemax  resw 1
              resd 1
    .name     resq 1
    .baseprio resd 1
              resd 1
    .pid      resq 1
    .ppid     resq 1
    .handles  resd 1
    .session  resd 1
              resb 0x78-0x68
    .vsize    resq 1            ; 0x78
    .pgfaults resd 1            ; 0x80
              resd 1
    .peakws   resq 1            ; 0x88
    .wset     resq 1            ; 0x90
              resq 1
    .pagedpool resq 1           ; 0xA0
              resq 1
    .npagedpool resq 1          ; 0xB0
              resq 1
    .peakcommit resq 1          ; 0xC0
    .commit   resq 1            ; 0xC8, private bytes
              resb 0xE8-0xD0
    .rbytes   resq 1            ; 0xE8
    .wbytes   resq 1
    .obytes   resq 1
    .thr      resb 0            ; 0x100: SYSTEM_THREAD_INFORMATION[]
endstruc
STI_SIZE   equ 0x50
STI_STATE  equ 0x44
STI_WAIT   equ 0x48

struc PR
    .key      resq 1
    .icon     resd 1
    .flags    resd 1
    .pid      resq 1
    .ppid     resq 1
    .ctime    resq 1
    .ptime    resq 1            ; kernel+user time at the previous sample
    .pio      resq 1            ; bytes transferred at the previous sample
    .mem      resq 1            ; private working set
    .io       resq 1            ; bytes per second
    .cpu      resd 1            ; tenths of a percent
    .threads  resd 1
    .handles  resd 1
    .session  resd 1
    .prio     resd 1
    .gen      resd 1
    .grp      resq 1            ; same for every process of one program file
    .gidx     resd 1            ; group number within the current list
    .members  resd 1            ; on a group row: processes in it
    .name     resw 100
    .user     resw 64
    .desc     resw 100
    .cmd      resw 320
    .path     resw 300
    .nextpid  resq 1            ; collision chain rebuilt during compaction
    .born     resq 1            ; tick it was first seen, 0 = before we started
    .died     resq 1            ; tick it was found missing
    .tparent  resq 1            ; links of the tree view, valid until the next refresh
    .tchild   resq 1
    .tlast    resq 1
    .tsib     resq 1
    .depth    resd 1
    .gpu      resd 1            ; tenths of a percent, busiest engine
    .utime    resq 1            ; raw counters for the details window
    .ktime    resq 1
    .rbytes   resq 1
    .wbytes   resq 1
    .commit   resq 1
    .peakws   resq 1
    .faults   resd 1
              resd 1
    .hotsince resq 1            ; tick since which it is busy, 0 = is not
    .membase  resq 1            ; memory at the start of the window, -1 = none yet
    .memtick  resq 1
    .memlast  resq 1            ; memory at the previous look
    .size:
endstruc

PF_RESOLVED  equ 1
PF_SUSPENDED equ 2
PF_HUNG      equ 4
PF_WOW       equ 8
PF_ECO       equ 16
PF_GROUP     equ 32             ; not a process but the total of several
PF_OPEN      equ 64             ; a group whose processes are listed below it
PF_CHILD     equ 128            ; listed below its group
PF_SHOWN     equ 256            ; passed the filter
PF_GONE      equ 512            ; has ended, listed for a moment longer
PF_HOT       equ 1024           ; busy for a while
PF_GROW      equ 2048           ; memory is growing fast
PF_WASHUNG   equ 4096           ; did not respond at the last look
PF_STARTED   equ 8192           ; not in the timeline yet
PF_X64       equ 16384          ; known to be 64-bit; neither this nor PF_WOW = unknown
PF_FOLDED    equ 65536          ; counted in a closed group, without a row
PF_TAKEN     equ 32768          ; already in g_tree, while that is being filled

WAIT_TIMEOUT equ 258

MAXPROC   equ 4096
MAXSID    equ 32

section .bss
alignb 16
g_pidheads resq MAXPROC         ; power-of-two bucket count
g_procs    resb MAXPROC*PR.size
g_procrows resq MAXROWS
g_target   resb PR.size         ; copy of the process being acted upon
g_snap     resq 1
g_snapsize resd 1
g_gen      resd 1
g_lastqpc  resq 1
g_qpf      resq 1
g_unresolved resd 1
alignb 8
g_sidcache resb MAXSID*(72+128) ; SID followed by the account name
g_sidcount resd 1
g_tree     resq MAXPROC             ; pids collected for "end process tree"
g_treetime resq MAXPROC

; ------------------------------------------------------------- sampling ----

proc proc_refresh
    local %$len, 8
    local %$now, 8
    cmp  qword [g_snap], 0
    jne  .query
    mov  dword [g_snapsize], 0x100000
.alloc:
    api  VirtualAlloc, 0, dword [g_snapsize], MEM_COMMIT|MEM_RESERVE, PAGE_READWRITE
    mov  [g_snap], rax
    test rax, rax
    jz   %$ret
.query:
    api  NtQuerySystemInformation, 5, [g_snap], dword [g_snapsize], &%$len
    cmp  eax, STATUS_INFO_LENGTH_MISMATCH
    jne  .got
    api  VirtualFree, [g_snap], 0, MEM_RELEASE
    shl  dword [g_snapsize], 1
    jmp  .alloc
.got:
    test eax, eax
    js   %$ret

    ; Time since the last sample in 100 ns units.  Kernel cpu accounting is only
    ; as fine as the clock tick, so a refresh right after another one (an action
    ; just ran) keeps the rates it has instead of computing noise.
    api  QueryPerformanceCounter, &%$now
    xor  r15d, r15d             ; hold the rates?
    xor  r12d, r12d
    mov  rax, [%$now]
    mov  rcx, [g_lastqpc]
    test rcx, rcx
    jz   .stamp
    sub  rax, rcx
    mov  ecx, 10000000
    mul  rcx
    div  qword [g_qpf]
    mov  r12, rax
    cmp  r12, 2000000           ; 200 ms
    jae  .stamp
    mov  r15d, 1
    jmp  .stamped
.stamp:
    mov  rax, [%$now]
    mov  [g_lastqpc], rax
.stamped:
    inc  dword [g_gen]
    api  GetTickCount64
    mov  [g_nowtick], rax

    mov  qword [pages+PG.left], 0
    mov  rsi, [g_snap]
.process:
    mov  rax, [rsi+SPI.pid]
    test rax, rax
    jz   .next                  ; the idle process is not a real process
    ; The previous snapshot stays indexed until the sweep. Check the full
    ; creation time as well so a recycled PID starts with fresh counters.
    inv  proc_bypid, rax
    mov  rdi, rax
    test rax, rax
    jz   .new
    mov  rdx, [rsi+SPI.created]
    cmp  [rdi+PR.ctime], rdx
    je   .update
.new:
    mov  rax, [pages+PG.count]
    cmp  rax, MAXPROC
    jb   .room
    inc  qword [pages+PG.left]
    jmp  .next
.room:
    imul rax, PR.size
    lea  rdi, [g_procs]
    add  rdi, rax
    inc  qword [pages+PG.count]
    inv  mzero, rdi, PR.size
    mov  rax, [rsi+SPI.pid]
    mov  [rdi+PR.pid], rax
    mov  rdx, [rsi+SPI.created]
    mov  [rdi+PR.ctime], rdx
    shl  rdx, 32
    or   rax, rdx
    mov  [rdi+PR.key], rax
    mov  rax, [rsi+SPI.ppid]
    mov  [rdi+PR.ppid], rax
    mov  eax, [rsi+SPI.session]
    mov  [rdi+PR.session], eax
    mov  eax, [g_deficon]
    mov  [rdi+PR.icon], eax
    mov  rax, [rsi+SPI.utime]
    add  rax, [rsi+SPI.ktime]
    mov  [rdi+PR.ptime], rax
    mov  rax, [rsi+SPI.rbytes]
    add  rax, [rsi+SPI.wbytes]
    mov  [rdi+PR.pio], rax
    mov  dword [g_unresolved], 1
    cmp  dword [g_gen], 1       ; everything is new the first time
    je   .named
    mov  rax, [g_nowtick]
    mov  [rdi+PR.born], rax
    or   dword [rdi+PR.flags], PF_STARTED
.named:
    movzx ecx, word [rsi+SPI.namelen]
    shr  ecx, 1
    cmp  ecx, 98
    jbe  .namefits
    mov  ecx, 98
.namefits:
    push rsi
    push rdi
    mov  rsi, [rsi+SPI.name]
    add  rdi, PR.name
    rep  movsw
    pop  rdi
    pop  rsi
    cmp  word [rsi+SPI.namelen], 98*2
    jbe  .whole
    mov  word [rdi+PR.name+97*2], 0x2026
.whole:
    inv  proc_groupkey, rdi

.update:
    mov  eax, [g_gen]
    mov  [rdi+PR.gen], eax
    mov  eax, [rsi+SPI.threads]
    mov  [rdi+PR.threads], eax
    mov  eax, [rsi+SPI.handles]
    mov  [rdi+PR.handles], eax
    mov  eax, [rsi+SPI.baseprio]
    mov  [rdi+PR.prio], eax
    mov  rax, [rsi+SPI.wspriv]
    mov  [rdi+PR.mem], rax
    mov  rax, [rsi+SPI.utime]
    mov  [rdi+PR.utime], rax
    mov  rax, [rsi+SPI.ktime]
    mov  [rdi+PR.ktime], rax
    mov  rax, [rsi+SPI.rbytes]
    mov  [rdi+PR.rbytes], rax
    mov  rax, [rsi+SPI.wbytes]
    mov  [rdi+PR.wbytes], rax
    mov  rax, [rsi+SPI.commit]
    mov  [rdi+PR.commit], rax
    mov  rax, [rsi+SPI.peakws]
    mov  [rdi+PR.peakws], rax
    mov  eax, [rsi+SPI.pgfaults]
    mov  [rdi+PR.faults], eax
    test r15d, r15d
    jnz  .suspended

    ; cpu share in tenths of a percent of all processors
    mov  rax, [rsi+SPI.utime]
    add  rax, [rsi+SPI.ktime]
    mov  rcx, rax
    sub  rax, [rdi+PR.ptime]
    mov  [rdi+PR.ptime], rcx
    mov  dword [rdi+PR.cpu], 0
    mov  r8, r12
    imul r8, [g_ncpu]
    test r8, r8
    jz   .io
    test rax, rax
    js   .io
    imul rax, 1000
    mov  rcx, r8
    shr  rcx, 1
    add  rax, rcx               ; round to nearest
    xor  edx, edx
    div  r8
    mov  ecx, 1000
    cmp  rax, rcx
    cmova rax, rcx
    mov  [rdi+PR.cpu], eax
.io:
    mov  rax, [rsi+SPI.rbytes]
    add  rax, [rsi+SPI.wbytes]
    mov  rcx, rax
    sub  rax, [rdi+PR.pio]
    mov  [rdi+PR.pio], rcx
    mov  qword [rdi+PR.io], 0
    test r12, r12
    jz   .suspended
    test rax, rax
    js   .suspended
    mov  ecx, 10000000
    mul  rcx
    cmp  rdx, r12               ; would overflow the division
    jae  .suspended
    div  r12
    mov  [rdi+PR.io], rax

.suspended:                     ; every thread waiting with reason "Suspended"
    and  dword [rdi+PR.flags], ~(PF_SUSPENDED|PF_HUNG)
    mov  ecx, [rsi+SPI.threads]
    test ecx, ecx
    jz   .next
    lea  rdx, [rsi+SPI.thr]
.thread:
    cmp  dword [rdx+STI_STATE], 5
    jne  .next
    cmp  dword [rdx+STI_WAIT], 5
    jne  .next
    add  rdx, STI_SIZE
    dec  ecx
    jnz  .thread
    or   dword [rdi+PR.flags], PF_SUSPENDED

.next:
    mov  eax, [rsi+SPI.next]
    add  rsi, rax
    test eax, eax
    jnz  .process

    ; drop processes that are gone: move the last record into the hole
    inv  ghosts_expire
    inv  mzero, &g_pidheads, MAXPROC*8
    lea  rbx, [g_procs]
    xor  r13d, r13d
.sweep:
    mov  rax, [pages+PG.count]
    cmp  r13, rax
    jae  %$ret
    mov  ecx, [g_gen]
    cmp  [rbx+PR.gen], ecx
    je   .alive
    inv  proc_gone, rbx
    mov  rax, [pages+PG.count]
    dec  rax
    mov  [pages+PG.count], rax
    cmp  r13, rax
    je   %$ret
    imul rax, rax, PR.size
    lea  rdx, [g_procs]
    add  rdx, rax
    inv  mcopy, rbx, rdx, PR.size
    jmp  .sweep
.alive:
    mov  eax, [rbx+PR.pid]
    shr  eax, 2
    and  eax, MAXPROC-1
    lea  rdx, [g_pidheads]
    mov  rcx, [rdx+rax*8]
    mov  [rbx+PR.nextpid], rcx
    mov  [rdx+rax*8], rbx
    add  rbx, PR.size
    inc  r13
    jmp  .sweep
endproc

proc proc_bypid                 ; rcx = pid  ->  rax = PR* or 0
    mov  eax, ecx
    shr  eax, 2
    and  eax, MAXPROC-1
    lea  rdx, [g_pidheads]
    mov  rax, [rdx+rax*8]
.next:
    test rax, rax
    jz   %$ret
    cmp  [rax+PR.pid], rcx
    je   %$ret
    mov  rax, [rax+PR.nextpid]
    jmp  .next
endproc

; -------------------------------------------------------------- groups ----
;
;  Processes that run the same program file are folded into one row.  Its record
;  is an ordinary PR with PF_GROUP set, holding the totals, so columns, sorting
;  and heat treat it like any process.

MAXGROUP  equ 512               ; groups of two or more
MAXOPEN   equ MAXPROC            ; enough to open or close every row there is

section .bss
alignb 16
g_groups   resb MAXGROUP*PR.size
g_sorted   resq MAXROWS         ; the processes in display order
GROUP_SLOTS equ MAXPROC*2       ; <= 50% full even with all unique paths
g_slots    resd GROUP_SLOTS     ; group index + 1, zero means unused
g_gmain    resq MAXROWS
g_grec     resq MAXROWS
g_gcount   resd MAXROWS
g_open     resq MAXOPEN         ; keys of the expanded groups
g_nopen    resd 1

; Two programs can share a name, so the full path decides.  This query needs no
; access to the process and works for services as well.   rcx = PR*
proc proc_groupkey
    local %$q, 24               ; SYSTEM_PROCESS_ID_INFORMATION
    local %$buf, 1040
    mov  rbx, rcx
    mov  rax, [rbx+PR.pid]
    mov  [%$q], rax
    mov  qword [%$q+8], 1024<<16 ; UNICODE_STRING: length 0, room for 1024 bytes
    lea  rax, [%$buf]
    mov  [%$q+16], rax
    api  NtQuerySystemInformation, 88, &%$q, 24, 0
    test eax, eax
    js   .name
    movzx ecx, word [%$q+8]
    shr  ecx, 1
    jz   .name
    mov  word [%$buf+rcx*2], 0
    jmp  .hash
.name:                          ; no file to go by: stay alone.  Two programs can share
    mov  rax, [rbx+PR.key]      ; a name, and a group can be ended as a whole
    jmp  .store
.hash:
    api  CharLowerW, &%$buf
    inv  str_hash, &%$buf, 0
.store:
    bts  rax, 63                ; never equal to the key of a process
    mov  [rbx+PR.grp], rax
endproc

proc group_find                 ; rcx = key  ->  eax = index in g_open or -1
    lea  rdx, [g_open]
    xor  eax, eax
.next:
    cmp  eax, [g_nopen]
    jae  .none
    cmp  [rdx+rax*8], rcx
    je   %$ret
    inc  eax
    jmp  .next
.none:
    mov  eax, -1
endproc

proc group_setopen              ; rcx = key, edx = 1 open, 0 closed
    mov  rbx, rcx
    mov  esi, edx
    inv  group_find, rbx
    lea  rdx, [g_open]
    test esi, esi
    jz   .close
    test eax, eax
    jns  %$ret
    mov  eax, [g_nopen]
    cmp  eax, MAXOPEN
    jb   .room
    mov  [rdx], rbx             ; full: forget one, most are long gone
    jmp  %$ret
.room:
    mov  [rdx+rax*8], rbx
    inc  dword [g_nopen]
    jmp  %$ret
.close:
    test eax, eax
    js   %$ret
    dec  dword [g_nopen]
    mov  ecx, [g_nopen]
    mov  rcx, [rdx+rcx*8]
    mov  [rdx+rax*8], rcx
endproc

; PG.expand: rcx = item, edx = 1 open, 0 close, -1 flip, -2 double click
; eax = 1 if handled
proc proc_expand
    cmp  dword [set_tree], 0
    je   .groups
    inv  tree_expand, rcx, edx
    jmp  %$ret
.groups:
    mov  rbx, [rcx+PR.grp]
    mov  esi, edx
    test dword [rcx+PR.flags], PF_GROUP
    jnz  .group
    test esi, esi               ; closing from inside goes to the group row
    jnz  .no
    test dword [rcx+PR.flags], PF_CHILD
    jz   .no
    mov  [pages+PG.selkey], rbx
    inv  list_findkey, &pages, rbx
    inv  list_select, &pages, eax, 1
    jmp  .yes
.group:
    test esi, esi
    jns  .known
    inv  group_find, rbx
    mov  esi, eax
    shr  esi, 31                ; not in the list: open it
.known:
    test esi, esi
    jnz  .set
    inv  page_selected, &pages  ; a selection about to disappear moves up
    test rax, rax
    jz   .set
    test dword [rax+PR.flags], PF_CHILD
    jz   .set
    cmp  [rax+PR.grp], rbx
    jne  .set
    mov  [pages+PG.selkey], rbx
.set:
    inv  group_setopen, rbx, esi
    inv  list_rebuild, &pages
    inv  invalidate_header
.yes:
    mov  eax, 1
    jmp  %$ret
.no:
    xor  eax, eax
endproc

proc proc_tree                  ; PG.tree: rcx = item  ->  eax = TREE_ flags | depth<<8
    cmp  dword [set_tree], 0
    je   .groups
    inv  tree_flags, rcx
    jmp  %$ret
.groups:
    mov  edx, [rcx+PR.flags]
    xor  eax, eax
    test edx, PF_CHILD
    jz   .notchild
    mov  eax, 1<<8
.notchild:
    test edx, PF_GROUP
    jz   %$ret
    mov  eax, TREE_GROUP
    test edx, PF_OPEN
    jz   %$ret
    mov  eax, TREE_GROUP|TREE_OPEN
endproc

; PG.group: replace the sorted processes in the rows of the page by groups and
; single processes, and list the members of open groups below them.  Only what
; passed the filter is here, so a group counts and acts on just that.
proc proc_group                 ; rcx = page
    local %$ngroup, 8
    local %$nsorted, 8
    mov  rbx, rcx
    lea  rdi, [g_procs]
    mov  rcx, [rbx+PG.count]
.clear:
    test rcx, rcx
    jz   .cleared
    and  dword [rdi+PR.flags], ~(PF_SHOWN|PF_CHILD|PF_FOLDED)
    add  rdi, PR.size
    dec  rcx
    jmp  .clear
.cleared:

    ; 1. number the groups, count their members and find the oldest one
    mov  rsi, [rbx+PG.rows]
    mov  r12, [rbx+PG.nrows]
    mov  [%$nsorted], r12
    inv  mzero, &g_slots, GROUP_SLOTS*4
    lea  r8, [g_slots]
    lea  r9, [g_gcount]
    lea  r10, [g_gmain]
    lea  r11, [g_sorted]
    xor  r13d, r13d
    xor  r14d, r14d
.row:
    cmp  r13, r12
    jae  .numbered
    mov  rdi, [rsi+r13*8]
    mov  [r11+r13*8], rdi
    inc  r13
    or   dword [rdi+PR.flags], PF_SHOWN
    mov  dword [rdi+PR.gidx], -1
    test dword [rdi+PR.flags], PF_GONE
    jnz  .row                   ; does not count as a member
    mov  rax, [rdi+PR.grp]
    mov  rcx, rax
    shr  rcx, 32
    xor  ecx, eax
.find:
    and  ecx, GROUP_SLOTS-1
    mov  edx, [r8+rcx*4]
    test edx, edx
    jz   .newgroup
    dec  edx
    mov  r15, [r10+rdx*8]
    cmp  [r15+PR.grp], rax
    je   .member
    inc  ecx
    jmp  .find
.newgroup:
    mov  edx, r14d
    lea  eax, [rdx+1]
    mov  [r8+rcx*4], eax
    mov  dword [r9+rdx*4], 0
    mov  [r10+rdx*8], rdi
    inc  r14d
.member:
    mov  [rdi+PR.gidx], edx
    inc  dword [r9+rdx*4]
    mov  rax, [r10+rdx*8]
    mov  rcx, [rdi+PR.ctime]
    cmp  rcx, [rax+PR.ctime]
    jae  .row
    mov  [r10+rdx*8], rdi
    jmp  .row
.numbered:
    mov  [%$ngroup], r14d

    ; an ended process stays with its group while that still is one
    cmp  dword [g_nghost], 0
    je   .placed
    xor  r13d, r13d
.ghost:
    cmp  r13, r12
    jae  .placed
    mov  rdi, [r11+r13*8]
    inc  r13
    test dword [rdi+PR.flags], PF_GONE
    jz   .ghost
    mov  rax, [rdi+PR.grp]
    mov  rcx, rax
    shr  rcx, 32
    xor  ecx, eax
.seek:
    and  ecx, GROUP_SLOTS-1
    mov  edx, [r8+rcx*4]
    test edx, edx
    jz   .ghost
    dec  edx
    mov  r15, [r10+rdx*8]
    cmp  [r15+PR.grp], rax
    je   .family
    inc  ecx
    jmp  .seek
.family:
    mov  [rdi+PR.gidx], edx
    jmp  .ghost
.placed:

    ; 2. a row for every group of two or more, described by its oldest process
    xor  r12d, r12d             ; group
    xor  r13d, r13d             ; group rows used
    xor  r14d, r14d             ; rows written
    mov  dword [g_groupleft], 0
.group:
    cmp  r12d, [%$ngroup]
    jae  .described
    lea  rax, [g_grec]
    mov  qword [rax+r12*8], 0
    lea  rax, [g_gcount]
    cmp  dword [rax+r12*4], 2
    jb   .nextgroup
    cmp  r13d, MAXGROUP
    jae  .toomany
    imul edi, r13d, PR.size
    lea  rax, [g_groups]
    add  rdi, rax
    inc  r13d
    lea  rax, [g_grec]
    mov  [rax+r12*8], rdi
    mov  [rsi+r14*8], rdi
    inc  r14
    lea  rax, [g_gmain]
    mov  r15, [rax+r12*8]
    inv  mcopy, rdi, r15, PR.size
    mov  rax, [rdi+PR.grp]
    mov  [rdi+PR.key], rax
    lea  rax, [g_gcount]
    mov  ecx, [rax+r12*4]
    mov  [rdi+PR.members], ecx
    mov  eax, [rdi+PR.flags]
    and  eax, PF_WOW|PF_X64
    or   eax, PF_RESOLVED|PF_GROUP|PF_SUSPENDED|PF_ECO
    mov  [rdi+PR.flags], eax
    xor  eax, eax
    mov  [rdi+PR.mem], rax
    mov  [rdi+PR.io], rax
    mov  [rdi+PR.cpu], eax
    mov  [rdi+PR.gpu], eax
    mov  [rdi+PR.threads], eax
    mov  [rdi+PR.handles], eax
    inv  group_find, [rdi+PR.grp]
    test eax, eax
    js   .nextgroup
    or   dword [rdi+PR.flags], PF_OPEN
    jmp  .nextgroup
.toomany:                       ; its processes stay single
    inc  dword [g_groupleft]
.nextgroup:
    inc  r12d
    jmp  .group
.described:

    ; 3. add up the members; everything else keeps a row of its own
    lea  r8, [g_sorted]
    lea  r9, [g_grec]
    xor  r13d, r13d
.sum:
    cmp  r13, [%$nsorted]
    jae  .summed
    mov  rdi, [r8+r13*8]
    inc  r13
    mov  eax, [rdi+PR.gidx]
    cmp  eax, -1
    je   .single
    mov  rdx, [r9+rax*8]
    test rdx, rdx
    jz   .single
    test dword [rdi+PR.flags], PF_GONE
    jnz  .sum                   ; listed below an open group, not added up
    jmp  .add
.single:
    mov  [rsi+r14*8], rdi
    inc  r14
    jmp  .sum
.add:
    test dword [rdx+PR.flags], PF_OPEN
    jnz  .listed
    or   dword [rdi+PR.flags], PF_FOLDED
.listed:
    mov  rax, [rdi+PR.mem]
    add  [rdx+PR.mem], rax
    mov  rax, [rdi+PR.io]
    add  [rdx+PR.io], rax
    mov  eax, [rdi+PR.threads]
    add  [rdx+PR.threads], eax
    mov  eax, [rdi+PR.handles]
    add  [rdx+PR.handles], eax
    mov  eax, [rdi+PR.cpu]
    add  eax, [rdx+PR.cpu]
    mov  ecx, 1000
    cmp  eax, ecx
    cmova eax, ecx
    mov  [rdx+PR.cpu], eax
    mov  eax, [rdi+PR.gpu]
    add  eax, [rdx+PR.gpu]
    cmp  eax, ecx
    cmova eax, ecx
    mov  [rdx+PR.gpu], eax
    ; suspended or efficient only if all are, not responding if any is
    mov  eax, [rdi+PR.flags]
    mov  ecx, eax
    or   eax, ~(PF_SUSPENDED|PF_ECO)
    and  [rdx+PR.flags], eax
    and  ecx, PF_HUNG|PF_HOT|PF_GROW
    or   [rdx+PR.flags], ecx
    cmp  dword [rdi+PR.session], 0 ; one service makes it a service group
    jne  .sum
    mov  dword [rdx+PR.session], 0
    jmp  .sum
.summed:
    mov  [rbx+PG.nrows], r14
    inv  sort_rows, rbx

    ; 4. put the members of open groups below them, in the same order
    mov  rsi, [rbx+PG.rows]
    lea  r8, [g_sorttmp]
    mov  r12, r14
    xor  ecx, ecx
.copy:
    cmp  rcx, r12
    jae  .copied
    mov  rax, [rsi+rcx*8]
    mov  [r8+rcx*8], rax
    inc  rcx
    jmp  .copy
.copied:
    lea  r9, [g_sorted]
    xor  r13d, r13d
    xor  r14d, r14d
.out:
    cmp  r13, r12
    jae  .done
    cmp  r14, MAXROWS
    jae  .done
    mov  rdi, [r8+r13*8]
    inc  r13
    mov  [rsi+r14*8], rdi
    inc  r14
    test dword [rdi+PR.flags], PF_OPEN
    jz   .out
    xor  ecx, ecx
.child:
    cmp  rcx, [%$nsorted]
    jae  .out
    mov  rax, [r9+rcx*8]
    inc  rcx
    mov  edx, [rax+PR.gidx]
    cmp  edx, [rdi+PR.gidx]
    jne  .child
    cmp  r14, MAXROWS
    jae  .done
    or   dword [rax+PR.flags], PF_CHILD
    mov  [rsi+r14*8], rax
    inc  r14
    jmp  .child
.done:
    mov  [rbx+PG.nrows], r14
endproc

; ------------------------------------------------- one-time details ----

; Look up details for unresolved processes for about 12 ms.
; eax = 1 while there is more to do
proc proc_resolve_some
    api  GetTickCount64
    mov  r12, rax
    lea  rbx, [g_procs]
    mov  rsi, [pages+PG.count]
.next:
    test rsi, rsi
    jz   .finished
    test dword [rbx+PR.flags], PF_RESOLVED
    jnz  .skip
    inv  proc_resolve, rbx
    api  GetTickCount64
    sub  rax, r12
    cmp  rax, 12
    jae  .more
.skip:
    add  rbx, PR.size
    dec  rsi
    jmp  .next
.finished:
    mov  dword [g_unresolved], 0
    xor  eax, eax
    jmp  %$ret
.more:
    mov  eax, 1
endproc

proc proc_resolve               ; rcx = PR*
    local %$cch, 8
    local %$h, 8
    local %$wow, 8
    mov  rbx, rcx
    or   dword [rbx+PR.flags], PF_RESOLVED
    cmp  qword [rbx+PR.pid], 4
    jne  .open
    inv  str_copy, &rbx+PR.user, "SYSTEM", 64
    inv  str_copy, &rbx+PR.desc, "Windows kernel and drivers", 100
    or   dword [rbx+PR.flags], PF_X64
    jmp  %$ret
.open:
    api  OpenProcess, PROCESS_QUERY_LIMITED_INFORMATION, 0, dword [rbx+PR.pid]
    test rax, rax
    jz   %$ret
    mov  [%$h], rax
    mov  dword [%$cch], 300
    api  QueryFullProcessImageNameW, rax, 0, &rbx+PR.path, &%$cch
    test eax, eax
    jnz  .path
    mov  word [rbx+PR.path], 0
    jmp  .user
.path:
    inv  icon_index, &rbx+PR.path
    mov  [rbx+PR.icon], eax
    inv  file_version_string, &rbx+PR.path, "FileDescription", &rbx+PR.desc, 100
.user:
    inv  token_user, [%$h], &rbx+PR.user
    mov  dword [%$wow], 0
    api  IsWow64Process, [%$h], &%$wow
    test eax, eax
    jz   .cmdline
    mov  eax, PF_X64
    mov  ecx, PF_WOW
    cmp  dword [%$wow], 0
    cmovne eax, ecx
    or   [rbx+PR.flags], eax
.cmdline:
    inv  cmdline_get, [%$h], &rbx+PR.cmd, 320
    inv  eco_query, [%$h]
    test eax, eax
    jz   .close
    or   dword [rbx+PR.flags], PF_ECO
.close:
    api  CloseHandle, [%$h]
endproc

; Command line, cut to what fits.   rcx = process handle, rdx = out, r8d = capacity
proc cmdline_get
    local %$len, 8
    mov  rsi, rcx
    mov  rdi, rdx
    mov  r12d, r8d
    mov  dword [%$len], 0
    api  NtQueryInformationProcess, rsi, 60, 0, 0, &%$len ; ProcessCommandLineInformation
    mov  r13d, [%$len]
    lea  eax, [r13-16]          ; UNICODE_STRING, then up to 64 KB of text
    cmp  eax, 0x20000
    ja   %$ret
    api  HeapAlloc, [g_heap], 0, &r13+2
    test rax, rax
    jz   %$ret
    mov  rbx, rax
    api  NtQueryInformationProcess, rsi, 60, rbx, r13d, &%$len
    test eax, eax
    js   .free
    movzx ecx, word [rbx]
    test ecx, ecx
    jz   .free
    mov  rdx, [rbx+8]
    mov  word [rdx+rcx], 0      ; not promised to be there
    inv  str_fit, rdi, rdx, r12d
.free:
    api  HeapFree, [g_heap], 0, rbx
endproc

; rcx = process handle  ->  eax = 1 when execution speed throttling is on
proc eco_query
    local %$pt, 16
    mov  dword [%$pt], 1
    mov  dword [%$pt+4], 0
    mov  dword [%$pt+8], 0
    api  GetProcessInformation, rcx, 4, &%$pt, 12
    test eax, eax
    jz   .no
    mov  eax, [%$pt+4]
    and  eax, [%$pt+8]
    and  eax, 1
    jmp  %$ret
.no:
    xor  eax, eax
endproc

; rcx = process handle, rdx = out (64 WCHARs).  Account names are cached by SID
; because LookupAccountSid can go out to a domain controller.
proc token_user
    local %$tok, 8
    local %$len, 8
    local %$cch, 8
    local %$cchdom, 8
    local %$use, 8
    local %$dom, 520
    local %$name, 520
    local %$ti, 128
    mov  rdi, rdx
    api  OpenProcessToken, rcx, TOKEN_QUERY, &%$tok
    test eax, eax
    jz   %$ret
    api  GetTokenInformation, [%$tok], 1, &%$ti, 128, &%$len
    mov  esi, eax
    api  CloseHandle, [%$tok]
    test esi, esi
    jz   %$ret
    mov  rsi, [%$ti]            ; TOKEN_USER.User.Sid
    lea  rbx, [g_sidcache]
    mov  r12d, [g_sidcount]
.cached:
    test r12d, r12d
    jz   .lookup
    api  EqualSid, rbx, rsi
    test eax, eax
    jnz  .hit
    add  rbx, 200
    dec  r12d
    jmp  .cached
.hit:
    inv  str_copy, rdi, &rbx+72, 64
    jmp  %$ret
.lookup:
    mov  dword [%$cch], 257
    mov  dword [%$cchdom], 257
    api  LookupAccountSidW, 0, rsi, &%$name, &%$cch, &%$dom, &%$cchdom, &%$use
    test eax, eax
    jnz  .named
    mov  word [rdi], 0
    jmp  %$ret
.named:
    inv  str_fit, rdi, &%$name, 64
    cmp  dword [g_sidcount], MAXSID
    jae  %$ret
    api  GetLengthSid, rsi
    cmp  eax, 72
    ja   %$ret
    inc  dword [g_sidcount]
    api  CopySid, 72, rbx, rsi
    inv  str_copy, &rbx+72, rdi, 64
endproc

; ------------------------------------------------------------- columns ----

PC_NAME   equ 0
PC_PID    equ 1
PC_STATUS equ 2
PC_CPU    equ 3
PC_MEM    equ 4
PC_IO     equ 5
PC_GPU    equ 6
PC_THR    equ 7
PC_HND    equ 8
PC_PRIO   equ 9
PC_ARCH   equ 10
PC_USER   equ 11
PC_DESC   equ 12
PC_CMD    equ 13

section .rdata
align 8
proc_cols:
    dqstr "Name"
    dd 220, 0
    dqstr "PID"
    dd 62, 1
    dqstr "Status"
    dd 104, 0
    dqstr "CPU"
    dd 72, 1
    dqstr "Memory"
    dd 92, 1
    dqstr "I/O"
    dd 108, 1
    dqstr "GPU"
    dd 66, 1
    dqstr "Threads"
    dd 66, 1
    dqstr "Handles"
    dd 70, 1
    dqstr "Priority"
    dd 94, 0
    dqstr "Platform"
    dd 70, 0
    dqstr "User name"
    dd 110, 0
    dqstr "Description"
    dd 230, 0
    dqstr "Command line"
    dd 420, 0
proc_cols_end:
PROC_COLS   equ ($-proc_cols)/COL.size
PROC_BASIC  equ 6               ; Name .. I/O; the rest is behind "Advanced"

; Apply set_advanced to the process list.
proc proc_columns
    lea  rbx, [pages]           ; PAGE_PROC is the first record
    mov  esi, PROC_COLS
    cmp  dword [set_advanced], 0
    jne  .set
    mov  esi, PROC_BASIC
.set:
    inv  list_setcols, rbx, esi
    cmp  [rbx+PG.sortcol], esi
    jb   .sorted
    mov  dword [rbx+PG.sortcol], PC_CPU ; the sort column was just hidden
    mov  dword [rbx+PG.sortdir], -1
.sorted:
    cmp  dword [set_advanced], 0
    je   .fit
    sc   eax, [proc_cols+COL.width]
    api  SendMessageW, [rbx+PG.hList], LVM_SETCOLUMNWIDTH, 0, eax
    jmp  %$ret
.fit:
    inv  proc_fit
endproc

; With the basic columns only, Name takes whatever width the others leave.
proc proc_fit
    cmp  dword [set_advanced], 0
    jne  %$ret
    lea  rbx, [pages]
    cmp  qword [rbx+PG.hList], 0
    je   %$ret
    api  GetSystemMetricsForDpi, SM_CXVSCROLL, dword [g_dpi]
    mov  esi, [g_cw]
    sub  esi, [g_navw]
    sub  esi, eax
    sc   eax, CARD_GAP+2*CARD_PAD
    sub  esi, eax
    mov  edi, 1
.col:
    api  SendMessageW, [rbx+PG.hList], LVM_GETCOLUMNWIDTH, rdi, 0
    sub  esi, eax
    inc  edi
    cmp  edi, PROC_BASIC
    jb   .col
    sc   eax, [proc_cols+COL.width]
    cmp  esi, eax
    jge  .set
    mov  esi, eax
.set:
    api  SendMessageW, [rbx+PG.hList], LVM_SETCOLUMNWIDTH, 0, esi
endproc

proc proc_text                  ; rcx = PR*, edx = col, r8 = buf
    mov  rbx, rcx
    mov  rdi, r8
    cmp  edx, PC_CMD
    ja   %$ret
    lea  rax, [.table]
    mov  edx, edx
    jmp  [rax+rdx*8]
    align 8
.table: dq .name, .pid, .status, .cpu, .mem, .io, .gpu, .thr, .hnd, .prio, .arch, .user, .desc, .cmd
.name:
    test dword [rbx+PR.flags], PF_GROUP
    jnz  .grpname
    lea  rdx, [rbx+PR.name]
    jmp  .copy
.grpname:
    api  wsprintfW, rdi, "%s (%u)", &rbx+PR.name, dword [rbx+PR.members]
    jmp  %$ret
.user:
    lea  rdx, [rbx+PR.user]
    jmp  .copy
.desc:
    lea  rdx, [rbx+PR.desc]
    jmp  .copy
.cmd:
    lea  rdx, [rbx+PR.cmd]
.copy:
    inv  str_copy, rdi, rdx, 1024
    jmp  %$ret
.pid:
    test dword [rbx+PR.flags], PF_GROUP
    jnz  %$ret
    mov  r8d, [rbx+PR.pid]
    jmp  .number
.thr:
    mov  r8d, [rbx+PR.threads]
    jmp  .number
.hnd:
    mov  r8d, [rbx+PR.handles]
.number:
    api  wsprintfW, rdi, "%u", r8d
    jmp  %$ret
.status:
    lstr rdx, "Ended"
    test dword [rbx+PR.flags], PF_GONE
    jnz  .copy
    lstr rdx, "Not responding"
    test dword [rbx+PR.flags], PF_HUNG
    jnz  .copy
    lstr rdx, "Suspended"
    test dword [rbx+PR.flags], PF_SUSPENDED
    jnz  .copy
    lstr rdx, "Efficiency"
    test dword [rbx+PR.flags], PF_ECO
    jnz  .copy
    lstr rdx, "Running"
    jmp  .copy
.gpu:
    mov  eax, [rbx+PR.gpu]
    inv  fmt_permille, rdi, eax
    jmp  %$ret
.cpu:
    mov  eax, [rbx+PR.cpu]
    inv  fmt_permille, rdi, eax
    jmp  %$ret
.mem:
    inv  fmt_mb, rdi, [rbx+PR.mem]
    jmp  %$ret
.io:
    cmp  qword [rbx+PR.io], 0
    je   .iozero
    inv  fmt_bytes, rdi, [rbx+PR.io], &s_per_s
    jmp  %$ret
.iozero:
    lstr rdx, "0 KB/s"
    jmp  .copy
.arch:
    lstr rdx, "32-bit"
    test dword [rbx+PR.flags], PF_WOW
    jnz  .copy
    test dword [rbx+PR.flags], PF_X64
    jz   %$ret                  ; could not be opened to find out
    lstr rdx, "64-bit"
    jmp  .copy
.prio:
    test dword [rbx+PR.flags], PF_GROUP
    jnz  %$ret
    mov  eax, [rbx+PR.prio]
    lstr rdx, "Realtime"
    cmp  eax, 16
    jae  .copy
    lstr rdx, "High"
    cmp  eax, 11
    jae  .copy
    lstr rdx, "Above normal"
    cmp  eax, 10
    je   .copy
    lstr rdx, "Normal"
    cmp  eax, 8
    jae  .copy
    lstr rdx, "Below normal"
    cmp  eax, 5
    jae  .copy
    lstr rdx, "Low"
    jmp  .copy
endproc

proc fmt_permille               ; rcx = buf, edx = tenths of a percent
    mov  rbx, rcx
    mov  eax, edx
    xor  edx, edx
    mov  ecx, 10
    div  ecx
    mov  r9d, edx
    api  wsprintfW, rbx, "%u.%u%%", eax, r9d
endproc

proc proc_compare               ; rcx = a, rdx = b, r8d = col  ->  eax
    mov  rsi, rcx
    mov  rdi, rdx
    cmp  r8d, PC_CMD
    ja   .equal
    lea  rax, [.table]
    mov  r8d, r8d
    jmp  [rax+r8*8]
    align 8
.table: dq .name, .pid, .status, .cpu, .mem, .io, .gpu, .thr, .hnd, .prio, .arch, .user, .desc, .cmd
.name:
    mov  ebx, PR.name
    jmp  .string
.user:
    mov  ebx, PR.user
    jmp  .string
.desc:
    mov  ebx, PR.desc
    jmp  .string
.cmd:
    mov  ebx, PR.cmd
.string:
    ; blanks sort after text
    xor  eax, eax
    xor  ecx, ecx
    cmp  word [rsi+rbx], 0
    sete al
    cmp  word [rdi+rbx], 0
    sete cl
    sub  eax, ecx
    jnz  %$ret
    api  lstrcmpiW, &rsi+rbx, &rdi+rbx
    jmp  %$ret
.pid:
    mov  rax, [rsi+PR.pid]
    mov  rcx, [rdi+PR.pid]
    jmp  .number
.status:
    mov  eax, [rsi+PR.flags]
    mov  ecx, [rdi+PR.flags]
    and  eax, PF_HUNG|PF_SUSPENDED|PF_ECO
    and  ecx, PF_HUNG|PF_SUSPENDED|PF_ECO
    jmp  .number
.cpu:
    mov  eax, [rsi+PR.cpu]
    mov  ecx, [rdi+PR.cpu]
    jmp  .number
.gpu:
    mov  eax, [rsi+PR.gpu]
    mov  ecx, [rdi+PR.gpu]
    jmp  .number
.mem:
    mov  rax, [rsi+PR.mem]
    mov  rcx, [rdi+PR.mem]
    jmp  .number
.io:
    mov  rax, [rsi+PR.io]
    mov  rcx, [rdi+PR.io]
    jmp  .number
.thr:
    mov  eax, [rsi+PR.threads]
    mov  ecx, [rdi+PR.threads]
    jmp  .number
.hnd:
    mov  eax, [rsi+PR.handles]
    mov  ecx, [rdi+PR.handles]
    jmp  .number
.prio:
    mov  eax, [rsi+PR.prio]
    mov  ecx, [rdi+PR.prio]
    jmp  .number
.arch:
    mov  eax, [rsi+PR.flags]
    mov  ecx, [rdi+PR.flags]
    and  eax, PF_WOW|PF_X64
    and  ecx, PF_WOW|PF_X64
.number:
    xor  edx, edx
    cmp  rax, rcx
    seta dl
    sbb  edx, 0
    mov  eax, edx
    jmp  %$ret
.equal:
    xor  eax, eax
endproc

proc proc_heat                  ; rcx = PR*, edx = col  ->  eax = tint 0..256
    on   edx, PC_CPU, .cpu
    on   edx, PC_MEM, .mem
    on   edx, PC_IO, .io
    on   edx, PC_GPU, .gpu
    xor  eax, eax
    jmp  %$ret
.gpu:
    mov  eax, [rcx+PR.gpu]
    jmp  .share
.cpu:
    mov  eax, [rcx+PR.cpu]
.share:
    imul eax, eax, 3
    jmp  .scale
.mem:
    mov  rax, [rcx+PR.mem]
    shr  rax, 20                ; 2 GB is as warm as it gets
    shr  eax, 3
    jmp  .scale
.io:
    mov  rax, [rcx+PR.io]
    shr  rax, 16                ; 16 MB/s likewise
.scale:
    mov  ecx, 170
    cmp  rax, rcx
    cmova rax, rcx
    test eax, eax
    jz   %$ret                  ; nothing used, no colour
    add  eax, 18
endproc

proc proc_hdr                   ; ecx = col, rdx = buf
    mov  rbx, rdx
    on   ecx, PC_CPU, .cpu
    on   ecx, PC_MEM, .mem
    on   ecx, PC_IO, .io
    on   ecx, PC_GPU, .gpu
    jmp  %$ret
.gpu:                           ; the busiest card
    xor  eax, eax
    lea  rcx, [g_ga]
    mov  edx, [g_nga]
.card:
    test edx, edx
    jz   .pct
    cmp  eax, [rcx+GA.util]
    jae  .nextcard
    mov  eax, [rcx+GA.util]
.nextcard:
    add  rcx, GA.size
    dec  edx
    jmp  .card
.cpu:
    mov  eax, [g_cputotal]
    jmp  .pct
.mem:
    mov  eax, [g_memload]
    imul eax, eax, 10
.pct:
    add  eax, 5
    xor  edx, edx
    mov  ecx, 10
    div  ecx
    api  wsprintfW, rbx, "%u%%", eax
    jmp  %$ret
.io:                            ; sum over all processes
    lea  rcx, [g_procs]
    mov  rdx, [pages+PG.count]
    xor  esi, esi
.sum:
    test rdx, rdx
    jz   .summed
    add  rsi, [rcx+PR.io]
    add  rcx, PR.size
    dec  rdx
    jmp  .sum
.summed:
    inv  fmt_bytes, rbx, rsi, &s_per_s
endproc

; ------------------------------------------------------------- actions ----

; Copy the selection into g_target.  Menus and message boxes pump messages, so
; the table may be reordered while they are open; actions use the copy.
proc target_from_selection      ; eax = 1 when there is one
    inv  page_selected, &pages
    test rax, rax
    jz   %$ret
    test dword [rax+PR.flags], PF_GONE
    jnz  .gone
    inv  mcopy, &g_target, rax, PR.size
    mov  eax, 1
    jmp  %$ret
.gone:                          ; nothing left to act on
    xor  eax, eax
endproc

; Open the target and make sure the pid still means the same process.
; ecx = access  ->  rax = handle, or 0 with the error in the last-error slot
proc target_open
    local %$c, 8
    local %$e, 8
    local %$k, 8
    local %$u, 8
    or   ecx, PROCESS_QUERY_LIMITED_INFORMATION
    api  OpenProcess, ecx, 0, dword [g_target+PR.pid]
    mov  rbx, rax
    test rax, rax
    jz   %$ret
    api  GetProcessTimes, rbx, &%$c, &%$e, &%$k, &%$u
    test eax, eax
    jnz  .verify
    api  GetLastError
    mov  esi, eax
    api  CloseHandle, rbx
    api  SetLastError, esi
    xor  eax, eax
    jmp  %$ret
.verify:
    mov  rax, [%$c]
    cmp  rax, [g_target+PR.ctime]
    je   .ok
    api  CloseHandle, rbx
    api  SetLastError, ERROR_NOT_FOUND
    xor  eax, eax
    jmp  %$ret
.ok:
    mov  rax, rbx
endproc

; "<verb> <name>?" confirmation.  rcx = format with one %s, eax = 1 to go ahead
proc confirm_target
    local %$buf, 2100
    mov  rbx, rcx
    api  wsprintfW, &%$buf, rbx, &g_target+PR.name
    api  MessageBoxW, [g_owner], &%$buf, "Task Manager", MB_YESNO|MB_ICONWARNING|MB_DEFBUTTON2
    xor  ecx, ecx
    cmp  eax, IDYES
    sete cl
    mov  eax, ecx
endproc

END_WAIT equ 2000               ; ms to wait for ended processes to be gone

; End g_target and see to it that it is gone.  Asks only for a process that takes
; Windows down with it, or when the option to confirm is on.
proc act_end_task
    local %$crit, 8
    inv  target_open, PROCESS_TERMINATE|SYNCHRONIZE
    test rax, rax
    jnz  .opened
    inv  target_open, PROCESS_TERMINATE ; then without checking on it
    test rax, rax
    jz   .fail
.opened:
    mov  rbx, rax
    mov  dword [%$crit], 0
    api  IsProcessCritical, rbx, &%$crit
    test eax, eax
    jz   .failed
    cmp  dword [%$crit], 0
    je   .normal
    lstr rcx, `"%s" is a critical system process. Ending it will crash Windows immediately and unsaved work will be lost.\n\nEnd it anyway?`
    jmp  .ask
.normal:
    cmp  dword [set_confirm], 0
    je   .kill
    lstr rcx, `Do you want to end "%s"?\n\nAny unsaved data in it will be lost.`
.ask:
    inv  confirm_target, rcx
    test eax, eax
    jz   .close
.kill:
    xor  esi, esi
    api  TerminateProcess, rbx, 1
    test eax, eax
    jnz  .wait
    api  GetLastError           ; also refused when it is on its way out already
    mov  esi, eax
.wait:
    api  WaitForSingleObject, rbx, END_WAIT
    test eax, eax
    jz   .close                 ; really gone
    test esi, esi
    jnz  .report
    cmp  eax, WAIT_TIMEOUT
    jne  .close
    api  CloseHandle, rbx
    inv  ghosts_quiet
    inv  tick
    api  MessageBoxW, [g_owner], `Windows is ending this process, but it has not gone yet. A driver or a debugger is probably holding it.\n\nIf it stays in the list, restarting Windows will remove it.`, "Task Manager", MB_OK|MB_ICONWARNING
    jmp  %$ret
.failed:
    api  GetLastError
    mov  esi, eax
.report:
    api  CloseHandle, rbx
    inv  show_error, "Unable to end the process.", esi
    jmp  %$ret
.close:
    api  CloseHandle, rbx
    inv  ghosts_quiet
    inv  tick
    jmp  %$ret
.fail:
    api  GetLastError
    mov  esi, eax
    cmp  esi, ERROR_NOT_FOUND
    je   .gone
    cmp  esi, ERROR_INVALID_PARAMETER
    je   .gone                  ; ended in the meantime, which is what was wanted
    inv  show_error, "Unable to end the process.", esi
    jmp  %$ret
.gone:
    inv  ghosts_quiet
    inv  tick
endproc

; Collect the target and all of its descendants into g_tree, parents first.  A
; child cannot be older than its parent, otherwise the parent pid has simply been
; reused.   eax = how many, or 0 when nothing can safely be ended: the target is
; not in the current snapshot (its pid may belong to something else by now), or
; the records contradict each other and it is among its own descendants.
proc tree_collect
    inv  proc_bypid, [g_target+PR.pid]
    test rax, rax
    jz   .none
    mov  rcx, [rax+PR.ctime]
    cmp  rcx, [g_target+PR.ctime]
    jne  .none
    lea  rsi, [g_procs]
    mov  rdi, [pages+PG.count]
.clear:
    test rdi, rdi
    jz   .cleared
    and  dword [rsi+PR.flags], ~PF_TAKEN
    add  rsi, PR.size
    dec  rdi
    jmp  .clear
.cleared:
    or   dword [rax+PR.flags], PF_TAKEN
    mov  rax, [g_target+PR.pid]
    mov  [g_tree], rax
    mov  rax, [g_target+PR.ctime]
    mov  [g_treetime], rax
    mov  r12d, 1                ; collected
    xor  r13d, r13d             ; being expanded
.expand:
    cmp  r13, r12
    jae  .collected
    lea  rax, [g_tree]
    mov  r14, [rax+r13*8]
    lea  rax, [g_treetime]
    mov  r15, [rax+r13*8]
    lea  rsi, [g_procs]
    mov  rdi, [pages+PG.count]
.child:
    test rdi, rdi
    jz   .expanded
    cmp  [rsi+PR.ppid], r14
    jne  .nextchild
    cmp  [rsi+PR.ctime], r15
    jb   .nextchild
    cmp  [rsi+PR.pid], r14
    je   .nextchild
    test dword [rsi+PR.flags], PF_TAKEN
    jnz  .none                  ; a circle
    or   dword [rsi+PR.flags], PF_TAKEN
    lea  rax, [g_tree]
    mov  rcx, [rsi+PR.pid]
    mov  [rax+r12*8], rcx
    lea  rax, [g_treetime]
    mov  rcx, [rsi+PR.ctime]
    mov  [rax+r12*8], rcx
    inc  r12
.nextchild:
    add  rsi, PR.size
    dec  rdi
    jmp  .child
.expanded:
    inc  r13
    jmp  .expand
.collected:
    mov  eax, r12d
    jmp  %$ret
.none:
    xor  eax, eax
endproc

; End the target and what it started, parent first so that nothing gets restarted.
; The list is complete before the question is asked and nothing is added to it
; afterwards, so what gets ended is what the question was about.
proc act_end_tree
    local %$buf, 1600
    inv  tick                   ; what is running now, not at the last refresh
    inv  tree_collect
    mov  r12d, eax
    test eax, eax
    jz   .gone
    inv  target_open, SYNCHRONIZE ; while this is open the pid stays taken
    mov  rbx, rax
    test rax, rax
    jz   .fail
    lstr r9, `Any unsaved data in them will be lost.`
    cmp  qword [pages+PG.left], 0
    je   .ask
    lstr r9, `There are more processes than fit in the list, so some that belong to it may keep running. Any unsaved data in those that end will be lost.`
.ask:
    api  wsprintfW, &%$buf, `Do you want to end "%s" and every process it started, %u in total?\n\n%s`, &g_target+PR.name, r12d, r9
    api  MessageBoxW, [g_owner], &%$buf, "Task Manager", MB_YESNO|MB_ICONWARNING|MB_DEFBUTTON2
    mov  esi, eax
    api  WaitForSingleObject, rbx, 0
    mov  edi, eax
    api  CloseHandle, rbx
    cmp  esi, IDYES
    jne  %$ret
    cmp  edi, WAIT_TIMEOUT      ; is it still running?
    jne  .gone
    inv  end_collected, r12d, "Some processes in the tree could not be ended. They may be protected or need administrator rights."
    jmp  %$ret
.gone:
    api  wsprintfW, &%$buf, `"%s" is no longer running, so nothing was ended.\n\nProcesses it started may still be running. They can be ended one by one.`, &g_target+PR.name
    api  MessageBoxW, [g_owner], &%$buf, "Task Manager", MB_OK|MB_ICONINFORMATION
    inv  tick
    jmp  %$ret
.fail:
    api  GetLastError
    inv  show_error, "Unable to end the process tree.", eax
endproc

; End the processes in g_tree in order.   ecx = how many, rdx = what to say if
; some of them are still there
proc end_collected
    local %$failed, 8
    local %$crit, 8
    local %$until, 8
    mov  r12d, ecx
    mov  r14, rdx
    mov  dword [%$failed], 0
    xor  r13d, r13d
.kill:
    cmp  r13, r12
    jae  .done
    lea  rax, [g_tree]
    mov  rax, [rax+r13*8]
    mov  [g_target+PR.pid], rax
    lea  rax, [g_treetime]
    mov  rax, [rax+r13*8]
    mov  [g_target+PR.ctime], rax
    lea  rax, [g_treetime]
    mov  qword [rax+r13*8], 0   ; from here on: the handle to wait for
    inc  r13
    inv  target_open, PROCESS_TERMINATE|SYNCHRONIZE
    test rax, rax
    jz   .openfail
    mov  rbx, rax
    mov  dword [%$crit], 0
    api  IsProcessCritical, rbx, &%$crit
    test eax, eax
    jz   .critical
    cmp  dword [%$crit], 0
    jne  .critical              ; never take Windows down as a side effect
    ; refused for a process that is already on its way out, as the children of
    ; a browser are once the main process is gone, so what counts is the wait
    api  TerminateProcess, rbx, 1
    lea  rax, [g_treetime]
    mov  [rax+r13*8-8], rbx
    jmp  .kill
.critical:
    inc  dword [%$failed]
    api  CloseHandle, rbx
    jmp  .kill
.openfail:
    api  GetLastError
    cmp  eax, ERROR_NOT_FOUND
    je   .kill
    cmp  eax, ERROR_INVALID_PARAMETER
    je   .kill                  ; already gone
    inc  dword [%$failed]
    jmp  .kill
.done:                          ; are they all gone?
    api  GetTickCount64
    add  rax, END_WAIT
    mov  [%$until], rax
    xor  r13d, r13d
.check:
    cmp  r13, r12
    jae  .checked
    lea  rax, [g_treetime]
    mov  rbx, [rax+r13*8]
    inc  r13
    test rbx, rbx
    jz   .check
    api  GetTickCount64
    mov  rdx, [%$until]
    sub  rdx, rax
    jns  .left
    xor  edx, edx
.left:
    api  WaitForSingleObject, rbx, edx
    test eax, eax
    jz   .ended
    inc  dword [%$failed]
.ended:
    api  CloseHandle, rbx
    jmp  .check
.checked:
    inv  ghosts_quiet
    inv  tick
    cmp  dword [%$failed], 0
    je   %$ret
    api  MessageBoxW, [g_owner], r14, "Task Manager", MB_OK|MB_ICONWARNING
endproc

; End every process of the group in g_target.  They are collected before any
; question is asked, so the number in it is exactly what gets ended.
proc act_end_group
    local %$buf, 800
    cmp  dword [g_target+PR.session], 0
    je   .windows
    inv  tick                   ; what is running now, not at the last refresh
    mov  rbx, [g_target+PR.grp]
    lea  rsi, [g_procs]
    mov  rdi, [pages+PG.count]
    lea  r8, [g_tree]
    lea  r9, [g_treetime]
    xor  r12d, r12d
.next:
    test rdi, rdi
    jz   .collected
    cmp  [rsi+PR.grp], rbx
    jne  .skip
    test dword [rsi+PR.flags], PF_SHOWN
    jz   .skip
    cmp  r12, MAXPROC
    jae  .collected
    mov  rax, [rsi+PR.pid]
    mov  rcx, [rsi+PR.ctime]
    test r12, r12
    jz   .store
    cmp  rcx, [r9]
    jae  .store
    xchg rax, [r8]              ; the oldest one, usually the main process,
    xchg rcx, [r9]              ; goes first
.store:
    mov  [r8+r12*8], rax
    mov  [r9+r12*8], rcx
    inc  r12
.skip:
    add  rsi, PR.size
    dec  rdi
    jmp  .next
.collected:
    test r12, r12
    jz   %$ret
    cmp  dword [set_confirm], 0
    je   .end
    api  wsprintfW, &%$buf, `Do you want to end all %u "%s" processes?\n\nAny unsaved data in them will be lost.`, r12d, &g_target+PR.name
    api  MessageBoxW, [g_owner], &%$buf, "Task Manager", MB_YESNO|MB_ICONWARNING|MB_DEFBUTTON2
    cmp  eax, IDYES
    jne  %$ret
.end:
    inv  end_collected, r12d, "Some of these processes could not be ended. They may be protected or need administrator rights."
    jmp  %$ret
.windows:
    api  MessageBoxW, [g_owner], `This group includes Windows services, so it cannot be ended as a whole.\n\nExpand it and choose a single process instead.`, "Task Manager", MB_OK|MB_ICONINFORMATION
endproc

proc act_suspend                ; ecx = 1 suspend, 0 resume
    mov  r12d, ecx
    test ecx, ecx
    jz   .open
    api  GetCurrentProcessId
    cmp  eax, [g_target+PR.pid]
    je   .self
    lstr rcx, `Do you want to suspend "%s"?\n\nIt will stop responding until you resume it.`
    inv  confirm_target, rcx
    test eax, eax
    jz   %$ret
.open:
    inv  target_open, PROCESS_SUSPEND_RESUME
    test rax, rax
    jz   .fail
    mov  rbx, rax
    test r12d, r12d
    jz   .resume
    api  NtSuspendProcess, rbx
    jmp  .did
.resume:
    api  NtResumeProcess, rbx
.did:
    mov  esi, eax
    api  CloseHandle, rbx
    inv  tick
    test esi, esi
    jns  %$ret
    api  RtlNtStatusToDosError, esi
    jmp  .report
.fail:
    api  GetLastError
.report:
    inv  show_error, "Unable to change the state of the process.", eax
    jmp  %$ret
.self:
    api  MessageBoxW, [g_owner], "Task Manager cannot suspend itself.", "Task Manager", MB_OK|MB_ICONINFORMATION
endproc

section .rdata
align 4
prio_classes:                   ; same order as the menu
    dd REALTIME_PRIORITY_CLASS, HIGH_PRIORITY_CLASS, ABOVE_NORMAL_PRIORITY_CLASS
    dd NORMAL_PRIORITY_CLASS, BELOW_NORMAL_PRIORITY_CLASS, IDLE_PRIORITY_CLASS

proc act_priority               ; ecx = index into prio_classes
    lea  rax, [prio_classes]
    mov  r12d, [rax+rcx*4]
    inv  target_open, PROCESS_SET_INFORMATION
    test rax, rax
    jz   .fail
    mov  rbx, rax
    api  SetPriorityClass, rbx, r12d
    mov  esi, eax
    api  GetLastError
    mov  edi, eax
    api  GetPriorityClass, rbx  ; Windows quietly downgrades realtime to high
    mov  r13d, eax
    api  CloseHandle, rbx
    test esi, esi
    jz   .fail2
    inv  tick
    cmp  r13d, r12d
    je   %$ret
    api  MessageBoxW, [g_owner], "Windows applied a lower priority than requested. Realtime priority needs administrator rights.", "Task Manager", MB_OK|MB_ICONINFORMATION
    jmp  %$ret
.fail:
    api  GetLastError
    mov  edi, eax
.fail2:
    inv  show_error, "Unable to change the priority.", edi
endproc

proc act_affinity               ; ecx = cpu to toggle, or -1 for all
    local %$pm, 8
    local %$sm, 8
    mov  r12d, ecx
    inv  target_open, PROCESS_SET_INFORMATION|PROCESS_QUERY_INFORMATION
    test rax, rax
    jz   .fail
    mov  rbx, rax
    api  GetProcessAffinityMask, rbx, &%$pm, &%$sm
    test eax, eax
    jz   .failclose
    mov  rsi, [%$sm]
    cmp  r12d, -1
    je   .set
    mov  rsi, [%$pm]
    mov  ecx, r12d
    btc  rsi, rcx
    test rsi, rsi
    jnz  .set
    api  CloseHandle, rbx
    api  MessageBoxW, [g_owner], "A process needs at least one processor.", "Task Manager", MB_OK|MB_ICONINFORMATION
    jmp  %$ret
.set:
    api  SetProcessAffinityMask, rbx, rsi
    test eax, eax
    jz   .failclose
    api  CloseHandle, rbx
    jmp  %$ret
.failclose:
    api  GetLastError
    mov  esi, eax
    api  CloseHandle, rbx
    jmp  .report
.fail:
    api  GetLastError
    mov  esi, eax
.report:
    inv  show_error, "Unable to change the processor affinity.", esi
endproc

; Toggle efficiency mode: low priority plus execution speed throttling.
proc act_efficiency
    local %$pt, 16
    inv  target_open, PROCESS_SET_INFORMATION
    test rax, rax
    jz   .fail
    mov  rbx, rax
    inv  eco_query, rbx
    xor  eax, 1
    mov  r12d, eax              ; wanted state
    mov  dword [%$pt], 1
    mov  dword [%$pt+4], eax    ; off: hand control back to the system
    mov  dword [%$pt+8], eax
    api  SetProcessInformation, rbx, 4, &%$pt, 12
    test eax, eax
    jz   .failclose
    mov  edx, IDLE_PRIORITY_CLASS
    test r12d, r12d
    jnz  .class
    mov  edx, NORMAL_PRIORITY_CLASS
.class:
    api  SetPriorityClass, rbx, edx
    mov  esi, 0
    test eax, eax
    jnz  .updated
    api  GetLastError
    mov  esi, eax
.updated:
    api  CloseHandle, rbx
    inv  proc_bypid, [g_target+PR.pid]
    test rax, rax
    jz   .refresh
    and  dword [rax+PR.flags], ~PF_ECO
    test r12d, r12d
    jz   .refresh
    or   dword [rax+PR.flags], PF_ECO
.refresh:
    inv  tick
    test esi, esi
    jz   %$ret
    inv  show_error, "Power throttling changed, but the priority change failed.", esi
    jmp  %$ret
.failclose:
    api  GetLastError
    mov  esi, eax
    api  CloseHandle, rbx
    jmp  .report
.fail:
    api  GetLastError
    mov  esi, eax
.report:
    inv  show_error, "Unable to change efficiency mode.", esi
endproc

proc act_search_web
    local %$url, 1200
    api  wsprintfW, &%$url, "https://www.bing.com/search?q=%s", &g_target+PR.name
    lea  rcx, [%$url]           ; image names may contain spaces
.next:
    movzx eax, word [rcx]
    test eax, eax
    jz   .go
    cmp  eax, ' '
    jne  .ok
    mov  word [rcx], '+'
.ok:
    add  rcx, 2
    jmp  .next
.go:
    api  ShellExecuteW, [g_hwnd], "open", &%$url, 0, 0, SW_SHOWNORMAL
endproc

; -------------------------------------------------------- context menu ----

proc proc_menu
    local %$pm, 8
    local %$sm, 8
    local %$cls, 8
    local %$eco, 8
    local %$text, 64
    inv  target_from_selection
    test eax, eax
    jz   %$ret
    test dword [g_target+PR.flags], PF_GROUP
    jnz  .group
    mov  qword [%$pm], 0
    mov  qword [%$sm], 0
    mov  dword [%$cls], 0
    mov  dword [%$eco], 0
    inv  target_open, 0
    test rax, rax
    jz   .closed
    mov  rbx, rax
    api  GetProcessAffinityMask, rbx, &%$pm, &%$sm
    api  GetPriorityClass, rbx
    mov  [%$cls], eax
    inv  eco_query, rbx
    mov  [%$eco], eax
    api  CloseHandle, rbx
.closed:
    api  CreatePopupMenu
    mov  rbx, rax
    api  CreatePopupMenu
    mov  rsi, rax               ; priority
    api  CreatePopupMenu
    mov  rdi, rax               ; affinity

    lea  r13, [prio_names]
    lea  r14, [prio_classes]
    xor  r12d, r12d
.prio:
    xor  r9d, r9d
    mov  eax, [r14+r12*4]
    cmp  eax, [%$cls]
    jne  .prioadd
    mov  r9d, MI_CHECK
.prioadd:
    inv  menu_add, rsi, &r12+ID_PRIO, [r13+r12*8], r9d
    inc  r12d
    cmp  r12d, 6
    jb   .prio

    inv  menu_add, rdi, ID_AFF_ALL, "All processors", 0
    inv  menu_add, rdi, 0, 0, 0
    mov  r13, [%$sm]
    xor  r12d, r12d
.cpu:
    bt   r13, r12
    jnc  .nextcpu
    api  wsprintfW, &%$text, "CPU %u", r12d
    xor  r9d, r9d
    mov  rax, [%$pm]
    bt   rax, r12
    jnc  .cpuadd
    mov  r9d, MI_CHECK
.cpuadd:
    inv  menu_add, rdi, &r12+ID_AFF, &%$text, r9d
.nextcpu:
    inc  r12d
    cmp  r12d, 64
    jb   .cpu

    inv  menu_add, rbx, ID_DETAILS, `Details\tEnter`, 0
    inv  menu_add, rbx, 0, 0, 0
    inv  menu_add, rbx, ID_ENDTASK, `End task\tDel`, 0
    inv  menu_add, rbx, ID_ENDTREE, "End process tree", 0
    xor  r9d, r9d
    cmp  dword [%$eco], 0
    je   .eco
    mov  r9d, MI_CHECK
.eco:
    inv  menu_add, rbx, ID_EFFICIENCY, "Efficiency mode", r9d
    test dword [g_target+PR.flags], PF_SUSPENDED
    jnz  .resume
    inv  menu_add, rbx, ID_SUSPEND, "Suspend", 0
    jmp  .sub
.resume:
    inv  menu_add, rbx, ID_RESUME, "Resume", 0
.sub:
    inv  menu_add, rbx, 0, 0, 0
    api  AppendMenuW, rbx, MF_POPUP, rsi, "Set priority"
    mov  edx, MF_POPUP
    cmp  qword [%$sm], 0        ; no access to the affinity mask
    jne  .affinity
    mov  edx, MF_POPUP|MF_GRAYED
.affinity:
    api  AppendMenuW, rbx, edx, rdi, "Set affinity"
    inv  menu_add, rbx, 0, 0, 0
    xor  r12d, r12d
    cmp  word [g_target+PR.path], 0
    jne  .haspath
    mov  r12d, MI_GRAY
.haspath:
    inv  menu_add, rbx, ID_OPENLOC, "Open file location", r12d
    inv  menu_add, rbx, ID_SEARCHWEB, "Search online", 0
    inv  menu_add, rbx, ID_COPY, `Copy row\tCtrl+C`, 0
    inv  menu_add, rbx, ID_PROPS, "Properties", r12d
    inv  menu_track, rbx
    jmp  %$ret

.group:                         ; what makes sense for several at once
    api  CreatePopupMenu
    mov  rbx, rax
    lstr r12, `Expand\tRight`
    test dword [g_target+PR.flags], PF_OPEN
    jz   .toggle
    lstr r12, `Collapse\tLeft`
.toggle:
    inv  menu_add, rbx, ID_TOGGLE, r12, 0
    xor  r13d, r13d
    cmp  dword [g_target+PR.session], 0
    jne  .endall
    mov  r13d, MI_GRAY
.endall:
    inv  menu_add, rbx, ID_ENDTASK, `End all\tDel`, r13d
    inv  menu_add, rbx, 0, 0, 0
    xor  r12d, r12d
    cmp  word [g_target+PR.path], 0
    jne  .grppath
    mov  r12d, MI_GRAY
.grppath:
    inv  menu_add, rbx, ID_OPENLOC, "Open file location", r12d
    inv  menu_add, rbx, ID_SEARCHWEB, "Search online", 0
    inv  menu_add, rbx, ID_COPY, `Copy row\tCtrl+C`, 0
    inv  menu_add, rbx, ID_PROPS, "Properties", r12d
    inv  menu_track, rbx
endproc

section .rdata
align 8
prio_names:
    dqstr "Realtime"
    dqstr "High"
    dqstr "Above normal"
    dqstr "Normal"
    dqstr "Below normal"
    dqstr "Low"

; Jump to a process on the Processes page.   rcx = pid
proc goto_process
    inv  proc_bypid, rcx
    test rax, rax
    jz   .gone
    mov  rbx, rax
    cmp  dword [set_tree], 0
    jne  .reveal
    inv  group_setopen, [rbx+PR.grp], 1 ; it may be inside a closed group
    jmp  .select
.reveal:
    inv  tree_reveal, rbx
.select:
    mov  rax, [rbx+PR.key]
    mov  [pages+PG.selkey], rax
    api  SetWindowTextW, [g_search], &s_empty
    inv  set_page, 0
    inv  list_findkey, &pages, [pages+PG.selkey]
    inv  list_select, &pages, eax, 1
    api  SetFocus, [pages+PG.hList]
    jmp  %$ret
.gone:
    api  MessageBoxW, [g_owner], "That process is no longer running.", "Task Manager", MB_OK|MB_ICONINFORMATION
endproc
