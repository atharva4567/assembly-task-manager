; ============================================================================
;  filter.inc - the search box: "chrome", "cpu>10 mem>500mb", "!user:system"
; ----------------------------------------------------------------------------
;  The text is compiled once into a list of terms when it changes.  Every term
;  has to hold for a row to stay.  Fields are compared as numbers straight from
;  the record; a page that does not know a field treats the term as plain text.
; ============================================================================

MAXTERM equ 64                  ; one-letter words filling the whole search box
TERMLEN equ 128                 ; as long as g_filter: nothing is ever cut off

struc FT
    .kind resd 1
    .op   resd 1
    .neg  resd 1                ; 1 = the row must not match
    .part resd 1                ; 1 = the number is a bit more than .num
    .num  resq 1
    .text resw TERMLEN          ; the value of a field
    .raw  resw TERMLEN          ; the whole word
    .size:
endstruc

FK_TEXT    equ 0
FK_CPU     equ 1
FK_MEM     equ 2
FK_IO      equ 3
FK_GPU     equ 4
FK_THREADS equ 5
FK_HANDLES equ 6
FK_PID     equ 7
FK_PORT    equ 8
FK_USER    equ 9
FK_NAME    equ 10
FK_PATH    equ 11
FK_STATUS  equ 12
FK_ARCH    equ 13
FK_CMD     equ 14

OP_EQ equ 0                     ; also ":", which means "contains" for text
OP_GT equ 1
OP_LT equ 2
OP_GE equ 3
OP_LE equ 4

AT_TEXT    equ 0                ; how the value of a field is written
AT_COUNT   equ 1
AT_PERCENT equ 2                ; kept in tenths
AT_MB      equ 3                ; bytes, megabytes unless a unit is given
AT_KB      equ 4

%macro field 3                  ; name, kind, value type
    dqstr %1
    dd %2, %3
%endmacro

section .rdata
align 8
filter_fields:
    field "cpu", FK_CPU, AT_PERCENT
    field "mem", FK_MEM, AT_MB
    field "memory", FK_MEM, AT_MB
    field "io", FK_IO, AT_KB
    field "disk", FK_IO, AT_KB
    field "gpu", FK_GPU, AT_PERCENT
    field "threads", FK_THREADS, AT_COUNT
    field "handles", FK_HANDLES, AT_COUNT
    field "pid", FK_PID, AT_COUNT
    field "port", FK_PORT, AT_COUNT
    field "user", FK_USER, AT_TEXT
    field "name", FK_NAME, AT_TEXT
    field "path", FK_PATH, AT_TEXT
    field "status", FK_STATUS, AT_TEXT
    field "state", FK_STATUS, AT_TEXT
    field "arch", FK_ARCH, AT_TEXT
    field "cmd", FK_CMD, AT_TEXT
    dq 0
arch_names:                     ; what arch: understands, and the flag it stands for
    dqstr "x86"
    dq PF_WOW
    dqstr "32"
    dq PF_WOW
    dqstr "32-bit"
    dq PF_WOW
    dqstr "i386"
    dq PF_WOW
    dqstr "x64"
    dq PF_X64
    dqstr "64"
    dq PF_X64
    dqstr "64-bit"
    dq PF_X64
    dqstr "amd64"
    dq PF_X64
    dqstr "x86_64"
    dq PF_X64
    dqstr "unknown"
    dq 0
    dq 0

section .bss
alignb 16
g_terms  resb MAXTERM*FT.size
g_nterms resd 1

; Compile g_filter into g_terms.
proc filter_compile
    local %$tok, TERMLEN*2
    local %$neg, 8
    mov  dword [g_nterms], 0
    lea  rsi, [g_filter]
.token:
    movzx eax, word [rsi]
    test eax, eax
    jz   %$ret
    cmp  eax, ' '
    jne  .begin
    add  rsi, 2
    jmp  .token
.begin:
    cmp  dword [g_nterms], MAXTERM
    jae  %$ret
    mov  dword [%$neg], 0
    cmp  eax, '!'
    jne  .word
    mov  dword [%$neg], 1
    add  rsi, 2
.word:
    lea  rdi, [%$tok]
    xor  ecx, ecx               ; length
    xor  edx, edx               ; inside quotes, where a space is just a space
.char:
    movzx eax, word [rsi]
    test eax, eax
    jz   .ended
    add  rsi, 2
    cmp  eax, '"'
    jne  .plain
    xor  edx, 1
    jmp  .char
.plain:
    cmp  eax, ' '
    jne  .store
    test edx, edx
    jz   .ended
.store:
    cmp  ecx, TERMLEN-1
    jae  .char
    mov  [rdi+rcx*2], ax
    inc  ecx
    jmp  .char
.ended:
    mov  word [rdi+rcx*2], 0
    test ecx, ecx
    jz   .token
    mov  eax, [g_nterms]
    imul eax, eax, FT.size
    lea  r12, [g_terms]
    add  r12, rax
    mov  dword [r12+FT.kind], FK_TEXT
    mov  eax, [%$neg]
    mov  [r12+FT.neg], eax
    mov  dword [r12+FT.part], 0
    inv  str_copy, &r12+FT.raw, rdi, TERMLEN

    xor  ecx, ecx               ; a field name in front of an operator?
.op:
    movzx eax, word [rdi+rcx*2]
    test eax, eax
    jz   .take
    on   eax, ':', .isop
    on   eax, '=', .isop
    on   eax, '>', .isop
    on   eax, '<', .isop
    inc  ecx
    jmp  .op
.isop:
    test ecx, ecx
    jz   .take
    mov  r13d, ecx
    mov  r14d, eax
    lea  r15, [filter_fields]
.field:
    mov  rbx, [r15]
    test rbx, rbx
    jz   .take
    api  lstrlenW, rbx
    cmp  eax, r13d
    jne  .nextfield
    api  StrCmpNIW, rbx, rdi, r13d
    test eax, eax
    jz   .known
.nextfield:
    add  r15, 16
    jmp  .field
.known:
    lea  rbx, [rdi+r13*2+2]
    mov  ecx, OP_EQ
    cmp  r14d, '>'
    jne  .notgt
    mov  ecx, OP_GT
    mov  edx, OP_GE
    jmp  .orequal
.notgt:
    cmp  r14d, '<'
    jne  .opset
    mov  ecx, OP_LT
    mov  edx, OP_LE
.orequal:
    cmp  word [rbx], '='
    jne  .opset
    mov  ecx, edx
    add  rbx, 2
.opset:
    mov  [r12+FT.op], ecx
    cmp  word [rbx], 0
    je   .token                 ; still being typed: no condition yet
    inv  str_copy, &r12+FT.text, rbx, TERMLEN
    cmp  dword [r15+8], FK_ARCH
    jne  .value
    inv  arch_value, rbx
    mov  [r12+FT.num], rax
.value:
    mov  edx, [r15+12]
    test edx, edx
    jz   .kind
    inv  parse_amount, rbx, edx
    test edx, edx
    jz   .take                  ; not a number: look for the text instead
    mov  [r12+FT.num], rax
    mov  [r12+FT.part], r8d
.kind:
    mov  eax, [r15+8]
    mov  [r12+FT.kind], eax
.take:
    inc  dword [g_nterms]
    jmp  .token
endproc

proc arch_value                 ; rcx = text  ->  rax = flag, 0 for unknown, -1 for nonsense
    mov  rsi, rcx
    lea  rbx, [arch_names]
.next:
    mov  rcx, [rbx]
    test rcx, rcx
    jz   .none
    api  lstrcmpiW, rcx, rsi
    test eax, eax
    jz   .found
    add  rbx, 16
    jmp  .next
.found:
    mov  rax, [rbx+8]
    jmp  %$ret
.none:
    mov  rax, -1
endproc

; "2.5", "10%", "1.5gb", "200kb/s"   rcx = text, edx = AT_ type
; edx = 1 when all of it made sense.  rax = value in the unit of the field, rounded
; down, and r8d = 1 if that dropped something: "12.59%" is more than 125 tenths.
proc parse_amount
    mov  rsi, rcx
    mov  ebx, edx
    xor  edi, edi
    xor  r12d, r12d             ; digits seen
    xor  r13d, r13d             ; more digits than fit, not all zero
.whole:
    movzx eax, word [rsi]
    lea  ecx, [rax-'0']
    cmp  ecx, 9
    ja   .fraction
    cmp  r12d, 12
    jae  .bad
    imul rdi, rdi, 10
    add  rdi, rcx
    inc  r12d
    add  rsi, 2
    jmp  .whole
.fraction:
    imul rdi, rdi, 1000000      ; in millionths from here on
    cmp  eax, '.'
    jne  .digits
    add  rsi, 2
    mov  r8d, 100000
.fdigit:
    movzx eax, word [rsi]
    lea  ecx, [rax-'0']
    cmp  ecx, 9
    ja   .digits
    test r8d, r8d
    jnz  .place
    or   r13d, ecx
.place:
    imul ecx, r8d
    add  rdi, rcx
    mov  eax, r8d
    xor  edx, edx
    mov  ecx, 10
    div  ecx
    mov  r8d, eax
    inc  r12d
    add  rsi, 2
    jmp  .fdigit
.digits:
    test r12d, r12d
    jz   .bad
    movzx eax, word [rsi]
    mov  r8d, 1                 ; multiplier
    mov  r9d, 1000000           ; divisor
    on   ebx, AT_COUNT, .end
    cmp  ebx, AT_PERCENT
    jne  .bytes
    mov  r9d, 100000
    cmp  eax, '%'
    jne  .end
    add  rsi, 2
    jmp  .end
.bytes:
    mov  ecx, 20
    cmp  ebx, AT_MB
    je   .unit
    mov  ecx, 10
.unit:
    or   eax, 0x20
    xor  edx, edx
    cmp  eax, 'b'
    je   .named
    mov  edx, 10
    cmp  eax, 'k'
    je   .named
    mov  edx, 20
    cmp  eax, 'm'
    je   .named
    mov  edx, 30
    cmp  eax, 'g'
    je   .named
    mov  edx, 40
    cmp  eax, 't'
    jne  .shift
.named:
    mov  ecx, edx
    add  rsi, 2
    test edx, edx
    jz   .persecond
    movzx eax, word [rsi]
    or   eax, 0x20
    cmp  eax, 'b'
    jne  .persecond
    add  rsi, 2
.persecond:
    cmp  ebx, AT_KB             ; only a rate is per second
    jne  .shift
    mov  eax, [rsi]
    or   eax, 0x20<<16
    cmp  eax, '/' | ('s'<<16)
    jne  .shift
    add  rsi, 4
.shift:
    shl  r8, cl
.end:
    cmp  word [rsi], 0
    jne  .bad
    mov  rax, rdi
    mul  r8
    cmp  rdx, r9
    jae  .bad
    div  r9
    xor  r8d, r8d
    or   rdx, r13
    setnz r8b
    cmp  ebx, AT_COUNT          ; there is no such thing as 40.9 threads
    jne  .good
    test r8d, r8d
    jnz  .bad
.good:
    mov  edx, 1
    jmp  %$ret
.bad:
    xor  eax, eax
    xor  edx, edx
endproc

; rcx = page, rdx = item  ->  eax != 0 if every term holds
proc row_matches
    mov  rbx, rcx
    mov  rsi, rdx
    xor  r12d, r12d
    lea  r13, [g_terms]
.term:
    cmp  r12d, [g_nterms]
    jae  .hit
    cmp  dword [r13+FT.kind], FK_TEXT
    je   .text
    cmp  qword [rbx+PG.match], 0
    je   .text
    inv  [rbx+PG.match], rsi, r13
    test eax, eax
    jns  .judge
.text:                          ; anywhere in the row
    xor  edi, edi
.col:
    mov  word [g_cell], 0
    inv  [rbx+PG.text], rsi, rdi, &g_cell
    api  StrStrIW, &g_cell, &r13+FT.raw
    test rax, rax
    jnz  .found
    inc  edi
    cmp  rdi, [rbx+PG.ncols]
    jb   .col
    xor  eax, eax
    jmp  .judge
.found:
    mov  eax, 1
.judge:
    xor  eax, [r13+FT.neg]
    jz   %$ret
    add  r13, FT.size
    inc  r12d
    jmp  .term
.hit:
    mov  eax, 1
endproc

proc num_test                   ; rcx = value, rdx = FT*  ->  eax = 1 if it holds
    mov  r8, [rdx+FT.num]
    mov  r9d, [rdx+FT.op]
    xor  eax, eax
    cmp  dword [rdx+FT.part], 0
    je   .exact
    ; the limit lies between .num and .num+1, where no value can be
    on   r9d, OP_GT, .gt
    on   r9d, OP_GE, .gt
    cmp  r9d, OP_EQ
    jne  .le
    jmp  %$ret
.exact:
    on   r9d, OP_GT, .gt
    on   r9d, OP_LT, .lt
    on   r9d, OP_GE, .ge
    on   r9d, OP_LE, .le
    cmp  rcx, r8
    sete al
    jmp  %$ret
.gt:
    cmp  rcx, r8
    seta al
    jmp  %$ret
.lt:
    cmp  rcx, r8
    setb al
    jmp  %$ret
.ge:
    cmp  rcx, r8
    setae al
    jmp  %$ret
.le:
    cmp  rcx, r8
    setbe al
endproc

; PG.match of the Processes page: rcx = PR*, rdx = FT*
; eax = 1 holds, 0 does not, -1 not a field of this page
proc proc_match
    mov  rsi, rcx
    mov  rdi, rdx
    mov  eax, [rdi+FT.kind]
    on   eax, FK_CPU, .cpu
    on   eax, FK_GPU, .gpu
    on   eax, FK_MEM, .mem
    on   eax, FK_IO, .io
    on   eax, FK_THREADS, .threads
    on   eax, FK_HANDLES, .handles
    on   eax, FK_PID, .pid
    on   eax, FK_USER, .user
    on   eax, FK_NAME, .name
    on   eax, FK_PATH, .path
    on   eax, FK_CMD, .cmd
    on   eax, FK_STATUS, .status
    on   eax, FK_ARCH, .arch
    mov  eax, -1
    jmp  %$ret
.gpu:
    mov  ecx, [rsi+PR.gpu]
    jmp  .number
.cpu:
    mov  ecx, [rsi+PR.cpu]
    jmp  .number
.mem:
    mov  rcx, [rsi+PR.mem]
    jmp  .number
.io:
    mov  rcx, [rsi+PR.io]
    jmp  .number
.threads:
    mov  ecx, [rsi+PR.threads]
    jmp  .number
.handles:
    mov  ecx, [rsi+PR.handles]
    jmp  .number
.pid:
    mov  rcx, [rsi+PR.pid]
.number:
    inv  num_test, rcx, rdi
    jmp  %$ret
.user:
    lea  rcx, [rsi+PR.user]
    jmp  .contains
.name:
    lea  rcx, [rsi+PR.name]
    jmp  .contains
.path:
    lea  rcx, [rsi+PR.path]
    jmp  .contains
.cmd:
    lea  rcx, [rsi+PR.cmd]
    jmp  .contains
.status:
    api  lstrcmpiW, &rdi+FT.text, "hung"
    test eax, eax
    jz   .hung
    mov  word [g_cell], 0
    inv  proc_text, rsi, PC_STATUS, &g_cell
    lea  rcx, [g_cell]
.contains:
    api  StrStrIW, rcx, &rdi+FT.text
    test rax, rax
    setnz al
    movzx eax, al
    jmp  %$ret
.hung:
    test dword [rsi+PR.flags], PF_HUNG
    setnz al
    movzx eax, al
    jmp  %$ret
.arch:                          ; see arch_names
    mov  ecx, [rsi+PR.flags]
    and  ecx, PF_WOW|PF_X64
    xor  eax, eax
    cmp  rcx, [rdi+FT.num]
    sete al
endproc

proc filter_help
    api  MessageBoxW, [g_hwnd], &s_filterhelp, "Filter help", MB_OK|MB_ICONINFORMATION
endproc

section .rdata
align 2
s_filterhelp:
    dw __utf16__(`Type part of a name, or a condition. Several conditions narrow the list further.\n\n`)
    dw __utf16__(`chrome\t\tcontains "chrome"\n!chrome\t\tdoes not contain it\n"visual studio"\twords that belong together\n\n`)
    dw __utf16__(`cpu>10\t\tmore than 10% CPU\nmem>500mb\tmore than 500 MB of memory\ngpu>5\t\tmore than 5% of a graphics card\nio>1mb\t\tmore than 1 MB/s\n`)
    dw __utf16__(`threads>50\thandles>1000\npid:1234\t\tuser:system\nstatus:suspended\tstatus:hung\narch:x86\t\tpath:windows\ncmd:text\t\tname:text\nport:443\t\tstate:listening   (Network page)\n\n`)
    dw __utf16__(`Example: cpu>1 mem>200mb !user:system`), 0
