; ============================================================================
;  gpu.inc - graphics processors: load by engine, memory, temperature
; ----------------------------------------------------------------------------
;  Everything is looked up at run time, so the program also starts where one of
;  these DLLs or counters is missing; the GPU entries are then simply absent.
;    dxgi.dll   name, memory and driver version of each card
;    pdh.dll    "GPU Engine" and "GPU Adapter Memory" counters
;    gdi32.dll  D3DKMT calls for the temperature, if the driver reports it
;  Opening the counters takes a few hundred milliseconds: a thread does that.
;  Whatever was opened is given back by gpu_free, on exit as well as when only
;  some of it could be had.
; ============================================================================

MAXGPU  equ 4
MAXENG  equ 64
GPU_WAIT equ 3000               ; ms the end of the program waits for the thread

GE_ALL    equ 0                 ; kinds of engines
GE_3D     equ 1
GE_COMP   equ 2
GE_COPY   equ 3
GE_DEC    equ 4
GE_ENC    equ 5
GE_COUNT  equ 6
GE_OTHER  equ 6                 ; counts for the overall figure only

struc GA                        ; one card
    .luid   resq 1
    .kmt    resd 1              ; D3DKMT handle, 0 = none
    .temp   resd 1              ; tenths of a degree, 0 = not known
    .pi     resq 1              ; its entry on the Performance page
    .ded    resq 1              ; memory in use, bytes
    .shr    resq 1
    .dedcap resq 1
    .shrcap resq 1
    .sum    resq MAXENG         ; load of each engine in percent, a double
    .kind   resb MAXENG         ; GE_ + 1, 0 = not known yet
    .util   resd 8              ; tenths of a percent, by GE_
    .hist   resd HIST*GE_COUNT
    .name   resw 128
    .drv    resw 40
    .size:
endstruc

PDH_MORE_DATA equ 0x800007D2
PDH_DOUBLE    equ 0x8200        ; PDH_FMT_DOUBLE | PDH_FMT_NOCAP100
PDH_LARGE     equ 0x400

section .bss
alignb 16
g_ga        resb MAXGPU*GA.size
g_nga       resd 1
g_gpuleft   resd 1              ; cards there was no room for
g_gpuquit   resd 1              ; tells the thread to give up
g_gpustate  resd 1              ; 1 loading, 2 to be listed, 3 running, 4 not available
g_gpuq      resq 1              ; PDH query
g_gpueng    resq 1              ; and its counters
g_gpuded    resq 1
g_gpushr    resq 1
g_gpubuf    resq 1
g_gpucb     resq 1
g_gputhread resq 1              ; the thread that opens all this
g_pdhlib    resq 1
p_pdhopen   resq 1
p_pdhclose  resq 1
p_pdhadd    resq 1
p_pdhcoll   resq 1
p_pdharr    resq 1
p_kmtquery  resq 1
p_kmtclose  resq 1

section .rdata
align 8
iid_factory1: dd 0x770AAE78
              dw 0xF26F, 0x4DBA
              db 0xA8, 0x29, 0x25, 0x3C, 0x83, 0xD1, 0xB3, 0x87
iid_dxgidev:  dd 0x54EC77FA
              dw 0x1377, 0x44E6
              db 0x8C, 0x32, 0x88, 0xFD, 0x5F, 0x44, 0xC8, 0x4C
gpu_kinds:                      ; part of the engine's name, kind; first match counts
    dqstr "compute"
    dq GE_COMP
    dqstr "3d"
    dq GE_3D
    dqstr "copy"
    dq GE_COPY
    dqstr "encode"
    dq GE_ENC
    dqstr "decode"
    dq GE_DEC
    dqstr "codec"
    dq GE_DEC
    dqstr "jpeg"
    dq GE_DEC
    dq 0
gpu_labels:
    dqstr "Overall"
    dqstr "3D"
    dqstr "Compute"
    dqstr "Copy"
    dqstr "Video decode"
    dqstr "Video encode"
cz_open:  db "PdhOpenQueryW", 0
cz_close: db "PdhCloseQuery", 0
cz_add:   db "PdhAddEnglishCounterW", 0
cz_coll:  db "PdhCollectQueryData", 0
cz_arr:   db "PdhGetFormattedCounterArrayW", 0
cz_fact:  db "CreateDXGIFactory1", 0
cz_kopen: db "D3DKMTOpenAdapterFromLuid", 0
cz_kinfo: db "D3DKMTQueryAdapterInfo", 0
cz_kclose: db "D3DKMTCloseAdapter", 0
align 8
dbl_ten:  dq 10.0
dbl_max:  dq 100.0
dbl_min:  dq 0.05

proc gpu_start
    cmp  qword [g_gputhread], 0
    jne  %$ret                  ; runs already
    mov  dword [g_gpuquit], 0
    mov  dword [g_gpustate], 1
    api  CreateThread, 0, 0, &gpu_thread, 0, 0, 0
    mov  [g_gputhread], rax
    test rax, rax
    jnz  %$ret
    mov  dword [g_gpustate], 4  ; do without
endproc

; Stop and give everything back.  The entries on the Performance page stay, so
; this is for the end of the program.
proc gpu_stop
    mov  dword [g_gpuquit], 1
    mov  rbx, [g_gputhread]
    test rbx, rbx
    jz   .ended
    api  WaitForSingleObject, rbx, GPU_WAIT
    test eax, eax
    jnz  %$ret                  ; stuck in a driver: it still uses all of it
    api  CloseHandle, rbx
    mov  qword [g_gputhread], 0
.ended:
    mov  dword [g_gpustate], 0
    inv  gpu_free
endproc

; Close and forget whatever is open, all of it or only a part.  Runs on the
; thread while that is loading, and on the window's thread once it has ended.
proc gpu_free
    cmp  qword [g_gpuq], 0
    je   .closed
    inv  [p_pdhclose], [g_gpuq] ; the counters go with their query
.closed:
    xor  eax, eax
    mov  [g_gpuq], rax
    mov  [g_gpueng], rax
    mov  [g_gpuded], rax
    mov  [g_gpushr], rax
    cmp  qword [g_gpubuf], 0
    je   .cards
    api  HeapFree, [g_heap], 0, [g_gpubuf]
    mov  qword [g_gpubuf], 0
.cards:
    mov  qword [g_gpucb], 0
    lea  rbx, [g_ga]
    mov  esi, [g_nga]
.card:
    test esi, esi
    jz   .library
    dec  esi
    cmp  dword [rbx+GA.kmt], 0
    je   .nextcard
    cmp  qword [p_kmtclose], 0
    je   .nextcard
    inv  [p_kmtclose], &rbx+GA.kmt ; D3DKMT_CLOSEADAPTER is just the handle
.nextcard:
    add  rbx, GA.size
    jmp  .card
.library:
    inv  mzero, &g_ga, MAXGPU*GA.size
    mov  dword [g_nga], 0
    mov  dword [g_gpuleft], 0
    cmp  qword [g_pdhlib], 0
    je   %$ret
    api  FreeLibrary, [g_pdhlib]
    mov  qword [g_pdhlib], 0
endproc

%macro gpu_goon 0               ; to .fail if the program ends meanwhile
    cmp  dword [g_gpuquit], 0
    jne  .fail
%endmacro

%macro getfn 3                  ; module, name, where to put it; to .fail if missing
    api  GetProcAddress, %1, &%2
    test rax, rax
    jz   .fail
    mov  [%3], rax
%endmacro

proc gpu_thread
    api  LoadLibraryExW, "pdh.dll", 0, 0x800 ; from System32 only
    test rax, rax
    jz   .fail
    mov  [g_pdhlib], rax
    mov  rbx, rax
    getfn rbx, cz_close, p_pdhclose
    getfn rbx, cz_open, p_pdhopen
    getfn rbx, cz_add, p_pdhadd
    getfn rbx, cz_coll, p_pdhcoll
    getfn rbx, cz_arr, p_pdharr
    gpu_goon
    inv  gpu_adapters
    gpu_goon
    cmp  dword [g_nga], 0
    je   .fail
    inv  [p_pdhopen], 0, 0, &g_gpuq
    test eax, eax
    jnz  .fail
    inv  [p_pdhadd], [g_gpuq], `\\GPU Engine(*)\\Utilization Percentage`, 0, &g_gpueng
    test eax, eax
    jnz  .fail
    gpu_goon
    inv  [p_pdhadd], [g_gpuq], `\\GPU Adapter Memory(*)\\Dedicated Usage`, 0, &g_gpuded
    inv  [p_pdhadd], [g_gpuq], `\\GPU Adapter Memory(*)\\Shared Usage`, 0, &g_gpushr
    gpu_goon
    inv  [p_pdhcoll], [g_gpuq]
    mov  dword [g_gpustate], 2  ; the window's thread takes over from here
    xor  eax, eax
    jmp  %$ret
.fail:
    inv  gpu_free
    mov  dword [g_gpustate], 4
    xor  eax, eax
endproc

; Fill g_ga with the cards that are not just software.
proc gpu_adapters
    local %$fac, 8
    local %$ad, 8
    local %$desc, 320           ; DXGI_ADAPTER_DESC1, 312 bytes
    local %$ver, 8
    local %$kopen, 16
    local %$pkopen, 8
    local %$lib, 8
    api  GetModuleHandleW, "gdi32.dll"
    mov  rbx, rax
    api  GetProcAddress, rbx, &cz_kinfo
    mov  [p_kmtquery], rax
    api  GetProcAddress, rbx, &cz_kclose
    mov  [p_kmtclose], rax
    api  GetProcAddress, rbx, &cz_kopen
    mov  [%$pkopen], rax
    api  LoadLibraryExW, "dxgi.dll", 0, 0x800
    test rax, rax
    jz   %$ret
    mov  [%$lib], rax
    api  GetProcAddress, rax, &cz_fact
    test rax, rax
    jz   .unload
    mov  qword [%$fac], 0
    inv  rax, &iid_factory1, &%$fac
    test eax, eax
    js   .unload
    xor  r12d, r12d
.next:
    cmp  dword [g_gpuquit], 0
    jne  .done
    mov  rcx, [%$fac]
    mov  rax, [rcx]
    mov  rbx, [rax+12*8]        ; IDXGIFactory1::EnumAdapters1
    inv  rbx, [%$fac], r12d, &%$ad
    test eax, eax
    js   .done
    inc  r12d
    mov  rcx, [%$ad]
    mov  rax, [rcx]
    mov  rbx, [rax+10*8]        ; IDXGIAdapter1::GetDesc1
    inv  rbx, [%$ad], &%$desc
    test eax, eax
    js   .release
    test dword [%$desc+304], 2  ; DXGI_ADAPTER_FLAG_SOFTWARE
    jnz  .release
    mov  rdx, [%$desc+296]      ; the same card can be listed twice
    lea  rdi, [g_ga]
    mov  ecx, [g_nga]
.dup:
    test ecx, ecx
    jz   .new
    cmp  [rdi+GA.luid], rdx
    je   .release
    add  rdi, GA.size
    dec  ecx
    jmp  .dup
.new:
    cmp  dword [g_nga], MAXGPU
    jb   .room
    inc  dword [g_gpuleft]
    jmp  .release
.room:
    mov  [rdi+GA.luid], rdx
    mov  rax, [%$desc+272]
    mov  [rdi+GA.dedcap], rax
    mov  rax, [%$desc+288]
    mov  [rdi+GA.shrcap], rax
    inv  str_copy, &rdi+GA.name, &%$desc, 128
    inv  hist_init, &rdi+GA.hist, HIST*GE_COUNT
    mov  rcx, [%$ad]
    mov  rax, [rcx]
    mov  rbx, [rax+9*8]         ; CheckInterfaceSupport tells the driver version
    inv  rbx, [%$ad], &iid_dxgidev, &%$ver
    test eax, eax
    js   .nodriver
    movzx r8d, word [%$ver+6]
    movzx r9d, word [%$ver+4]
    movzx esi, word [%$ver+2]
    movzx r13d, word [%$ver]
    api  wsprintfW, &rdi+GA.drv, "%u.%u.%u.%u", r8d, r9d, esi, r13d
.nodriver:
    cmp  qword [%$pkopen], 0
    je   .counted
    mov  rax, [rdi+GA.luid]
    mov  [%$kopen], rax
    mov  dword [%$kopen+8], 0
    inv  [%$pkopen], &%$kopen
    test eax, eax
    js   .counted
    mov  eax, [%$kopen+8]
    mov  [rdi+GA.kmt], eax
.counted:
    inc  dword [g_nga]
.release:
    mov  rcx, [%$ad]
    mov  rax, [rcx]
    mov  rbx, [rax+2*8]
    inv  rbx, [%$ad]
    jmp  .next
.done:
    mov  rcx, [%$fac]
    mov  rax, [rcx]
    mov  rbx, [rax+2*8]
    inv  rbx, [%$fac]
.unload:
    api  FreeLibrary, [%$lib]
endproc

; Read one counter into g_gpubuf.   rcx = counter, edx = format  ->  eax = items
; An item is { name, status, value }, 24 bytes.
proc gpu_array
    local %$cb, 8
    local %$n, 8
    mov  rbx, rcx
    mov  esi, edx
    mov  edi, 4
.try:
    mov  rax, [g_gpucb]
    mov  [%$cb], eax
    mov  dword [%$n], 0
    inv  [p_pdharr], rbx, esi, &%$cb, &%$n, [g_gpubuf]
    test eax, eax
    jz   .have
    cmp  eax, PDH_MORE_DATA
    jne  .none
    dec  edi
    jz   .none
    cmp  qword [g_gpubuf], 0
    je   .alloc
    api  HeapFree, [g_heap], 0, [g_gpubuf]
.alloc:
    mov  eax, [%$cb]
    add  eax, 0x4000
    mov  [g_gpucb], rax
    api  HeapAlloc, [g_heap], 0, rax
    mov  [g_gpubuf], rax
    test rax, rax
    jnz  .try
    mov  qword [g_gpucb], 0
.none:
    xor  eax, eax
    jmp  %$ret
.have:
    mov  eax, [%$n]
endproc

proc gpu_hex                    ; rcx = text  ->  eax = value, rcx = behind it
    xor  eax, eax
.next:
    movzx edx, word [rcx]
    lea  r8d, [rdx-'0']
    cmp  r8d, 9
    jbe  .digit
    or   edx, 0x20
    lea  r8d, [rdx-'a'+10]
    lea  edx, [rdx-'a']
    cmp  edx, 5
    ja   %$ret
.digit:
    shl  eax, 4
    or   eax, r8d
    add  rcx, 2
    jmp  .next
endproc

proc gpu_dec                    ; rcx = text  ->  eax = value, rcx = behind it
    xor  eax, eax
.next:
    movzx edx, word [rcx]
    sub  edx, '0'
    cmp  edx, 9
    ja   %$ret
    imul eax, eax, 10
    add  eax, edx
    add  rcx, 2
    jmp  .next
endproc

; "luid_0x00000000_0x0000DF38..."   rcx = text  ->  rax = GA* or 0, rcx = behind it
proc gpu_byluid
    add  rcx, 7*2               ; "luid_0x"
    inv  gpu_hex, rcx
    mov  ebx, eax
    add  rcx, 3*2               ; "_0x"
    inv  gpu_hex, rcx
    shl  rbx, 32
    or   rbx, rax
    lea  rax, [g_ga]
    mov  edx, [g_nga]
.next:
    test edx, edx
    jz   .none
    cmp  [rax+GA.luid], rbx
    je   %$ret
    add  rax, GA.size
    dec  edx
    jmp  .next
.none:
    xor  eax, eax
endproc

; "pid_12_luid_0x0_0x0_phys_0_eng_3_engtype_Copy"
; rcx = text  ->  rax = GA* or 0, ecx = engine, edx = pid
proc gpu_instance
    mov  rsi, rcx
    cmp  dword [rsi], 'p' | ('i'<<16)
    jne  .bad
    add  rcx, 4*2
    inv  gpu_dec, rcx
    mov  r12d, eax
    add  rcx, 2                 ; "_"
    cmp  dword [rcx], 'l' | ('u'<<16)
    jne  .bad
    inv  gpu_byluid, rcx
    test rax, rax
    jz   .bad
    mov  rdi, rax
    cmp  dword [rcx], '_' | ('p'<<16)
    jne  .bad
    add  rcx, 6*2               ; "_phys_"
    inv  gpu_dec, rcx
    cmp  dword [rcx], '_' | ('e'<<16)
    jne  .bad
    add  rcx, 5*2               ; "_eng_"
    inv  gpu_dec, rcx
    cmp  eax, MAXENG
    jae  .bad
    mov  r13d, eax
    cmp  byte [rdi+GA.kind+r13], 0
    jne  .known
    cmp  dword [rcx], '_' | ('e'<<16)
    jne  .bad
    lea  rsi, [rcx+9*2]         ; "_engtype_"
    lea  rbx, [gpu_kinds]
.kind:
    mov  rdx, [rbx]
    mov  r14d, GE_OTHER
    test rdx, rdx
    jz   .classified
    api  StrStrIW, rsi, rdx
    mov  r14d, [rbx+8]
    test rax, rax
    jnz  .classified
    add  rbx, 16
    jmp  .kind
.classified:
    inc  r14d
    mov  [rdi+GA.kind+r13], r14b
.known:
    mov  rax, rdi
    mov  ecx, r13d
    mov  edx, r12d
    jmp  %$ret
.bad:
    xor  eax, eax
endproc

; One sample.  Called with the other counters, on the window's thread.
proc gpu_sample
    local %$perf, 64            ; D3DKMT_ADAPTER_PERFDATA
    local %$qa, 24              ; D3DKMT_QUERYADAPTERINFO
    cmp  dword [g_gpustate], 3
    je   .running
    cmp  dword [g_gpustate], 2
    jne  %$ret
    ; first time: list the cards on the Performance page
    mov  dword [g_gpustate], 3
    lea  rbx, [g_ga]
    xor  r12d, r12d
.list:
    cmp  r12d, [g_nga]
    jae  .running
    inv  pi_new, PT_GPU
    mov  [rbx+GA.pi], rax
    test rax, rax
    jz   .noroom
    mov  rsi, rax
    mov  [rsi+PI.index], r12d
    lstr rdx, "GPU"
    cmp  dword [g_nga], 1
    jne  .number
    inv  str_copy, &rsi+PI.name, rdx, 80
    jmp  .model
.number:
    api  wsprintfW, &rsi+PI.name, "GPU %u", r12d ; numbered as Windows does
.model:
    inv  str_copy, &rsi+PI.model, &rbx+GA.name, 128
    jmp  .listed
.noroom:
    inc  dword [g_pileft]
.listed:
    add  rbx, GA.size
    inc  r12d
    jmp  .list

.running:
    lea  rbx, [g_ga]
    mov  r12d, [g_nga]
.zero:
    test r12d, r12d
    jz   .zeroed
    inv  mzero, &rbx+GA.sum, MAXENG*8
    add  rbx, GA.size
    dec  r12d
    jmp  .zero
.zeroed:
    lea  rax, [g_procs]
    mov  rcx, [pages+PG.count]
.zeroproc:
    test rcx, rcx
    jz   .collect
    mov  dword [rax+PR.gpu], 0
    add  rax, PR.size
    dec  rcx
    jmp  .zeroproc
.collect:
    inv  [p_pdhcoll], [g_gpuq]
    test eax, eax
    jnz  .totals

    inv  gpu_array, [g_gpueng], PDH_DOUBLE
    mov  r12d, eax
    mov  r13, [g_gpubuf]
.engine:
    test r12d, r12d
    jz   .memory
    dec  r12d
    cmp  dword [r13+8], 1       ; valid data, new or not
    ja   .nextengine
    movsd xmm0, [r13+16]
    comisd xmm0, [dbl_min]
    jbe  .nextengine            ; most of them are idle
    inv  gpu_instance, [r13]
    test rax, rax
    jz   .nextengine
    movsd xmm0, [r13+16]
    movsd xmm1, [rax+GA.sum+rcx*8]
    addsd xmm1, xmm0
    movsd [rax+GA.sum+rcx*8], xmm1
    minsd xmm0, [dbl_max]
    mulsd xmm0, [dbl_ten]
    cvtsd2si esi, xmm0
    mov  ecx, edx               ; a process counts with its busiest engine
    inv  proc_bypid, rcx
    test rax, rax
    jz   .nextengine
    cmp  esi, [rax+PR.gpu]
    jbe  .nextengine
    mov  [rax+PR.gpu], esi
.nextengine:
    add  r13, 24
    jmp  .engine

.memory:
    mov  r14d, GA.ded
    mov  rcx, [g_gpuded]
.memcounter:
    test rcx, rcx
    jz   .memnext
    inv  gpu_array, rcx, PDH_LARGE
    mov  r12d, eax
    mov  r13, [g_gpubuf]
.memitem:
    test r12d, r12d
    jz   .memnext
    dec  r12d
    cmp  dword [r13+8], 1
    ja   .memskip
    inv  gpu_byluid, [r13]
    test rax, rax
    jz   .memskip
    mov  rcx, [r13+16]
    mov  [rax+r14], rcx
.memskip:
    add  r13, 24
    jmp  .memitem
.memnext:
    mov  rcx, [g_gpushr]
    cmp  r14d, GA.ded
    mov  r14d, GA.shr
    je   .memcounter

.totals:                        ; the busiest engine of each kind, and of all
    lea  rbx, [g_ga]
    mov  r12d, [g_nga]
.card:
    test r12d, r12d
    jz   %$ret
    dec  r12d
    inv  mzero, &rbx+GA.util, 8*4
    xor  ecx, ecx
.eng:
    movsd xmm0, [rbx+GA.sum+rcx*8]
    minsd xmm0, [dbl_max]
    mulsd xmm0, [dbl_ten]
    cvtsd2si eax, xmm0
    cmp  eax, [rbx+GA.util]
    jbe  .notall
    mov  [rbx+GA.util], eax
.notall:
    movzx edx, byte [rbx+GA.kind+rcx]
    test edx, edx
    jz   .nexteng
    dec  edx
    cmp  eax, [rbx+GA.util+rdx*4]
    jbe  .nexteng
    mov  [rbx+GA.util+rdx*4], eax
.nexteng:
    inc  ecx
    cmp  ecx, MAXENG
    jb   .eng
    xor  esi, esi
.push:
    imul ecx, esi, HIST*4
    lea  rcx, [rbx+GA.hist+rcx]
    inv  hist_push, rcx, dword [rbx+GA.util+rsi*4]
    inc  esi
    cmp  esi, GE_COUNT
    jb   .push

    ; temperature
    mov  dword [rbx+GA.temp], 0
    cmp  dword [rbx+GA.kmt], 0
    je   .entry
    cmp  qword [p_kmtquery], 0
    je   .entry
    inv  mzero, &%$perf, 64
    mov  eax, [rbx+GA.kmt]
    mov  [%$qa], eax
    mov  dword [%$qa+4], 62     ; KMTQAITYPE_ADAPTERPERFDATA
    lea  rax, [%$perf]
    mov  [%$qa+8], rax
    mov  qword [%$qa+16], 64
    inv  [p_kmtquery], &%$qa
    test eax, eax
    js   .entry
    mov  eax, [%$perf+56]
    cmp  eax, 1500              ; no card is that hot
    ja   .entry
    mov  [rbx+GA.temp], eax
.entry:
    mov  rsi, [rbx+GA.pi]
    test rsi, rsi
    jz   .nextcard
    mov  eax, [rbx+GA.util]
    mov  [rsi+PI.util], eax
    inv  hist_push, &rsi+PI.ha, dword [rbx+GA.util]
    mov  rdx, [rbx+GA.ded]      ; memory in use, in MB
    shr  rdx, 20
    inv  hist_push, &rsi+PI.hc, edx
.nextcard:
    add  rbx, GA.size
    jmp  .card
endproc

proc gpu_ofpi                   ; rcx = PI*  ->  rax = GA*
    mov  eax, [rcx+PI.index]
    imul eax, eax, GA.size
    lea  rcx, [g_ga]
    add  rax, rcx
endproc

; Six small graphs, one per kind of engine, and memory below them, in the area
; of g_gd.   rcx = hdc, rdx = PI*
proc gpu_graphs
    local %$x, 8
    local %$y, 8
    local %$w, 8
    local %$h, 8
    local %$cw, 8               ; cell size including the gap
    local %$ch, 8
    local %$cap, 8
    local %$gap, 8
    local %$num, 64
    mov  rbx, rcx
    mov  rsi, rdx
    inv  gpu_ofpi, rsi
    mov  rdi, rax
    inv  graph_setup, rsi
    mov  eax, [g_gd+GD.x]
    mov  [%$x], eax
    mov  eax, [g_gd+GD.y]
    mov  [%$y], eax
    mov  eax, [g_gd+GD.w]
    mov  [%$w], eax
    mov  eax, [g_gd+GD.h]
    mov  [%$h], eax
    sc   ecx, 22
    mov  [%$cap], ecx
    sc   ecx, 14
    mov  [%$gap], ecx
    ; three rows of equal height, each with a caption above but the first,
    ; whose caption has its place already
    mov  eax, [%$h]
    add  eax, [%$cap]
    xor  edx, edx
    mov  ecx, 3
    div  ecx
    mov  [%$ch], eax
    mov  eax, [%$w]
    add  eax, [%$gap]
    xor  edx, edx
    mov  ecx, 3
    div  ecx
    mov  [%$cw], eax
    sc   ecx, 10                ; first: sc overwrites eax
    mov  eax, [%$ch]
    sub  eax, [%$cap]
    cmp  eax, ecx
    jl   %$ret
    mov  [g_gd+GD.h], eax
    mov  eax, [%$cw]
    sub  eax, [%$gap]
    mov  [g_gd+GD.w], eax
    mov  dword [g_gd+GD.grid], 0
    mov  qword [g_gd+GD.hb], 0
    xor  r12d, r12d
.cell:
    mov  eax, r12d
    xor  edx, edx
    mov  ecx, 3
    div  ecx
    imul edx, [%$cw]
    add  edx, [%$x]
    mov  [g_gd+GD.x], edx
    imul eax, [%$ch]
    add  eax, [%$y]
    mov  [g_gd+GD.y], eax
    imul ecx, r12d, HIST*4
    lea  rcx, [rdi+GA.hist+rcx]
    mov  [g_gd+GD.ha], rcx
    inv  round_pct, dword [rdi+GA.util+r12*4]
    mov  r8d, eax
    api  wsprintfW, &%$num, "%u%%", r8d
    lea  rdx, [gpu_labels]
    inv  graph_caption, rbx, [rdx+r12*8], &%$num
    inv  graph_draw, rbx
    inc  r12d
    cmp  r12d, GE_COUNT
    jb   .cell

    ; dedicated memory, or shared where a card has none of its own
    mov  eax, [%$x]
    mov  [g_gd+GD.x], eax
    mov  eax, [%$w]
    mov  [g_gd+GD.w], eax
    mov  eax, [%$ch]
    add  eax, eax
    add  eax, [%$y]
    mov  [g_gd+GD.y], eax
    lea  rcx, [rsi+PI.hc]
    mov  [g_gd+GD.ha], rcx
    mov  rax, [rdi+GA.dedcap]
    shr  rax, 20
    mov  ecx, 1
    cmp  eax, ecx
    cmovb eax, ecx
    mov  [g_gd+GD.max], eax
    inv  fmt_bytes, &%$num, [rdi+GA.dedcap], &s_empty
    inv  graph_caption, rbx, "Dedicated memory in use", &%$num
    inv  graph_draw, rbx
endproc
