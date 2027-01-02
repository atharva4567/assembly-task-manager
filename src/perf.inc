; ============================================================================
;  perf.inc - system counters, history and the Performance page
; ============================================================================

HIST     equ 61                 ; samples kept, 60 intervals
MAXPI    equ 14
MAXCORE  equ 64
NODATA   equ 0xFFFFFFFF

PT_CPU   equ 0
PT_MEM   equ 1
PT_DISK  equ 2
PT_NET   equ 3
PT_GPU   equ 4

struc PI
    .type    resd 1
    .index   resd 1             ; disk number / interface index
    .luid    resq 1
    .handle  resq 1
    .util    resd 1             ; tenths of a percent
    .seen    resd 1             ; network: up in the last sample
    .wasup   resd 1             ; for the timeline
             resd 1
    .r1      resq 1             ; read / receive, bytes per second
    .r2      resq 1             ; write / send
    .p       resq 5             ; counters at the last sample
    .cap     resq 1             ; bytes, or link speed in bit/s
    .bus     resd 1             ; storage bus type / interface type
    .hdd     resd 1             ; 0 unknown, 1 spinning, 2 solid state
    .ha      resd HIST          ; utilisation / receive
    .hb      resd HIST          ; kernel time / send
    .hc      resd HIST          ; disk read
    .hd      resd HIST          ; disk write
    .name    resw 88
    .model   resw 160
    .size:
endstruc

struc GD                        ; one graph
    .x      resd 1
    .y      resd 1
    .w      resd 1
    .h      resd 1
    .max    resd 1
    .color  resd 1
    .ha     resq 1
    .hb     resq 1
    .grid   resd 1
            resd 1
    .size:
endstruc

section .bss
alignb 16
g_pi        resb MAXPI*PI.size
g_npi       resd 1
g_pisel     resd 1
g_piscroll  resd 1
g_cpuview   resd 1              ; 1 = one graph per logical processor
g_plast     resq 1
g_cputotal  resd 1
g_memload   resd 1
g_disktotal resd 1
g_nettotal  resq 1
g_ncpu      resq 1
g_ncores    resd 1
g_mhz       resd 1
g_basemhz   resd 1
g_cores     resd 1
g_l1        resq 1
g_l2        resq 1
g_l3        resq 1
g_virt      resq 1              ; string
g_dimmspeed resd 1
g_dimmused  resd 1
g_dimmslots resd 1
g_dimmform  resd 1
alignb 16
g_cpubuf    resb MAXCORE*48
g_coreprev  resq MAXCORE*3      ; idle, kernel, user
g_corehist  resd MAXCORE*HIST
g_ms        resb MEMORYSTATUSEX.size
alignb 8
g_pinfo     resb PERFORMANCE_INFORMATION.size
alignb 8
g_gd        resb GD.size
g_gfx       resq 1
g_pts       resd (HIST+2)*2
g_num       resw 256
g_gdiptoken resq 1

; ------------------------------------------------------------- history ----

proc hist_push                  ; rcx = history, edx = value
    mov  ebx, edx
    lea  rdi, [rcx]
    lea  rsi, [rcx+4]
    mov  ecx, HIST-1
    rep  movsd
    mov  [rdi], ebx
endproc

proc hist_init                  ; rcx = history, edx = dwords
    mov  rdi, rcx
    mov  ecx, edx
    mov  eax, NODATA
    rep  stosd
endproc

proc hist_max                   ; rcx = history, edx = start value  ->  eax
    mov  eax, edx
    mov  edx, HIST
.next:
    mov  r8d, [rcx]
    cmp  r8d, NODATA
    je   .skip
    cmp  r8d, eax
    cmova eax, r8d
.skip:
    add  rcx, 4
    dec  edx
    jnz  .next
endproc

; rcx = new counter, rdx = ptr to old counter, r8 = elapsed (100 ns)
; rax = units per second; stores the new counter
proc rate_update
    mov  rax, rcx
    sub  rax, [rdx]
    mov  [rdx], rcx
    js   .zero
    test r8, r8
    jz   .zero
    mov  ecx, 10000000
    mul  rcx
    cmp  rdx, r8
    jae  .zero
    div  r8
    jmp  %$ret
.zero:
    xor  eax, eax
endproc

; ---------------------------------------------------------- static info ----

; rcx = type  ->  rax = new PI*, or 0 when full
proc pi_new
    mov  ebx, ecx
    mov  eax, [g_npi]
    cmp  eax, MAXPI
    jae  .full
    inc  dword [g_npi]
    imul eax, eax, PI.size
    lea  rsi, [g_pi]
    add  rsi, rax
    inv  mzero, rsi, PI.size
    mov  [rsi+PI.type], ebx
    inv  hist_init, &rsi+PI.ha, HIST*4
    mov  rax, rsi
    jmp  %$ret
.full:
    xor  eax, eax
endproc

proc perf_init
    local %$len, 8
    api  QueryPerformanceFrequency, &g_qpf
    inv  hist_init, &g_corehist, MAXCORE*HIST

    inv  pi_new, PT_CPU
    mov  rbx, rax
    inv  str_copy, &rbx+PI.name, "CPU", 80
    mov  dword [%$len], 318
    api  RegGetValueW, HKEY_LOCAL_MACHINE, `HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0`, "ProcessorNameString", RRF_RT_REG_SZ, 0, &rbx+PI.model, &%$len
    api  StrTrimW, &rbx+PI.model, " "
    mov  dword [%$len], 4
    api  RegGetValueW, HKEY_LOCAL_MACHINE, `HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0`, "~MHz", RRF_RT_REG_DWORD, 0, &g_basemhz, &%$len
    inv  cpu_topology

    inv  pi_new, PT_MEM
    mov  rbx, rax
    inv  str_copy, &rbx+PI.name, "Memory", 80
    mov  dword [g_ms+MEMORYSTATUSEX.dwLength], MEMORYSTATUSEX.size
    api  GlobalMemoryStatusEx, &g_ms
    inv  smbios_memory
    mov  qword [%$len], 0
    api  GetPhysicallyInstalledSystemMemory, &%$len
    mov  rax, [%$len]
    shl  rax, 10
    mov  [rbx+PI.cap], rax
    test rax, rax
    jnz  .installed
    mov  rax, [g_ms+MEMORYSTATUSEX.ullTotalPhys]
.installed:
    inv  fmt_bytes, &rbx+PI.model, rax, &s_empty

    xor  esi, esi
.disk:
    inv  disk_open, esi
    inc  esi
    cmp  esi, 32
    jb   .disk
    inv  gpu_start
endproc

proc cpu_topology
    local %$len, 8
    api  GetActiveProcessorCount, 0xFFFF
    mov  eax, eax
    mov  [g_ncpu], rax
    mov  dword [%$len], 0
    api  GetLogicalProcessorInformation, 0, &%$len
    mov  esi, [%$len]
    test esi, esi
    jz   .virt
    api  HeapAlloc, [g_heap], 0, rsi
    test rax, rax
    jz   .virt
    mov  rbx, rax
    api  GetLogicalProcessorInformation, rbx, &%$len
    test eax, eax
    jz   .free
    mov  rdi, rbx
    mov  esi, [%$len]
    shr  esi, 5                 ; 32 byte records
    jz   .free
.record:
    mov  eax, [rdi+8]
    test eax, eax
    jnz  .notcore
    inc  dword [g_cores]
.notcore:
    cmp  eax, 2                 ; RelationCache
    jne  .next
    mov  ecx, [rdi+20]
    movzx eax, byte [rdi+16]
    dec  eax
    cmp  eax, 2
    ja   .next
    lea  rdx, [g_l1]
    add  [rdx+rax*8], rcx
.next:
    add  rdi, 32
    dec  esi
    jnz  .record
.free:
    api  HeapFree, [g_heap], 0, rbx
.virt:                          ; under a hypervisor the feature flag reads as off
    mov  eax, 1
    xor  ecx, ecx
    cpuid
    bt   ecx, 31
    jc   .on
    api  IsProcessorFeaturePresent, 21
    test eax, eax
    jnz  .on
    lstr rax, "Disabled"
    jmp  .set
.on:
    lstr rax, "Enabled"
.set:
    mov  [g_virt], rax
endproc

; Memory module details from the firmware's SMBIOS table (type 17 records).
proc smbios_memory
    api  GetSystemFirmwareTable, 0x52534D42, 0, 0, 0
    mov  esi, eax
    cmp  esi, 8
    jbe  %$ret
    api  HeapAlloc, [g_heap], 0, rsi
    test rax, rax
    jz   %$ret
    mov  rbx, rax
    api  GetSystemFirmwareTable, 0x52534D42, 0, rbx, esi
    cmp  eax, esi
    ja   .free
    cmp  eax, 12
    jb   .free
    mov  esi, eax
    lea  rdi, [rbx+8]
    lea  r12, [rbx+rsi-4]       ; last place a header may start
.record:
    cmp  rdi, r12
    ja   .free
    movzx ecx, byte [rdi+1]     ; formatted length
    cmp  ecx, 4
    jb   .free
    cmp  byte [rdi], 127
    je   .free
    cmp  byte [rdi], 17
    jne  .skip
    lea  rax, [rdi+rcx]
    cmp  rax, r12
    ja   .free
    cmp  ecx, 0x0F
    jb   .skip
    inc  dword [g_dimmslots]
    cmp  word [rdi+0x0C], 0
    je   .skip
    inc  dword [g_dimmused]
    movzx eax, byte [rdi+0x0E]
    mov  [g_dimmform], eax
    cmp  ecx, 0x17
    jb   .skip
    movzx eax, word [rdi+0x15]
    cmp  ecx, 0x22
    jb   .speed
    movzx edx, word [rdi+0x20]  ; configured speed, when reported
    test edx, edx
    cmovnz eax, edx
.speed:
    mov  [g_dimmspeed], eax
.skip:
    add  rdi, rcx               ; string area ends with a double zero
.strings:
    cmp  rdi, r12
    ja   .free
    cmp  word [rdi], 0
    je   .endstrings
    inc  rdi
    jmp  .strings
.endstrings:
    add  rdi, 2
    jmp  .record
.free:
    api  HeapFree, [g_heap], 0, rbx
endproc

proc disk_open                  ; ecx = physical drive number
    local %$path, 64
    local %$ret_, 8
    local %$buf, 1024
    local %$num, 16
    mov  r12d, ecx
    api  wsprintfW, &%$path, `\\\\.\\PhysicalDrive%u`, r12d
    ; no access rights are needed for the queries used here
    api  CreateFileW, &%$path, 0, FILE_SHARE_READ|FILE_SHARE_WRITE, 0, OPEN_EXISTING, 0, 0
    cmp  rax, -1
    je   %$ret
    mov  rsi, rax
    inv  pi_new, PT_DISK
    test rax, rax
    jz   .noroom
    mov  rbx, rax
    mov  [rbx+PI.handle], rsi
    mov  [rbx+PI.index], r12d
    api  wsprintfW, &rbx+PI.name, "Disk %u", r12d

    api  DeviceIoControl, rsi, 0x700A0, 0, 0, &%$buf, 1024, &%$ret_, 0
    test eax, eax
    jz   .model
    mov  rax, [%$buf+24]        ; DISK_GEOMETRY_EX.DiskSize
    mov  [rbx+PI.cap], rax
.model:
    mov  qword [%$num], 0       ; StorageDeviceProperty, standard query
    mov  dword [%$num+8], 0
    api  DeviceIoControl, rsi, 0x2D1400, &%$num, 12, &%$buf, 1000, &%$ret_, 0
    test eax, eax
    jz   .seek
    cmp  dword [%$ret_], 32
    jb   .seek
    mov  eax, [%$buf+28]
    mov  [rbx+PI.bus], eax
    mov  eax, [%$buf+16]        ; ProductIdOffset
    test eax, eax
    jz   .seek
    mov  ecx, [%$ret_]
    cmp  eax, ecx
    jae  .seek
    lea  r8, [%$buf]
    add  r8, rax
    mov  byte [%$buf+rcx], 0
    api  MultiByteToWideChar, 0, 0, r8, -1, &rbx+PI.model, 150
    api  StrTrimW, &rbx+PI.model, " "
.seek:
    mov  dword [%$num], 7       ; StorageDeviceSeekPenaltyProperty
    mov  dword [%$num+4], 0
    api  DeviceIoControl, rsi, 0x2D1400, &%$num, 12, &%$buf, 64, &%$ret_, 0
    test eax, eax
    jz   .letters
    mov  dword [rbx+PI.hdd], 2
    cmp  byte [%$buf+8], 0
    je   .letters
    mov  dword [rbx+PI.hdd], 1

.letters:                       ; which volumes live on this disk?
    api  GetLogicalDrives
    mov  r13d, eax
    xor  r14d, r14d
    xor  r15d, r15d             ; found any
.letter:
    bt   r13d, r14d
    jnc  .nextletter
    lea  r8d, [r14+'A']
    api  wsprintfW, &%$path, `%c:\\`, r8d
    api  GetDriveTypeW, &%$path
    cmp  eax, DRIVE_FIXED
    je   .local
    cmp  eax, DRIVE_REMOVABLE
    jne  .nextletter
.local:
    lea  r8d, [r14+'A']
    api  wsprintfW, &%$path, `\\\\.\\%c:`, r8d
    api  CreateFileW, &%$path, 0, FILE_SHARE_READ|FILE_SHARE_WRITE, 0, OPEN_EXISTING, 0, 0
    cmp  rax, -1
    je   .nextletter
    mov  rdi, rax
    api  DeviceIoControl, rdi, 0x2D1080, 0, 0, &%$num, 12, &%$ret_, 0
    mov  esi, eax
    api  CloseHandle, rdi
    test esi, esi
    jz   .nextletter
    cmp  dword [%$num], 7       ; FILE_DEVICE_DISK
    jne  .nextletter
    cmp  [%$num+4], r12d
    jne  .nextletter
    lea  rdi, [rbx+PI.name]
    api  lstrlenW, rdi
    lea  rdi, [rdi+rax*2]
    lea  r8d, [r14+'A']
    test r15d, r15d
    jnz  .more
    api  wsprintfW, rdi, " (%c:", r8d
    mov  r15d, 1
    jmp  .nextletter
.more:
    api  wsprintfW, rdi, " %c:", r8d
.nextletter:
    inc  r14d
    cmp  r14d, 26
    jb   .letter
    test r15d, r15d
    jz   %$ret
    api  lstrcatW, &rbx+PI.name, ")"
    jmp  %$ret
.noroom:
    inc  dword [g_pileft]
    api  CloseHandle, rsi
endproc

; ------------------------------------------------------------- sampling ----

; Clock speed of the core we are on, in MHz.  A chain of dependent one-cycle
; instructions takes exactly one core clock each, whatever the CPU, so timing
; the chain yields the real frequency including boost.
proc measure_mhz
    local %$t0, 8
    local %$t1, 8
    mov  r12, -1
    mov  r13d, 4                ; best of four: interrupts only add time
.run:
    api  QueryPerformanceCounter, &%$t0
    mov  ecx, 2000
    mov  edx, 0x5A5A5A5A
.chain:
%rep 100
    xor  rax, rdx
%endrep
    dec  ecx
    jnz  .chain
    api  QueryPerformanceCounter, &%$t1
    mov  rax, [%$t1]
    sub  rax, [%$t0]
    jle  .again
    cmp  rax, r12
    cmovb r12, rax
.again:
    dec  r13d
    jnz  .run
    cmp  r12, -1
    je   %$ret
    mov  rax, [g_qpf]           ; 200000 cycles / ticks * qpf / 1e6
    xor  edx, edx
    mov  ecx, 5
    div  rcx
    xor  edx, edx
    div  r12
    mov  [g_mhz], eax
endproc

proc perf_sample
    local %$now, 8
    local %$len, 8
    local %$sumidle, 8
    local %$sumtotal, 8
    local %$sumkern, 8
    local %$dp, 128
    api  QueryPerformanceCounter, &%$now
    mov  rax, [%$now]
    mov  rcx, [g_plast]
    xor  r15d, r15d             ; elapsed, 0 on the first sample
    test rcx, rcx
    jz   .stamp
    sub  rax, rcx
    mov  ecx, 10000000
    mul  rcx
    div  qword [g_qpf]
    cmp  rax, 2000000           ; 200 ms: too soon, as in proc_refresh
    jb   %$ret
    mov  r15, rax
.stamp:
    mov  rax, [%$now]
    mov  [g_plast], rax

    ; ---- processors
    cmp  dword [g_page], PAGE_PERF
    jne  .counters
    inv  measure_mhz            ; only displayed on the Performance page
.counters:
    api  NtQuerySystemInformation, 8, &g_cpubuf, MAXCORE*48, &%$len
    test eax, eax
    js   .memory
    mov  eax, [%$len]
    xor  edx, edx
    mov  ecx, 48
    div  ecx
    mov  [g_ncores], eax
    mov  r12d, eax
    lea  rsi, [g_cpubuf]
    lea  rdi, [g_coreprev]
    lea  rbx, [g_corehist]
    xor  eax, eax
    mov  [%$sumidle], rax
    mov  [%$sumtotal], rax
    mov  [%$sumkern], rax
.core:
    test r12d, r12d
    jz   .cpudone
    mov  rax, [rsi]             ; idle
    mov  rcx, [rsi+8]           ; kernel, idle included
    mov  rdx, [rsi+16]          ; user
    mov  r8, rax
    mov  r9, rcx
    mov  r10, rdx
    sub  r8, [rdi]
    sub  r9, [rdi+8]
    sub  r10, [rdi+16]
    mov  [rdi], rax
    mov  [rdi+8], rcx
    mov  [rdi+16], rdx
    add  [%$sumidle], r8
    add  [%$sumkern], r9
    lea  rcx, [r9+r10]          ; total
    add  [%$sumtotal], rcx
    test r15, r15
    jz   .nextcore
    mov  rdx, rcx
    inv  busy_share, r8, rdx
    inv  hist_push, rbx, eax
.nextcore:
    add  rsi, 48
    add  rdi, 24
    add  rbx, HIST*4
    dec  r12d
    jmp  .core
.cpudone:
    test r15, r15
    jz   .memory
    lea  rbx, [g_pi]            ; item 0 is the CPU
    inv  busy_share, [%$sumidle], [%$sumtotal]
    mov  [g_cputotal], eax
    mov  [rbx+PI.util], eax
    inv  hist_push, &rbx+PI.ha, eax
    mov  rax, [%$sumkern]       ; kernel share: total minus (kernel - idle)
    sub  rax, [%$sumidle]
    mov  rcx, [%$sumtotal]
    sub  rcx, rax
    inv  busy_share, rcx, [%$sumtotal]
    inv  hist_push, &rbx+PI.hb, eax

    ; ---- memory
.memory:
    mov  dword [g_ms+MEMORYSTATUSEX.dwLength], MEMORYSTATUSEX.size
    api  GlobalMemoryStatusEx, &g_ms
    api  K32GetPerformanceInfo, &g_pinfo, PERFORMANCE_INFORMATION.size
    mov  eax, [g_ms+MEMORYSTATUSEX.dwMemoryLoad]
    mov  [g_memload], eax
    lea  rbx, [g_pi+PI.size]
    inv  busy_share, [g_ms+MEMORYSTATUSEX.ullAvailPhys], [g_ms+MEMORYSTATUSEX.ullTotalPhys]
    mov  [rbx+PI.util], eax
    test r15, r15
    jz   .disks
    inv  hist_push, &rbx+PI.ha, eax

    ; ---- disks
.disks:
    mov  dword [g_disktotal], 0
    lea  rbx, [g_pi+2*PI.size]
    mov  r12d, 2
.disk:
    cmp  r12d, [g_npi]
    jae  .network
    cmp  dword [rbx+PI.type], PT_DISK
    jne  .nextdisk
    api  DeviceIoControl, [rbx+PI.handle], 0x70020, 0, 0, &%$dp, 128, &%$len, 0
    test eax, eax
    jz   .lost
    inv  rate_update, [%$dp+DISK_PERFORMANCE.BytesRead], &rbx+PI.p, r15
    mov  [rbx+PI.r1], rax
    inv  rate_update, [%$dp+DISK_PERFORMANCE.BytesWritten], &rbx+PI.p+8, r15
    mov  [rbx+PI.r2], rax
    mov  rax, [%$dp+DISK_PERFORMANCE.IdleTime]
    mov  rcx, [%$dp+DISK_PERFORMANCE.QueryTime]
    mov  rsi, rax
    mov  rdi, rcx
    sub  rsi, [rbx+PI.p+16]
    sub  rdi, [rbx+PI.p+24]
    mov  [rbx+PI.p+16], rax
    mov  [rbx+PI.p+24], rcx
    test r15, r15
    jz   .nextdisk
    inv  busy_share, rsi, rdi
    mov  [rbx+PI.util], eax
    cmp  eax, [g_disktotal]
    jbe  .notbusiest
    mov  [g_disktotal], eax
.notbusiest:
    inv  hist_push, &rbx+PI.ha, eax
    mov  rdx, [rbx+PI.r1]
    shr  rdx, 10
    inv  hist_push, &rbx+PI.hc, edx
    mov  rdx, [rbx+PI.r2]
    shr  rdx, 10
    inv  hist_push, &rbx+PI.hd, edx
.nextdisk:
    add  rbx, PI.size
    inc  r12d
    jmp  .disk
.lost:                          ; pulled out
    xor  eax, eax
    mov  [rbx+PI.util], eax
    mov  [rbx+PI.r1], rax
    mov  [rbx+PI.r2], rax
    jmp  .notbusiest

    ; ---- network
.network:
    inv  net_sample, r15
    inv  gpu_sample
endproc

; rcx = idle part, rdx = whole  ->  eax = busy share in tenths of a percent
proc busy_share
    test rdx, rdx
    jle  .zero
    mov  r8, rdx
    mov  rax, rdx
    sub  rax, rcx
    jle  .zero
    imul rax, 1000
    xor  edx, edx
    div  r8
    mov  ecx, 1000
    cmp  rax, rcx
    cmova rax, rcx
    jmp  %$ret
.zero:
    xor  eax, eax
endproc

proc net_sample                 ; rcx = elapsed
    local %$tbl, 8
    mov  r15, rcx
    mov  qword [g_nettotal], 0
    mov  dword [g_netleft], 0
    lea  rax, [g_pi]
    mov  ecx, [g_npi]
.unseen:
    mov  dword [rax+PI.seen], 0
    add  rax, PI.size
    dec  ecx
    jnz  .unseen
    api  GetIfTable2, &%$tbl
    test eax, eax
    jnz  .history
    mov  rsi, [%$tbl]
    mov  r12d, [rsi]
    add  rsi, 8
.row:
    test r12d, r12d
    jz   .free
    ; physical adapters that are up, but not the filter layers stacked on them
    movzx eax, byte [rsi+MIB_IF_ROW2.InterfaceAndOperStatusFlags]
    and  eax, 3
    cmp  eax, 1
    jne  .nextrow
    cmp  dword [rsi+MIB_IF_ROW2.OperStatus], 1
    jne  .nextrow
    lea  rbx, [g_pi]
    mov  ecx, [g_npi]
    mov  rax, [rsi+MIB_IF_ROW2.InterfaceLuid]
.find:
    cmp  dword [rbx+PI.type], PT_NET
    jne  .notit
    cmp  [rbx+PI.luid], rax
    je   .known
.notit:
    add  rbx, PI.size
    dec  ecx
    jnz  .find
    inv  pi_new, PT_NET
    test rax, rax
    jnz  .new
    inc  dword [g_netleft]
    jmp  .nextrow
.new:
    mov  rbx, rax
    mov  rax, [rsi+MIB_IF_ROW2.InterfaceLuid]
    mov  [rbx+PI.luid], rax
    mov  eax, [rsi+MIB_IF_ROW2.Type]
    mov  [rbx+PI.bus], eax
    inv  str_fit, &rbx+PI.name, &rsi+MIB_IF_ROW2.Alias, 80
    inv  str_fit, &rbx+PI.model, &rsi+MIB_IF_ROW2.Description, 160
    mov  rax, [rsi+MIB_IF_ROW2.InOctets]
    mov  [rbx+PI.p], rax
    mov  rax, [rsi+MIB_IF_ROW2.OutOctets]
    mov  [rbx+PI.p+8], rax
.known:
    mov  dword [rbx+PI.seen], 1
    mov  eax, [rsi+MIB_IF_ROW2.InterfaceIndex]
    mov  [rbx+PI.index], eax
    mov  rax, [rsi+MIB_IF_ROW2.ReceiveLinkSpeed]
    mov  [rbx+PI.cap], rax
    inv  rate_update, [rsi+MIB_IF_ROW2.InOctets], &rbx+PI.p, r15
    mov  [rbx+PI.r1], rax
    add  [g_nettotal], rax
    inv  rate_update, [rsi+MIB_IF_ROW2.OutOctets], &rbx+PI.p+8, r15
    mov  [rbx+PI.r2], rax
    add  [g_nettotal], rax
.nextrow:
    add  rsi, MIB_IF_ROW2.size
    dec  r12d
    jmp  .row
.free:
    api  FreeMibTable, [%$tbl]
.history:
    test r15, r15
    jnz  .later
    lea  rbx, [g_pi]            ; the first look only notes what is up
    mov  r12d, [g_npi]
.note:
    mov  eax, [rbx+PI.seen]
    mov  [rbx+PI.wasup], eax
    add  rbx, PI.size
    dec  r12d
    jnz  .note
    jmp  %$ret
.later:
    lea  rbx, [g_pi]
    mov  r12d, [g_npi]
.item:
    cmp  dword [rbx+PI.type], PT_NET
    jne  .nextitem
    mov  eax, [rbx+PI.seen]
    cmp  eax, [rbx+PI.wasup]
    je   .same
    mov  [rbx+PI.wasup], eax
    mov  ecx, EV_NETUP
    test eax, eax
    jnz  .report
    mov  ecx, EV_NETDOWN
.report:
    inv  ev_add, ecx, &rbx+PI.name, 0, dword [g_svcicon]
    inv  str_copy, &rax+EV.detail, &rbx+PI.model, 160
.same:
    cmp  dword [rbx+PI.seen], 0
    jne  .up
    mov  qword [rbx+PI.r1], 0
    mov  qword [rbx+PI.r2], 0
.up:
    mov  rax, [rbx+PI.r1]
    inv  to_kbps, rax
    inv  hist_push, &rbx+PI.ha, eax
    mov  rax, [rbx+PI.r2]
    inv  to_kbps, rax
    inv  hist_push, &rbx+PI.hb, eax
.nextitem:
    add  rbx, PI.size
    dec  r12d
    jnz  .item
endproc

proc to_kbps                    ; rcx = bytes/s  ->  eax = kbit/s
    mov  rax, rcx
    xor  edx, edx
    mov  ecx, 125
    div  rcx
endproc

; ------------------------------------------------------------- drawing ----

; Points of one history for the current graph.   rcx = history  ->  eax = count
proc graph_points
    mov  rsi, rcx
    lea  rdi, [g_pts]
    xor  ebx, ebx               ; sample
    xor  r12d, r12d             ; count
.next:
    mov  eax, [rsi+rbx*4]
    cmp  eax, NODATA
    je   .skip
    cmp  eax, [g_gd+GD.max]
    jbe  .fits
    mov  eax, [g_gd+GD.max]
.fits:
    mov  ecx, [g_gd+GD.h]
    sub  ecx, 3
    imul rax, rcx
    xor  edx, edx
    mov  ecx, [g_gd+GD.max]
    div  rcx
    mov  ecx, [g_gd+GD.y]
    add  ecx, [g_gd+GD.h]
    sub  ecx, 2
    sub  ecx, eax
    mov  [rdi+4], ecx
    mov  eax, [g_gd+GD.w]
    dec  eax
    imul eax, ebx
    xor  edx, edx
    mov  ecx, HIST-1
    div  ecx
    add  eax, [g_gd+GD.x]
    mov  [rdi], eax
    add  rdi, 8
    inc  r12d
.skip:
    inc  ebx
    cmp  ebx, HIST
    jb   .next
    mov  eax, r12d
endproc

; Draw g_gd on rcx = hdc (g_gfx must wrap the same dc).
proc graph_draw
    local %$rc, 16
    local %$obj, 8
    local %$p1, 8
    local %$p2, 8
    local %$path, 8
    mov  rbx, rcx
    ; frame
    mov  eax, [g_gd+GD.x]
    mov  [%$rc], eax
    add  eax, [g_gd+GD.w]
    mov  [%$rc+8], eax
    mov  eax, [g_gd+GD.y]
    mov  [%$rc+4], eax
    add  eax, [g_gd+GD.h]
    mov  [%$rc+12], eax
    sc   eax, 8
    mov  r12d, eax
    inv  blend, dword [c_surface], dword [g_gd+GD.color], 14
    mov  r13d, eax
    inv  blend, dword [c_border], dword [g_gd+GD.color], 50
    mov  r14d, eax
    inv  round_box, rbx, &%$rc, r13d, r14d, r12d
    inc  dword [%$rc]
    inc  dword [%$rc+4]
    dec  dword [%$rc+8]
    dec  dword [%$rc+12]
    sub  r12d, 2
    inv  round_path, &%$rc, r12d ; what is drawn stays inside the corners
    mov  r14, rax
    test rax, rax
    jz   .grid
    api  GdipSetClipPath, [g_gfx], r14, 0
    api  GdipDeletePath, r14
.grid:
    cmp  dword [g_gd+GD.grid], 0
    je   .series
    ; grid: every 6 samples, every quarter of the height
    inv  blend, r13d, dword [g_gd+GD.color], 26
    mov  r12d, eax
    mov  esi, 1
.vline:
    mov  eax, [g_gd+GD.w]
    dec  eax
    imul eax, esi
    xor  edx, edx
    mov  ecx, 10
    div  ecx
    add  eax, [g_gd+GD.x]
    mov  [%$rc], eax
    inc  eax
    mov  [%$rc+8], eax
    inv  fill, rbx, &%$rc, r12d
    inc  esi
    cmp  esi, 10
    jb   .vline
    mov  eax, [g_gd+GD.x]
    inc  eax
    mov  [%$rc], eax
    add  eax, [g_gd+GD.w]
    sub  eax, 2
    mov  [%$rc+8], eax
    mov  esi, 1
.hline:
    mov  eax, [g_gd+GD.h]
    dec  eax
    imul eax, esi
    shr  eax, 2
    add  eax, [g_gd+GD.y]
    mov  [%$rc+4], eax
    inc  eax
    mov  [%$rc+12], eax
    inv  fill, rbx, &%$rc, r12d
    inc  esi
    cmp  esi, 4
    jb   .hline

.series:
    inv  graph_points, [g_gd+GD.ha]
    mov  r13d, eax
    cmp  eax, 2
    jb   .unclip
    mov  dword [%$p1], 0        ; strong at the top, fading out below
    mov  eax, [g_gd+GD.y]
    dec  eax
    mov  [%$p1+4], eax
    mov  dword [%$p2], 0
    add  eax, [g_gd+GD.h]
    inc  eax
    mov  [%$p2+4], eax
    inv  argb, dword [g_gd+GD.color], 120
    mov  r12d, eax
    inv  argb, dword [g_gd+GD.color], 24
    mov  r14d, eax
    api  GdipCreateLineBrushI, &%$p1, &%$p2, r12d, r14d, 3, &%$obj
    mov  qword [%$path], 0
    api  GdipCreatePath, 0, &%$path
    movss xmm3, [curve_tension]
    api  GdipAddPathCurve2I, [%$path], &g_pts, r13d
    lea  rdi, [g_pts]           ; back along the bottom edge
    mov  r12d, [rdi]
    mov  r14d, [rdi+r13*8-8]
    mov  edi, [g_gd+GD.y]
    add  edi, [g_gd+GD.h]
    dec  edi
    api  GdipAddPathLineI, [%$path], r14d, edi, r12d, edi
    api  GdipClosePathFigure, [%$path]
    api  GdipFillPath, [g_gfx], [%$obj], [%$path]
    api  GdipDeletePath, [%$path]
    api  GdipDeleteBrush, [%$obj]
    inv  argb, dword [g_gd+GD.color], 255
    mov  ecx, eax
    movss xmm1, [pen_width]
    api  GdipCreatePen1, ecx, 0, 2, &%$obj
    api  GdipDrawCurve2I, [g_gfx], [%$obj], &g_pts, r13d, 0x3E800000 ; 0.25
    api  GdipDeletePen, [%$obj]

    mov  rcx, [g_gd+GD.hb]
    test rcx, rcx
    jz   .unclip
    inv  graph_points, rcx
    mov  r13d, eax
    cmp  eax, 2
    jb   .unclip
    inv  argb, dword [g_gd+GD.color], 200
    mov  ecx, eax
    movss xmm1, [pen_width]
    api  GdipCreatePen1, ecx, 0, 2, &%$obj
    api  GdipSetPenDashStyle, [%$obj], 1
    api  GdipDrawCurve2I, [g_gfx], [%$obj], &g_pts, r13d, 0x3E800000 ; 0.25
    api  GdipDeletePen, [%$obj]
.unclip:
    api  GdipResetClip, [g_gfx]
endproc

section .rdata
align 4
pen_width: dd 1.8
curve_tension: dd 0.25

align 8
; graph limits: value, label
scale_net:
    dq 100
    dqstr "100 Kbps"
    dq 500
    dqstr "500 Kbps"
    dq 1000
    dqstr "1 Mbps"
    dq 5000
    dqstr "5 Mbps"
    dq 10000
    dqstr "10 Mbps"
    dq 50000
    dqstr "50 Mbps"
    dq 100000
    dqstr "100 Mbps"
    dq 500000
    dqstr "500 Mbps"
    dq 1000000
    dqstr "1 Gbps"
    dq 2500000
    dqstr "2.5 Gbps"
    dq 10000000
    dqstr "10 Gbps"
    dq 100000000
    dqstr "100 Gbps"
    dq 4000000000
    dqstr "4 Tbps"
scale_disk:
    dq 100
    dqstr "100 KB/s"
    dq 500
    dqstr "500 KB/s"
    dq 1024
    dqstr "1 MB/s"
    dq 5*1024
    dqstr "5 MB/s"
    dq 10*1024
    dqstr "10 MB/s"
    dq 50*1024
    dqstr "50 MB/s"
    dq 100*1024
    dqstr "100 MB/s"
    dq 500*1024
    dqstr "500 MB/s"
    dq 1024*1024
    dqstr "1 GB/s"
    dq 5*1024*1024
    dqstr "5 GB/s"
    dq 20*1024*1024
    dqstr "20 GB/s"
    dq 4000000000
    dqstr "3.8 TB/s"

; rcx = scale table, edx = peak  ->  eax = limit, rdx = label
proc pick_scale
    mov  edx, edx
.next:
    mov  rax, [rcx]
    cmp  rax, rdx
    jae  .found
    add  rcx, 16
    jmp  .next
.found:
    mov  rdx, [rcx+8]
endproc

section .bss
alignb 8
g_statx  resd 1                 ; cursor for the statistics block
g_staty  resd 1

; label above a large value.  rcx = hdc, rdx = label, r8d = x, r9d = y; g_num = value
proc stat_big
    mov  rbx, rcx
    mov  rsi, rdx
    mov  edi, r8d
    mov  r12d, r9d
    inv  textxy, rbx, rsi, edi, r12d, dword [c_dim], [f_small]
    sc   ecx, 15
    add  r12d, ecx
    inv  textxy, rbx, &g_num, edi, r12d, dword [c_text], [f_value]
endproc

; "label   value" line at g_statx/g_staty, then advance.  rcx = hdc, rdx = label, r8 = value
proc stat_line
    sc   eax, 200               ; no room beside the figures: leave it out
    add  eax, [g_statx]
    cmp  eax, [g_cw]
    jg   %$ret
    mov  rbx, rcx
    mov  rsi, rdx
    mov  rdi, r8
    inv  textxy, rbx, rsi, dword [g_statx], dword [g_staty], dword [c_dim], [f_ui]
    sc   ecx, 128
    add  ecx, [g_statx]
    mov  r12d, ecx
    inv  textxy, rbx, rdi, r12d, dword [g_staty], dword [c_text], [f_ui]
    sc   ecx, 21
    add  [g_staty], ecx
endproc

; ecx = item, rdx = RECT*  - position in the left hand list
proc perf_itemrect
    mov  rsi, rdx
    sc   edi, 66
    imul edi, ecx
    add  edi, [g_hdrh]
    sub  edi, [g_piscroll]
    mov  [rsi+4], edi
    sc   eax, 62
    add  eax, edi
    mov  [rsi+12], eax
    sc   eax, 8
    add  eax, [g_navw]
    mov  [rsi], eax
    sc   eax, 236
    add  eax, [g_navw]
    mov  [rsi+8], eax
endproc

proc perf_item_text             ; rcx = PI*  ->  g_num, second line of a list item
    local %$a, 64
    local %$b, 64
    mov  rbx, rcx
    mov  eax, [rbx+PI.type]
    on   eax, PT_CPU, .cpu
    on   eax, PT_MEM, .mem
    on   eax, PT_DISK, .disk
    on   eax, PT_GPU, .gpu
    mov  rdx, [rbx+PI.r2]
    shl  rdx, 3
    inv  fmt_bits, &%$a, rdx
    mov  rdx, [rbx+PI.r1]
    shl  rdx, 3
    inv  fmt_bits, &%$b, rdx
    api  wsprintfW, &g_num, "S: %s  R: %s", &%$a, &%$b
    jmp  %$ret
.gpu:
    inv  gpu_ofpi, rbx
    mov  edi, [rax+GA.temp]
    inv  round_pct, dword [rbx+PI.util]
    mov  esi, eax
    test edi, edi
    jz   .gpucold
    inv  round_pct, edi
    api  wsprintfW, &g_num, `%u%%  (%u \u00b0C)`, esi, eax
    jmp  %$ret
.gpucold:
    api  wsprintfW, &g_num, "%u%%", esi
    jmp  %$ret
.cpu:
    inv  round_pct, dword [rbx+PI.util]
    mov  esi, eax
    inv  fmt_ghz, &%$a, dword [g_mhz]
    api  wsprintfW, &g_num, "%u%%  %s", esi, &%$a
    jmp  %$ret
.mem:
    mov  rdx, [g_ms+MEMORYSTATUSEX.ullTotalPhys]
    sub  rdx, [g_ms+MEMORYSTATUSEX.ullAvailPhys]
    inv  fmt_bytes, &%$a, rdx, &s_empty
    api  wsprintfW, &g_num, "%s  (%u%%)", &%$a, dword [g_memload]
    jmp  %$ret
.disk:
    inv  round_pct, dword [rbx+PI.util]
    mov  esi, eax
    lstr rdi, "SSD"
    cmp  dword [rbx+PI.hdd], 2
    je   .kind
    lstr rdi, "HDD"
    cmp  dword [rbx+PI.hdd], 1
    je   .kind
    lea  rdi, [s_empty]
.kind:
    api  wsprintfW, &g_num, "%u%%  %s", esi, rdi
endproc

proc round_pct                  ; ecx = tenths  ->  eax = whole percent
    lea  eax, [rcx+5]
    xor  edx, edx
    mov  ecx, 10
    div  ecx
endproc

proc fmt_ghz                    ; rcx = buf, edx = MHz
    mov  rbx, rcx
    lea  eax, [rdx+5]
    xor  edx, edx
    mov  ecx, 1000
    div  ecx
    mov  esi, eax
    mov  eax, edx
    xor  edx, edx
    mov  ecx, 10
    div  ecx
    mov  r9d, eax
    api  wsprintfW, rbx, "%u.%02u GHz", esi, r9d
endproc

; Performance page.   rcx = hdc
proc perf_draw
    local %$rc, 16
    local %$l, 8                ; right hand panel
    local %$r, 8
    local %$gtop, 8
    local %$gbot, 8
    local %$stat, 8
    local %$tmp, 128
    mov  rbx, rcx
    mov  eax, [g_navw]
    mov  [%$rc], eax
    mov  eax, [g_hdrh]
    mov  [%$rc+4], eax
    mov  eax, [g_cw]
    mov  [%$rc+8], eax
    mov  eax, [g_ch]
    sub  eax, [g_sth]
    dec  eax                    ; the border of the card
    mov  [%$rc+12], eax
    api  IntersectClipRect, rbx, dword [%$rc], dword [%$rc+4], dword [%$rc+8], dword [%$rc+12]
    mov  qword [g_gfx], 0       ; created now so that it inherits the clipping
    api  GdipCreateFromHDC, rbx, &g_gfx
    api  GdipSetSmoothingMode, [g_gfx], 4

    ; ---- list of resources
    xor  r12d, r12d
    lea  rsi, [g_pi]
.item:
    cmp  r12d, [g_npi]
    jae  .panel
    inv  perf_itemrect, r12d, &%$rc
    mov  r8d, [c_hover]
    cmp  r12d, [g_pisel]
    je   .itembg
    lea  eax, [r12+HT_PERF]
    cmp  eax, [g_hot]
    jne  .itemplain
    inv  blend, dword [c_surface], dword [c_hover], 150
    mov  r8d, eax
.itembg:
    mov  edi, r8d
    sc   r9d, 8
    inv  round_fill, rbx, &%$rc, edi, r9d
    cmp  r12d, [g_pisel]
    jne  .itemplain
    mov  rax, [%$rc]            ; the same mark as in the sidebar
    mov  [%$tmp], rax
    mov  rax, [%$rc+8]
    mov  [%$tmp+8], rax
    sc   ecx, 3
    add  ecx, [%$tmp]
    mov  [%$tmp+8], ecx
    sc   ecx, 20
    add  [%$tmp+4], ecx
    sub  [%$tmp+12], ecx
    sc   r9d, 3
    inv  round_fill, rbx, &%$tmp, dword [c_accent], r9d
.itemplain:
    ; small graph
    sc   ecx, 10
    mov  eax, [%$rc]
    add  eax, ecx
    mov  [g_gd+GD.x], eax
    mov  eax, [%$rc+4]
    add  eax, ecx
    mov  [g_gd+GD.y], eax
    sc   eax, 62
    mov  [g_gd+GD.w], eax
    sc   eax, 42
    mov  [g_gd+GD.h], eax
    mov  dword [g_gd+GD.grid], 0
    inv  graph_setup, rsi
    mov  qword [g_gd+GD.hb], 0
    inv  graph_draw, rbx
    ; name and value
    sc   ecx, 82
    add  [%$rc], ecx
    sc   ecx, 6
    sub  [%$rc+8], ecx
    sc   ecx, 10
    add  [%$rc+4], ecx
    inv  dtext, rbx, &rsi+PI.name, &%$rc, DT_SINGLELINE|DT_NOPREFIX|DT_END_ELLIPSIS, dword [c_text], [f_uib]
    sc   ecx, 21
    add  [%$rc+4], ecx
    inv  perf_item_text, rsi
    inv  dtext, rbx, &g_num, &%$rc, DT_SINGLELINE|DT_NOPREFIX|DT_END_ELLIPSIS, dword [c_dim], [f_small]
    add  rsi, PI.size
    inc  r12d
    jmp  .item

    ; ---- details of the selected one
.panel:
    sc   eax, 256
    add  eax, [g_navw]
    mov  [%$l], eax
    sc   ecx, 32
    mov  eax, [g_cw]
    sub  eax, ecx
    mov  [%$r], eax
    sc   ecx, 178
    mov  edx, [g_ch]
    sub  edx, [g_sth]
    sub  edx, ecx
    mov  [%$stat], edx
    sc   ecx, 24
    sub  edx, ecx
    mov  [%$gbot], edx
    sc   ecx, 66
    add  ecx, [g_hdrh]
    mov  [%$gtop], ecx

    mov  eax, [g_pisel]
    imul eax, eax, PI.size
    lea  rsi, [g_pi]
    add  rsi, rax
    ; title left, model right
    setrc %$rc, [%$l], [g_hdrh], [%$r], [g_hdrh]
    sc   ecx, 40
    add  [%$rc+12], ecx
    inv  dtext, rbx, &rsi+PI.name, &%$rc, DT_SINGLELINE|DT_NOPREFIX|DT_BOTTOM, dword [c_text], [f_big]
    inv  mzero, &%$tmp, 16
    api  DrawTextW, rbx, &rsi+PI.name, -1, &%$tmp, DT_SINGLELINE|DT_NOPREFIX|DT_CALCRECT
    sc   ecx, 5
    sub  [%$rc+12], ecx
    sc   ecx, 24
    add  ecx, [%$tmp+8]
    add  [%$rc], ecx
    inv  dtext, rbx, &rsi+PI.model, &%$rc, DT_SINGLELINE|DT_NOPREFIX|DT_BOTTOM|DT_RIGHT|DT_END_ELLIPSIS, dword [c_dim], [f_uib]

    mov  dword [g_gd+GD.grid], 1
    mov  eax, [%$l]
    mov  [g_gd+GD.x], eax
    mov  ecx, [%$r]
    sub  ecx, eax
    mov  [g_gd+GD.w], ecx
    mov  eax, [%$gtop]
    mov  [g_gd+GD.y], eax
    mov  ecx, [%$gbot]
    sub  ecx, eax
    mov  [g_gd+GD.h], ecx

    mov  eax, [rsi+PI.type]
    on   eax, PT_CPU, .cpu
    on   eax, PT_MEM, .mem
    on   eax, PT_DISK, .disk
    on   eax, PT_GPU, .gpu

    ; ---- network
    inv  graph_setup, rsi
    inv  graph_caption, rbx, "Throughput (solid: receive, dashed: send)", rax
    inv  graph_draw, rbx
    inv  graph_axis, rbx
    mov  rdx, [rsi+PI.r2]
    shl  rdx, 3
    inv  fmt_bits, &g_num, rdx
    inv  stat_big, rbx, "Send", dword [%$l], dword [%$stat]
    mov  rdx, [rsi+PI.r1]
    shl  rdx, 3
    inv  fmt_bits, &g_num, rdx
    sc   ecx, 110
    add  ecx, [%$l]
    mov  r12d, ecx
    inv  stat_big, rbx, "Receive", r12d, dword [%$stat]
    inv  stat_column, dword [%$l], dword [%$stat]
    lstr r12, "Not connected"
    cmp  dword [rsi+PI.seen], 0
    je   .state
    lstr r12, "Connected"
.state:
    inv  stat_line, rbx, "Status", r12
    lstr r12, "Ethernet"
    cmp  dword [rsi+PI.bus], 6
    je   .iftype
    lstr r12, "Wi-Fi"
    cmp  dword [rsi+PI.bus], 71
    je   .iftype
    lstr r12, "Other"
.iftype:
    inv  stat_line, rbx, "Connection type", r12
    inv  fmt_bits, &g_num, [rsi+PI.cap]
    inv  stat_line, rbx, "Link speed", &g_num
    inv  fmt_ipv4, &g_num, dword [rsi+PI.index]
    inv  stat_line, rbx, "IPv4 address", &g_num
    jmp  .finish

    ; ---- graphics card
.gpu:
    inv  gpu_ofpi, rsi
    mov  r13, rax
    inv  gpu_graphs, rbx, rsi
    inv  graph_axis, rbx
    inv  round_pct, dword [rsi+PI.util]
    mov  r8d, eax
    api  wsprintfW, &g_num, "%u%%", r8d
    inv  stat_big, rbx, "Utilization", dword [%$l], dword [%$stat]
    cmp  dword [r13+GA.temp], 0
    je   .nogputemp
    inv  round_pct, dword [r13+GA.temp]
    mov  r8d, eax
    api  wsprintfW, &g_num, `%u \u00b0C`, r8d
    sc   ecx, 150
    add  ecx, [%$l]
    mov  r12d, ecx
    inv  stat_big, rbx, "Temperature", r12d, dword [%$stat]
.nogputemp:
    sc   edi, 46
    add  edi, [%$stat]
    inv  fmt_bytes, &%$tmp, [r13+GA.ded], &s_empty
    inv  fmt_bytes, &%$tmp+64, [r13+GA.dedcap], &s_empty
    api  wsprintfW, &g_num, "%s / %s", &%$tmp, &%$tmp+64
    inv  stat_big, rbx, "Dedicated memory", dword [%$l], edi
    sc   ecx, 46
    add  edi, ecx
    inv  fmt_bytes, &%$tmp, [r13+GA.shr], &s_empty
    inv  fmt_bytes, &%$tmp+64, [r13+GA.shrcap], &s_empty
    api  wsprintfW, &g_num, "%s / %s", &%$tmp, &%$tmp+64
    inv  stat_big, rbx, "Shared memory", dword [%$l], edi
    inv  stat_column, dword [%$l], dword [%$stat]
    cmp  word [r13+GA.drv], 0
    je   .finish
    inv  stat_line, rbx, "Driver version", &r13+GA.drv
    jmp  .finish

    ; ---- disk: activity above, transfer rate below
.disk:
    mov  eax, [g_gd+GD.h]
    imul eax, eax, 11
    xor  edx, edx
    mov  ecx, 20
    div  ecx
    mov  edi, [g_gd+GD.h]
    mov  [g_gd+GD.h], eax
    sub  edi, eax
    inv  graph_setup, rsi
    inv  graph_caption, rbx, "Active time", "100%"
    inv  graph_draw, rbx
    mov  eax, [g_gd+GD.h]
    add  [g_gd+GD.y], eax
    sc   ecx, 24
    add  [g_gd+GD.y], ecx
    sub  edi, ecx
    mov  [g_gd+GD.h], edi
    lea  rax, [rsi+PI.hc]
    mov  [g_gd+GD.ha], rax
    lea  rcx, [rsi+PI.hd]
    mov  [g_gd+GD.hb], rcx
    inv  hist_max, rax, 0
    inv  hist_max, &rsi+PI.hd, eax
    inv  pick_scale, &scale_disk, eax
    mov  [g_gd+GD.max], eax
    mov  r12, rdx
    inv  graph_caption, rbx, "Transfer rate (solid: read, dashed: write)", r12
    inv  graph_draw, rbx
    inv  graph_axis, rbx
    inv  round_pct, dword [rsi+PI.util]
    mov  r8d, eax
    api  wsprintfW, &g_num, "%u%%", r8d
    inv  stat_big, rbx, "Active time", dword [%$l], dword [%$stat]
    inv  fmt_bytes, &g_num, [rsi+PI.r1], &s_per_s
    sc   edi, 46
    add  edi, [%$stat]
    inv  stat_big, rbx, "Read speed", dword [%$l], edi
    inv  fmt_bytes, &g_num, [rsi+PI.r2], &s_per_s
    sc   ecx, 110
    add  ecx, [%$l]
    mov  r12d, ecx
    inv  stat_big, rbx, "Write speed", r12d, edi
    inv  stat_column, dword [%$l], dword [%$stat]
    inv  fmt_bytes, &g_num, [rsi+PI.cap], &s_empty
    inv  stat_line, rbx, "Capacity", &g_num
    lstr r12, "SSD"
    cmp  dword [rsi+PI.hdd], 2
    je   .disktype
    lstr r12, "HDD"
    cmp  dword [rsi+PI.hdd], 1
    je   .disktype
    lstr r12, "Unknown"
.disktype:
    inv  stat_line, rbx, "Type", r12
    mov  eax, [rsi+PI.bus]
    lstr r12, "NVMe"
    cmp  eax, 17
    je   .bus
    lstr r12, "SATA"
    cmp  eax, 11
    je   .bus
    lstr r12, "USB"
    cmp  eax, 7
    je   .bus
    lstr r12, "RAID"
    cmp  eax, 8
    je   .bus
    lstr r12, "SD card"
    cmp  eax, 12
    je   .bus
    lstr r12, "Virtual"
    cmp  eax, 14
    je   .bus
    lstr r12, "Other"
.bus:
    inv  stat_line, rbx, "Interface", r12
    jmp  .finish

    ; ---- memory
.mem:
    inv  graph_setup, rsi
    inv  fmt_bytes, &%$tmp, [g_ms+MEMORYSTATUSEX.ullTotalPhys], &s_empty
    inv  graph_caption, rbx, "Memory usage", &%$tmp
    inv  graph_draw, rbx
    inv  graph_axis, rbx
    mov  rdx, [g_ms+MEMORYSTATUSEX.ullTotalPhys]
    sub  rdx, [g_ms+MEMORYSTATUSEX.ullAvailPhys]
    inv  fmt_bytes, &g_num, rdx, &s_empty
    inv  stat_big, rbx, "In use", dword [%$l], dword [%$stat]
    inv  fmt_bytes, &g_num, [g_ms+MEMORYSTATUSEX.ullAvailPhys], &s_empty
    sc   ecx, 150
    add  ecx, [%$l]
    mov  r12d, ecx
    inv  stat_big, rbx, "Available", r12d, dword [%$stat]
    sc   edi, 46
    add  edi, [%$stat]
    mov  rdx, [g_pinfo+PERFORMANCE_INFORMATION.CommitTotal]
    shl  rdx, 12
    inv  fmt_bytes, &%$tmp, rdx, &s_empty
    mov  rdx, [g_pinfo+PERFORMANCE_INFORMATION.CommitLimit]
    shl  rdx, 12
    inv  fmt_bytes, &%$tmp+64, rdx, &s_empty
    api  wsprintfW, &g_num, "%s / %s", &%$tmp, &%$tmp+64
    inv  stat_big, rbx, "Committed", dword [%$l], edi
    mov  rdx, [g_pinfo+PERFORMANCE_INFORMATION.SystemCache]
    shl  rdx, 12
    inv  fmt_bytes, &g_num, rdx, &s_empty
    sc   ecx, 180
    add  ecx, [%$l]
    mov  r12d, ecx
    inv  stat_big, rbx, "Cached", r12d, edi
    sc   ecx, 46
    add  edi, ecx
    mov  rdx, [g_pinfo+PERFORMANCE_INFORMATION.KernelPaged]
    shl  rdx, 12
    inv  fmt_bytes, &g_num, rdx, &s_empty
    inv  stat_big, rbx, "Paged pool", dword [%$l], edi
    mov  rdx, [g_pinfo+PERFORMANCE_INFORMATION.KernelNonpaged]
    shl  rdx, 12
    inv  fmt_bytes, &g_num, rdx, &s_empty
    inv  stat_big, rbx, "Non-paged pool", r12d, edi
    inv  stat_column, dword [%$l], dword [%$stat]
    cmp  dword [g_dimmspeed], 0
    je   .nospeed
    api  wsprintfW, &g_num, "%u MT/s", dword [g_dimmspeed]
    inv  stat_line, rbx, "Speed", &g_num
.nospeed:
    cmp  dword [g_dimmslots], 0
    je   .noslots
    api  wsprintfW, &g_num, "%u of %u", dword [g_dimmused], dword [g_dimmslots]
    inv  stat_line, rbx, "Slots used", &g_num
    lstr r12, "DIMM"
    cmp  dword [g_dimmform], 9
    je   .form
    lstr r12, "SODIMM"
    cmp  dword [g_dimmform], 13
    je   .form
    lstr r12, "Row of chips"
    cmp  dword [g_dimmform], 11
    je   .form
    lstr r12, "Other"
.form:
    inv  stat_line, rbx, "Form factor", r12
.noslots:
    mov  rdx, [rsi+PI.cap]
    sub  rdx, [g_ms+MEMORYSTATUSEX.ullTotalPhys]
    jle  .finish
    inv  fmt_bytes, &g_num, rdx, &s_empty
    inv  stat_line, rbx, "Hardware reserved", &g_num
    jmp  .finish

    ; ---- processor
.cpu:
    inv  graph_setup, rsi
    cmp  dword [g_cpuview], 0
    jne  .cores
    inv  graph_caption, rbx, "Utilization (dashed: kernel time)", "100%"
    inv  graph_draw, rbx
    jmp  .cpuaxis
.cores:
    inv  graph_caption, rbx, "Utilization by logical processor", "100%"
    inv  cores_draw, rbx
    mov  eax, [%$l]             ; the axis labels span the whole block again
    mov  [g_gd+GD.x], eax
    mov  ecx, [%$r]
    sub  ecx, eax
    mov  [g_gd+GD.w], ecx
    mov  eax, [%$gtop]
    mov  [g_gd+GD.y], eax
    mov  ecx, [%$gbot]
    sub  ecx, eax
    mov  [g_gd+GD.h], ecx
.cpuaxis:
    inv  graph_axis, rbx
    inv  round_pct, dword [rsi+PI.util]
    mov  r8d, eax
    api  wsprintfW, &g_num, "%u%%", r8d
    inv  stat_big, rbx, "Utilization", dword [%$l], dword [%$stat]
    inv  fmt_ghz, &g_num, dword [g_mhz]
    sc   ecx, 100
    add  ecx, [%$l]
    mov  r12d, ecx
    inv  stat_big, rbx, "Speed", r12d, dword [%$stat]
    sc   edi, 46
    add  edi, [%$stat]
    mov  edx, [g_pinfo+PERFORMANCE_INFORMATION.ProcessCount]
    inv  fmt_count, &g_num, rdx
    inv  stat_big, rbx, "Processes", dword [%$l], edi
    mov  edx, [g_pinfo+PERFORMANCE_INFORMATION.ThreadCount]
    inv  fmt_count, &g_num, rdx
    inv  stat_big, rbx, "Threads", r12d, edi
    mov  edx, [g_pinfo+PERFORMANCE_INFORMATION.HandleCount]
    inv  fmt_count, &g_num, rdx
    sc   ecx, 180
    add  ecx, [%$l]
    mov  r12d, ecx
    inv  stat_big, rbx, "Handles", r12d, edi
    sc   ecx, 46
    add  edi, ecx
    api  GetTickCount64
    inv  fmt_uptime, &g_num, rax
    inv  stat_big, rbx, "Up time", dword [%$l], edi
    inv  stat_column, dword [%$l], dword [%$stat]
    inv  fmt_ghz, &g_num, dword [g_basemhz]
    inv  stat_line, rbx, "Base speed", &g_num
    api  wsprintfW, &g_num, "%u", dword [g_cores]
    inv  stat_line, rbx, "Cores", &g_num
    api  wsprintfW, &g_num, "%u", dword [g_ncpu]
    inv  stat_line, rbx, "Logical processors", &g_num
    inv  stat_line, rbx, "Virtualization", [g_virt]
    inv  fmt_bytes, &g_num, [g_l1], &s_empty
    inv  stat_line, rbx, "L1 cache", &g_num
    inv  fmt_bytes, &g_num, [g_l2], &s_empty
    inv  stat_line, rbx, "L2 cache", &g_num
    inv  fmt_bytes, &g_num, [g_l3], &s_empty
    inv  stat_line, rbx, "L3 cache", &g_num

.finish:
    api  GdipDeleteGraphics, [g_gfx] ; first: it restores the clipping it saw
    api  SelectClipRgn, rbx, 0
endproc

; Colour, histories and limit for an item.  rcx = PI*  ->  rax = scale label
proc graph_setup
    mov  rbx, rcx
    mov  eax, [rbx+PI.type]
    lea  rdx, [c_series]
    mov  edx, [rdx+rax*4]
    mov  [g_gd+GD.color], edx
    lea  rcx, [rbx+PI.ha]
    mov  [g_gd+GD.ha], rcx
    mov  qword [g_gd+GD.hb], 0
    mov  dword [g_gd+GD.max], 1000
    on   eax, PT_CPU, .cpu
    on   eax, PT_NET, .net
    lstr rax, "100%"
    jmp  %$ret
.cpu:
    lea  rcx, [rbx+PI.hb]
    mov  [g_gd+GD.hb], rcx
    lstr rax, "100%"
    jmp  %$ret
.net:
    lea  rcx, [rbx+PI.hb]
    mov  [g_gd+GD.hb], rcx
    inv  hist_max, &rbx+PI.ha, 0
    inv  hist_max, &rbx+PI.hb, eax
    inv  pick_scale, &scale_net, eax
    mov  [g_gd+GD.max], eax
    mov  rax, rdx
endproc

; Text above the current graph.  rcx = hdc, rdx = left, r8 = right
proc graph_caption
    local %$rc, 16
    mov  rbx, rcx
    mov  rsi, rdx
    mov  rdi, r8
    mov  eax, [g_gd+GD.x]
    mov  [%$rc], eax
    add  eax, [g_gd+GD.w]
    mov  [%$rc+8], eax
    sc   ecx, 19
    mov  eax, [g_gd+GD.y]
    mov  [%$rc+12], eax
    sub  eax, ecx
    mov  [%$rc+4], eax
    inv  dtext, rbx, rsi, &%$rc, DT_SINGLELINE|DT_NOPREFIX, dword [c_dim], [f_small]
    inv  dtext, rbx, rdi, &%$rc, DT_SINGLELINE|DT_NOPREFIX|DT_RIGHT, dword [c_dim], [f_small]
endproc

; Time axis below the current graph.   rcx = hdc
proc graph_axis
    local %$rc, 16
    mov  rbx, rcx
    mov  eax, [g_gd+GD.x]
    mov  [%$rc], eax
    add  eax, [g_gd+GD.w]
    mov  [%$rc+8], eax
    sc   ecx, 3
    mov  eax, [g_gd+GD.y]
    add  eax, [g_gd+GD.h]
    add  eax, ecx
    mov  [%$rc+4], eax
    sc   ecx, 18
    mov  edx, [%$rc+4]
    add  edx, ecx
    mov  [%$rc+12], edx
    mov  eax, [g_interval]
    imul eax, eax, HIST-1
    xor  edx, edx
    mov  ecx, 1000
    div  ecx
    mov  r8d, eax
    api  wsprintfW, &g_num, "%u seconds", r8d
    inv  dtext, rbx, &g_num, &%$rc, DT_SINGLELINE|DT_NOPREFIX, dword [c_dim], [f_small]
    inv  dtext, rbx, "0", &%$rc, DT_SINGLELINE|DT_NOPREFIX|DT_RIGHT, dword [c_dim], [f_small]
endproc

; Start the label/value column to the right of the big numbers.  ecx = x, edx = y
proc stat_column
    sc   eax, 340
    add  eax, ecx
    mov  [g_statx], eax
    mov  [g_staty], edx
endproc

; One graph per logical processor inside the current graph area.  rcx = hdc
proc cores_draw
    local %$x0, 8
    local %$y0, 8
    local %$cw, 8
    local %$ch, 8
    local %$gap, 8
    mov  rbx, rcx
    mov  r12d, [g_ncores]
    test r12d, r12d
    jz   %$ret
    ; columns: the smallest of 1, 2, 4, 8 that keeps the grid wider than tall
    mov  r13d, 1
.cols:
    mov  eax, r13d
    imul eax, eax
    cmp  eax, r12d
    jae  .cols_ok
    add  r13d, r13d
    cmp  r13d, 8
    jb   .cols
.cols_ok:
    lea  eax, [r12+r13-1]
    xor  edx, edx
    div  r13d
    mov  r14d, eax              ; rows
    sc   eax, 5
    mov  [%$gap], eax
    mov  eax, [g_gd+GD.x]
    mov  [%$x0], eax
    mov  eax, [g_gd+GD.y]
    mov  [%$y0], eax
    mov  eax, [g_gd+GD.w]
    add  eax, [%$gap]
    xor  edx, edx
    div  r13d
    mov  [%$cw], eax
    mov  eax, [g_gd+GD.h]
    add  eax, [%$gap]
    xor  edx, edx
    div  r14d
    mov  [%$ch], eax
    mov  dword [g_gd+GD.grid], 0
    mov  qword [g_gd+GD.hb], 0
    mov  eax, [%$cw]
    sub  eax, [%$gap]
    mov  [g_gd+GD.w], eax
    mov  eax, [%$ch]
    sub  eax, [%$gap]
    cmp  eax, 6
    jl   %$ret
    mov  [g_gd+GD.h], eax
    xor  esi, esi
.core:
    mov  eax, esi
    xor  edx, edx
    div  r13d
    imul edx, [%$cw]
    add  edx, [%$x0]
    mov  [g_gd+GD.x], edx
    imul eax, [%$ch]
    add  eax, [%$y0]
    mov  [g_gd+GD.y], eax
    imul eax, esi, HIST*4
    lea  rcx, [g_corehist]
    add  rcx, rax
    mov  [g_gd+GD.ha], rcx
    inv  graph_draw, rbx
    inc  esi
    cmp  esi, r12d
    jb   .core
endproc

; First IPv4 address of an interface.   rcx = buf, edx = interface index
proc fmt_ipv4
    local %$size, 8
    local %$tab, 3076
    mov  rbx, rcx
    mov  esi, edx
    inv  str_copy, rbx, "None", 8
    mov  dword [%$size], 3076
    api  GetIpAddrTable, &%$tab, &%$size, 0
    test eax, eax
    jnz  %$ret
    mov  ecx, [%$tab]
    lea  rdi, [%$tab+4]
.row:
    test ecx, ecx
    jz   %$ret
    cmp  [rdi+4], esi
    jne  .next
    cmp  dword [rdi], 0
    jne  .found
.next:
    add  rdi, 24
    dec  ecx
    jmp  .row
.found:
    movzx r8d, byte [rdi]
    movzx r9d, byte [rdi+1]
    movzx r10d, byte [rdi+2]
    movzx r11d, byte [rdi+3]
    api  wsprintfW, rbx, "%u.%u.%u.%u", r8d, r9d, r10d, r11d
endproc
