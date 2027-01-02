; ============================================================================
;  macros.inc - Win64 calling convention, stack frames, unwind data
; ----------------------------------------------------------------------------
;  proc NAME ... endproc
;      Uniform frame.  Saves every non-volatile GPR, reserves 128 bytes of
;      outgoing argument space (16 arguments) and emits .pdata/.xdata so that
;      debuggers and SEH can unwind through us.   "jmp %$ret" leaves early.
;
;  local %$name, bytes
;      Declares a stack local.  Use it as [%$name] or, as an argument, &%$name.
;
;  api Func, args...     call an imported function (declares the extern itself)
;  inv func, args...     call one of our own procedures
;
;  Argument forms understood by api/inv:
;      reg / imm / [mem]     passed as is (64-bit)
;      reg32 / dword [mem]   zero extended
;      &symbol               address of symbol
;      "text"                address of a UTF-16 literal placed in .rdata
;
;  Stack arguments are stored first (clobbering rax), then rcx, rdx, r8, r9 in
;  that order, so only pass volatile registers where that order is harmless.
; ============================================================================

bits 64
default rel

%define ARG1  rcx
%define ARG2  rdx
%define ARG3  r8
%define ARG4  r9
%define ARGD1 ecx
%define ARGD2 edx
%define ARGD3 r8d
%define ARGD4 r9d

; incoming stack arguments, valid inside a proc
%define SARG5 rbp+48
%define SARG6 rbp+56
%define SARG7 rbp+64

; 32-bit register -> containing 64-bit register
%define __r32_eax  rax
%define __r32_ebx  rbx
%define __r32_ecx  rcx
%define __r32_edx  rdx
%define __r32_esi  rsi
%define __r32_edi  rdi
%define __r32_r8d  r8
%define __r32_r9d  r9
%define __r32_r10d r10
%define __r32_r11d r11
%define __r32_r12d r12
%define __r32_r13d r13
%define __r32_r14d r14
%define __r32_r15d r15

; ---------------------------------------------------------------- frames ----

%macro proc 1
    %push proc
    %assign %$loc 0
    section .text
    align 16
%1:
%$start:
    push rbp
    mov  rbp, rsp
    push rbx
    push rsi
    push rdi
    push r12
    push r13
    push r14
    push r15
    sub  rsp, %$frame
%$body:
%endmacro

%macro local 1-2 8
    %assign %$loc ((%$loc + (%2) + 7) & ~7)
    %xdefine %1 rbp-56-%$loc
%endmacro

%macro endproc 0
%$ret:
    add  rsp, %$frame
    pop  r15
    pop  r14
    pop  r13
    pop  r12
    pop  rdi
    pop  rsi
    pop  rbx
    pop  rbp
    ret
%$end:
    ; rbp is 16-aligned after its push; 7 more pushes = 56 bytes, so the
    ; allocation must be 8 mod 16 to leave rsp aligned at every call.
%$frame equ (((%$loc) + 15) & ~15) + 136
    section .pdata
    dd %$start wrt ..imagebase
    dd %$end   wrt ..imagebase
    dd %$xd    wrt ..imagebase
    section .xdata rdata align=4
    align 4, db 0
%$xd:
    db 1, 22, 10, 0             ; version 1, prologue 22 bytes, 10 slots
    db 22, 0x01                 ; UWOP_ALLOC_LARGE
    dw %$frame/8
    db 15, 0xF0                 ; UWOP_PUSH_NONVOL r15
    db 13, 0xE0                 ; r14
    db 11, 0xD0                 ; r13
    db  9, 0xC0                 ; r12
    db  7, 0x70                 ; rdi
    db  6, 0x60                 ; rsi
    db  5, 0x30                 ; rbx
    db  1, 0x50                 ; rbp
    section .text
    %pop proc
%endmacro

; ----------------------------------------------------------------- calls ----

%macro _setarg 2                ; index, value
    %ifstr %2
        [section .rdata]
        align 2, db 0
%%s:    dw __utf16__(%2), 0
        __SECT__
        %if %1 <= 4
            lea ARG%1, [%%s]
        %else
            lea rax, [%%s]
            mov [rsp+(%1-1)*8], rax
        %endif
    %else
        %defstr %%t %2
        %substr %%c %%t 1
        %substr %%d %%t 1,5
        %if %%c == '&'
            %substr %%r %%t 2,-1
            %deftok %%x %%r
            %if %1 <= 4
                lea ARG%1, [%%x]
            %else
                lea rax, [%%x]
                mov [rsp+(%1-1)*8], rax
            %endif
        %elifidn %%d,'dword'
            %if %1 <= 4
                mov ARGD%1, %2
            %else
                mov eax, %2
                mov [rsp+(%1-1)*8], rax
            %endif
        %elif %%c == '['
            %if %1 <= 4
                mov ARG%1, %2
            %else
                mov rax, %2
                mov [rsp+(%1-1)*8], rax
            %endif
        %elifidn %2,0
            %if %1 <= 4
                xor ARGD%1, ARGD%1
            %else
                mov qword [rsp+(%1-1)*8], 0
            %endif
        %else
            %assign %%is32 0
            %iftoken %2
                %ifid %2
                    %ifdef __r32_%2
                        %assign %%is32 1
                    %endif
                %endif
            %endif
            %if %%is32
                %if %1 <= 4
                    %ifnidni %2,ARGD%1
                        mov ARGD%1, %2
                    %endif
                %else
                    mov [rsp+(%1-1)*8], __r32_%2
                %endif
            %else
                %if %1 <= 4
                    %ifnidni %2,ARG%1
                        mov ARG%1, %2
                    %endif
                %else
                    mov qword [rsp+(%1-1)*8], %2
                %endif
            %endif
        %endif
    %endif
%endmacro

%macro _args 1-*
    %assign %%i 1
    %rep %0
        %if %%i > 4
            _setarg %%i, %1
        %endif
        %rotate 1
        %assign %%i %%i+1
    %endrep
    %assign %%i 1
    %rep %0
        %if %%i <= 4
            _setarg %%i, %1
        %endif
        %rotate 1
        %assign %%i %%i+1
    %endrep
%endmacro

%macro api 1-*
    %ifndef __ext_%1
        %define __ext_%1 1
        extern %1
    %endif
    %if %0 > 1
        _args %{2:-1}
    %endif
    call %1
%endmacro

%macro inv 1-*
    %if %0 > 1
        _args %{2:-1}
    %endif
    call %1
%endmacro

; ------------------------------------------------------------------ misc ----

; load the address of a UTF-16 literal
%macro lstr 2
    [section .rdata]
    align 2, db 0
%%s: dw __utf16__(%2), 0
    __SECT__
    lea %1, [%%s]
%endmacro

; named UTF-16 string (use inside .rdata)
%macro ustr 2+
    align 2, db 0
%1: dw __utf16__(%2), 0
%endmacro

; pointer to a UTF-16 literal, for tables
%macro dqstr 1
    [section .rdstr rdata align=2]
%%s: dw __utf16__(%1), 0
    __SECT__
    dq %%s
%endmacro

; fill a RECT:  setrc base, left, top, right, bottom   (clobbers eax)
%macro setrc 5
    mov eax, %2
    mov [%1], eax
    mov eax, %3
    mov [%1+4], eax
    mov eax, %4
    mov [%1+8], eax
    mov eax, %5
    mov [%1+12], eax
%endmacro

; dst = n scaled from 96 dpi to the window dpi   (clobbers eax only)
%macro sc 2
    mov eax, %2
    call scale_eax
    %ifnidni %1,eax
        mov %1, eax
    %endif
%endmacro

; dispatch on a value held in a register
%macro on 3                     ; reg, value, label
    cmp %1, %2
    je  %3
%endmacro

; eax = 1, 0 or -1 for a > b, a = b, a < b, unsigned   (clobbers edx)
%macro order 2
    xor  edx, edx
    cmp  %1, %2
    seta dl
    sbb  edx, 0
    mov  eax, edx
%endmacro

; colours are written 0xRRGGBB and stored as COLORREF 0x00BBGGRR
%define HEX(x) ((((x)>>16)&0xFF)|((x)&0xFF00)|(((x)&0xFF)<<16))
