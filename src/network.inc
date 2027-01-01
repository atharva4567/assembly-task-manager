; ============================================================================
;  network.inc - open TCP and UDP endpoints, and the process behind each
; ============================================================================

struc NC
    .key    resq 1              ; hash of everything from .pid to .rscope
    .icon   resd 1
    .state  resd 1              ; MIB_TCP_STATE, 0 for UDP
    .pid    resd 1
    .proto  resd 1              ; NP_ bits
    .lport  resd 1              ; host byte order
    .rport  resd 1
    .laddr  resb 16
    .raddr  resb 16
    .lscope resd 1
    .rscope resd 1
    .first  resq 1              ; tick at which we first saw it
    .quiet  resd 1              ; was already there when the page opened
            resd 1
    .ctime  resq 1              ; when its process started, 0 = not in the snapshot
    .name   resw 64
    .size:
endstruc

NP_UDP    equ 1
NP_V6     equ 2
MAXCONN   equ 4096
CONN_SLOTS equ 16384
TCP_LISTENING equ 2
ERROR_INSUFFICIENT_BUFFER equ 122
NET_AWAY  equ 10000             ; not looked for this long: nothing counts as new

section .bss
alignb 16
g_conns    resb MAXCONN*NC.size
g_connold  resb MAXCONN*NC.size
g_connrows resq MAXROWS
g_connslot resd CONN_SLOTS      ; index + 1 into g_connold, by key
g_connkeys resq CONN_SLOTS      ; keys given out in this round
g_nettgt   resb NC.size
g_netbuf   resq 1
g_netlast  resq 1
g_netnow   resq 1
g_netsnap  resq 1               ; the snapshot (g_nowtick) this belongs to
g_netsize  resd 1
g_nconn    resd 1

section .rdata
align 8
net_cols:
    dqstr "Process"
    dd 180, 0
    dqstr "PID"
    dd 66, 1
    dqstr "Protocol"
    dd 80, 0
    dqstr "Local address"
    dd 200, 0
    dqstr "Remote address"
    dd 200, 0
    dqstr "State"
    dd 110, 0
    dqstr "Seen for"
    dd 90, 1
align 8
net_states:
    dq s_empty
    dqstr "Closed"
    dqstr "Listening"
    dqstr "Connecting"
    dqstr "Answering"
    dqstr "Connected"
    dqstr "Closing (1)"
    dqstr "Closing (2)"
    dqstr "Close wait"
    dqstr "Closing"
    dqstr "Last ack"
    dqstr "Time wait"
    dqstr "Deleted"
net_protos:
    dqstr "TCP"
    dqstr "UDP"
    dqstr "TCP v6"
    dqstr "UDP v6"

proc net_refresh                ; PG.refresh
    api  GetTickCount64
    mov  [g_netnow], rax
    ; index what was there last time, so that ages carry over
    inv  mzero, &g_connslot, CONN_SLOTS*4
    inv  mzero, &g_connkeys, CONN_SLOTS*8
    mov  r12d, [g_nconn]
    imul r8d, r12d, NC.size
    inv  mcopy, &g_connold, &g_conns, r8
    lea  rsi, [g_connold]
    lea  rdi, [g_connslot]
    xor  ebx, ebx
.index:
    cmp  ebx, r12d
    jae  .indexed
    mov  eax, [rsi+NC.key]
.slot:
    and  eax, CONN_SLOTS-1
    cmp  dword [rdi+rax*4], 0
    je   .put
    inc  eax
    jmp  .slot
.put:
    inc  ebx
    mov  [rdi+rax*4], ebx
    add  rsi, NC.size
    jmp  .index
.indexed:
    mov  dword [g_nconn], 0
    mov  qword [pages+PAGE_NET*PG.size+PG.left], 0
    inv  net_table, 2, 0        ; AF_INET
    inv  net_table, 23, 0       ; AF_INET6
    inv  net_table, 2, 1
    inv  net_table, 23, 1
    mov  rax, [g_netnow]
    mov  [g_netlast], rax
    mov  rax, [g_nowtick]
    mov  [g_netsnap], rax
    mov  eax, [g_nconn]
    mov  [pages+PAGE_NET*PG.size+PG.count], rax
    inv  dtl_netsync            ; its rows point into the records just replaced
endproc

; Add one of the four tables.   ecx = address family, edx = 1 for UDP
proc net_table
    local %$cb, 8
    mov  r12d, ecx
    mov  r13d, edx
    mov  r14d, 5                ; tries, the table can grow in between
.try:
    mov  eax, [g_netsize]
    mov  [%$cb], eax
    test r13d, r13d
    jnz  .udp
    api  GetExtendedTcpTable, [g_netbuf], &%$cb, 0, r12d, 5, 0 ; TCP_TABLE_OWNER_PID_ALL
    jmp  .asked
.udp:
    api  GetExtendedUdpTable, [g_netbuf], &%$cb, 0, r12d, 1, 0 ; UDP_TABLE_OWNER_PID
.asked:
    test eax, eax
    jz   .have
    cmp  eax, ERROR_INSUFFICIENT_BUFFER
    jne  %$ret
    dec  r14d
    jz   %$ret
    mov  eax, [%$cb]
    add  eax, 0x4000
    mov  [g_netsize], eax
    cmp  qword [g_netbuf], 0
    je   .alloc
    api  HeapFree, [g_heap], 0, [g_netbuf]
.alloc:
    api  HeapAlloc, [g_heap], 0, dword [g_netsize]
    mov  [g_netbuf], rax
    test rax, rax
    jnz  .try
    mov  dword [g_netsize], 0
    jmp  %$ret
.have:
    mov  rsi, [g_netbuf]
    test rsi, rsi
    jz   %$ret
    mov  r14d, [rsi]            ; rows
    add  rsi, 4
.row:
    test r14d, r14d
    jz   %$ret
    dec  r14d
    mov  eax, [g_nconn]
    cmp  eax, MAXCONN
    jb   .room
    lea  eax, [r14+1]           ; this one and the rest of the table
    add  [pages+PAGE_NET*PG.size+PG.left], rax
    jmp  %$ret
.room:
    imul eax, eax, NC.size
    lea  rbx, [g_conns]
    add  rbx, rax
    inv  mzero, rbx, NC.size
    mov  [rbx+NC.proto], r13d
    cmp  r12d, 2
    jne  .v6
    test r13d, r13d
    jnz  .udp4
    mov  eax, [rsi]             ; MIB_TCPROW_OWNER_PID
    mov  [rbx+NC.state], eax
    mov  eax, [rsi+4]
    mov  [rbx+NC.laddr], eax
    mov  eax, [rsi+8]
    mov  [rbx+NC.lport], eax
    mov  eax, [rsi+12]
    mov  [rbx+NC.raddr], eax
    mov  eax, [rsi+16]
    mov  [rbx+NC.rport], eax
    mov  eax, [rsi+20]
    mov  [rbx+NC.pid], eax
    add  rsi, 24
    jmp  .filled
.udp4:
    mov  eax, [rsi]             ; MIB_UDPROW_OWNER_PID
    mov  [rbx+NC.laddr], eax
    mov  eax, [rsi+4]
    mov  [rbx+NC.lport], eax
    mov  eax, [rsi+8]
    mov  [rbx+NC.pid], eax
    add  rsi, 12
    jmp  .filled
.v6:
    or   dword [rbx+NC.proto], NP_V6
    movups xmm0, [rsi]          ; both begin with address, scope and port
    movups [rbx+NC.laddr], xmm0
    mov  eax, [rsi+16]
    mov  [rbx+NC.lscope], eax
    mov  eax, [rsi+20]
    mov  [rbx+NC.lport], eax
    test r13d, r13d
    jnz  .udp6
    movups xmm0, [rsi+24]       ; MIB_TCP6ROW_OWNER_PID
    movups [rbx+NC.raddr], xmm0
    mov  eax, [rsi+40]
    mov  [rbx+NC.rscope], eax
    mov  eax, [rsi+44]
    mov  [rbx+NC.rport], eax
    mov  eax, [rsi+48]
    mov  [rbx+NC.state], eax
    mov  eax, [rsi+52]
    mov  [rbx+NC.pid], eax
    add  rsi, 56
    jmp  .filled
.udp6:
    mov  eax, [rsi+24]          ; MIB_UDP6ROW_OWNER_PID
    mov  [rbx+NC.pid], eax
    add  rsi, 28
.filled:
    movzx eax, word [rbx+NC.lport] ; ports arrive in network byte order
    xchg al, ah
    mov  [rbx+NC.lport], eax
    movzx eax, word [rbx+NC.rport]
    xchg al, ah
    mov  [rbx+NC.rport], eax
    cmp  dword [rbx+NC.state], TCP_LISTENING
    jne  .hash
    mov  dword [rbx+NC.rport], 0 ; means nothing while listening
.hash:
    mov  rdx, 0x9E3779B97F4A7C15
    xor  eax, eax
    xor  ecx, ecx
.mix:
    xor  rax, [rbx+NC.pid+rcx*8]
    imul rax, rdx
    mov  r8, rax
    shr  r8, 32
    xor  rax, r8
    inc  ecx
    cmp  ecx, (NC.first-NC.pid)/8
    jb   .mix
    lea  rdi, [g_connkeys]      ; one socket can be bound several times over
.unique:
    mov  ecx, eax
.taken:
    and  ecx, CONN_SLOTS-1
    mov  r8, [rdi+rcx*8]
    test r8, r8
    jz   .give
    inc  ecx
    cmp  r8, rax
    jne  .taken
    imul rax, rdx
    inc  rax
    jmp  .unique
.give:
    mov  [rdi+rcx*8], rax
    mov  [rbx+NC.key], rax

    mov  rcx, [g_netnow]        ; new, unless the last look had it as well
    mov  [rbx+NC.first], rcx
    sub  rcx, [g_netlast]
    cmp  rcx, NET_AWAY
    jb   .find
    mov  dword [rbx+NC.quiet], 1
.find:
    lea  rdi, [g_connslot]
    lea  r9, [g_connold]
    mov  r8, rax
.probe:
    and  eax, CONN_SLOTS-1
    mov  edx, [rdi+rax*4]
    test edx, edx
    jz   .owner
    dec  edx
    imul edx, edx, NC.size
    cmp  [r9+rdx+NC.key], r8
    je   .known
    inc  eax
    jmp  .probe
.known:
    mov  rax, [r9+rdx+NC.first]
    mov  [rbx+NC.first], rax
    mov  eax, [r9+rdx+NC.quiet]
    mov  [rbx+NC.quiet], eax
.owner:
    mov  eax, [g_deficon]
    mov  [rbx+NC.icon], eax
    mov  ecx, [rbx+NC.pid]
    lstr rdi, "No process"      ; closed by its owner, winding down
    test ecx, ecx
    jz   .named
    inv  proc_bypid, rcx
    lstr rdi, "Unknown"
    test rax, rax
    jz   .named
    mov  ecx, [rax+PR.icon]
    mov  [rbx+NC.icon], ecx
    mov  rcx, [rax+PR.ctime]
    mov  [rbx+NC.ctime], rcx
    lea  rdi, [rax+PR.name]
.named:
    inv  str_fit, &rbx+NC.name, rdi, 64
    inc  dword [g_nconn]
    jmp  .row
endproc

; Address and port as text.   rcx = NC*, edx = 1 for the remote end, r8 = buf
proc net_address
    local %$len, 8
    mov  rbx, rcx
    mov  rdi, r8
    mov  word [rdi], 0
    mov  dword [%$len], 64
    lea  rsi, [rbx+NC.laddr]
    mov  r12d, [rbx+NC.lport]
    mov  r13d, [rbx+NC.lscope]
    test edx, edx
    jz   .chosen
    test dword [rbx+NC.proto], NP_UDP ; has no fixed other end
    jnz  %$ret
    cmp  dword [rbx+NC.state], TCP_LISTENING
    je   %$ret
    lea  rsi, [rbx+NC.raddr]
    mov  r12d, [rbx+NC.rport]
    mov  r13d, [rbx+NC.rscope]
.chosen:
    movzx eax, r12w
    xchg al, ah
    mov  r12d, eax
    test dword [rbx+NC.proto], NP_V6
    jnz  .v6
    api  RtlIpv4AddressToStringExW, rsi, r12d, rdi, &%$len
    jmp  %$ret
.v6:
    api  RtlIpv6AddressToStringExW, rsi, r13d, r12d, rdi, &%$len
endproc

proc net_text                   ; rcx = NC*, edx = col, r8 = buf
    mov  rbx, rcx
    mov  rdi, r8
    lea  rcx, [rbx+NC.name]
    on   edx, 0, .copy
    on   edx, 1, .pid
    on   edx, 2, .proto
    on   edx, 3, .local
    on   edx, 4, .remote
    on   edx, 5, .state
    mov  rdx, [g_netnow]
    sub  rdx, [rbx+NC.first]
    inv  fmt_uptime, rdi, rdx
    jmp  %$ret
.pid:
    mov  r8d, [rbx+NC.pid]
    test r8d, r8d
    jz   %$ret
    api  wsprintfW, rdi, "%u", r8d
    jmp  %$ret
.proto:
    mov  eax, [rbx+NC.proto]
    lea  rcx, [net_protos]
    mov  rcx, [rcx+rax*8]
    jmp  .copy
.local:
    inv  net_address, rbx, 0, rdi
    jmp  %$ret
.remote:
    inv  net_address, rbx, 1, rdi
    jmp  %$ret
.state:
    mov  eax, [rbx+NC.state]
    cmp  eax, 12
    ja   %$ret
    lea  rcx, [net_states]
    mov  rcx, [rcx+rax*8]
.copy:
    mov  rdx, rcx
    inv  str_copy, rdi, rdx, 128
endproc

proc net_compare                ; rcx = a, rdx = b, r8d = col  ->  eax
    mov  rsi, rcx
    mov  rdi, rdx
    on   r8d, 0, .name
    mov  ebx, NC.pid
    on   r8d, 1, .number
    mov  ebx, NC.proto
    on   r8d, 2, .number
    mov  ebx, NC.state
    on   r8d, 5, .number
    mov  ebx, NC.laddr
    mov  r9d, NC.lport
    on   r8d, 3, .address
    mov  ebx, NC.raddr
    mov  r9d, NC.rport
    on   r8d, 4, .address
    mov  rax, [rdi+NC.first]    ; the youngest is the smallest age
    mov  rcx, [rsi+NC.first]
    jmp  .order
.address:                       ; v4 before v6, then in reading order
    mov  eax, [rsi+NC.proto]
    mov  ecx, [rdi+NC.proto]
    and  eax, NP_V6
    and  ecx, NP_V6
    cmp  eax, ecx
    jne  .order
    mov  rax, [rsi+rbx]
    mov  rcx, [rdi+rbx]
    bswap rax
    bswap rcx
    cmp  rax, rcx
    jne  .order
    mov  rax, [rsi+rbx+8]
    mov  rcx, [rdi+rbx+8]
    bswap rax
    bswap rcx
    cmp  rax, rcx
    jne  .order
    mov  ebx, r9d
.number:
    mov  eax, [rsi+rbx]
    mov  ecx, [rdi+rbx]
.order:
    xor  edx, edx
    cmp  rax, rcx
    seta dl
    sbb  edx, 0
    mov  eax, edx
    jmp  %$ret
.name:
    api  lstrcmpiW, &rsi+NC.name, &rdi+NC.name
endproc

proc net_tint                   ; rcx = NC*, edx = background  ->  eax
    mov  eax, edx
    cmp  dword [set_hilite], 0
    je   %$ret
    cmp  dword [rcx+NC.quiet], 0
    jne  %$ret
    mov  r8, [g_netnow]
    sub  r8, [rcx+NC.first]
    cmp  r8, NEW_MS
    jae  %$ret
    inv  blend, edx, TINT_GREEN, 56
endproc

proc net_match                  ; rcx = NC*, rdx = FT*  ->  eax = 1 / 0 / -1
    mov  rsi, rcx
    mov  rdi, rdx
    mov  eax, [rdi+FT.kind]
    on   eax, FK_PID, .pid
    on   eax, FK_PORT, .port
    on   eax, FK_NAME, .name
    on   eax, FK_STATUS, .status
    mov  eax, -1
    jmp  %$ret
.pid:
    mov  ecx, [rsi+NC.pid]
    inv  num_test, rcx, rdi
    jmp  %$ret
.port:                          ; at either end
    mov  ecx, [rsi+NC.lport]
    inv  num_test, rcx, rdi
    test eax, eax
    jnz  %$ret
    mov  ecx, [rsi+NC.rport]
    test ecx, ecx
    jz   %$ret
    inv  num_test, rcx, rdi
    jmp  %$ret
.name:
    lea  rcx, [rsi+NC.name]
    jmp  .contains
.status:
    mov  word [g_cell], 0
    inv  net_text, rsi, 5, &g_cell
    lea  rcx, [g_cell]
.contains:
    api  StrStrIW, rcx, &rdi+FT.text
    test rax, rax
    setnz al
    movzx eax, al
endproc

proc net_target                 ; eax = 1 when a connection is selected
    inv  page_selected, &pages+PAGE_NET*PG.size
    test rax, rax
    jz   %$ret
    inv  mcopy, &g_nettgt, rax, NC.size
    mov  eax, 1
endproc

proc net_menu
    inv  net_target
    test eax, eax
    jz   %$ret
    api  CreatePopupMenu
    mov  rbx, rax
    xor  esi, esi
    cmp  dword [g_nettgt+NC.pid], 0
    jne  .owned
    mov  esi, MI_GRAY
.owned:
    inv  menu_add, rbx, ID_GOTOPROC, "Go to process", esi
    inv  menu_add, rbx, ID_NET_ONLY, "Only this process", esi
    inv  menu_add, rbx, 0, 0, 0
    inv  net_address, &g_nettgt, 1, &g_cell
    xor  esi, esi
    cmp  word [g_cell], 0
    jne  .remote
    mov  esi, MI_GRAY
.remote:
    inv  menu_add, rbx, ID_NET_COPYLOC, "Copy local address", 0
    inv  menu_add, rbx, ID_NET_COPYREM, "Copy remote address", esi
    inv  menu_add, rbx, ID_COPY, `Copy row\tCtrl+C`, 0
    inv  menu_track, rbx
endproc

proc act_net                    ; ecx = command, on g_nettgt
    local %$text, 256
    on   ecx, ID_GOTOPROC, .goto
    on   ecx, ID_NET_ONLY, .only
    xor  edx, edx
    on   ecx, ID_NET_COPYLOC, .copy
    mov  edx, 1
    cmp  ecx, ID_NET_COPYREM
    jne  %$ret
.copy:
    inv  net_address, &g_nettgt, edx, &%$text
    inv  copy_text, &%$text
    jmp  %$ret
.goto:
    mov  ecx, [g_nettgt+NC.pid]
    test ecx, ecx
    jz   %$ret
    inv  goto_process, rcx
    jmp  %$ret
.only:                          ; once more takes the filter away again
    mov  r8d, [g_nettgt+NC.pid]
    test r8d, r8d
    jz   %$ret
    api  wsprintfW, &%$text, "pid:%u", r8d
    api  lstrcmpiW, &%$text, &g_filter
    lea  rdx, [%$text]
    test eax, eax
    jnz  .set
    lea  rdx, [s_empty]
.set:
    api  SetWindowTextW, [g_search], rdx
endproc
