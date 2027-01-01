; ============================================================================
;  users.inc - signed-in sessions with their share of the machine
; ============================================================================

struc US
    .key    resq 1              ; session id + 1
    .icon   resd 1
    .id     resd 1
    .state  resd 1
    .procs  resd 1
    .cpu    resd 1
            resd 1
    .mem    resq 1
    .name   resw 128
    .client resw 64
    .size:
endstruc
MAXUSERS equ 64

section .bss
alignb 16
g_users    resb MAXUSERS*US.size
g_userrows resq MAXROWS
g_usertgt  resb US.size

section .rdata
align 8
user_cols:
    dqstr "User"
    dd 260, 0
    dqstr "Session"
    dd 72, 1
    dqstr "Status"
    dd 120, 0
    dqstr "Processes"
    dd 80, 1
    dqstr "CPU"
    dd 72, 1
    dqstr "Memory"
    dd 100, 1
    dqstr "Client"
    dd 160, 0
align 8
user_states:                    ; WTS_CONNECTSTATE_CLASS
    dqstr "Active"
    dqstr "Connected"
    dqstr "Connecting"
    dqstr "Shadowing"
    dqstr "Disconnected"
    dqstr "Idle"
    dqstr "Listening"
    dqstr "Resetting"
    dqstr "Down"
    dqstr "Initializing"

proc users_refresh
    local %$list, 8
    local %$n, 8
    local %$str, 8
    local %$cb, 8
    api  WTSEnumerateSessionsW, 0, 0, 1, &%$list, &%$n
    test eax, eax
    jz   %$ret
    mov  qword [pages+4*PG.size+PG.count], 0
    mov  qword [pages+4*PG.size+PG.left], 0
    mov  rsi, [%$list]
    mov  r12d, [%$n]
.session:
    test r12d, r12d
    jz   .free
    ; sessions without a user (services, listeners) are not shown
    mov  r13d, [rsi+WTS_SESSION_INFOW.SessionId]
    api  WTSQuerySessionInformationW, 0, r13d, 5, &%$str, &%$cb
    test eax, eax
    jz   .next
    mov  rbx, [%$str]
    cmp  word [rbx], 0
    je   .nouser
    cmp  qword [pages+4*PG.size+PG.count], MAXUSERS
    jb   .room
    inc  qword [pages+4*PG.size+PG.left]
    jmp  .nouser
.room:
    imul rdi, [pages+4*PG.size+PG.count], US.size
    lea  rax, [g_users]
    add  rdi, rax
    inv  mzero, rdi, US.size
    inv  str_fit, &rdi+US.name, rbx, 128
    lea  eax, [r13+1]
    mov  [rdi+US.key], rax
    mov  [rdi+US.id], r13d
    mov  eax, [rsi+WTS_SESSION_INFOW.State]
    mov  [rdi+US.state], eax
    mov  eax, [g_usericon]
    mov  [rdi+US.icon], eax
    ; totals over the session's processes
    lea  rcx, [g_procs]
    mov  rdx, [pages+PG.count]
.proc:
    test rdx, rdx
    jz   .summed
    cmp  [rcx+PR.session], r13d
    jne  .nextproc
    inc  dword [rdi+US.procs]
    mov  eax, [rcx+PR.cpu]
    add  [rdi+US.cpu], eax
    mov  rax, [rcx+PR.mem]
    add  [rdi+US.mem], rax
.nextproc:
    add  rcx, PR.size
    dec  rdx
    jmp  .proc
.summed:
    inc  qword [pages+4*PG.size+PG.count]
    api  WTSFreeMemory, rbx
    api  WTSQuerySessionInformationW, 0, r13d, 10, &%$str, &%$cb
    test eax, eax
    jz   .next
    mov  rbx, [%$str]
    inv  str_fit, &rdi+US.client, rbx, 64
.nouser:
    api  WTSFreeMemory, rbx
.next:
    add  rsi, WTS_SESSION_INFOW.size
    dec  r12d
    jmp  .session
.free:
    api  WTSFreeMemory, [%$list]
endproc

proc users_text                 ; rcx = US*, edx = col, r8 = buf
    mov  rbx, rcx
    mov  rdi, r8
    mov  r8d, [rbx+US.id]
    on   edx, 1, .number
    mov  r8d, [rbx+US.procs]
    on   edx, 3, .number
    on   edx, 4, .cpu
    on   edx, 5, .mem
    lea  rcx, [rbx+US.name]
    on   edx, 0, .copy
    lea  rcx, [rbx+US.client]
    on   edx, 6, .copy
    mov  eax, [rbx+US.state]
    cmp  eax, 9
    ja   %$ret
    lea  rcx, [user_states]
    mov  rcx, [rcx+rax*8]
.copy:
    mov  rdx, rcx
    inv  str_copy, rdi, rdx, 256
    jmp  %$ret
.number:
    api  wsprintfW, rdi, "%u", r8d
    jmp  %$ret
.cpu:
    inv  fmt_permille, rdi, dword [rbx+US.cpu]
    jmp  %$ret
.mem:
    inv  fmt_mb, rdi, [rbx+US.mem]
endproc

proc users_compare              ; rcx = a, rdx = b, r8d = col  ->  eax
    mov  rsi, rcx
    mov  rdi, rdx
    mov  ebx, US.name
    on   r8d, 0, .string
    mov  ebx, US.client
    on   r8d, 6, .string
    mov  rax, [rsi+US.mem]
    mov  rcx, [rdi+US.mem]
    on   r8d, 5, .number
    mov  ebx, US.id
    on   r8d, 1, .dword
    mov  ebx, US.state
    on   r8d, 2, .dword
    mov  ebx, US.procs
    on   r8d, 3, .dword
    mov  ebx, US.cpu
.dword:
    mov  eax, [rsi+rbx]
    mov  ecx, [rdi+rbx]
.number:
    xor  edx, edx
    cmp  rax, rcx
    seta dl
    sbb  edx, 0
    mov  eax, edx
    jmp  %$ret
.string:
    api  lstrcmpiW, &rsi+rbx, &rdi+rbx
endproc

proc users_heat                 ; rcx = US*, edx = col
    on   edx, 4, .cpu
    on   edx, 5, .mem
    xor  eax, eax
    jmp  %$ret
.cpu:
    mov  eax, [rcx+US.cpu]
    jmp  .scale
.mem:
    mov  rax, [rcx+US.mem]
    shr  rax, 26
.scale:
    mov  ecx, 170
    cmp  rax, rcx
    cmova rax, rcx
    test eax, eax
    jz   %$ret                  ; nothing used, no colour
    add  eax, 18
endproc

proc users_target
    inv  page_selected, &pages+4*PG.size
    test rax, rax
    jz   %$ret
    inv  mcopy, &g_usertgt, rax, US.size
    mov  eax, 1
endproc

proc users_menu
    inv  users_target
    test eax, eax
    jz   %$ret
    api  CreatePopupMenu
    mov  rbx, rax
    inv  menu_add, rbx, ID_US_DISC, "Disconnect", 0
    inv  menu_add, rbx, ID_US_LOGOFF, "Sign out", 0
    inv  menu_add, rbx, 0, 0, 0
    inv  menu_add, rbx, ID_COPY, `Copy row\tCtrl+C`, 0
    inv  menu_track, rbx
endproc

proc act_user                   ; ecx = 0 disconnect, 1 sign out
    local %$buf, 2100
    mov  r12d, ecx
    lstr rbx, `Disconnect "%s"?\n\nTheir programs keep running and they can sign in again to continue.`
    test ecx, ecx
    jz   .ask
    lstr rbx, `Sign out "%s"?\n\nAny unsaved data in their programs will be lost.`
.ask:
    api  wsprintfW, &%$buf, rbx, &g_usertgt+US.name
    api  MessageBoxW, [g_hwnd], &%$buf, "Task Manager", MB_YESNO|MB_ICONWARNING|MB_DEFBUTTON2
    cmp  eax, IDYES
    jne  %$ret
    mov  edx, [g_usertgt+US.id]
    test r12d, r12d
    jnz  .logoff
    api  WTSDisconnectSession, 0, edx, 0
    jmp  .check
.logoff:
    api  WTSLogoffSession, 0, edx, 0
.check:
    test eax, eax
    jnz  %$ret
    api  GetLastError
    inv  show_error, "The session could not be changed.", eax
endproc
