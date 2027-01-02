; ============================================================================
;  util.inc - memory, strings, number formatting, errors, shell helpers
; ============================================================================

; eax = value at 96 dpi  ->  eax = value at the window dpi.  Preserves the rest.
scale_eax:
    imul eax, [g_dpi]
    add  eax, 48
    push rdx
    push rcx
    xor  edx, edx
    mov  ecx, 96
    div  ecx
    pop  rcx
    pop  rdx
    ret

proc mzero                      ; rcx = ptr, rdx = bytes
    mov  rdi, rcx
    mov  rcx, rdx
    xor  eax, eax
    rep  stosb
endproc

proc mcopy                      ; rcx = dst, rdx = src, r8 = bytes (forward)
    mov  rdi, rcx
    mov  rsi, rdx
    mov  rcx, r8
    rep  movsb
endproc

; rcx = dst, rdx = src (may be null), r8d = capacity in WCHARs
; rax = pointer to the terminator written
proc str_copy
    test r8d, r8d
    jle  .done
    test rdx, rdx
    jz   .end
.next:
    dec  r8d
    jle  .end
    movzx eax, word [rdx]
    mov  [rcx], ax
    test eax, eax
    jz   .done
    add  rcx, 2
    add  rdx, 2
    jmp  .next
.end:
    mov  word [rcx], 0
.done:
    mov  rax, rcx
endproc

; The same for text that is only shown: when it does not fit, it ends in an
; ellipsis.
proc str_fit
    mov  rbx, rcx
    mov  rsi, rdx
    inv  str_copy, rcx, rdx, r8d
    mov  rcx, rax
    sub  rcx, rbx               ; bytes copied
    jz   %$ret
    cmp  word [rsi+rcx], 0
    je   %$ret                  ; that was all
    cmp  rcx, 4
    jb   .mark
    movzx edx, word [rax-2]     ; do not leave half of a character outside the
    and  edx, 0xFC00            ; basic plane behind
    cmp  edx, 0xDC00
    jne  .mark
    sub  rax, 2
    mov  word [rax], 0
.mark:
    mov  word [rax-2], 0x2026
endproc

; rcx = string, edx = seed  ->  rax = non-zero FNV-1a style 64-bit hash
proc str_hash
    mov  rax, 0xcbf29ce484222325
    xor  rax, rdx
    mov  r8, 0x100000001b3
.next:
    movzx edx, word [rcx]
    test edx, edx
    jz   .done
    xor  rax, rdx
    imul rax, r8
    add  rcx, 2
    jmp  .next
.done:
    or   rax, 1
endproc

; rcx = buf, rdx = bytes  ->  "1,234.5 MB"
proc fmt_mb
    mov  rbx, rcx
    mov  rax, rdx
    shr  rax, 10
    lea  rax, [rax+rax*4]
    add  rax, rax
    shr  rax, 10                ; tenths of a megabyte
    xor  edx, edx
    mov  ecx, 10
    div  rcx
    mov  r12, rdx               ; fraction
    cmp  rax, 1000
    jae  .big
    api  wsprintfW, rbx, "%u.%u MB", rax, r12
    jmp  %$ret
.big:
    xor  edx, edx
    mov  ecx, 1000
    div  rcx
    mov  rsi, rax
    mov  rdi, rdx
    api  wsprintfW, rbx, "%u,%03u.%u MB", rsi, rdi, r12
endproc

section .rdata
align 8
size_units: dq .b, .k, .m, .g, .t, .p, .e
ustr .e, "EB"
ustr .b, "B"
ustr .k, "KB"
ustr .m, "MB"
ustr .g, "GB"
ustr .t, "TB"
ustr .p, "PB"
align 8
bit_units: dq .b, .k, .m, .g, .t, .p, .e
ustr .p, "Pbps"
ustr .e, "Ebps"
ustr .b, "bps"
ustr .k, "Kbps"
ustr .m, "Mbps"
ustr .g, "Gbps"
ustr .t, "Tbps"
ustr s_empty, ""
ustr s_per_s, "/s"

; rcx = buf, rdx = bytes, r8 = suffix string ("" or "/s")
proc fmt_bytes
    mov  rbx, rcx
    mov  rsi, r8
    mov  eax, 10
    mul  rdx                    ; retain overflow for the first scaling step
    xor  edi, edi
    test rdx, rdx
    jz   .scale
    shrd rax, rdx, 10
    inc  edi
.scale:
    cmp  rax, 10240
    jb   .scaled
    shr  rax, 10
    inc  edi
    jmp  .scale
.scaled:
    xor  edx, edx
    mov  ecx, 10
    div  rcx
    lea  r9, [size_units]
    mov  r12, [r9+rdi*8]
    mov  r13, rdx
    mov  r14, rax
    test edi, edi
    jz   .whole
    cmp  r14, 100
    jae  .whole
    api  wsprintfW, rbx, "%u.%u %s%s", r14, r13, r12, rsi
    jmp  %$ret
.whole:
    api  wsprintfW, rbx, "%u %s%s", r14, r12, rsi
endproc

; rcx = buf, rdx = bits per second
proc fmt_bits
    mov  rbx, rcx
    mov  eax, 10
    mul  rdx
    xor  edi, edi
    mov  ecx, 1000
    test rdx, rdx
    jz   .scale
    div  rcx
    inc  edi
.scale:
    cmp  rax, 10000
    jb   .scaled
    xor  edx, edx
    div  rcx
    inc  edi
    jmp  .scale
.scaled:
    xor  edx, edx
    mov  ecx, 10
    div  rcx
    lea  r9, [bit_units]
    mov  r12, [r9+rdi*8]
    mov  r13, rdx
    mov  r14, rax
    test edi, edi
    jz   .whole
    cmp  r14, 100
    jae  .whole
    api  wsprintfW, rbx, "%u.%u %s", r14, r13, r12
    jmp  %$ret
.whole:
    api  wsprintfW, rbx, "%u %s", r14, r12
endproc

; rcx = buf, rdx = count  ->  "123,456"
proc fmt_count
    mov  rbx, rcx
    mov  rax, rdx
    mov  ecx, 1000
    xor  edx, edx
    div  rcx
    mov  rsi, rdx               ; ones
    test rax, rax
    jz   .small
    xor  edx, edx
    div  rcx
    mov  rdi, rdx               ; thousands
    mov  r12, rax               ; millions
    test rax, rax
    jz   .mid
    cmp  rax, rcx
    jae  .billions
    api  wsprintfW, rbx, "%u,%03u,%03u", r12, rdi, rsi
    jmp  %$ret
.billions:
    xor  edx, edx
    div  rcx
    mov  r12, rdx
    api  wsprintfW, rbx, "%u,%03u,%03u,%03u", rax, r12, rdi, rsi
    jmp  %$ret
.mid:
    api  wsprintfW, rbx, "%u,%03u", rdi, rsi
    jmp  %$ret
.small:
    api  wsprintfW, rbx, "%u", rsi
endproc

; rcx = buf, rdx = milliseconds  ->  d:hh:mm:ss
proc fmt_uptime
    mov  rbx, rcx
    mov  rax, rdx
    xor  edx, edx
    mov  ecx, 1000
    div  rcx
    xor  edx, edx
    mov  ecx, 60
    div  rcx
    mov  rsi, rdx               ; s
    xor  edx, edx
    div  rcx
    mov  rdi, rdx               ; m
    xor  edx, edx
    mov  ecx, 24
    div  rcx
    mov  r12, rdx               ; h
    mov  r13, rax               ; d
    api  wsprintfW, rbx, "%u:%02u:%02u:%02u", r13, r12, rdi, rsi
endproc

; ecx = base colour, edx = tint, r8d = amount 0..256  ->  eax
proc blend
    xor  eax, eax
    xor  r9d, r9d               ; shift
.chan:
    mov  r10d, ecx
    mov  r11d, edx
    and  r10d, 0xFF
    and  r11d, 0xFF
    sub  r11d, r10d
    imul r11d, r8d
    sar  r11d, 8
    add  r10d, r11d
    push rcx
    mov  ecx, r9d
    shl  r10d, cl
    pop  rcx
    or   eax, r10d
    shr  ecx, 8
    shr  edx, 8
    add  r9d, 8
    cmp  r9d, 24
    jb   .chan
endproc

; ecx = COLORREF, edx = alpha 0..255  ->  eax = GDI+ ARGB
proc argb
    mov  eax, ecx
    bswap eax                   ; RRGGBB00
    shr  eax, 8
    shl  edx, 24
    or   eax, edx
endproc

; rcx = what failed, edx = win32 error.   Offers elevation on access denied.
proc show_error
    local %$msg, 1024
    local %$buf, 2400
    mov  rbx, rcx
    mov  esi, edx
    mov  word [%$msg], 0
    api  FormatMessageW, FORMAT_MESSAGE_FROM_SYSTEM|FORMAT_MESSAGE_IGNORE_INSERTS, 0, esi, 0, &%$msg, 500, 0
    test eax, eax
    jnz  .have
    inv  str_copy, &%$msg, "The operation could not be completed.", 100
.have:
    cmp  esi, ERROR_ACCESS_DENIED
    jne  .plain
    cmp  dword [g_isadmin], 0
    jne  .plain
    api  wsprintfW, &%$buf, `%s\n\n%s\nTask Manager is not running with administrator rights. Restart it as administrator?`, rbx, &%$msg
    api  MessageBoxW, [g_owner], &%$buf, "Task Manager", MB_YESNO|MB_ICONWARNING
    cmp  eax, IDYES
    jne  %$ret
    inv  restart_admin
    jmp  %$ret
.plain:
    api  wsprintfW, &%$buf, `%s\n\n%s\nError code: %u`, rbx, &%$msg, esi
    api  MessageBoxW, [g_owner], &%$buf, "Task Manager", MB_OK|MB_ICONERROR
endproc

; Relaunch elevated.  The new instance gets /elevated so that it does not hand
; over to this one, which exits once the launch has succeeded.
proc restart_admin
    local %$path, 1040
    inv  settings_save          ; before the new one reads them
    api  GetModuleFileNameW, 0, &%$path, 520
    api  ShellExecuteW, [g_hwnd], "runas", &%$path, "/elevated", 0, SW_SHOWNORMAL
    cmp  rax, 32
    jle  %$ret                  ; declined at the UAC prompt
    api  DestroyWindow, [g_hwnd]
endproc

; rcx = text  ->  clipboard
proc copy_text
    mov  rbx, rcx
    api  lstrlenW, rbx
    lea  esi, [rax*2+2]
    ; Prepare the replacement before touching the user's clipboard.
    api  GlobalAlloc, GMEM_MOVEABLE, rsi
    mov  rdi, rax
    test rax, rax
    jz   %$ret
    api  GlobalLock, rdi
    test rax, rax
    jz   .free
    inv  mcopy, rax, rbx, rsi
    api  GlobalUnlock, rdi
    api  OpenClipboard, [g_hwnd]
    test eax, eax
    jz   .free
    api  EmptyClipboard
    test eax, eax
    jz   .failed
    api  SetClipboardData, CF_UNICODETEXT, rdi
    test rax, rax
    jnz  .close                 ; ownership transferred to the system
.failed:
    api  CloseClipboard
.free:
    api  GlobalFree, rdi
    jmp  %$ret
.close:
    api  CloseClipboard
endproc

; Read one string from a file's version resource.
; rcx = path, rdx = value name, r8 = out, r9d = capacity
proc file_version_string
    local %$dummy, 8
    local %$ptr, 8
    local %$len, 8
    local %$query, 256
    mov  r12, rcx
    mov  r13, rdx
    mov  r14, r8
    mov  r15d, r9d
    mov  word [r14], 0
    api  GetFileVersionInfoSizeW, r12, &%$dummy
    test eax, eax
    jz   %$ret
    mov  esi, eax
    api  HeapAlloc, [g_heap], 0, rsi
    test rax, rax
    jz   %$ret
    mov  rbx, rax
    api  GetFileVersionInfoW, r12, 0, esi, rbx
    test eax, eax
    jz   .free
    api  VerQueryValueW, rbx, `\\VarFileInfo\\Translation`, &%$ptr, &%$len
    test eax, eax
    jz   .free
    cmp  dword [%$len], 4
    jb   .free
    mov  rax, [%$ptr]
    movzx esi, word [rax]
    movzx edi, word [rax+2]
    api  wsprintfW, &%$query, `\\StringFileInfo\\%04x%04x\\%s`, rsi, rdi, r13
    api  VerQueryValueW, rbx, &%$query, &%$ptr, &%$len
    test eax, eax
    jz   .free
    cmp  dword [%$len], 0
    je   .free
    inv  str_fit, r14, [%$ptr], r15d
.free:
    api  HeapFree, [g_heap], 0, rbx
endproc

; rcx = path  ->  eax = index in the system image list (default icon on failure)
proc icon_index
    local %$sfi, SHFILEINFOW.size
    mov  dword [%$sfi+SHFILEINFOW.iIcon], 0
    api  SHGetFileInfoW, rcx, 0, &%$sfi, SHFILEINFOW.size, SHGFI_SYSICONINDEX|SHGFI_SMALLICON
    test rax, rax
    jz   .def
    mov  eax, [%$sfi+SHFILEINFOW.iIcon]
    jmp  %$ret
.def:
    mov  eax, [g_deficon]
endproc

; rcx = path  ->  open Explorer with the file selected
proc open_location
    local %$args, 1400
    cmp  word [rcx], 0
    je   .none
    mov  rbx, rcx
    api  wsprintfW, &%$args, '/select,"%s"', rbx
    api  ShellExecuteW, [g_hwnd], "open", "explorer.exe", &%$args, 0, SW_SHOWNORMAL
    jmp  %$ret
.none:
    api  MessageBoxW, [g_owner], "The file location is not available. Windows protects this item from standard users.", "Task Manager", MB_OK|MB_ICONINFORMATION
endproc

; rcx = path  ->  shell property sheet
proc open_properties
    local %$sei, SHELLEXECUTEINFOW.size
    cmp  word [rcx], 0
    je   .none
    mov  rbx, rcx
    inv  mzero, &%$sei, SHELLEXECUTEINFOW.size
    mov  dword [%$sei+SHELLEXECUTEINFOW.cbSize], SHELLEXECUTEINFOW.size
    mov  dword [%$sei+SHELLEXECUTEINFOW.fMask], SEE_MASK_INVOKEIDLIST
    mov  rax, [g_hwnd]
    mov  [%$sei+SHELLEXECUTEINFOW.hwnd], rax
    mov  [%$sei+SHELLEXECUTEINFOW.lpFile], rbx
    lstr rax, "properties"
    mov  [%$sei+SHELLEXECUTEINFOW.lpVerb], rax
    mov  dword [%$sei+SHELLEXECUTEINFOW.nShow], SW_SHOWNORMAL
    api  ShellExecuteExW, &%$sei
    jmp  %$ret
.none:
    api  MessageBoxW, [g_owner], "Properties are not available. Windows protects this item from standard users.", "Task Manager", MB_OK|MB_ICONINFORMATION
endproc

; Turn on SeDebugPrivilege when the token has it (elevated runs only).
proc enable_debug_priv
    local %$tok, 8
    local %$tp, 16
    api  GetCurrentProcess
    api  OpenProcessToken, rax, TOKEN_ADJUST_PRIVILEGES|TOKEN_QUERY, &%$tok
    test eax, eax
    jz   %$ret
    mov  dword [%$tp], 1
    mov  dword [%$tp+12], SE_PRIVILEGE_ENABLED
    api  LookupPrivilegeValueW, 0, "SeDebugPrivilege", &%$tp+4
    api  AdjustTokenPrivileges, [%$tok], 0, &%$tp, 0, 0, 0
    api  CloseHandle, [%$tok]
endproc
