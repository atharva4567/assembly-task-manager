; ============================================================================
;  startup.inc - programs that run at sign-in, with enable/disable
; ----------------------------------------------------------------------------
;  Entries come from the Run keys and the Startup folders.  Whether one is
;  enabled is kept where Windows keeps it: a 12 byte value per entry below
;  Explorer\StartupApproved, bit 0 of the first byte meaning "disabled",
;  followed by the time it was disabled.
; ============================================================================

struc ST
    .key     resq 1
    .icon    resd 1
    .enabled resd 1
    .src     resq 1             ; SRC*
    .name    resw 260
    .cmd     resw 600
    .exe     resw 600
    .pub     resw 100
    .size:
endstruc
MAXSTART equ 128

struc SRC
    .root    resq 1
    .path    resq 1             ; Run key, or null for a folder
    .csidl   resq 1
    .appr    resq 1             ; StartupApproved subkey
    .label   resq 1
    .size:
endstruc

%define RUNKEY   `Software\\Microsoft\\Windows\\CurrentVersion\\Run`
%define RUNKEY32 `Software\\WOW6432Node\\Microsoft\\Windows\\CurrentVersion\\Run`
%define APPR     `Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run`
%define APPR32   `Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run32`
%define APPRDIR  `Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\StartupFolder`

section .rdata
align 8
startup_sources:
    dq HKEY_CURRENT_USER
    dqstr RUNKEY
    dq 0
    dqstr APPR
    dqstr "Registry (user)"

    dq HKEY_LOCAL_MACHINE
    dqstr RUNKEY
    dq 0
    dqstr APPR
    dqstr "Registry (all users)"

    dq HKEY_LOCAL_MACHINE
    dqstr RUNKEY32
    dq 0
    dqstr APPR32
    dqstr "Registry (all users, 32-bit)"

    dq HKEY_CURRENT_USER, 0, 0x07
    dqstr APPRDIR
    dqstr "Startup folder (user)"

    dq HKEY_LOCAL_MACHINE, 0, 0x18
    dqstr APPRDIR
    dqstr "Startup folder (all users)"
STARTUP_SOURCES equ 5

startup_cols:
    dqstr "Name"
    dd 240, 0
    dqstr "Publisher"
    dd 190, 0
    dqstr "Status"
    dd 90, 0
    dqstr "Source"
    dd 190, 0
    dqstr "Command"
    dd 520, 0

section .bss
alignb 16
g_start     resb (MAXSTART+1)*ST.size ; one more to look at those that do not fit
g_startrows resq MAXROWS
g_starttgt  resb ST.size

proc startup_refresh
    mov  qword [pages+3*PG.size+PG.count], 0
    mov  qword [pages+3*PG.size+PG.left], 0
    mov  dword [g_startskip], 0
    lea  rbx, [startup_sources]
    mov  esi, STARTUP_SOURCES
.source:
    cmp  qword [rbx+SRC.path], 0
    je   .folder
    inv  startup_from_key, rbx
    jmp  .next
.folder:
    inv  startup_from_folder, rbx
.next:
    add  rbx, SRC.size
    dec  esi
    jnz  .source
endproc

; rcx = SRC*  ->  rax = zeroed record, not counted yet
proc startup_slot
    mov  rbx, rcx
    imul rsi, [pages+3*PG.size+PG.count], ST.size
    lea  rax, [g_start]
    add  rsi, rax
    inv  mzero, rsi, ST.size
    mov  [rsi+ST.src], rbx
    mov  rax, rsi
endproc

; Finish a record whose name, command and file are set.   rcx = ST*
proc startup_commit
    local %$val, 32
    local %$cb, 8
    mov  rbx, rcx
    cmp  qword [pages+3*PG.size+PG.count], MAXSTART
    jb   .room
    inc  qword [pages+3*PG.size+PG.left]
    jmp  %$ret
.room:
    mov  rsi, [rbx+ST.src]
    inv  str_hash, &rbx+ST.name, rsi ; the same name may exist in two sources
    mov  [rbx+ST.key], rax
    ; no value, or an even first byte, means enabled
    mov  dword [rbx+ST.enabled], 1
    mov  dword [%$cb], 32
    api  RegGetValueW, [rsi+SRC.root], [rsi+SRC.appr], &rbx+ST.name, RRF_RT_REG_BINARY, 0, &%$val, &%$cb
    test eax, eax
    jnz  .icon
    cmp  dword [%$cb], 0
    je   .icon
    test byte [%$val], 1
    jz   .icon
    mov  dword [rbx+ST.enabled], 0
.icon:
    inv  icon_index, &rbx+ST.exe
    mov  [rbx+ST.icon], eax
    inv  file_version_string, &rbx+ST.exe, "CompanyName", &rbx+ST.pub, 100
    inc  qword [pages+3*PG.size+PG.count]
endproc

proc startup_from_key           ; rcx = SRC*
    local %$key, 8
    local %$cch, 8
    local %$cb, 8
    local %$type, 8
    mov  rbx, rcx
    api  RegOpenKeyExW, [rbx+SRC.root], [rbx+SRC.path], 0, KEY_READ|KEY_WOW64_64KEY, &%$key
    test eax, eax
    jnz  %$ret
    xor  esi, esi
.value:
    inv  startup_slot, rbx
    mov  rdi, rax
    mov  dword [%$cch], 200
    mov  dword [%$cb], 1198
    api  RegEnumValueW, [%$key], esi, &rdi+ST.name, &%$cch, 0, &%$type, &rdi+ST.cmd, &%$cb
    inc  esi
    cmp  eax, ERROR_MORE_DATA
    je   .toolong
    test eax, eax
    jnz  .done
    cmp  word [rdi+ST.name], 0
    je   .value
    mov  eax, [%$type]
    cmp  eax, REG_SZ
    je   .string
    cmp  eax, REG_EXPAND_SZ
    jne  .value
.string:
    inv  command_to_path, &rdi+ST.cmd, &rdi+ST.exe
    inv  startup_commit, rdi
    jmp  .value
.toolong:
    inc  dword [g_startskip]
    jmp  .value
.done:
    api  RegCloseKey, [%$key]
endproc

; Extract the program from a command line.  rcx = command, rdx = out (600)
proc command_to_path
    local %$tmp, 1300
    mov  rdi, rdx
    api  ExpandEnvironmentStringsW, rcx, &%$tmp, 600
    dec  eax                    ; 0 on failure or >600 including the NUL
    cmp  eax, 600
    jb   .expanded
    mov  word [rdi], 0
    jmp  %$ret
.expanded:
    lea  rsi, [%$tmp]
    cmp  word [rsi], '"'
    jne  .bare
    add  rsi, 2                 ; quoted: up to the closing quote
    mov  rcx, rsi
.quote:
    movzx eax, word [rcx]
    test eax, eax
    jz   .copy
    cmp  eax, '"'
    je   .cut
    add  rcx, 2
    jmp  .quote
.cut:
    mov  word [rcx], 0
    jmp  .copy
.bare:                          ; unquoted: the shortest prefix that is a file
    mov  rbx, rsi
.space:
    movzx eax, word [rbx]
    test eax, eax
    jz   .try
    cmp  eax, ' '
    je   .try
    add  rbx, 2
    jmp  .space
.try:
    movzx r12d, word [rbx]
    mov  word [rbx], 0
    api  PathFileExistsW, rsi
    test eax, eax
    jz   .longer
    api  PathIsDirectoryW, rsi
    test eax, eax
    jz   .copy
.longer:
    mov  [rbx], r12w
    test r12d, r12d
    jz   .firstword
    add  rbx, 2
    jmp  .space
.firstword:                     ; found through PATH, for example
    api  PathGetArgsW, rsi
    cmp  rax, rsi
    je   .copy
    cmp  word [rax], 0
    je   .copy
    mov  word [rax-2], 0
.copy:
    inv  str_copy, rdi, rsi, 600
    ; resolve bare names so that icon and publisher can be found
    api  PathFileExistsW, rdi
    test eax, eax
    jnz  %$ret
    api  PathFindOnPathW, rdi, 0
endproc

proc startup_from_folder        ; rcx = SRC*
    local %$dir, 640
    local %$pat, 700
    local %$fd, WIN32_FIND_DATAW.size
    mov  rbx, rcx
    api  SHGetFolderPathW, 0, dword [rbx+SRC.csidl], 0, 0, &%$dir
    test eax, eax
    jnz  %$ret
    api  wsprintfW, &%$pat, `%s\\*`, &%$dir
    api  FindFirstFileW, &%$pat, &%$fd
    cmp  rax, -1
    je   %$ret
    mov  r12, rax
.file:
    test dword [%$fd+WIN32_FIND_DATAW.dwFileAttributes], FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_HIDDEN
    jnz  .next
    inv  startup_slot, rbx
    mov  rdi, rax
    inv  str_copy, &rdi+ST.name, &%$fd+WIN32_FIND_DATAW.cFileName, 260
    api  wsprintfW, &rdi+ST.exe, `%s\\%s`, &%$dir, &%$fd+WIN32_FIND_DATAW.cFileName
    inv  str_copy, &rdi+ST.cmd, &rdi+ST.exe, 600
    inv  startup_commit, rdi
.next:
    api  FindNextFileW, r12, &%$fd
    test eax, eax
    jnz  .file
    api  FindClose, r12
endproc

proc startup_text               ; rcx = ST*, edx = col, r8 = buf
    mov  rbx, rcx
    mov  rdi, r8
    lea  rcx, [rbx+ST.name]
    on   edx, 0, .copy
    lea  rcx, [rbx+ST.pub]
    on   edx, 1, .copy
    on   edx, 2, .status
    mov  rcx, [rbx+ST.src]
    mov  rcx, [rcx+SRC.label]
    on   edx, 3, .copy
    lea  rcx, [rbx+ST.cmd]
    jmp  .copy
.status:
    lstr rcx, "Enabled"
    cmp  dword [rbx+ST.enabled], 0
    jne  .copy
    lstr rcx, "Disabled"
.copy:
    mov  rdx, rcx
    inv  str_copy, rdi, rdx, 1024
endproc

proc startup_compare            ; rcx = a, rdx = b, r8d = col  ->  eax
    local %$a, 1300
    mov  rsi, rcx
    mov  rdi, rdx
    mov  r12d, r8d
    inv  startup_text, rsi, r12d, &%$a
    inv  startup_text, rdi, r12d, &g_cell
    api  lstrcmpiW, &%$a, &g_cell
endproc

proc startup_target
    inv  page_selected, &pages+3*PG.size
    test rax, rax
    jz   %$ret
    inv  mcopy, &g_starttgt, rax, ST.size
    mov  eax, 1
endproc

proc startup_menu
    inv  startup_target
    test eax, eax
    jz   %$ret
    api  CreatePopupMenu
    mov  rbx, rax
    xor  esi, esi
    mov  edi, MI_GRAY
    cmp  dword [g_starttgt+ST.enabled], 0
    je   .state
    xchg esi, edi
.state:
    inv  menu_add, rbx, ID_ST_ENABLE, "Enable", esi
    inv  menu_add, rbx, ID_ST_DISABLE, "Disable", edi
    inv  menu_add, rbx, 0, 0, 0
    inv  menu_add, rbx, ID_OPENLOC, "Open file location", 0
    inv  menu_add, rbx, ID_COPY, `Copy row\tCtrl+C`, 0
    inv  menu_add, rbx, ID_PROPS, "Properties", 0
    inv  menu_track, rbx
endproc

proc act_startup_set            ; ecx = 1 enable, 0 disable
    local %$val, 16
    local %$key, 8
    mov  r12d, ecx
    mov  dword [%$val], 2
    mov  qword [%$val+4], 0
    test ecx, ecx
    jnz  .write
    mov  dword [%$val], 3
    api  GetSystemTimeAsFileTime, &%$val+4
.write:
    mov  rbx, [g_starttgt+ST.src]
    api  RegCreateKeyExW, [rbx+SRC.root], [rbx+SRC.appr], 0, 0, 0, KEY_SET_VALUE|KEY_WOW64_64KEY, 0, &%$key, 0
    test eax, eax
    jnz  .fail
    api  RegSetValueExW, [%$key], &g_starttgt+ST.name, 0, REG_BINARY, &%$val, 12
    mov  esi, eax
    api  RegCloseKey, [%$key]
    mov  eax, esi
    test eax, eax
    jnz  .fail
    inv  startup_refresh
    inv  list_rebuild, &pages+3*PG.size
    inv  invalidate_header
    jmp  %$ret
.fail:
    inv  show_error, "Unable to change this startup entry.", eax
endproc
