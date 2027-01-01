; ============================================================================
;  tree.inc - row highlighting, ended processes, and the parent/child view
; ============================================================================

; ---------------------------------------------------------- highlighting ----

NEW_MS    equ 3000              ; how long a new process stays green
GHOST_MS  equ 2500              ; and an ended one stays in the list
QUIET_MS  equ 3000              ; no such rows after the user ended something
MAXGHOST  equ 64
%if MAXROWS < MAXPROC + MAXGROUP + MAXGHOST
    %error the visible rows could overflow
%endif

section .bss
alignb 16
g_ghosts  resb MAXGHOST*PR.size ; last known state of processes that just ended
g_nghost  resd 1
alignb 8
g_quiet   resq 1                ; until then, what ends leaves the list at once
g_nowtick resq 1                ; GetTickCount64 of the current snapshot

; A process has ended.   rcx = its record, about to be overwritten
proc proc_gone
    mov  rbx, rcx
    inv  ev_process, EV_ENDED, rbx
    cmp  dword [set_hilite], 0
    je   %$ret
    test dword [rbx+PR.flags], PF_FOLDED
    jnz  %$ret                  ; had no row of its own, so it must not get one now
    mov  rax, [g_nowtick]
    cmp  rax, [g_quiet]
    jb   %$ret
    mov  eax, [g_nghost]
    cmp  eax, MAXGHOST
    jae  .noroom
    inc  dword [g_nghost]
    imul eax, eax, PR.size
    lea  rsi, [g_ghosts]
    add  rsi, rax
    inv  mcopy, rsi, rbx, PR.size
    mov  rax, [g_nowtick]
    mov  [rsi+PR.died], rax
    mov  eax, [rsi+PR.flags]
    and  eax, PF_WOW|PF_X64|PF_ECO
    or   eax, PF_GONE|PF_RESOLVED
    mov  [rsi+PR.flags], eax
    jmp  %$ret
.noroom:                        ; disappears at once, only the timeline has it
    mov  rax, [g_nowtick]
    cmp  rax, [g_ghosttick]
    je   .count
    mov  [g_ghosttick], rax
    mov  dword [g_ghostleft], 0
.count:
    inc  dword [g_ghostleft]
endproc

; The user has just ended something: it goes without a trace, and so does what
; follows it a moment later, as the helpers of a browser do.
proc ghosts_quiet
    api  GetTickCount64
    add  rax, QUIET_MS
    mov  [g_quiet], rax
endproc

proc ghosts_expire
    lea  rbx, [g_ghosts]
    xor  esi, esi
.next:
    mov  edi, [g_nghost]
    cmp  esi, edi
    jae  %$ret
    mov  rax, [g_nowtick]
    sub  rax, [rbx+PR.died]
    cmp  rax, GHOST_MS
    jae  .drop
    add  rbx, PR.size
    inc  esi
    jmp  .next
.drop:                          ; the last one fills the hole
    dec  edi
    mov  [g_nghost], edi
    cmp  esi, edi
    je   %$ret
    imul edi, edi, PR.size
    lea  rdx, [g_ghosts]
    add  rdx, rdi
    inv  mcopy, rbx, rdx, PR.size
    jmp  .next
endproc

; PG.tint: rcx = PR*, edx = background  ->  eax = background to use
proc proc_tint
    mov  r12d, edx
    cmp  dword [set_hilite], 0
    je   .none
    mov  eax, [rcx+PR.flags]
    mov  edx, TINT_RED
    test eax, PF_GONE
    jnz  .mix
    mov  edx, TINT_YELLOW
    test eax, PF_HUNG
    jnz  .mix
    mov  edx, TINT_BLUE
    test eax, PF_SUSPENDED
    jnz  .mix
    mov  r8, [rcx+PR.born]
    test r8, r8                 ; was there before we started
    jz   .busy
    mov  r9, [g_nowtick]
    sub  r9, r8
    mov  edx, TINT_GREEN
    cmp  r9, NEW_MS
    jb   .mix
.busy:
    mov  edx, TINT_ORANGE
    test eax, PF_HOT
    jnz  .mix
    mov  edx, TINT_PURPLE
    test eax, PF_GROW
    jnz  .mix
.none:
    mov  eax, r12d
    jmp  %$ret
.mix:
    inv  blend, r12d, edx, 56
endproc

; ---------------------------------------------------------- tree of rows ----
;
;  In this view g_open lists the processes that are closed, by PR.key.

MAXINDENT equ 12                ; levels drawn, deeper ones line up

proc proc_arrange               ; PG.group: rcx = page
    cmp  dword [set_tree], 0
    jne  .tree
    inv  proc_group, rcx
    jmp  %$ret
.tree:
    inv  proc_ptree, rcx
endproc

; Replace the sorted rows of the page by the family tree, depth first.  Brothers
; keep the sort order.  A parent that is gone or filtered out leaves its children
; at the top level, and so does one younger than the child: its pid was reused.
; Every row is listed once even if the parents run in a circle.
proc proc_ptree
    mov  rbx, rcx
    mov  rsi, [rbx+PG.rows]
    mov  r12, [rbx+PG.nrows]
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
    xor  r13d, r13d
    xor  eax, eax
.mark:
    cmp  r13, r12
    jae  .marked
    mov  rdi, [rsi+r13*8]
    inc  r13
    or   dword [rdi+PR.flags], PF_SHOWN
    mov  [rdi+PR.tparent], rax
    mov  [rdi+PR.tchild], rax
    mov  [rdi+PR.tlast], rax
    mov  [rdi+PR.tsib], rax
    jmp  .mark
.marked:
    xor  r13d, r13d
    xor  r14d, r14d             ; first and last at the top level
    xor  r15d, r15d
.link:
    cmp  r13, r12
    jae  .linked
    mov  rdi, [rsi+r13*8]
    inc  r13
    inv  proc_bypid, [rdi+PR.ppid]
    test rax, rax
    jz   .root
    cmp  rax, rdi
    je   .root
    test dword [rax+PR.flags], PF_SHOWN
    jz   .root
    mov  rcx, [rax+PR.ctime]
    cmp  rcx, [rdi+PR.ctime]
    ja   .root
    jb   .under
    mov  rcx, rax               ; as old as each other: only then can there be a
.above:                         ; circle, so do not close one
    cmp  rcx, rdi
    je   .root
    mov  rcx, [rcx+PR.tparent]
    test rcx, rcx
    jnz  .above
.under:
    mov  [rdi+PR.tparent], rax
    mov  rcx, [rax+PR.tlast]
    mov  [rax+PR.tlast], rdi
    test rcx, rcx
    jz   .firstchild
    mov  [rcx+PR.tsib], rdi
    jmp  .link
.firstchild:
    mov  [rax+PR.tchild], rdi
    jmp  .link
.root:
    test r14, r14
    jz   .firstroot
    mov  [r15+PR.tsib], rdi
    mov  r15, rdi
    jmp  .link
.firstroot:
    mov  r14, rdi
    mov  r15, rdi
    jmp  .link
.linked:
    mov  rdi, r14
    xor  r13d, r13d             ; rows written
    xor  r14d, r14d             ; depth
    test rdi, rdi
    jz   .done
.emit:
    mov  [rsi+r13*8], rdi
    inc  r13
    mov  [rdi+PR.depth], r14d
    cmp  qword [rdi+PR.tchild], 0
    je   .brother
    inv  group_find, [rdi+PR.key]
    test eax, eax
    jns  .brother               ; closed
    mov  rdi, [rdi+PR.tchild]
    inc  r14d
    jmp  .emit
.brother:
    mov  rax, [rdi+PR.tsib]
    test rax, rax
    jz   .up
    mov  rdi, rax
    jmp  .emit
.up:
    mov  rdi, [rdi+PR.tparent]
    dec  r14d
    test rdi, rdi
    jnz  .brother
.done:
    mov  [rbx+PG.nrows], r13
endproc

; PG.tree in this view: rcx = PR*  ->  eax = TREE_ flags, depth in bits 8..15
proc tree_flags
    mov  rbx, rcx
    mov  esi, [rbx+PR.depth]
    mov  eax, MAXINDENT
    cmp  esi, eax
    cmova esi, eax
    shl  esi, 8
    cmp  qword [rbx+PR.tchild], 0
    je   .leaf
    or   esi, TREE_GROUP
    inv  group_find, [rbx+PR.key]
    test eax, eax
    jns  .leaf
    or   esi, TREE_OPEN
.leaf:
    mov  eax, esi
endproc

; PG.expand in this view.  rcx = PR*, edx = 1 open, 0 close, -1 flip, -2 double click
proc tree_expand
    mov  rbx, rcx
    mov  esi, edx
    cmp  esi, -2                ; that shows the details here
    je   .no
    cmp  qword [rbx+PR.tchild], 0
    je   .leaf
    inv  group_find, [rbx+PR.key]
    mov  edi, eax
    not  edi
    shr  edi, 31                ; 1 = closed now
    cmp  esi, -1
    jne  .known
    mov  esi, edi
.known:
    test esi, esi
    jnz  .open
    test edi, edi
    jnz  .leaf
    inv  page_selected, &pages  ; a selection about to disappear moves up here
.above:
    test rax, rax
    jz   .close
    mov  rax, [rax+PR.tparent]
    cmp  rax, rbx
    jne  .above
    mov  rax, [rbx+PR.key]
    mov  [pages+PG.selkey], rax
.close:
    inv  group_setopen, [rbx+PR.key], 1
    jmp  .rebuild
.open:
    inv  group_setopen, [rbx+PR.key], 0
.rebuild:
    inv  list_rebuild, &pages
    inv  invalidate_header
    jmp  .yes
.leaf:                          ; closing once more goes to the parent
    test esi, esi
    jnz  .no
    mov  rax, [rbx+PR.tparent]
    test rax, rax
    jz   .no
    mov  rax, [rax+PR.key]
    mov  [pages+PG.selkey], rax
    inv  list_findkey, &pages, rax
    inv  list_select, &pages, eax, 1
.yes:
    mov  eax, 1
    jmp  %$ret
.no:
    xor  eax, eax
endproc

; Open everything above a process so that its row exists.   rcx = PR*
proc tree_reveal
    mov  rbx, rcx
    mov  esi, 64                ; more levels than any real family has
.up:
    inv  proc_bypid, [rbx+PR.ppid]
    test rax, rax
    jz   %$ret
    cmp  rax, rbx
    je   %$ret
    mov  rbx, rax
    inv  group_setopen, [rbx+PR.key], 0
    dec  esi
    jnz  .up
endproc
