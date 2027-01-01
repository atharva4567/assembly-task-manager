; ============================================================================
;  services.inc - Windows services: list, start, stop, restart
; ============================================================================

struc SV
    .key     resq 1             ; hash of the service name
    .icon    resd 1
    .state   resd 1
    .name    resq 1             ; into g_svcbuf
    .display resq 1
    .pid     resd 1
    .start   resd 1             ; SERVICE_*_START, bit 8 = delayed
    .accept  resd 1
             resd 1
    .size:
endstruc
MAXSVC equ 2048

section .bss
alignb 16
g_svcs     resb MAXSVC*SV.size
g_svcrows  resq MAXROWS
g_svcbuf   resq 1
g_svcsize  resd 1
g_svcpid   resd 1
g_svcname  resw 260             ; service being acted upon
g_workername resw 260           ; immutable until WM_APP_SVCDONE
g_svcbusy  resd 1
g_scm      resq 1
g_svcfresh resd 1               ; start types must be read again

section .rdata
align 8
svc_cols:
    dqstr "Name"
    dd 230, 0
    dqstr "PID"
    dd 66, 1
    dqstr "Status"
    dd 100, 0
    dqstr "Startup type"
    dd 150, 0
    dqstr "Description"
    dd 460, 0
align 8
svc_states:
    dqstr "Stopped"
    dqstr "Starting"
    dqstr "Stopping"
    dqstr "Running"
    dqstr "Resuming"
    dqstr "Pausing"
    dqstr "Paused"
svc_starts:
    dqstr "Boot"
    dqstr "System"
    dqstr "Automatic"
    dqstr "Manual"
    dqstr "Disabled"

proc svc_refresh
    local %$need, 8
    local %$n, 8
    local %$resume, 8
    cmp  qword [g_scm], 0
    jne  .haveman
    api  OpenSCManagerW, 0, 0, SC_MANAGER_CONNECT|SC_MANAGER_ENUMERATE_SERVICE
    mov  [g_scm], rax
    test rax, rax
    jz   %$ret
.haveman:
    cmp  qword [g_svcbuf], 0
    jne  .query
    mov  dword [g_svcsize], 0x40000 ; the API accepts at most 256 KB
    api  HeapAlloc, [g_heap], 0, dword [g_svcsize]
    mov  [g_svcbuf], rax
    test rax, rax
    jz   %$ret
.query:
    xor  r15d, r15d             ; how many are left out
    mov  dword [%$resume], 0
    api  EnumServicesStatusExW, [g_scm], 0, SERVICE_WIN32, SERVICE_STATE_ALL, [g_svcbuf], dword [g_svcsize], &%$need, &%$n, &%$resume, 0
    test eax, eax
    jnz  .have
    api  GetLastError
    cmp  eax, ERROR_MORE_DATA
    jne  %$ret
    inv  svc_rest, dword [%$resume] ; more data: show what fits
    mov  r15d, eax
.have:
    mov  rsi, [g_svcbuf]
    mov  r12d, [%$n]
    cmp  r12d, MAXSVC
    jbe  .fits
    lea  r15d, [r15+r12-MAXSVC]
    mov  r12d, MAXSVC
.fits:
    mov  [pages+5*PG.size+PG.left], r15
    lea  rbx, [g_svcs]
    xor  r13d, r13d
.service:
    cmp  r13, r12
    jae  .done
    mov  rax, [rsi+ENUM_SERVICE_STATUS_PROCESSW.lpServiceName]
    mov  [rbx+SV.name], rax
    mov  rcx, [rsi+ENUM_SERVICE_STATUS_PROCESSW.lpDisplayName]
    mov  [rbx+SV.display], rcx
    mov  r14d, [rbx+SV.state]   ; what it was at the last look
    mov  eax, [rsi+ENUM_SERVICE_STATUS_PROCESSW.ServiceStatusProcess+SERVICE_STATUS_PROCESS.dwCurrentState]
    mov  [rbx+SV.state], eax
    mov  eax, [rsi+ENUM_SERVICE_STATUS_PROCESSW.ServiceStatusProcess+SERVICE_STATUS_PROCESS.dwProcessId]
    mov  [rbx+SV.pid], eax
    mov  eax, [rsi+ENUM_SERVICE_STATUS_PROCESSW.ServiceStatusProcess+SERVICE_STATUS_PROCESS.dwControlsAccepted]
    mov  [rbx+SV.accept], eax
    mov  eax, [g_svcicon]
    mov  [rbx+SV.icon], eax
    inv  str_hash, [rbx+SV.name], 0
    ; the enumeration order is stable, so a matching key in this slot means the
    ; start type read earlier still belongs to the same service
    cmp  rax, [rbx+SV.key]
    jne  .config
    inv  svc_changed, rbx, r14d
    mov  rax, [rbx+SV.key]
    cmp  dword [g_svcfresh], 0
    je   .next
.config:
    mov  [rbx+SV.key], rax
    inv  svc_starttype, [rbx+SV.name]
    mov  [rbx+SV.start], eax
.next:
    add  rbx, SV.size
    add  rsi, ENUM_SERVICE_STATUS_PROCESSW.size
    inc  r13
    jmp  .service
.done:
    mov  dword [g_svcfresh], 0
    mov  [pages+5*PG.size+PG.count], r12
endproc

; Count the services behind those that fitted.   ecx = where to go on  ->  eax
proc svc_rest
    local %$need, 8
    local %$n, 8
    local %$resume, 8
    mov  [%$resume], ecx
    xor  esi, esi
    api  HeapAlloc, [g_heap], 0, dword [g_svcsize]
    test rax, rax
    jz   .done
    mov  rbx, rax
.more:
    mov  dword [%$n], 0
    api  EnumServicesStatusExW, [g_scm], 0, SERVICE_WIN32, SERVICE_STATE_ALL, rbx, dword [g_svcsize], &%$need, &%$n, &%$resume, 0
    mov  edi, eax
    api  GetLastError
    test edi, edi
    jnz  .counted
    cmp  eax, ERROR_MORE_DATA
    jne  .free
.counted:
    add  esi, [%$n]
    test edi, edi
    jnz  .free
    cmp  dword [%$n], 0
    jne  .more
.free:
    api  HeapFree, [g_heap], 0, rbx
.done:
    mov  eax, esi
endproc

proc svc_changed                ; rcx = SV*, edx = state before: note it in the timeline
    mov  rbx, rcx
    mov  eax, [rbx+SV.state]
    cmp  eax, edx
    je   %$ret
    mov  ecx, EV_SVCUP
    cmp  eax, SERVICE_RUNNING
    je   .add
    mov  ecx, EV_SVCDOWN
    cmp  eax, SERVICE_STOPPED
    jne  %$ret                  ; only on its way
.add:
    inv  ev_add, ecx, [rbx+SV.name], dword [rbx+SV.pid], dword [rbx+SV.icon]
    mov  rsi, rax
    inv  str_fit, &rsi+EV.detail, [rbx+SV.display], 200
    mov  ecx, [rbx+SV.pid]
    test ecx, ecx
    jz   %$ret
    inv  proc_bypid, rcx
    test rax, rax
    jz   %$ret
    mov  rax, [rax+PR.ctime]
    mov  [rsi+EV.ctime], rax
endproc

proc svc_starttype              ; rcx = service name  ->  eax = start type
    local %$need, 8
    local %$delayed, 8
    local %$cfg, 3000
    mov  rbx, rcx
    api  OpenServiceW, [g_scm], rbx, SERVICE_QUERY_CONFIG
    test rax, rax
    jz   .unknown
    mov  rbx, rax
    mov  esi, 0xFF
    api  QueryServiceConfigW, rbx, &%$cfg, 3000, &%$need
    test eax, eax
    jz   .close
    mov  esi, [%$cfg+QUERY_SERVICE_CONFIGW.dwStartType]
    cmp  esi, SERVICE_AUTO_START
    jne  .close
    mov  dword [%$delayed], 0
    api  QueryServiceConfig2W, rbx, 3, &%$delayed, 8, &%$need
    cmp  dword [%$delayed], 0
    je   .close
    or   esi, 0x100
.close:
    api  CloseServiceHandle, rbx
    mov  eax, esi
    jmp  %$ret
.unknown:
    mov  eax, 0xFF
endproc

proc svc_text                   ; rcx = SV*, edx = col, r8 = buf
    mov  rbx, rcx
    mov  rdi, r8
    mov  rcx, [rbx+SV.name]
    on   edx, 0, .copy
    mov  rcx, [rbx+SV.display]
    on   edx, 4, .copy
    on   edx, 1, .pid
    on   edx, 3, .start
    mov  eax, [rbx+SV.state]
    dec  eax
    cmp  eax, 6
    ja   %$ret
    lea  rcx, [svc_states]
    mov  rcx, [rcx+rax*8]
.copy:
    mov  rdx, rcx
    inv  str_copy, rdi, rdx, 1024
    jmp  %$ret
.pid:
    mov  r8d, [rbx+SV.pid]
    test r8d, r8d
    jz   %$ret
    api  wsprintfW, rdi, "%u", r8d
    jmp  %$ret
.start:
    lstr rcx, "Automatic (delayed)"
    test dword [rbx+SV.start], 0x100
    jnz  .copy
    mov  eax, [rbx+SV.start]
    cmp  eax, 4
    ja   %$ret
    lea  rcx, [svc_starts]
    mov  rcx, [rcx+rax*8]
    jmp  .copy
endproc

proc svc_compare                ; rcx = a, rdx = b, r8d = col  ->  eax
    mov  rsi, rcx
    mov  rdi, rdx
    mov  ebx, SV.name
    on   r8d, 0, .string
    mov  ebx, SV.display
    on   r8d, 4, .string
    mov  ebx, SV.pid
    on   r8d, 1, .number
    mov  ebx, SV.state
    on   r8d, 2, .number
    mov  ebx, SV.start
.number:
    mov  eax, [rsi+rbx]
    mov  ecx, [rdi+rbx]
    xor  edx, edx
    cmp  eax, ecx
    seta dl
    sbb  edx, 0
    mov  eax, edx
    jmp  %$ret
.string:
    api  lstrcmpiW, [rsi+rbx], [rdi+rbx]
endproc

proc svc_target                 ; eax = 1 when a service is selected
    inv  page_selected, &pages+5*PG.size
    test rax, rax
    jz   %$ret
    mov  rbx, rax
    mov  eax, [rbx+SV.pid]
    mov  [g_svcpid], eax
    inv  str_copy, &g_svcname, [rbx+SV.name], 260
    mov  eax, 1
endproc

proc svc_menu
    inv  svc_target
    test eax, eax
    jz   %$ret
    api  CreatePopupMenu
    mov  rbx, rax
    inv  cmd_enabled, ID_SV_START
    xor  eax, 1
    lea  r9d, [rax*MI_GRAY]
    inv  menu_add, rbx, ID_SV_START, "Start", r9d
    inv  cmd_enabled, ID_SV_STOP
    xor  eax, 1
    lea  esi, [rax*MI_GRAY]
    inv  menu_add, rbx, ID_SV_STOP, "Stop", esi
    inv  cmd_enabled, ID_SV_RESTART
    xor  eax, 1
    lea  esi, [rax*MI_GRAY]
    inv  menu_add, rbx, ID_SV_RESTART, "Restart", esi
    inv  menu_add, rbx, 0, 0, 0
    xor  r9d, r9d
    cmp  dword [g_svcpid], 0
    jne  .goto
    mov  r9d, MI_GRAY
.goto:
    inv  menu_add, rbx, ID_GOTOPROC, "Go to process", r9d
    inv  menu_add, rbx, ID_SV_MMC, "Open Services", 0
    inv  menu_add, rbx, ID_COPY, `Copy row\tCtrl+C`, 0
    inv  menu_track, rbx
endproc

CONFIG_MAX    equ 8192          ; the most QueryServiceConfig ever needs
SVC_UNTOUCHED equ 0x10000       ; how far a failed restart got, added to the command
SVC_STOPPED   equ 0x20000
ERROR_NOT_ENOUGH_MEMORY equ 8
ERROR_SERVICE_DISABLED  equ 1058

; Starting and stopping can take many seconds, so it happens on a thread that
; reports back with WM_APP_SVCDONE.   ecx = ID_SV_START / STOP / RESTART
proc act_service
    mov  r12d, ecx
    mov  eax, 1
    xchg eax, [g_svcbusy]
    test eax, eax
    jnz  .busy
    inv  str_copy, &g_workername, &g_svcname, 260
    api  CreateThread, 0, 0, &svc_worker, r12, 0, 0
    test rax, rax
    jz   .failed
    api  CloseHandle, rax
    inv  invalidate_header
    jmp  %$ret
.failed:
    api  GetLastError
    mov  dword [g_svcbusy], 0
    inv  show_error, "Unable to launch the service operation.", eax
    jmp  %$ret
.busy:
    api  MessageBoxW, [g_hwnd], "Another service operation is still in progress.", "Task Manager", MB_OK|MB_ICONINFORMATION
endproc

; Can this service be started once it is stopped?  The list may be out of date, so
; this asks Windows.   rcx = handle with SERVICE_QUERY_CONFIG  ->  eax = 0 or error
proc svc_startable
    local %$need, 8
    mov  rbx, rcx
    mov  esi, ERROR_NOT_ENOUGH_MEMORY
    api  HeapAlloc, [g_heap], 0, CONFIG_MAX
    test rax, rax
    jz   .done
    mov  rdi, rax
    api  QueryServiceConfigW, rbx, rdi, CONFIG_MAX, &%$need
    test eax, eax
    jnz  .have
    api  GetLastError
    mov  esi, eax
    jmp  .free
.have:
    xor  esi, esi
    mov  ecx, ERROR_SERVICE_DISABLED
    cmp  dword [rdi+QUERY_SERVICE_CONFIGW.dwStartType], SERVICE_DISABLED
    cmove esi, ecx
.free:
    api  HeapFree, [g_heap], 0, rdi
.done:
    mov  eax, esi
endproc

proc svc_worker                 ; rcx = command id
    local %$st, 64
    local %$need, 8
    mov  r12d, ecx
    xor  esi, esi               ; error
    xor  ebx, ebx
    api  OpenSCManagerW, 0, 0, SC_MANAGER_CONNECT
    mov  rdi, rax
    test rax, rax
    jz   .error
    mov  r8d, SERVICE_QUERY_STATUS|SERVICE_START
    cmp  r12d, ID_SV_START
    je   .open
    mov  r8d, SERVICE_QUERY_STATUS|SERVICE_STOP
    cmp  r12d, ID_SV_STOP
    je   .open
    mov  r8d, SERVICE_QUERY_CONFIG|SERVICE_QUERY_STATUS|SERVICE_STOP|SERVICE_START
.open:
    api  OpenServiceW, rdi, &g_workername, r8d
    mov  rbx, rax
    test rax, rax
    jz   .error
    cmp  r12d, ID_SV_START
    je   .start
    cmp  r12d, ID_SV_RESTART
    jne  .stop
    inv  svc_startable, rbx     ; before anything is stopped
    test eax, eax
    jz   .stop
    mov  esi, eax
    or   r12d, SVC_UNTOUCHED
    jmp  .close
.stop:
    api  ControlService, rbx, SERVICE_CONTROL_STOP, &%$st
    test eax, eax
    jz   .error
    mov  r13d, 100              ; up to 20 seconds
.wait:
    api  QueryServiceStatusEx, rbx, 0, &%$st, SERVICE_STATUS_PROCESS.size, &%$need
    test eax, eax
    jz   .error
    cmp  dword [%$st+SERVICE_STATUS_PROCESS.dwCurrentState], SERVICE_STOPPED
    je   .stopped
    api  Sleep, 200
    dec  r13d
    jnz  .wait
    mov  esi, ERROR_SERVICE_REQUEST_TIMEOUT
    jmp  .close
.stopped:
    cmp  r12d, ID_SV_RESTART
    jne  .close
    or   r12d, SVC_STOPPED
.start:
    api  StartServiceW, rbx, 0, 0
    test eax, eax
    jnz  .close
.error:
    api  GetLastError
    mov  esi, eax
.close:
    test rbx, rbx
    jz   .closeman
    api  CloseServiceHandle, rbx
.closeman:
    test rdi, rdi
    jz   .post
    api  CloseServiceHandle, rdi
.post:
    api  PostMessageW, [g_hwnd], WM_APP_SVCDONE, rsi, r12
    xor  eax, eax
endproc
