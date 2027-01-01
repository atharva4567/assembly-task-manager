; ============================================================================
;  notes.inc - says so when something did not fit
; ----------------------------------------------------------------------------
;  Every table has a fixed size.  Whoever fills one counts what it had to leave
;  out (PG.left and the counters below); the notes made from that are shown in
;  the status bar, and at the bottom of the details window.  Text that was cut
;  ends in "...", see str_fit.
; ============================================================================

section .bss
alignb 8
g_note      resw 200            ; for the current page, empty = everything fits
g_ghosttick resq 1              ; snapshot that g_ghostleft is about
g_ghostleft resd 1              ; processes that ended and could not stay listed
g_groupleft resd 1              ; programs whose processes are not grouped
g_startskip resd 1              ; startup apps with too long a name or command
g_pileft    resd 1              ; disks and graphics cards without an entry
g_netleft   resd 1              ; network adapters without one, by now

section .rdata
align 8
note_nouns:                     ; what the pages list, by PAGE_
    dqstr "processes"
    dqstr "devices"
    dqstr "windows"
    dqstr "startup apps"
    dqstr "users"
    dqstr "services"
    dqstr "connections"
    dqstr "events"

; rcx = how many there is room for, rdx = how many there are, r8 = of what,
; r9 = buf
proc note_full
    local %$held, 64
    local %$all, 64
    mov  rbx, rdx
    mov  rsi, r8
    mov  rdi, r9
    mov  rdx, rcx
    inv  fmt_count, &%$held, rdx
    inv  fmt_count, &%$all, rbx
    api  wsprintfW, rdi, "The list is full: it holds %s of %s %s", &%$held, &%$all, rsi
endproc

proc page_note                  ; ecx = PAGE_, rdx = buf (200)
    local %$held, 64
    local %$all, 64
    mov  ebx, ecx
    mov  rdi, rdx
    mov  word [rdi], 0
    on   ebx, PAGE_PERF, .perf
    on   ebx, PAGE_LOG, .log
    imul esi, ebx, PG.size
    lea  rax, [pages]
    add  rsi, rax
    mov  rdx, [rsi+PG.left]
    test rdx, rdx
    jz   .fits
    mov  rcx, [rsi+PG.count]
    add  rdx, rcx
.full:
    lea  rax, [note_nouns]
    mov  r8, [rax+rbx*8]
    inv  note_full, rcx, rdx, r8, rdi
    jmp  %$ret
.fits:
    on   ebx, PAGE_PROC, .proc
    on   ebx, PAGE_START, .start
    cmp  ebx, PAGE_USERS        ; adds up the processes of each user
    jne  %$ret
    cmp  qword [pages+PG.left], 0
    je   %$ret
    mov  rdx, [pages+PG.count]
    mov  rsi, [pages+PG.left]
    add  rsi, rdx
    inv  fmt_count, &%$held, rdx
    inv  fmt_count, &%$all, rsi
    api  wsprintfW, rdi, "Only %s of %s processes are counted here", &%$held, &%$all
    jmp  %$ret

.proc:
    mov  r8d, [g_groupleft]
    test r8d, r8d
    jz   .ended
    cmp  dword [set_tree], 0    ; has no groups
    jne  .ended
    api  wsprintfW, rdi, "Too many groups: %u more programs are listed process by process", r8d
    jmp  %$ret
.ended:
    mov  r8d, [g_ghostleft]
    test r8d, r8d
    jz   %$ret
    mov  rax, [g_nowtick]
    sub  rax, [g_ghosttick]
    cmp  rax, GHOST_MS          ; as long as the others that ended are listed
    jae  %$ret
    api  wsprintfW, rdi, "Many processes just ended: %u more are only in the Timeline", r8d
    jmp  %$ret

.start:
    mov  r8d, [g_startskip]
    test r8d, r8d
    jz   %$ret
    api  wsprintfW, rdi, "Not shown because the name or command is too long: %u", r8d
    jmp  %$ret

.log:
    mov  rsi, [g_evseq]
    cmp  rsi, MAXEV
    jbe  %$ret
    inv  fmt_count, &%$held, MAXEV
    inv  fmt_count, &%$all, rsi
    api  wsprintfW, rdi, "Only the newest %s of %s events are kept", &%$held, &%$all
    jmp  %$ret

.perf:
    mov  ecx, [g_npi]
    mov  edx, [g_pileft]
    add  edx, [g_netleft]
    add  edx, [g_gpuleft]
    jz   .cores
    add  edx, ecx
    jmp  .full
.cores:                         ; Windows reports on one group of up to 64 at a time
    mov  r8d, [g_ncores]
    test r8d, r8d
    jz   %$ret                  ; not measured yet
    mov  r9d, [g_ncpu]
    cmp  r8d, r9d
    jae  %$ret
    api  wsprintfW, rdi, "The CPU graphs cover %u of %u logical processors", r8d, r9d
endproc
