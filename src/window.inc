; ============================================================================
;  window.inc - main window: layout, painting, input, menus, commands
; ============================================================================

; ------------------------------------------------------------ page table ----

%macro page_rec 1-*             ; title, glyph, cols, ncols, base, stride, rows, text, compare, heat, hdr, refresh, menu, action, buttons, sortcol, sortdir
    dq 0
    dqstr %1
    dq %2, %3, %4, %5, %6, 0, %7, 0, %8, %9, %10, %11, %12, %13, %14, %15, 0
    dd %16, %17
%if %0 >= 23
    dq %18, %19, %20, %21, %22, %23
%else
    dq 0, 0, 0, 0, 0, 0
%endif
    dq 0, 0, 0
%endmacro

section .data
align 16
pages:
    page_rec "Processes", 0xE71D, proc_cols, 14, g_procs, PR.size, g_procrows, proc_text, proc_compare, proc_heat, proc_hdr, 0, proc_menu, ID_DETAILS, btns_proc, PC_CPU, -1, proc_arrange, proc_tree, proc_expand, proc_tint, proc_match, 0
    page_rec "Performance", 0xE9D9, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, btns_perf, 0, 1
    page_rec "Apps", 0xE7C4, apps_cols, 6, g_apps, AP.size, g_approws, apps_text, apps_compare, apps_heat, 0, 0, apps_menu, ID_SWITCHTO, btns_apps, 0, 1
    page_rec "Startup apps", 0xE7B5, startup_cols, 5, g_start, ST.size, g_startrows, startup_text, startup_compare, 0, 0, startup_refresh, startup_menu, 0, btns_start, 0, 1
    page_rec "Users", 0xE716, user_cols, 7, g_users, US.size, g_userrows, users_text, users_compare, users_heat, 0, users_refresh, users_menu, 0, btns_users, 0, 1
    page_rec "Services", 0xEA86, svc_cols, 5, g_svcs, SV.size, g_svcrows, svc_text, svc_compare, 0, 0, svc_refresh, svc_menu, 0, btns_svc, 0, 1
    page_rec "Network", 0xE774, net_cols, 7, g_conns, NC.size, g_connrows, net_text, net_compare, 0, 0, net_refresh, net_menu, ID_GOTOPROC, btns_net, 0, 1, 0, 0, 0, net_tint, net_match, 0
    page_rec "Timeline", 0xE81C, ev_cols, 5, g_events, EV.size, g_evrows, ev_text, ev_compare, 0, 0, ev_refresh, ev_menu, ID_GOTOPROC, btns_log, 0, -1, 0, 0, 0, ev_tint, ev_match, 2

; ---- saved settings, one binary registry value
align 8
settings:
set_version  dd 4
set_theme    dd 0
set_speed    dd 1               ; 0 high, 1 normal, 2 low, 3 paused
set_ontop    dd 0
set_hidemin  dd 0
set_confirm  dd 0               ; 0 or 2; 1 is from when asking was the default
set_collapse dd 0
set_lastpage dd 0
set_cpuview  dd 0
set_advanced dd 0               ; detail columns on the Processes page
set_max      dd 0
set_rect     dd 0, 0, 0, 0
SETTINGS_V4  equ $-settings     ; what the first version 4 files hold; add below only
set_hilite   dd 1               ; colour rows that changed
set_tree     dd 0               ; parents and children instead of groups
SETTINGS_SIZE equ $-settings

g_dpi        dd 96              ; of the window being served, see ui_select
g_uidpi      dd 96, 96
g_uictx      dd UI_MAIN
g_interval   dd 1000

section .rdata
btns_proc:  dw ID_RUN, ID_ENDTASK, ID_EFFICIENCY, ID_TREEVIEW, ID_ADVCOLS, 0
btns_perf:  dw ID_RUN, ID_CPUVIEW, 0
btns_apps:  dw ID_RUN, ID_SWITCHTO, ID_ENDTASK, 0
btns_start: dw ID_RUN, ID_ST_ENABLE, ID_ST_DISABLE, 0
btns_users: dw ID_RUN, ID_US_DISC, ID_US_LOGOFF, 0
btns_svc:   dw ID_SV_START, ID_SV_STOP, ID_SV_RESTART, ID_SV_MMC, 0
btns_net:   dw ID_GOTOPROC, ID_NET_ONLY, 0
btns_log:   dw ID_GOTOPROC, ID_EV_CLEAR, 0

align 8
btn_defs:                       ; id, glyph, text
    dd ID_RUN, 0xE8A7
    dqstr "Run new task"
    dd ID_ENDTASK, 0xE711
    dqstr "End task"
    dd ID_EFFICIENCY, 0xEC0A
    dqstr "Efficiency mode"
    dd ID_TREEVIEW, 0xF168
    dqstr "Tree view"
    dd ID_ADVCOLS, 0xE9E9
    dqstr "Advanced"
    dd ID_CPUVIEW, 0xE80A
    dqstr "Processor view"
    dd ID_SWITCHTO, 0xE8AB
    dqstr "Switch to"
    dd ID_ST_ENABLE, 0xE73E
    dqstr "Enable"
    dd ID_ST_DISABLE, 0xE733
    dqstr "Disable"
    dd ID_US_DISC, 0xE8CD
    dqstr "Disconnect"
    dd ID_US_LOGOFF, 0xF3B1
    dqstr "Sign out"
    dd ID_SV_START, 0xE768
    dqstr "Start"
    dd ID_SV_STOP, 0xE71A
    dqstr "Stop"
    dd ID_SV_RESTART, 0xE72C
    dqstr "Restart"
    dd ID_SV_MMC, 0xE8A7
    dqstr "Open Services"
    dd ID_GOTOPROC, 0xE8AD
    dqstr "Go to process"
    dd ID_EV_CLEAR, 0xE74D
    dqstr "Clear"
    dd ID_NET_ONLY, 0xE71C
    dqstr "Only this process"

speeds: dd 500, 1000, 4000, 0

align 2
accels:                         ; ACCEL: flags, key, command
%macro accel 3
    dw %1, %2, %3
%endmacro
    accel FVIRTKEY|FCONTROL, 'N', ID_RUN
    accel FVIRTKEY|FCONTROL, 'F', ID_FIND
    accel FVIRTKEY, VK_F5, ID_REFRESH
    accel FVIRTKEY|FCONTROL, VK_TAB, ID_NEXTPAGE
    accel FVIRTKEY|FCONTROL|FSHIFT, VK_TAB, ID_PREVPAGE
    accel FVIRTKEY|FCONTROL, '1', ID_PAGE
    accel FVIRTKEY|FCONTROL, '2', ID_PAGE+1
    accel FVIRTKEY|FCONTROL, '3', ID_PAGE+2
    accel FVIRTKEY|FCONTROL, '4', ID_PAGE+3
    accel FVIRTKEY|FCONTROL, '5', ID_PAGE+4
    accel FVIRTKEY|FCONTROL, '6', ID_PAGE+5
    accel FVIRTKEY|FCONTROL, '7', ID_PAGE+6
    accel FVIRTKEY|FCONTROL, '8', ID_PAGE+7
ACCEL_COUNT equ ($-accels)/6

ustr s_class, "AsmTaskManagerWindow"
ustr s_regkey, `Software\\AsmTaskManager`

struc BT                        ; laid out command bar button
    .id    resd 1
    .x     resd 1
    .w     resd 1
    .glyph resd 1
    .text  resq 1
    .size:
endstruc

section .bss
alignb 8
g_hwnd      resq 1
g_inst      resq 1
g_heap      resq 1
g_search    resq 1
g_accel     resq 1
g_icon      resq 1
g_sysimg    resq 1
g_memdc     resq 1
g_membmp    resq 1
g_trayicon  resq 1
p_SetPreferredAppMode resq 1
p_FlushMenuThemes     resq 1
g_page      resd 1
g_dark      resd 1
g_isadmin   resd 1
g_deficon   resd 1
g_usericon  resd 1
g_svcicon   resd 1
g_iconcx    resd 1
g_cw        resd 1              ; client size
g_ch        resd 1
g_navw      resd 1              ; sidebar, header and status bar sizes
g_hdrh      resd 1
g_sth       resd 1
g_searchx   resd 1
g_searchw   resd 1
g_hot       resd 1
g_tracking  resd 1
g_nbtn      resd 1
g_btncompact resd 1
g_trayon    resd 1
g_traymsg   resd 1
g_traypct   resd 1
alignb 8
g_btns      resb 8*BT.size
g_nid       resb NOTIFYICONDATAW.size
g_status    resw 512

; ------------------------------------------------------- entry point ----

global start
proc start
    local %$msg, MSG.size
    local %$wc, WNDCLASSEXW.size
    local %$gdip, 24
    local %$sfi, SHFILEINFOW.size
    api  GetModuleHandleW, 0
    mov  [g_inst], rax
    api  GetProcessHeap
    mov  [g_heap], rax
    api  IsUserAnAdmin
    mov  [g_isadmin], eax

    ; one instance only, unless we were just relaunched elevated
    api  GetCommandLineW
    api  StrStrIW, rax, "/elevated"
    test rax, rax
    jnz  .first
    api  FindWindowW, &s_class, 0
    test rax, rax
    jz   .first
    mov  rbx, rax
    api  AllowSetForegroundWindow, -1
    api  PostMessageW, rbx, WM_APP_SHOW, 0, 0
    api  SetForegroundWindow, rbx
    api  ExitProcess, 0

.first:
    api  CoInitializeEx, 0, 2
    mov  dword [%$gdip], 1
    mov  dword [%$gdip+4], 0
    mov  qword [%$gdip+8], 0
    mov  qword [%$gdip+16], 0
    api  GdiplusStartup, &g_gdiptoken, &%$gdip, 0
    mov  dword [%$wc], 8
    mov  dword [%$wc+4], ICC_LISTVIEW_CLASSES|ICC_STANDARD_CLASSES
    api  InitCommonControlsEx, &%$wc
    inv  enable_debug_priv
    inv  settings_load
    inv  theme_init
    inv  theme_apply

    ; icons: the shared system image list and a few stock images
    api  SHGetFileInfoW, ".exe", FILE_ATTRIBUTE_NORMAL, &%$sfi, SHFILEINFOW.size, SHGFI_SYSICONINDEX|SHGFI_SMALLICON|SHGFI_USEFILEATTRIBUTES
    mov  [g_sysimg], rax
    mov  eax, [%$sfi+SHFILEINFOW.iIcon]
    mov  [g_deficon], eax
    api  GetSystemMetrics, SM_CXSMICON
    mov  [g_iconcx], eax
    api  ImageList_GetIconSize, [g_sysimg], &g_iconcx, &%$sfi
    inv  stock_icon, 96         ; SIID_USERS
    mov  [g_usericon], eax
    api  SHGetFileInfoW, ".dll", FILE_ATTRIBUTE_NORMAL, &%$sfi, SHFILEINFOW.size, SHGFI_SYSICONINDEX|SHGFI_SMALLICON|SHGFI_USEFILEATTRIBUTES
    mov  eax, [%$sfi+SHFILEINFOW.iIcon]
    mov  [g_svcicon], eax

    api  LoadIconW, [g_inst], 1
    mov  [g_icon], rax
    inv  mzero, &%$wc, WNDCLASSEXW.size
    mov  dword [%$wc+WNDCLASSEXW.cbSize], WNDCLASSEXW.size
    mov  dword [%$wc+WNDCLASSEXW.style], CS_DBLCLKS
    lea  rax, [wndproc]
    mov  [%$wc+WNDCLASSEXW.lpfnWndProc], rax
    mov  rax, [g_inst]
    mov  [%$wc+WNDCLASSEXW.hInstance], rax
    mov  rax, [g_icon]
    mov  [%$wc+WNDCLASSEXW.hIcon], rax
    api  LoadCursorW, 0, IDC_ARROW
    mov  [%$wc+WNDCLASSEXW.hCursor], rax
    lea  rax, [s_class]
    mov  [%$wc+WNDCLASSEXW.lpszClassName], rax
    api  RegisterClassExW, &%$wc

    api  RegisterWindowMessageW, "TaskbarCreated"
    mov  [g_traymsg], eax
    api  CreateAcceleratorTableW, &accels, ACCEL_COUNT
    mov  [g_accel], rax

    inv  perf_init
    api  CreateWindowExW, 0, &s_class, "Task Manager", WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN, CW_USEDEFAULT, 0, 100, 100, 0, 0, [g_inst], 0
    test rax, rax
    jz   .quit
    ; these may also come from programs with fewer rights, when this one is elevated
    api  ChangeWindowMessageFilterEx, [g_hwnd], WM_APP_SHOW, 1, 0
    api  ChangeWindowMessageFilterEx, [g_hwnd], dword [g_traymsg], 1, 0
    inv  window_place
.loop:
    api  GetMessageW, &%$msg, 0, 0, 0
    test eax, eax
    jle  .quit
    inv  dtl_message, &%$msg
    test eax, eax
    jnz  .loop
    api  TranslateAcceleratorW, [g_hwnd], [g_accel], &%$msg
    test eax, eax
    jnz  .loop
    cmp  dword [g_page], PAGE_PERF  ; no controls there; arrows pick the graph
    je   .plain
    api  IsDialogMessageW, [g_hwnd], &%$msg
    test eax, eax
    jnz  .loop
.plain:
    api  TranslateMessage, &%$msg
    api  DispatchMessageW, &%$msg
    jmp  .loop
.quit:
    inv  gpu_stop
    api  GdiplusShutdown, [g_gdiptoken]
    api  ExitProcess, 0
endproc

proc stock_icon                 ; ecx = SHSTOCKICONID  ->  eax = system image index
    local %$sii, SHSTOCKICONINFO.size
    mov  dword [%$sii+SHSTOCKICONINFO.cbSize], SHSTOCKICONINFO.size
    api  SHGetStockIconInfo, ecx, SHGSI_SYSICONINDEX|SHGSI_SMALLICON, &%$sii
    test eax, eax
    jnz  .def
    mov  eax, [%$sii+SHSTOCKICONINFO.iSysImageIndex]
    jmp  %$ret
.def:
    mov  eax, [g_deficon]
endproc

; Restore the saved position if it is still on a monitor, else a default size.
proc window_place
    local %$wp, WINDOWPLACEMENT.size
    mov  dword [%$wp+WINDOWPLACEMENT.length], WINDOWPLACEMENT.size
    api  GetWindowPlacement, [g_hwnd], &%$wp
    mov  eax, [set_rect+8]
    sub  eax, [set_rect]
    cmp  eax, 200
    jl   .default
    api  MonitorFromRect, &set_rect, MONITOR_DEFAULTTONULL
    test rax, rax
    jz   .default
    mov  rax, [set_rect]
    mov  [%$wp+WINDOWPLACEMENT.rcNormalPosition], rax
    mov  rax, [set_rect+8]
    mov  [%$wp+WINDOWPLACEMENT.rcNormalPosition+8], rax
    jmp  .show
.default:
    sc   ecx, 1180
    add  ecx, [%$wp+WINDOWPLACEMENT.rcNormalPosition]
    mov  [%$wp+WINDOWPLACEMENT.rcNormalPosition+8], ecx
    sc   ecx, 740
    add  ecx, [%$wp+WINDOWPLACEMENT.rcNormalPosition+4]
    mov  [%$wp+WINDOWPLACEMENT.rcNormalPosition+12], ecx
.show:
    mov  eax, SW_SHOWNORMAL
    cmp  dword [set_max], 0
    je   .cmd
    mov  eax, SW_SHOWMAXIMIZED
.cmd:
    mov  [%$wp+WINDOWPLACEMENT.showCmd], eax
    mov  dword [%$wp+WINDOWPLACEMENT.flags], 0
    api  SetWindowPlacement, [g_hwnd], &%$wp
    api  SetForegroundWindow, [g_hwnd]
endproc

; ------------------------------------------------------------ settings ----

proc settings_load
    local %$buf, 256
    local %$cb, 8
    mov  dword [%$cb], 256
    api  RegGetValueW, HKEY_CURRENT_USER, &s_regkey, "Settings", RRF_RT_REG_BINARY, 0, &%$buf, &%$cb
    test eax, eax
    jnz  .apply
    cmp  dword [%$cb], SETTINGS_SIZE
    ja   .apply
    cmp  dword [%$cb], SETTINGS_V4 ; an older file keeps the newer defaults
    jb   .apply
    mov  eax, [set_version]
    cmp  [%$buf], eax
    jne  .apply
    mov  r8d, [%$cb]
    inv  mcopy, &settings, &%$buf, r8
    cmp  dword [set_confirm], 2
    je   .page
    mov  dword [set_confirm], 0
.page:
    cmp  dword [set_lastpage], PAGE_COUNT
    jb   .speed
    mov  dword [set_lastpage], 0
.speed:
    cmp  dword [set_speed], 3   ; never start out paused
    jb   .apply
    mov  dword [set_speed], 1
.apply:
    mov  eax, [set_cpuview]
    mov  [g_cpuview], eax
    mov  ecx, [set_speed]
    lea  rax, [speeds]
    mov  eax, [rax+rcx*4]
    mov  [g_interval], eax
endproc

proc settings_save
    local %$wp, WINDOWPLACEMENT.size
    local %$key, 8
    mov  dword [%$wp+WINDOWPLACEMENT.length], WINDOWPLACEMENT.size
    api  GetWindowPlacement, [g_hwnd], &%$wp
    mov  rax, [%$wp+WINDOWPLACEMENT.rcNormalPosition]
    mov  [set_rect], rax
    mov  rax, [%$wp+WINDOWPLACEMENT.rcNormalPosition+8]
    mov  [set_rect+8], rax
    mov  eax, [%$wp+WINDOWPLACEMENT.flags]
    shr  eax, 1                 ; WPF_RESTORETOMAXIMIZED
    and  eax, 1
    cmp  dword [%$wp+WINDOWPLACEMENT.showCmd], SW_SHOWMINIMIZED
    je   .max
    api  IsZoomed, [g_hwnd]
.max:
    mov  [set_max], eax
    mov  eax, [g_page]
    mov  [set_lastpage], eax
    mov  eax, [g_cpuview]
    mov  [set_cpuview], eax
    api  RegCreateKeyExW, HKEY_CURRENT_USER, &s_regkey, 0, 0, 0, KEY_SET_VALUE, 0, &%$key, 0
    test eax, eax
    jnz  %$ret
    api  RegSetValueExW, [%$key], "Settings", 0, REG_BINARY, &settings, SETTINGS_SIZE
    api  RegCloseKey, [%$key]
endproc

; -------------------------------------------------------------- layout ----

proc page_ptr                   ; rax = PG* of the current page
    mov  eax, [g_page]
    imul eax, eax, PG.size
    lea  rcx, [pages]
    add  rax, rcx
endproc

TILE_H     equ 68
TILE_GAP   equ 8
TILE_MAX   equ 5

proc strip_height               ; eax = room for the tiles above the process list
    sc   ecx, 600               ; a low window needs it for the list
    xor  eax, eax
    cmp  [g_ch], ecx
    jl   %$ret
    sc   eax, TILE_H+10
endproc

proc tile_count                 ; eax = how many fit side by side
    inv  strip_height
    test eax, eax
    jz   %$ret
    sc   ecx, 28
    mov  esi, [g_cw]
    sub  esi, [g_navw]
    sub  esi, ecx
    sc   ecx, 160+TILE_GAP
    mov  eax, esi
    xor  edx, edx
    div  ecx
    mov  ecx, TILE_MAX
    cmp  eax, ecx
    cmova eax, ecx
    cmp  eax, [g_npi]
    cmova eax, [g_npi]
endproc

proc tile_rect                  ; ecx = tile, rdx = RECT*
    mov  ebx, ecx
    mov  rsi, rdx
    inv  tile_count
    mov  edi, eax
    test edi, edi
    jz   %$ret
    sc   r12d, TILE_GAP
    sc   ecx, 10
    mov  r13d, ecx
    add  r13d, [g_navw]         ; left
    sc   ecx, 18
    mov  eax, [g_cw]
    sub  eax, ecx
    sub  eax, r13d
    add  eax, r12d              ; width of all, each with its gap
    xor  edx, edx
    div  edi
    mov  edi, eax
    imul ebx, edi
    add  ebx, r13d
    mov  [rsi], ebx
    add  ebx, edi
    sub  ebx, r12d
    mov  [rsi+8], ebx
    mov  eax, [g_hdrh]
    mov  [rsi+4], eax
    sc   ecx, TILE_H
    add  ecx, [rsi+4]
    mov  [rsi+12], ecx
endproc

; What the machine is doing, above the process list.   rcx = hdc
proc paint_tiles
    local %$rc, 16
    local %$tx, 16
    mov  rbx, rcx
    inv  tile_count
    mov  r15d, eax
    test eax, eax
    jz   %$ret
    mov  qword [g_gfx], 0
    api  GdipCreateFromHDC, rbx, &g_gfx
    test eax, eax
    jnz  %$ret
    api  GdipSetSmoothingMode, [g_gfx], 4
    lea  rsi, [g_pi]
    xor  r12d, r12d
.tile:
    inv  tile_rect, r12d, &%$rc
    inv  blend, dword [c_surface], dword [c_bg], 150
    mov  r13d, eax
    lea  eax, [r12+HT_TILE]
    cmp  eax, [g_hot]
    jne  .box
    mov  r13d, [c_hover]
.box:
    sc   edi, 12
    inv  round_box, rbx, &%$rc, r13d, dword [c_border], edi
    ; the graph takes the right 40 percent
    sc   edi, 10
    mov  eax, [%$rc+8]
    sub  eax, [%$rc]
    imul eax, eax, 40
    xor  edx, edx
    mov  ecx, 100
    div  ecx
    mov  [g_gd+GD.w], eax
    mov  ecx, [%$rc+8]
    sub  ecx, edi
    sub  ecx, eax
    mov  [g_gd+GD.x], ecx
    mov  r14d, ecx
    mov  eax, [%$rc+4]
    add  eax, edi
    mov  [g_gd+GD.y], eax
    mov  ecx, [%$rc+12]
    sub  ecx, edi
    sub  ecx, eax
    mov  [g_gd+GD.h], ecx
    mov  dword [g_gd+GD.grid], 0
    inv  graph_setup, rsi
    mov  qword [g_gd+GD.hb], 0
    inv  graph_draw, rbx
    ; name, and the first figure of its line on the Performance page
    mov  eax, [%$rc]
    add  eax, edi
    mov  [%$tx], eax
    mov  eax, [%$rc+4]
    add  eax, edi
    mov  [%$tx+4], eax
    sc   ecx, 4
    sub  r14d, ecx
    mov  [%$tx+8], r14d
    mov  eax, [%$rc+12]
    mov  [%$tx+12], eax
    inv  dtext, rbx, &rsi+PI.name, &%$tx, DT_SINGLELINE|DT_NOPREFIX|DT_END_ELLIPSIS, dword [c_dim], [f_small]
    sc   ecx, 18
    add  [%$tx+4], ecx
    cmp  dword [rsi+PI.type], PT_NET
    je   .net
    inv  perf_item_text, rsi
    lea  rax, [g_num]
.first:                         ; up to the two spaces
    cmp  word [rax], 0
    je   .value
    cmp  dword [rax], 0x00200020
    je   .cut
    add  rax, 2
    jmp  .first
.cut:
    mov  word [rax], 0
    jmp  .value
.net:
    mov  rdx, [rsi+PI.r1]
    add  rdx, [rsi+PI.r2]
    shl  rdx, 3
    inv  fmt_bits, &g_num, rdx
.value:
    inv  dtext, rbx, &g_num, &%$tx, DT_SINGLELINE|DT_NOPREFIX|DT_END_ELLIPSIS, dword [c_text], [f_value]
    add  rsi, PI.size
    inc  r12d
    cmp  r12d, r15d
    jb   .tile
    api  GdipDeleteGraphics, [g_gfx]
    mov  qword [g_gfx], 0
endproc

CARD_GAP equ 8                  ; between the card with the content and the window
CARD_PAD equ 6                  ; between its border and the list

; The column of a list that takes what the others leave: a long text at the end,
; or else the first one.   rcx = page
proc list_fit
    mov  rbx, rcx
    lea  rax, [pages]
    cmp  rbx, rax
    je   %$ret                  ; proc_fit
    api  GetSystemMetricsForDpi, SM_CXVSCROLL, dword [g_dpi]
    mov  esi, [g_cw]
    sub  esi, [g_navw]
    sub  esi, eax
    sc   eax, CARD_GAP+2*CARD_PAD
    sub  esi, eax
    mov  r12, [rbx+PG.ncols]
    dec  r12
    imul eax, r12d, COL.size
    add  rax, [rbx+PG.cols]
    mov  r13d, 180              ; least width
    cmp  dword [rax+COL.width], 390
    jae  .found
    xor  r12d, r12d
.found:
    xor  edi, edi
.col:
    cmp  rdi, [rbx+PG.ncols]
    jae  .set
    cmp  rdi, r12
    je   .next
    api  SendMessageW, [rbx+PG.hList], LVM_GETCOLUMNWIDTH, rdi, 0
    sub  esi, eax
.next:
    inc  edi
    jmp  .col
.set:
    sc   eax, r13d
    cmp  esi, eax
    cmovl esi, eax
    api  SendMessageW, [rbx+PG.hList], LVM_SETCOLUMNWIDTH, r12, rsi
endproc

proc layout
    local %$rc, 16
    api  GetClientRect, [g_hwnd], &%$rc
    mov  eax, [%$rc+8]
    mov  [g_cw], eax
    mov  eax, [%$rc+12]
    mov  [g_ch], eax
    mov  eax, 190
    cmp  dword [set_collapse], 0
    je   .nav
    mov  eax, 52
.nav:
    call scale_eax
    mov  [g_navw], eax
    sc   eax, 56
    mov  [g_hdrh], eax
    sc   eax, 28
    mov  [g_sth], eax

    xor  ebx, ebx
.list:
    imul esi, ebx, PG.size
    lea  rax, [pages]
    add  rsi, rax
    cmp  qword [rsi+PG.hList], 0
    je   .next
    mov  r12d, [g_cw]
    sub  r12d, [g_navw]
    sc   eax, CARD_GAP+2*CARD_PAD
    sub  r12d, eax
    mov  r15d, [g_hdrh]
    test ebx, ebx
    jnz  .top
    inv  strip_height
    add  r15d, eax
.top:
    mov  r13d, [g_ch]
    sub  r13d, r15d
    sub  r13d, [g_sth]
    sc   eax, CARD_PAD
    sub  r13d, eax
    add  eax, [g_navw]
    mov  r14d, eax
    api  MoveWindow, [rsi+PG.hList], r14d, r15d, r12d, r13d, 1
    inv  list_fit, rsi
.next:
    inc  ebx
    cmp  ebx, PAGE_COUNT
    jb   .list

    inv  proc_fit
    inv  layout_header
    ; the back buffer matches the client area
    api  GetDC, [g_hwnd]
    mov  rbx, rax
    cmp  qword [g_memdc], 0
    jne  .havedc
    api  CreateCompatibleDC, rbx
    mov  [g_memdc], rax
.havedc:
    mov  r12d, [g_cw]
    mov  r13d, [g_ch]
    cmp  r12d, 1
    jge  .w
    mov  r12d, 1
.w:
    cmp  r13d, 1
    jge  .h
    mov  r13d, 1
.h:
    api  CreateCompatibleBitmap, rbx, r12d, r13d
    mov  rsi, rax
    api  SelectObject, [g_memdc], rsi
    api  DeleteObject, [g_membmp]
    mov  [g_membmp], rsi
    api  ReleaseDC, [g_hwnd], rbx
    inv  perf_clampscroll       ; repaints, too
endproc

; Position the search box and the command bar.  Buttons lose their captions
; when the window is too narrow for them.
proc layout_header
    local %$sz, 8
    local %$total, 8
    api  GetDC, [g_hwnd]
    mov  rbx, rax
    api  SelectObject, rbx, [f_ui]
    mov  r15, rax
    inv  page_ptr
    mov  rsi, [rax+PG.buttons]
    lea  rdi, [g_btns]
    xor  r12d, r12d
    mov  dword [%$total], 0
.button:
    movzx eax, word [rsi]
    test eax, eax
    jz   .measured
    lea  r13, [btn_defs]
.def:
    cmp  [r13], eax
    je   .got
    add  r13, 16
    jmp  .def
.got:
    mov  [rdi+BT.id], eax
    mov  eax, [r13+4]
    mov  [rdi+BT.glyph], eax
    mov  rax, [r13+8]
    mov  [rdi+BT.text], rax
    api  lstrlenW, [rdi+BT.text]
    api  GetTextExtentPoint32W, rbx, [rdi+BT.text], eax, &%$sz
    sc   eax, 48
    add  eax, [%$sz]
    mov  [rdi+BT.w], eax
    add  [%$total], eax
    add  rsi, 2
    add  rdi, BT.size
    inc  r12d
    jmp  .button
.measured:
    mov  [g_nbtn], r12d
    api  SelectObject, rbx, r15
    api  ReleaseDC, [g_hwnd], rbx

    ; search box: right after the title, on list pages only
    sc   eax, 176
    add  eax, [g_navw]
    mov  [g_searchx], eax
    sc   eax, 200
    mov  [g_searchw], eax
    cmp  dword [g_page], PAGE_PERF
    jne  .room
    mov  dword [g_searchw], 0
.room:
    mov  dword [g_btncompact], 0
    sc   ecx, 32                ; before eax is in use: sc overwrites it
    mov  eax, [g_searchx]
    add  eax, [g_searchw]
    add  eax, [%$total]
    add  eax, ecx
    cmp  eax, [g_cw]
    jle  .place
    mov  dword [g_btncompact], 1
    sc   eax, 44
    mov  r13d, eax
    imul eax, r12d
    mov  [%$total], eax
    lea  rdi, [g_btns]
    mov  ecx, r12d
.shrink:
    test ecx, ecx
    jz   .place
    mov  [rdi+BT.w], r13d
    add  rdi, BT.size
    dec  ecx
    jmp  .shrink
.place:
    sc   ecx, 18
    mov  eax, [g_cw]
    sub  eax, ecx
    sub  eax, [%$total]
    lea  rdi, [g_btns]
    mov  ecx, r12d
.pos:
    test ecx, ecx
    jz   .search
    mov  [rdi+BT.x], eax
    add  eax, [rdi+BT.w]
    add  rdi, BT.size
    dec  ecx
    jmp  .pos

.search:
    cmp  dword [g_page], PAGE_PERF
    je   .nosearch
    sc   esi, 34
    add  esi, [g_searchx]
    sc   edi, 19
    sc   r12d, 136
    sc   r13d, 18
    api  MoveWindow, [g_search], esi, edi, r12d, r13d, 1
    api  ShowWindow, [g_search], SW_SHOWNA
    jmp  %$ret
.nosearch:
    api  ShowWindow, [g_search], SW_HIDE
endproc

proc invalidate_header
    local %$rc, 16
    setrc %$rc, [g_navw], 0, [g_cw], [g_hdrh]
    cmp  dword [g_page], PAGE_PROC
    jne  .set
    inv  strip_height           ; the tiles go with it
    add  [%$rc+12], eax
.set:
    api  InvalidateRect, [g_hwnd], &%$rc, 0
endproc

proc invalidate_status
    local %$rc, 16
    mov  ecx, [g_ch]
    sub  ecx, [g_sth]
    setrc %$rc, 0, ecx, [g_cw], [g_ch]
    api  InvalidateRect, [g_hwnd], &%$rc, 0
endproc

proc set_page_visible           ; show the current list, hide the others
    xor  ebx, ebx
.next:
    imul esi, ebx, PG.size
    lea  rax, [pages]
    add  rsi, rax
    cmp  qword [rsi+PG.hList], 0
    je   .skip
    mov  edx, SW_HIDE
    cmp  ebx, [g_page]
    jne  .show
    mov  edx, SW_SHOWNA
.show:
    api  ShowWindow, [rsi+PG.hList], edx
.skip:
    inc  ebx
    cmp  ebx, PAGE_COUNT
    jb   .next
endproc

proc set_page                   ; ecx = page index
    mov  [g_page], ecx
    cmp  ecx, PAGE_PERF
    jne  .reload
    inv  measure_mhz
.reload:
    cmp  dword [g_page], PAGE_SVC
    jne  .cue_text
    mov  dword [g_svcfresh], 1
.cue_text:
    lstr r9, "Filter this list"
    cmp  dword [g_page], PAGE_PROC
    jne  .notproc
    lstr r9, "Filter, e.g. cpu>10"
.notproc:
    cmp  dword [g_page], PAGE_NET
    jne  .cue
    lstr r9, "Filter, e.g. port:443"
.cue:
    api  SendMessageW, [g_search], EM_SETCUEBANNER, 1, r9
    inv  page_reload
    inv  layout_header
    inv  set_page_visible
    inv  page_ptr
    mov  rcx, [rax+PG.hList]
    test rcx, rcx
    jnz  .focus
    mov  rcx, [g_hwnd]
.focus:
    api  SetFocus, rcx
    api  InvalidateRect, [g_hwnd], 0, 0
endproc

proc page_reload                ; reload and re-sort the current page
    inv  page_ptr
    mov  rbx, rax
    cmp  qword [rbx+PG.hList], 0
    je   %$ret
    cmp  qword [rbx+PG.refresh], 0
    je   .rebuild
    call [rbx+PG.refresh]
.rebuild:
    inv  list_rebuild, rbx
endproc

; ------------------------------------------------------------- refresh ----

proc tick                       ; processes and whatever page is showing
    inv  proc_refresh
    inv  eco_refresh
    inv  apps_refresh
    inv  ev_scan
    cmp  dword [g_unresolved], 0
    je   .resolved
    api  SetTimer, [g_hwnd], TIMER_RESOLVE, 15, 0
.resolved:
    cmp  dword [g_page], PAGE_START ; changes only on demand
    je   .status
    inv  page_reload
.status:
    inv  dtl_update
    inv  update_status
    inv  invalidate_header      ; button states can follow the data
    inv  invalidate_status
    cmp  dword [g_page], PAGE_PERF
    jne  %$ret
    api  InvalidateRect, [g_hwnd], 0, 0
endproc

proc timer_tick
    inv  perf_sample
    inv  tick
    inv  dtl_sample
    inv  tray_update
endproc

proc apply_speed                ; (re)start the refresh timer from set_speed
    mov  ecx, [set_speed]
    lea  rax, [speeds]
    mov  ebx, [rax+rcx*4]
    test ebx, ebx
    jz   .paused
    mov  [g_interval], ebx
    api  SetTimer, [g_hwnd], TIMER_TICK, ebx, 0
    jmp  .done
.paused:
    api  KillTimer, [g_hwnd], TIMER_TICK
.done:
    inv  update_status
    inv  invalidate_status
endproc

proc update_status
    local %$thr, 64
    local %$hnd, 64
    local %$net, 64
    local %$up, 64
    cmp  dword [set_advanced], 0
    je   .basic
    mov  edx, [g_pinfo+PERFORMANCE_INFORMATION.ThreadCount]
    inv  fmt_count, &%$thr, rdx
    mov  edx, [g_pinfo+PERFORMANCE_INFORMATION.HandleCount]
    inv  fmt_count, &%$hnd, rdx
.basic:
    mov  rdx, [g_nettotal]
    shl  rdx, 3
    inv  fmt_bits, &%$net, rdx
    api  GetTickCount64
    inv  fmt_uptime, &%$up, rax
    inv  round_pct, dword [g_cputotal]
    mov  esi, eax
    inv  round_pct, dword [g_disktotal]
    mov  edi, eax
    cmp  dword [set_advanced], 0
    jne  .detailed
    api  wsprintfW, &g_status, `Processes\1%u\1CPU\1%u%%\1Memory\1%u%%\1Disk\1%u%%\1Network\1%s\1Up time\1%s`, dword [g_pinfo+PERFORMANCE_INFORMATION.ProcessCount], esi, dword [g_memload], edi, &%$net, &%$up
    jmp  %$ret
.detailed:                      ; thread and handle totals go with "Advanced"
    api  wsprintfW, &g_status, `Processes\1%u\1Threads\1%s\1Handles\1%s\1CPU\1%u%%\1Memory\1%u%%\1Disk\1%u%%\1Network\1%s\1Up time\1%s`, dword [g_pinfo+PERFORMANCE_INFORMATION.ProcessCount], &%$thr, &%$hnd, esi, dword [g_memload], edi, &%$net, &%$up
endproc

; ------------------------------------------------------------ painting ----

proc nav_rect                   ; ecx = slot (0 = menu button, 1.. pages, -1 = options), rdx = RECT*
    mov  rsi, rdx
    test ecx, ecx
    js   .bottom
    jz   .top
    lea  ecx, [rcx-1]
    sc   edi, 40
    imul edi, ecx
    sc   eax, 58
    add  edi, eax
    jmp  .set
.top:
    sc   edi, 9
    jmp  .set
.bottom:
    mov  edi, [g_ch]
    sub  edi, [g_sth]
    sc   eax, 44
    sub  edi, eax
.set:
    mov  [rsi+4], edi
    sc   eax, 37
    add  eax, edi
    mov  [rsi+12], eax
    sc   eax, 6
    mov  [rsi], eax
    mov  edx, [g_navw]
    sub  edx, eax
    mov  [rsi+8], edx
endproc

; One sidebar entry.  rcx = hdc, edx = slot, r8d = glyph, r9 = text, [5] = hit code, [6] = selected
proc nav_item
    local %$rc, 16
    local %$in, 16
    mov  rbx, rcx
    mov  esi, edx
    mov  r12d, r8d
    mov  r13, r9
    inv  nav_rect, esi, &%$rc
    mov  edi, [c_hover]
    cmp  dword [SARG6], 0
    jne  .bg
    inv  blend, dword [c_bg], dword [c_hover], 150
    mov  edi, eax
    mov  eax, [g_hot]
    cmp  eax, [SARG5]
    jne  .content
.bg:
    sc   r9d, 8
    inv  round_fill, rbx, &%$rc, edi, r9d
    cmp  dword [SARG6], 0
    je   .content
    mov  rax, [%$rc]            ; accent mark
    mov  [%$in], rax
    mov  rax, [%$rc+8]
    mov  [%$in+8], rax
    sc   ecx, 3
    add  ecx, [%$in]
    mov  [%$in+8], ecx
    sc   ecx, 10
    add  [%$in+4], ecx
    sub  [%$in+12], ecx
    sc   r9d, 3
    inv  round_fill, rbx, &%$in, dword [c_accent], r9d
.content:
    mov  rax, [%$rc]
    mov  [%$in], rax
    mov  rax, [%$rc+8]
    mov  [%$in+8], rax
    sc   ecx, 40
    add  ecx, [%$in]
    mov  [%$in+8], ecx
    mov  edi, [c_text]
    cmp  dword [SARG6], 0
    je   .icon
    mov  edi, [c_accent]
.icon:
    inv  glyph, rbx, r12d, &%$in, edi, [f_icon]
    cmp  dword [set_collapse], 0
    jne  %$ret
    test r13, r13
    jz   %$ret
    sc   ecx, 44
    add  [%$rc], ecx
    inv  dtext, rbx, r13, &%$rc, DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX, dword [c_text], [f_ui]
endproc

proc paint_nav                  ; rcx = hdc
    local %$rc, 16
    mov  rbx, rcx
    setrc %$rc, 0, 0, [g_cw], [g_ch]
    inv  fill, rbx, &%$rc, dword [c_bg]
    mov  eax, [g_navw]          ; the card everything else is on
    mov  [%$rc], eax
    sc   eax, CARD_GAP
    sub  [%$rc+8], eax
    mov  eax, [g_sth]
    sub  [%$rc+12], eax
    sc   eax, 16
    mov  r12d, eax
    inv  round_box, rbx, &%$rc, dword [c_surface], dword [c_border], r12d
    inv  nav_item, rbx, 0, 0xE700, 0, HT_MENU, 0
    xor  esi, esi
.page:
    imul edi, esi, PG.size
    lea  rax, [pages]
    add  rdi, rax
    xor  r12d, r12d
    cmp  esi, [g_page]
    sete r12b
    lea  r13d, [rsi+HT_PAGE]
    lea  r14d, [rsi+1]
    inv  nav_item, rbx, r14d, dword [rdi+PG.glyph], [rdi+PG.title], r13d, r12d
    inc  esi
    cmp  esi, PAGE_COUNT
    jb   .page
    inv  nav_item, rbx, -1, 0xE713, "Options", HT_OPTIONS, 0
endproc

proc paint_header               ; rcx = hdc
    local %$rc, 16
    local %$box, 16
    mov  rbx, rcx
    setrc %$rc, [g_navw], 0, [g_cw], [g_hdrh]
    inv  page_ptr
    mov  rsi, rax
    sc   ecx, 18
    add  [%$rc], ecx
    inv  dtext, rbx, [rsi+PG.title], &%$rc, DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX, dword [c_text], [f_title]
    cmp  dword [g_page], PAGE_PERF
    je   .buttons               ; nothing to filter there
    ; search box frame with a magnifier; the edit control sits inside
    mov  eax, [g_searchx]
    mov  [%$box], eax
    add  eax, [g_searchw]
    mov  [%$box+8], eax
    sc   eax, 12
    mov  [%$box+4], eax
    sc   eax, 44
    mov  [%$box+12], eax
    api  GetFocus
    mov  r9d, [c_border]
    cmp  rax, [g_search]
    jne  .frame
    mov  r9d, [c_accent]
.frame:
    sc   ecx, 32
    mov  r12d, ecx
    inv  round_box, rbx, &%$box, dword [c_edit], r9d, r12d
    sc   ecx, 34
    add  ecx, [%$box]
    mov  [%$box+8], ecx
    inv  glyph, rbx, 0xE721, &%$box, dword [c_dim], [f_icon]
    cmp  word [g_filter], 0
    je   .buttons
    mov  eax, [g_searchx]       ; the cross that empties it
    add  eax, [g_searchw]
    mov  [%$box+8], eax
    sc   ecx, 4
    mov  eax, [%$box+8]
    sub  eax, ecx
    mov  [%$box+8], eax
    sc   eax, 26
    neg  eax
    add  eax, [%$box+8]
    mov  [%$box], eax
    sc   ecx, 4
    add  [%$box+4], ecx
    sub  [%$box+12], ecx
    cmp  dword [g_hot], HT_CLEAR
    jne  .cross
    sc   r9d, 24
    inv  round_fill, rbx, &%$box, dword [c_hover], r9d
.cross:
    inv  glyph, rbx, 0xE711, &%$box, dword [c_dim], [f_chev]
.buttons:
    lea  rsi, [g_btns]
    xor  edi, edi
.button:
    cmp  edi, [g_nbtn]
    jae  %$ret
    mov  eax, [rsi+BT.x]
    mov  [%$rc], eax
    add  eax, [rsi+BT.w]
    mov  [%$rc+8], eax
    sc   eax, 11
    mov  [%$rc+4], eax
    sc   eax, 45
    mov  [%$rc+12], eax
    inv  cmd_enabled, dword [rsi+BT.id]
    mov  r12d, [c_off]
    test eax, eax
    jz   .draw
    mov  r12d, [c_text]
    mov  edx, [set_advanced]
    cmp  dword [rsi+BT.id], ID_ADVCOLS
    je   .switch
    mov  edx, [set_tree]
    cmp  dword [rsi+BT.id], ID_TREEVIEW
    jne  .hot
.switch:
    test edx, edx
    jz   .hot
    sc   r9d, 16                ; a switch that is on stays lit
    inv  round_fill, rbx, &%$rc, dword [c_sel], r9d
.hot:
    lea  eax, [rdi+HT_BUTTON]
    cmp  eax, [g_hot]
    jne  .draw
    sc   r9d, 16
    inv  round_fill, rbx, &%$rc, dword [c_hover], r9d
.draw:
    mov  r13d, [%$rc+8]
    sc   ecx, 40
    add  ecx, [%$rc]
    mov  [%$rc+8], ecx
    mov  r14d, r12d
    cmp  dword [rsi+BT.id], ID_ENDTASK
    jne  .icon
    cmp  r12d, [c_off]
    je   .icon
    mov  r14d, [c_danger]
.icon:
    inv  glyph, rbx, dword [rsi+BT.glyph], &%$rc, r14d, [f_icon]
    cmp  dword [g_btncompact], 0
    jne  .next
    mov  eax, [%$rc+8]
    mov  [%$rc], eax
    mov  [%$rc+8], r13d
    inv  dtext, rbx, [rsi+BT.text], &%$rc, DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX, r12d, [f_ui]
.next:
    add  rsi, BT.size
    inc  edi
    jmp  .button
endproc

proc paint_status               ; rcx = hdc
    local %$rc, 16
    local %$sz, 8
    mov  rbx, rcx
    mov  ecx, [g_ch]
    sub  ecx, [g_sth]
    setrc %$rc, 0, ecx, [g_cw], [g_ch]
    sc   ecx, 14
    add  [%$rc], ecx
    sub  [%$rc+8], ecx
    lstr rsi, "Paused"
    cmp  dword [set_speed], 3
    je   .right
    lstr rsi, "Administrator"
    cmp  dword [g_isadmin], 0
    je   .note
.right:
    inv  dtext, rbx, rsi, &%$rc, DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX|DT_RIGHT, dword [c_accent], [f_small]
    api  lstrlenW, rsi
    api  GetTextExtentPoint32W, rbx, rsi, eax, &%$sz
    sc   ecx, 20
    add  ecx, [%$sz]
    sub  [%$rc+8], ecx
.note:                          ; what is missing on the page comes first
    inv  page_note, dword [g_page], &g_note
    cmp  word [g_note], 0
    je   .figures
    inv  dtext, rbx, &g_note, &%$rc, DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX|DT_END_ELLIPSIS, dword [c_accent], [f_small]
    api  lstrlenW, &g_note
    api  GetTextExtentPoint32W, rbx, &g_note, eax, &%$sz
    sc   ecx, 24
    add  ecx, [%$sz]
    add  [%$rc], ecx
.figures:
    lea  rsi, [g_status]        ; label, value, label, value, ... with 1 between
    xor  r13d, r13d
.part:
    lea  rdi, [g_cell]
.char:
    movzx eax, word [rsi]
    cmp  eax, 1
    jbe  .ended
    mov  [rdi], ax
    add  rsi, 2
    add  rdi, 2
    jmp  .char
.ended:
    mov  word [rdi], 0
    mov  r12d, eax
    lea  rax, [g_cell]
    sub  rdi, rax
    shr  rdi, 1
    api  SelectObject, rbx, [f_small]
    api  GetTextExtentPoint32W, rbx, &g_cell, edi, &%$sz
    mov  eax, [%$rc]
    add  eax, [%$sz]
    cmp  eax, [%$rc+8]
    jg   %$ret
    mov  r14d, [c_dim]
    sc   edi, 5
    test r13d, r13d
    jz   .color
    mov  r14d, [c_text]
    sc   edi, 18
.color:
    inv  dtext, rbx, &g_cell, &%$rc, DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX, r14d, [f_small]
    add  edi, [%$sz]
    add  [%$rc], edi
    xor  r13d, 1
    add  rsi, 2
    test r12d, r12d
    jnz  .part
endproc

proc paint_window
    local %$ps, PAINTSTRUCT.size
    api  BeginPaint, [g_hwnd], &%$ps
    mov  rbx, [g_memdc]
    api  SetBkMode, rbx, TRANSPARENT
    inv  paint_nav, rbx
    inv  paint_header, rbx
    inv  paint_status, rbx
    cmp  dword [g_page], PAGE_PROC
    jne  .notiles
    inv  paint_tiles, rbx
.notiles:
    cmp  dword [g_page], PAGE_PERF
    jne  .blit
    inv  perf_draw, rbx
.blit:
    mov  esi, [%$ps+PAINTSTRUCT.rcPaint]
    mov  edi, [%$ps+PAINTSTRUCT.rcPaint+4]
    mov  r12d, [%$ps+PAINTSTRUCT.rcPaint+8]
    mov  r13d, [%$ps+PAINTSTRUCT.rcPaint+12]
    sub  r12d, esi
    sub  r13d, edi
    api  BitBlt, [%$ps+PAINTSTRUCT.hdc], esi, edi, r12d, r13d, rbx, esi, edi, SRCCOPY
    api  EndPaint, [g_hwnd], &%$ps
endproc

; --------------------------------------------------------------- input ----

proc hit_test                   ; ecx = x, edx = y  ->  eax = HT_ code
    local %$rc, 16
    local %$pt, 8
    mov  [%$pt], ecx
    mov  [%$pt+4], edx
    cmp  ecx, [g_navw]
    jge  .content
    xor  ebx, ebx
.nav:
    inv  nav_rect, ebx, &%$rc
    api  PtInRect, &%$rc, [%$pt]
    test eax, eax
    jnz  .navhit
    inc  ebx
    cmp  ebx, PAGE_COUNT+1
    jb   .nav
    inv  nav_rect, -1, &%$rc
    api  PtInRect, &%$rc, [%$pt]
    test eax, eax
    jz   .none
    mov  eax, HT_OPTIONS
    jmp  %$ret
.navhit:
    mov  eax, HT_MENU
    test ebx, ebx
    jz   %$ret
    lea  eax, [rbx+HT_PAGE-1]
    jmp  %$ret
.content:
    cmp  edx, [g_hdrh]
    jge  .body
    cmp  dword [g_searchw], 0
    je   .nosearch
    sc   eax, 12
    cmp  edx, eax
    jl   .nosearch
    sc   eax, 44
    cmp  edx, eax
    jge  .nosearch
    sub  ecx, [g_searchx]
    js   .nosearch
    sub  ecx, [g_searchw]
    jns  .nosearch
    sc   eax, 32
    add  ecx, eax
    js   .box
    cmp  word [g_filter], 0
    je   .box
    mov  eax, HT_CLEAR
    jmp  %$ret
.box:
    mov  eax, HT_SEARCH
    jmp  %$ret
.nosearch:
    lea  rsi, [g_btns]
    xor  ebx, ebx
.button:
    cmp  ebx, [g_nbtn]
    jae  .none
    mov  eax, [%$pt]
    sub  eax, [rsi+BT.x]
    js   .nextbtn
    cmp  eax, [rsi+BT.w]
    jl   .btnhit
.nextbtn:
    add  rsi, BT.size
    inc  ebx
    jmp  .button
.btnhit:
    lea  eax, [rbx+HT_BUTTON]
    jmp  %$ret
.body:
    cmp  dword [g_page], PAGE_PROC
    jne  .notiles
    inv  tile_count
    mov  edi, eax
    xor  ebx, ebx
.tile:
    cmp  ebx, edi
    jae  .none
    inv  tile_rect, ebx, &%$rc
    api  PtInRect, &%$rc, [%$pt]
    test eax, eax
    jnz  .tilehit
    inc  ebx
    jmp  .tile
.tilehit:
    lea  eax, [rbx+HT_TILE]
    jmp  %$ret
.notiles:
    cmp  dword [g_page], PAGE_PERF
    jne  .none
    mov  eax, [g_ch]
    sub  eax, [g_sth]
    cmp  edx, eax
    jge  .none
    xor  ebx, ebx
.item:
    cmp  ebx, [g_npi]
    jae  .graph
    inv  perf_itemrect, ebx, &%$rc
    api  PtInRect, &%$rc, [%$pt]
    test eax, eax
    jnz  .itemhit
    inc  ebx
    jmp  .item
.itemhit:
    lea  eax, [rbx+HT_PERF]
    jmp  %$ret
.graph:
    sc   eax, 256
    add  eax, [g_navw]
    cmp  [%$pt], eax
    jl   .none
    mov  eax, HT_GRAPH
    jmp  %$ret
.none:
    xor  eax, eax
endproc

proc set_hot                    ; ecx = hit code
    cmp  ecx, [g_hot]
    je   %$ret
    mov  [g_hot], ecx
    api  SendMessageW, [g_tip], TTM_POP, 0, 0
    api  InvalidateRect, [g_hwnd], 0, 0
endproc

TTM_POP       equ 1052
TTM_ADDTOOLW  equ 1074
TTN_GETDISPINFOW equ -530

section .bss
alignb 8
g_tip resq 1

; One tip for the whole window; what it says depends on what is under the mouse.
proc tip_create
    local %$ti, 72
    api  CreateWindowExW, 0, "tooltips_class32", 0, WS_POPUP|3, 0, 0, 0, 0, [g_hwnd], 0, [g_inst], 0 ; always, no prefix
    mov  [g_tip], rax
    inv  mzero, &%$ti, 72
    mov  dword [%$ti], 72
    mov  dword [%$ti+4], 0x11   ; subclass, id is the window
    mov  rax, [g_hwnd]
    mov  [%$ti+8], rax
    mov  [%$ti+16], rax
    mov  qword [%$ti+48], -1    ; ask when it is needed
    api  SendMessageW, [g_tip], TTM_ADDTOOLW, 0, &%$ti
endproc

; rax = text for what is under the mouse, empty when that is written there
proc tip_text
    lea  rax, [s_empty]
    mov  ecx, [g_hot]
    on   ecx, HT_MENU, .menu
    on   ecx, HT_OPTIONS, .options
    on   ecx, HT_CLEAR, .clear
    cmp  ecx, HT_SEARCH
    je   %$ret
    cmp  ecx, HT_BUTTON
    jae  .button
    cmp  ecx, HT_PAGE
    jb   %$ret
    cmp  ecx, HT_TILE
    jae  .tile
    cmp  dword [set_collapse], 0
    je   %$ret
    sub  ecx, HT_PAGE
    imul ecx, ecx, PG.size
    lea  rax, [pages]
    mov  rax, [rax+rcx+PG.title]
    jmp  %$ret
.button:
    sub  ecx, HT_BUTTON
    cmp  ecx, [g_nbtn]
    jae  %$ret
    imul ecx, ecx, BT.size
    lea  rdx, [g_btns]
    add  rdx, rcx
    cmp  dword [g_btncompact], 0
    je   .written
    mov  rax, [rdx+BT.text]
.written:
    cmp  dword [rdx+BT.id], ID_ENDTASK
    jne  .notend
    lstr rax, "End task (Del)"
.notend:
    cmp  dword [rdx+BT.id], ID_RUN
    jne  %$ret
    lstr rax, "Run new task (Ctrl+N)"
    jmp  %$ret
.tile:
    lstr rax, "Show on the Performance page"
    jmp  %$ret
.menu:
    lstr rax, "Hide the names"
    cmp  dword [set_collapse], 0
    je   %$ret
    lstr rax, "Show the names"
    jmp  %$ret
.options:
    cmp  dword [set_collapse], 0
    je   %$ret
    lstr rax, "Options"
    jmp  %$ret
.clear:
    lstr rax, "Clear the filter (Esc)"
endproc

; Is a command available for the current selection?   ecx = id  ->  eax
proc cmd_enabled
    mov  ebx, ecx
    on   ebx, ID_RUN, .yes
    on   ebx, ID_SV_MMC, .yes
    on   ebx, ID_ADVCOLS, .yes
    on   ebx, ID_TREEVIEW, .yes
    on   ebx, ID_EV_CLEAR, .yes
    cmp  ebx, ID_CPUVIEW
    jne  .needsel
    xor  eax, eax
    cmp  dword [g_pisel], 0
    sete al
    jmp  %$ret
.needsel:
    inv  page_ptr
    mov  rsi, rax
    cmp  qword [rsi+PG.rows], 0
    je   .no
    inv  page_selected, rsi
    test rax, rax
    jz   .no
    cmp  dword [g_page], PAGE_PROC
    jne  .one
    test dword [rax+PR.flags], PF_GONE
    jnz  .no
    test dword [rax+PR.flags], PF_GROUP
    jz   .one
    cmp  ebx, ID_ENDTASK        ; the only button that works on a whole group
    jne  .no
    cmp  dword [rax+PR.session], 0
    je   .no
.one:
    on   ebx, ID_ST_ENABLE, .enable
    on   ebx, ID_ST_DISABLE, .disable
    on   ebx, ID_SV_START, .svstart
    on   ebx, ID_SV_STOP, .svstop
    on   ebx, ID_SV_RESTART, .svrestart
    on   ebx, ID_GOTOPROC, .owned
    on   ebx, ID_NET_ONLY, .owned
.yes:
    mov  eax, 1
    jmp  %$ret
.no:
    xor  eax, eax
    jmp  %$ret
.owned:                         ; Network and Timeline
    cmp  dword [g_page], PAGE_LOG
    jne  .owner
    inv  ev_alive, rax
    jmp  %$ret
.owner:
    cmp  dword [rax+NC.pid], 0
    jne  .yes
    jmp  .no
.enable:
    mov  eax, [rax+ST.enabled]
    xor  eax, 1
    jmp  %$ret
.disable:
    mov  eax, [rax+ST.enabled]
    jmp  %$ret
.svstart:
    cmp  dword [g_svcbusy], 0
    jne  .no
    cmp  dword [rax+SV.start], SERVICE_DISABLED
    je   .no
    cmp  dword [rax+SV.state], SERVICE_STOPPED
    je   .yes
    jmp  .no
.svrestart:
    cmp  dword [rax+SV.start], SERVICE_DISABLED
    je   .no                   ; it can stop but could not be started again
.svstop:
    cmp  dword [g_svcbusy], 0
    jne  .no
    cmp  dword [rax+SV.state], SERVICE_RUNNING
    jne  .no
    test dword [rax+SV.accept], SERVICE_ACCEPT_STOP
    jnz  .yes
    jmp  .no
endproc

; --------------------------------------------------------------- menus ----

; rcx = menu, edx = id (0 = separator), r8 = text, r9d = MI_ flags
proc menu_add
    test edx, edx
    jz   .separator
    mov  eax, MF_STRING
    test r9d, MI_CHECK
    jz   .nocheck
    or   eax, MF_CHECKED
.nocheck:
    test r9d, MI_GRAY
    jz   .add
    or   eax, MF_GRAYED
.add:
    mov  r9, r8
    mov  r8d, edx
    mov  edx, eax
    api  AppendMenuW, rcx, rdx, r8, r9
    jmp  %$ret
.separator:
    api  AppendMenuW, rcx, MF_SEPARATOR, 0, 0
endproc

; Show a popup at the pointer, or at the selected row for the keyboard, then
; run what was chosen.   rcx = menu (destroyed)
proc menu_track
    local %$pt, 16
    mov  rbx, rcx
    api  GetCursorPos, &%$pt
    cmp  dword [g_menukbd], 0
    je   .track
    mov  dword [g_menukbd], 0
    inv  page_ptr
    mov  rsi, rax
    cmp  qword [rsi+PG.hList], 0
    je   .track
    api  SendMessageW, [rsi+PG.hList], LVM_GETNEXTITEM, -1, LVNI_SELECTED
    test eax, eax
    js   .track
    mov  dword [%$pt], LVIR_BOUNDS
    api  SendMessageW, [rsi+PG.hList], LVM_GETITEMRECT, rax, &%$pt
    sc   ecx, 40
    mov  [%$pt], ecx
    mov  eax, [%$pt+12]
    mov  [%$pt+4], eax
    api  ClientToScreen, [rsi+PG.hList], &%$pt
.track:
    api  SetForegroundWindow, [g_hwnd]
    api  TrackPopupMenu, rbx, TPM_RIGHTBUTTON|TPM_RETURNCMD, dword [%$pt], dword [%$pt+4], 0, [g_hwnd], 0
    mov  esi, eax
    api  DestroyMenu, rbx
    test esi, esi
    jz   %$ret
    mov  dword [g_menuact], 1   ; targets were captured when the menu opened
    inv  on_command, esi
    mov  dword [g_menuact], 0
endproc

section .bss
g_menukbd resd 1
g_infilter resd 1             ; the filter box had the focus last, not the list
g_menuact resd 1

%macro check_flag 2             ; reg, condition memory
    xor  %1, %1
    cmp  dword [%2], 0
    je   %%no
    mov  %1, MI_CHECK
%%no:
%endmacro

proc options_menu
    api  CreatePopupMenu
    mov  rbx, rax
    api  CreatePopupMenu
    mov  rsi, rax
    api  CreatePopupMenu
    mov  rdi, rax
    lea  r13, [speed_names]
    xor  r12d, r12d
.speed:
    xor  r9d, r9d
    cmp  r12d, [set_speed]
    jne  .speedadd
    mov  r9d, MI_CHECK
.speedadd:
    inv  menu_add, rsi, &r12+ID_SPEED, [r13+r12*8], r9d
    inc  r12d
    cmp  r12d, 4
    jb   .speed
    lea  r13, [theme_names]
    xor  r12d, r12d
.theme:
    xor  r9d, r9d
    cmp  r12d, [set_theme]
    jne  .themeadd
    mov  r9d, MI_CHECK
.themeadd:
    inv  menu_add, rdi, &r12+ID_THEME, [r13+r12*8], r9d
    inc  r12d
    cmp  r12d, 3
    jb   .theme

    api  AppendMenuW, rbx, MF_POPUP, rsi, "Update speed"
    inv  menu_add, rbx, ID_REFRESH, `Refresh now\tF5`, 0
    api  AppendMenuW, rbx, MF_POPUP, rdi, "Theme"
    inv  menu_add, rbx, 0, 0, 0
    check_flag r9d, set_ontop
    inv  menu_add, rbx, ID_ONTOP, "Always on top", r9d
    check_flag r9d, set_hidemin
    inv  menu_add, rbx, ID_HIDEMIN, "Hide when minimized", r9d
    check_flag r9d, set_confirm
    inv  menu_add, rbx, ID_CONFIRM, "Confirm before ending tasks", r9d
    check_flag r9d, set_hilite
    inv  menu_add, rbx, ID_HILITE, "Highlight changes", r9d
    inv  menu_add, rbx, 0, 0, 0
    xor  r9d, r9d
    cmp  dword [g_isadmin], 0
    je   .admin
    mov  r9d, MI_GRAY
.admin:
    inv  menu_add, rbx, ID_ADMIN, "Restart as administrator", r9d
    inv  menu_add, rbx, ID_FILTERHELP, "Filter help", 0
    inv  menu_add, rbx, ID_ABOUT, "About Task Manager", 0
    inv  menu_add, rbx, 0, 0, 0
    inv  menu_add, rbx, ID_EXIT, "Exit", 0
    inv  menu_track, rbx
endproc

section .rdata
align 8
speed_names:
    dqstr "High (0.5 seconds)"
    dqstr "Normal (1 second)"
    dqstr "Low (4 seconds)"
    dqstr "Paused"
theme_names:
    dqstr "Use system setting"
    dqstr "Light"
    dqstr "Dark"

; ------------------------------------------------------------ commands ----

proc on_command                 ; ecx = id
    mov  ebx, ecx
    ; ranges
    lea  eax, [rbx-ID_PAGE]
    cmp  eax, PAGE_COUNT
    jb   .page
    lea  eax, [rbx-ID_PRIO]
    cmp  eax, 6
    jb   .priority
    lea  eax, [rbx-ID_AFF]
    cmp  eax, 64
    jb   .affinity
    lea  eax, [rbx-ID_SPEED]
    cmp  eax, 4
    jb   .speed
    lea  eax, [rbx-ID_THEME]
    cmp  eax, 3
    jb   .theme
    on   ebx, ID_RUN, .run
    on   ebx, ID_EXIT, .exit
    on   ebx, ID_REFRESH, .refresh
    on   ebx, ID_FIND, .find
    on   ebx, ID_NEXTPAGE, .nextpage
    on   ebx, ID_PREVPAGE, .prevpage
    on   ebx, ID_ONTOP, .ontop
    on   ebx, ID_HIDEMIN, .hidemin
    on   ebx, ID_CONFIRM, .confirm
    on   ebx, ID_ADMIN, .admin
    on   ebx, ID_ABOUT, .about
    on   ebx, ID_FILTERHELP, .filterhelp
    on   ebx, ID_TRAYSHOW, .trayshow
    on   ebx, ID_CPUVIEW, .cpuview
    on   ebx, ID_ADVCOLS, .advcols
    on   ebx, ID_TREEVIEW, .treeview
    on   ebx, ID_EV_CLEAR, .clearlog
    on   ebx, ID_HILITE, .hilite
    on   ebx, ID_COPY, .copy
    on   ebx, ID_SV_MMC, .mmc

    ; everything below acts on the selection of the current page
    cmp  dword [g_menuact], 0
    jne  .captured
    mov  eax, [g_page]
    on   eax, PAGE_PROC, .cap_proc
    on   eax, PAGE_APPS, .cap_apps
    on   eax, PAGE_START, .cap_start
    on   eax, PAGE_USERS, .cap_users
    on   eax, PAGE_SVC, .cap_svc
    on   eax, PAGE_NET, .cap_net
    on   eax, PAGE_LOG, .cap_log
    jmp  %$ret
.cap_proc:
    inv  target_from_selection
    jmp  .cap
.cap_apps:
    inv  apps_target
    jmp  .cap
.cap_start:
    inv  startup_target
    jmp  .cap
.cap_users:
    inv  users_target
    jmp  .cap
.cap_log:
    inv  ev_target
    jmp  .cap
.cap_net:
    inv  net_target
    jmp  .cap
.cap_svc:
    inv  svc_target
.cap:
    test eax, eax
    jz   %$ret
.captured:
    mov  eax, [g_page]
    on   eax, PAGE_APPS, .in_apps
    on   eax, PAGE_START, .in_start
    on   eax, PAGE_USERS, .in_users
    on   eax, PAGE_SVC, .in_svc
    on   eax, PAGE_NET, .in_net
    on   eax, PAGE_LOG, .in_log
    on   eax, PAGE_PROC, .in_proc
    jmp  %$ret

.in_proc:
    test dword [g_target+PR.flags], PF_GROUP
    jz   .in_single
    on   ebx, ID_TOGGLE, .toggle
    on   ebx, ID_DETAILS, .toggle
    on   ebx, ID_ENDTASK, .endgroup
    on   ebx, ID_OPENLOC, .proc_loc
    on   ebx, ID_PROPS, .proc_props
    on   ebx, ID_SEARCHWEB, .searchweb
    jmp  %$ret
.toggle:
    inv  proc_expand, &g_target, -1
    jmp  %$ret
.endgroup:
    inv  act_end_group
    jmp  %$ret
.in_single:
    on   ebx, ID_DETAILS, .details
    on   ebx, ID_ENDTASK, .endtask
    on   ebx, ID_ENDTREE, .endtree
    on   ebx, ID_SUSPEND, .suspend
    on   ebx, ID_RESUME, .resume
    on   ebx, ID_EFFICIENCY, .efficiency
    on   ebx, ID_OPENLOC, .proc_loc
    on   ebx, ID_PROPS, .proc_props
    on   ebx, ID_SEARCHWEB, .searchweb
    cmp  ebx, ID_AFF_ALL
    jne  %$ret
    inv  act_affinity, -1
    jmp  %$ret
.details:
    inv  dtl_open, &g_target
    jmp  %$ret
.endtask:
    inv  act_end_task
    jmp  %$ret
.endtree:
    inv  act_end_tree
    jmp  %$ret
.suspend:
    inv  act_suspend, 1
    jmp  %$ret
.resume:
    inv  act_suspend, 0
    jmp  %$ret
.efficiency:
    inv  act_efficiency
    jmp  %$ret
.proc_loc:
    inv  open_location, &g_target+PR.path
    jmp  %$ret
.proc_props:
    inv  open_properties, &g_target+PR.path
    jmp  %$ret
.searchweb:
    inv  act_search_web
    jmp  %$ret

.in_apps:
    inv  app_still_owned
    test eax, eax
    jz   %$ret
    on   ebx, ID_SWITCHTO, .switchto
    on   ebx, ID_ENDTASK, .closeapp
    on   ebx, ID_MINIMIZE, .minimize
    cmp  ebx, ID_GOTOPROC
    jne  %$ret
    inv  goto_process, [g_apptgt+AP.pid]
    jmp  %$ret
.switchto:
    inv  act_switch_to
    jmp  %$ret
.closeapp:
    inv  act_close_app
    jmp  %$ret
.minimize:
    api  ShowWindowAsync, [g_apptgt+AP.key], SW_MINIMIZE
    jmp  %$ret

.in_start:
    on   ebx, ID_ST_ENABLE, .st_enable
    on   ebx, ID_ST_DISABLE, .st_disable
    on   ebx, ID_OPENLOC, .st_loc
    cmp  ebx, ID_PROPS
    jne  %$ret
    inv  open_properties, &g_starttgt+ST.exe
    jmp  %$ret
.st_enable:
    inv  act_startup_set, 1
    jmp  %$ret
.st_disable:
    inv  act_startup_set, 0
    jmp  %$ret
.st_loc:
    inv  open_location, &g_starttgt+ST.exe
    jmp  %$ret

.in_users:
    on   ebx, ID_US_DISC, .disconnect
    cmp  ebx, ID_US_LOGOFF
    jne  %$ret
    inv  act_user, 1
    jmp  %$ret
.disconnect:
    inv  act_user, 0
    jmp  %$ret

.in_log:
    inv  act_event, ebx
    jmp  %$ret
.in_net:
    inv  act_net, ebx
    jmp  %$ret

.in_svc:
    on   ebx, ID_SV_START, .service
    on   ebx, ID_SV_STOP, .service
    on   ebx, ID_SV_RESTART, .service
    cmp  ebx, ID_GOTOPROC
    jne  %$ret
    mov  ecx, [g_svcpid]
    inv  goto_process, rcx
    jmp  %$ret
.service:
    cmp  dword [g_menuact], 0
    jne  .service_run
    inv  cmd_enabled, ebx
    test eax, eax
    jz   %$ret
.service_run:
    inv  act_service, ebx
    jmp  %$ret

.page:
    inv  set_page, eax
    jmp  %$ret
.priority:
    inv  act_priority, eax
    jmp  %$ret
.affinity:
    inv  act_affinity, eax
    jmp  %$ret
.speed:
    mov  [set_speed], eax
    inv  apply_speed
    jmp  %$ret
.theme:
    mov  [set_theme], eax
    inv  theme_apply
    jmp  %$ret
.run:
    inv  run_dialog
    jmp  %$ret
.exit:
    api  DestroyWindow, [g_hwnd]
    jmp  %$ret
.refresh:
    mov  dword [g_svcfresh], 1
    cmp  dword [g_page], PAGE_START
    jne  .refreshed
    inv  page_reload
.refreshed:
    inv  timer_tick
    jmp  %$ret
.find:
    cmp  dword [g_page], PAGE_PERF
    jne  .focus
    inv  set_page, PAGE_PROC
.focus:
    api  SetFocus, [g_search]
    api  SendMessageW, [g_search], EM_SETSEL, 0, -1
    jmp  %$ret
.nextpage:
    mov  eax, [g_page]
    inc  eax
    cmp  eax, PAGE_COUNT
    jb   .page
    xor  eax, eax
    jmp  .page
.prevpage:
    mov  eax, [g_page]
    dec  eax
    jns  .page
    mov  eax, PAGE_COUNT-1
    jmp  .page
.ontop:
    xor  dword [set_ontop], 1
    inv  apply_ontop
    jmp  %$ret
.hidemin:
    xor  dword [set_hidemin], 1
    jmp  %$ret
.confirm:
    xor  dword [set_confirm], 2
    jmp  %$ret
.admin:
    inv  restart_admin
    jmp  %$ret
.about:
    api  MessageBoxW, [g_hwnd], `Task Manager\n\nWritten entirely in x64 assembly language (NASM), using the Windows API directly. No C runtime and no frameworks.`, "About Task Manager", MB_OK|MB_ICONINFORMATION
    jmp  %$ret
.filterhelp:
    inv  filter_help
    jmp  %$ret
.trayshow:
    api  ShowWindow, [g_hwnd], SW_SHOW
    api  IsIconic, [g_hwnd]
    test eax, eax
    jz   .front
    api  ShowWindow, [g_hwnd], SW_RESTORE
.front:
    api  SetForegroundWindow, [g_hwnd]
    jmp  %$ret
.cpuview:
    xor  dword [g_cpuview], 1
    api  InvalidateRect, [g_hwnd], 0, 0
    jmp  %$ret
.advcols:
    xor  dword [set_advanced], 1
    inv  proc_columns
    inv  page_reload            ; the filter and the sort order may change
    inv  update_status
    api  InvalidateRect, [g_hwnd], 0, 0
    jmp  %$ret
.clearlog:
    mov  qword [g_evseq], 0
    inv  page_reload
    inv  invalidate_header
    jmp  %$ret
.treeview:
    xor  dword [set_tree], 1
    mov  dword [g_nopen], 0     ; the two views keep different things in there
    inv  page_reload
    api  InvalidateRect, [g_hwnd], 0, 0
    jmp  %$ret
.hilite:
    xor  dword [set_hilite], 1
    mov  dword [g_nghost], 0
    inv  page_reload
    jmp  %$ret
.copy:
    inv  page_ptr
    cmp  qword [rax+PG.hList], 0
    je   %$ret
    inv  list_copy_row, rax
    jmp  %$ret
.mmc:
    api  ShellExecuteW, [g_hwnd], "open", "services.msc", 0, 0, SW_SHOWNORMAL
endproc

proc apply_ontop
    mov  rdx, -2                ; HWND_NOTOPMOST
    cmp  dword [set_ontop], 0
    je   .set
    mov  rdx, -1                ; HWND_TOPMOST
.set:
    api  SetWindowPos, [g_hwnd], rdx, 0, 0, 0, 0, SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE
endproc

; ----------------------------------------------------------- tray icon ----

; A little gauge: a frame filled from the bottom according to cpu use.
; ecx = percent  ->  rax = HICON
proc tray_make_icon
    local %$rc, 16
    local %$ii, 32
    mov  r15d, ecx
    api  GetSystemMetrics, SM_CXSMICON
    mov  r12d, eax
    api  GetDC, 0
    mov  rbx, rax
    api  CreateCompatibleDC, rbx
    mov  rsi, rax
    api  CreateCompatibleBitmap, rbx, r12d, r12d
    mov  rdi, rax
    api  ReleaseDC, 0, rbx
    api  SelectObject, rsi, rdi
    mov  r14, rax
    setrc %$rc, 0, 0, r12d, r12d
    inv  fill, rsi, &%$rc, HEX(0x4CC2FF)
    lea  ecx, [r12-1]
    setrc %$rc, 1, 1, ecx, ecx
    inv  fill, rsi, &%$rc, HEX(0x10222E)
    lea  eax, [r12-4]           ; bar height
    imul eax, r15d
    add  eax, 99
    xor  edx, edx
    mov  ecx, 100
    div  ecx
    lea  ecx, [r12-2]
    mov  [%$rc+12], ecx
    mov  [%$rc+8], ecx
    sub  ecx, eax
    mov  [%$rc+4], ecx
    mov  dword [%$rc], 2
    inv  fill, rsi, &%$rc, HEX(0x4CC2FF)
    api  SelectObject, rsi, r14
    api  DeleteDC, rsi
    inv  mzero, &%$ii, 32
    api  CreateBitmap, r12d, r12d, 1, 1, 0
    mov  r13, rax               ; an all black mask means fully opaque
    api  CreateCompatibleDC, 0
    mov  rsi, rax
    api  SelectObject, rsi, r13
    mov  r14, rax
    api  PatBlt, rsi, 0, 0, r12d, r12d, BLACKNESS
    api  SelectObject, rsi, r14
    api  DeleteDC, rsi
    mov  dword [%$ii], 1        ; ICONINFO: fIcon, hot spot, mask, colour
    mov  [%$ii+16], r13
    mov  [%$ii+24], rdi
    api  CreateIconIndirect, &%$ii
    mov  rbx, rax
    api  DeleteObject, r13
    api  DeleteObject, rdi
    mov  rax, rbx
endproc

proc tray_update
    inv  round_pct, dword [g_cputotal]
    mov  esi, eax
    cmp  dword [g_trayon], 0
    je   .build
    cmp  esi, [g_traypct]
    je   %$ret
.build:
    mov  [g_traypct], esi
    inv  tray_make_icon, esi
    mov  rdi, [g_trayicon]
    mov  [g_trayicon], rax
    lea  rbx, [g_nid]
    mov  dword [rbx+NOTIFYICONDATAW.cbSize], NOTIFYICONDATAW.size
    mov  rcx, [g_hwnd]
    mov  [rbx+NOTIFYICONDATAW.hWnd], rcx
    mov  dword [rbx+NOTIFYICONDATAW.uID], 1
    mov  dword [rbx+NOTIFYICONDATAW.uFlags], NIF_ICON|NIF_MESSAGE|NIF_TIP
    mov  dword [rbx+NOTIFYICONDATAW.uCallbackMessage], WM_APP_TRAY
    mov  [rbx+NOTIFYICONDATAW.hIcon], rax
    api  wsprintfW, &rbx+NOTIFYICONDATAW.szTip, `Task Manager\nCPU %u%%\nMemory %u%%`, esi, dword [g_memload]
    mov  ecx, NIM_MODIFY
    cmp  dword [g_trayon], 0
    jne  .notify
    mov  ecx, NIM_ADD
.notify:
    api  Shell_NotifyIconW, ecx, rbx
    mov  [g_trayon], eax        ; retried on the next tick if it failed
    test rdi, rdi
    jz   %$ret
    api  DestroyIcon, rdi
endproc

proc tray_menu
    api  CreatePopupMenu
    mov  rbx, rax
    inv  menu_add, rbx, ID_TRAYSHOW, "Open Task Manager", 0
    api  SetMenuDefaultItem, rbx, ID_TRAYSHOW, 0
    check_flag r9d, set_ontop
    inv  menu_add, rbx, ID_ONTOP, "Always on top", r9d
    inv  menu_add, rbx, 0, 0, 0
    inv  menu_add, rbx, ID_EXIT, "Exit", 0
    inv  menu_track, rbx
endproc

; ---------------------------------------------------------- run dialog ----

RD_EDIT    equ 1001
RD_ADMIN   equ 1002
RD_BROWSE  equ 1003
RD_ADMINTX equ 1004

%macro dlgitem 8                ; style, x, y, w, h, id, class atom, text
    align 4, db 0
    dd WS_CHILD|WS_VISIBLE|(%1), 0
    dw %2, %3, %4, %5, %6, 0xFFFF, %7
    dw __utf16__(%8), 0
    dw 0
%endmacro

section .rdata
align 8
run_template:
    dd DS_MODALFRAME|DS_CENTER|DS_SETFONT|WS_POPUP|WS_CAPTION|WS_SYSMENU, 0
    dw 7, 0, 0, 262, 92, 0, 0
    dw __utf16__("Run new task"), 0
    dw 9
    dw __utf16__("Segoe UI"), 0
    dlgitem 0, 10, 9, 242, 18, 1000, 0x82, "Type the name of a program, folder, document or website to open."
    dlgitem WS_TABSTOP|WS_BORDER|ES_AUTOHSCROLL, 10, 30, 184, 13, RD_EDIT, 0x81, ""
    dlgitem WS_TABSTOP, 200, 29, 52, 15, RD_BROWSE, 0x80, "Browse..."
    dlgitem WS_TABSTOP|BS_AUTOCHECKBOX, 10, 51, 10, 10, RD_ADMIN, 0x80, ""
    dlgitem SS_NOTIFY, 23, 51, 220, 10, RD_ADMINTX, 0x82, "Create this task with administrative privileges"
    dlgitem WS_TABSTOP|BS_DEFPUSHBUTTON, 142, 71, 52, 15, IDOK, 0x80, "OK"
    dlgitem WS_TABSTOP, 200, 71, 52, 15, IDCANCEL, 0x80, "Cancel"

section .bss
alignb 8
g_runcmd  resw 1100
g_runfile resw 1100

proc run_dialog
    api  DialogBoxIndirectParamW, [g_inst], &run_template, [g_hwnd], &run_dlgproc, 0
endproc

proc run_dlgproc                ; rcx = hwnd, edx = msg, r8 = wp, r9 = lp
    local %$ofn, OPENFILENAMEW.size
    mov  rbx, rcx
    mov  r12, r8
    on   edx, WM_INITDIALOG, .init
    on   edx, WM_COMMAND, .command
    on   edx, WM_CTLCOLORDLG, .colour
    on   edx, WM_CTLCOLORSTATIC, .colour
    on   edx, WM_CTLCOLORBTN, .colour
    on   edx, WM_CTLCOLOREDIT, .editcolour
.no:
    xor  eax, eax
    jmp  %$ret
.init:
    inv  theme_window, rbx
    lea  rsi, [.themed]
.theme:
    movzx edx, word [rsi]
    test edx, edx
    jz   .inited
    api  GetDlgItem, rbx, edx
    inv  theme_control, rax
    add  rsi, 2
    jmp  .theme
.inited:
    api  GetDlgItem, rbx, RD_EDIT
    mov  rsi, rax
    api  SendMessageW, rsi, EM_LIMITTEXT, 1000, 0
    api  SetWindowTextW, rsi, &g_runcmd ; last command, selected
    api  SendMessageW, rsi, EM_SETSEL, 0, -1
    api  SetFocus, rsi
    jmp  .no
    align 2
.themed: dw RD_EDIT, RD_BROWSE, RD_ADMIN, IDOK, IDCANCEL, 0
.colour:
    api  SetTextColor, r12, dword [c_text]
    api  SetBkColor, r12, dword [c_bg]
    mov  rax, [br_bg]
    jmp  %$ret
.editcolour:
    api  SetTextColor, r12, dword [c_text]
    api  SetBkColor, r12, dword [c_edit]
    mov  rax, [br_edit]
    jmp  %$ret
.command:
    movzx eax, r12w
    on   eax, IDOK, .ok
    on   eax, IDCANCEL, .cancel
    on   eax, RD_BROWSE, .browse
    cmp  eax, RD_ADMINTX        ; clicking the caption toggles the box
    jne  .no
    shr  r12d, 16
    test r12d, r12d             ; STN_CLICKED
    jnz  .no
    api  IsDlgButtonChecked, rbx, RD_ADMIN
    xor  eax, 1
    mov  r8d, eax
    api  CheckDlgButton, rbx, RD_ADMIN, r8d
    jmp  .yes
.browse:
    inv  mzero, &%$ofn, OPENFILENAMEW.size
    mov  word [g_runfile+2], 0
    mov  dword [%$ofn+OPENFILENAMEW.lStructSize], OPENFILENAMEW.size
    mov  [%$ofn+OPENFILENAMEW.hwndOwner], rbx
    lea  rax, [run_filter]
    mov  [%$ofn+OPENFILENAMEW.lpstrFilter], rax
    lea  rax, [g_runfile+2]     ; room for an opening quote in front
    mov  [%$ofn+OPENFILENAMEW.lpstrFile], rax
    mov  dword [%$ofn+OPENFILENAMEW.nMaxFile], 1000
    mov  dword [%$ofn+OPENFILENAMEW.Flags], OFN_FILEMUSTEXIST|OFN_HIDEREADONLY|OFN_NOCHANGEDIR|OFN_EXPLORER
    api  GetOpenFileNameW, &%$ofn
    test eax, eax
    jz   .yes
    mov  word [g_runfile], '"'
    api  lstrcatW, &g_runfile, '"'
    api  SetDlgItemTextW, rbx, RD_EDIT, &g_runfile
    jmp  .yes
.ok:
    api  GetDlgItemTextW, rbx, RD_EDIT, &g_runcmd, 1024
    test eax, eax
    jz   .yes
    api  IsDlgButtonChecked, rbx, RD_ADMIN
    inv  run_command, rbx, eax
    test eax, eax
    jz   .yes                   ; failed: keep the dialog open
    api  EndDialog, rbx, 1
    jmp  .yes
.cancel:
    api  EndDialog, rbx, 0
.yes:
    mov  eax, 1
endproc

section .rdata
run_filter:
    dw __utf16__("Programs"), 0, __utf16__("*.exe;*.cmd;*.bat;*.com;*.msc;*.lnk"), 0
    dw __utf16__("All files"), 0, __utf16__("*.*"), 0, 0

; Launch g_runcmd.  rcx = owner, edx = elevated  ->  eax = 1 on success
proc run_command
    local %$sei, SHELLEXECUTEINFOW.size
    local %$prof, 540
    mov  rbx, rcx
    mov  r12d, edx
    api  ExpandEnvironmentStringsW, &g_runcmd, &g_runfile, 1090
    dec  eax
    cmp  eax, 1090
    jb   .expanded
    api  MessageBoxW, rbx, "The command could not be expanded or is too long.", "Task Manager", MB_OK|MB_ICONERROR
    xor  eax, eax
    jmp  %$ret
.expanded:
    ; split into program and arguments, unless the whole text is a file
    lea  rsi, [g_runfile]
    lea  rdi, [s_empty]
    api  PathFileExistsW, rsi
    test eax, eax
    jnz  .launch
    api  PathIsURLW, rsi
    test eax, eax
    jnz  .launch
    api  StrTrimW, rsi, " "
    api  PathGetArgsW, rsi
    mov  rdi, rax
    cmp  word [rdi], 0
    je   .unquote
    mov  word [rdi-2], 0
.unquote:
    api  StrTrimW, rsi, " "
    api  PathUnquoteSpacesW, rsi
.launch:
    inv  mzero, &%$sei, SHELLEXECUTEINFOW.size
    mov  dword [%$sei+SHELLEXECUTEINFOW.cbSize], SHELLEXECUTEINFOW.size
    mov  dword [%$sei+SHELLEXECUTEINFOW.fMask], SEE_MASK_NOASYNC
    mov  [%$sei+SHELLEXECUTEINFOW.hwnd], rbx
    mov  [%$sei+SHELLEXECUTEINFOW.lpFile], rsi
    mov  [%$sei+SHELLEXECUTEINFOW.lpParameters], rdi
    mov  dword [%$sei+SHELLEXECUTEINFOW.nShow], SW_SHOWNORMAL
    mov  word [%$prof], 0
    api  ExpandEnvironmentStringsW, "%USERPROFILE%", &%$prof, 260
    dec  eax
    cmp  eax, 260
    jae  .directory
    lea  rax, [%$prof]
    mov  [%$sei+SHELLEXECUTEINFOW.lpDirectory], rax
.directory:
    test r12d, r12d
    jz   .go
    lstr rax, "runas"
    mov  [%$sei+SHELLEXECUTEINFOW.lpVerb], rax
.go:
    api  ShellExecuteExW, &%$sei
    xor  ecx, ecx
    test eax, eax
    setnz cl
    mov  eax, ecx               ; the shell has already shown any error
endproc

; ---------------------------------------------------- window procedure ----

proc wndproc                    ; rcx = hwnd, edx = msg, r8 = wp, r9 = lp
    mov  rbx, rcx
    mov  esi, edx
    mov  r12, r8
    mov  r13, r9
    inv  ui_select, UI_MAIN
    mov  edi, eax
    inv  main_message, rbx, esi, r12, r13
    mov  rbx, rax
    inv  ui_select, edi
    mov  rax, rbx
endproc

proc main_message
    local %$tme, 24
    mov  rbx, rcx
    mov  esi, edx
    mov  r12, r8
    mov  r13, r9
    on   esi, WM_NCCREATE, .nccreate
    on   esi, WM_CREATE, .create
    on   esi, WM_SIZE, .size
    on   esi, WM_PAINT, .paint
    on   esi, WM_ERASEBKGND, .one
    on   esi, WM_TIMER, .timer
    on   esi, WM_NOTIFY, .notify
    on   esi, WM_COMMAND, .command
    on   esi, WM_MOUSEMOVE, .mousemove
    on   esi, WM_MOUSELEAVE, .mouseleave
    on   esi, WM_LBUTTONDOWN, .lbutton
    on   esi, WM_LBUTTONDBLCLK, .lbutton
    on   esi, WM_MOUSEWHEEL, .wheel
    on   esi, WM_KEYDOWN, .keydown
    on   esi, WM_CONTEXTMENU, .contextmenu
    on   esi, WM_CTLCOLOREDIT, .ctlcolor
    on   esi, WM_GETMINMAXINFO, .minmax
    on   esi, WM_DPICHANGED, .dpichanged
    on   esi, WM_SETTINGCHANGE, .setting
    on   esi, WM_SETFOCUS, .setfocus
    on   esi, WM_APP_TRAY, .tray
    on   esi, WM_APP_SVCDONE, .svcdone
    on   esi, WM_APP_SHOW, .show
    on   esi, WM_ENDSESSION, .endsession
    on   esi, WM_DESTROY, .destroy
    cmp  esi, [g_traymsg]       ; Explorer restarted: put the icon back
    je   .taskbar
.default:
    api  DefWindowProcW, rbx, esi, r12, r13
    jmp  %$ret
.zero:
    xor  eax, eax
    jmp  %$ret
.one:
    mov  eax, 1
    jmp  %$ret

.nccreate:
    mov  [g_hwnd], rbx
    mov  [g_owner], rbx
    api  GetDpiForWindow, rbx
    test eax, eax
    jz   .default
    mov  [g_dpi], eax
    jmp  .default

.create:
    inv  fonts_create
    inv  theme_window, rbx
    api  CreateWindowExW, 0, "EDIT", 0, WS_CHILD|WS_TABSTOP|ES_AUTOHSCROLL, 0, 0, 10, 10, rbx, ID_SEARCHBOX, [g_inst], 0
    mov  [g_search], rax
    api  SendMessageW, rax, WM_SETFONT, [f_ui], 0
    api  SendMessageW, [g_search], EM_SETCUEBANNER, 1, "Filter this list"
    api  SendMessageW, [g_search], EM_LIMITTEXT, 100, 0
    inv  theme_control, [g_search]
    inv  tip_create
    inv  theme_control, [g_tip]
    xor  edi, edi
.lists:
    imul ecx, edi, PG.size
    lea  rax, [pages]
    add  rcx, rax
    cmp  qword [rcx+PG.cols], 0
    je   .nolist
    inv  list_create, rcx
.nolist:
    inc  edi
    cmp  edi, PAGE_COUNT
    jb   .lists
    inv  proc_columns
    mov  eax, [set_lastpage]
    mov  [g_page], eax
    inv  layout
    inv  perf_sample
    inv  proc_refresh
    inv  apps_refresh
    mov  dword [g_svcfresh], 1
    inv  set_page, dword [g_page]
    api  SetTimer, rbx, TIMER_RESOLVE, 15, 0
    inv  apply_speed
    inv  apply_ontop
    jmp  .zero

.size:
    cmp  r12d, SIZE_MINIMIZED
    jne  .resized
    cmp  dword [set_hidemin], 0
    je   .zero
    cmp  dword [g_trayon], 0    ; never hide without a way back
    je   .zero
    api  ShowWindow, rbx, SW_HIDE
    jmp  .zero
.resized:
    inv  layout
    jmp  .zero

.paint:
    inv  paint_window
    jmp  .zero

.timer:
    cmp  r12d, TIMER_RESOLVE
    je   .resolve
    inv  timer_tick
    jmp  .zero
.resolve:
    inv  proc_resolve_some
    test eax, eax
    jnz  .resolvedsome
    api  KillTimer, rbx, TIMER_RESOLVE
    inv  apps_refresh           ; pick up the icons just found
    cmp  dword [g_page], PAGE_START
    je   .zero
    inv  page_reload
    jmp  .zero
.resolvedsome:
    inv  page_ptr
    mov  rcx, [rax+PG.hList]
    test rcx, rcx
    jz   .zero
    api  InvalidateRect, rcx, 0, 0
    jmp  .zero

.notify:
    mov  rax, [r13+NMHDR.hwndFrom]
    cmp  rax, [g_tip]
    jne  .fromlist
    cmp  dword [r13+NMHDR.code], TTN_GETDISPINFOW
    jne  .default
    inv  tip_text
    mov  [r13+24], rax
    jmp  .zero
.fromlist:
    lea  rcx, [pages]
    mov  edx, PAGE_COUNT
.which:
    cmp  [rcx+PG.hList], rax
    je   .thislist
    add  rcx, PG.size
    dec  edx
    jnz  .which
    jmp  .default
.thislist:
    cmp  dword [r13+NMHDR.code], NM_SETFOCUS
    jne  .tolist
    mov  dword [g_infilter], 0
.tolist:
    test rax, rax
    jz   .default
    inv  list_notify, rcx, r13
    jmp  %$ret

.command:
    movzx eax, r12w
    on   eax, ID_SEARCHBOX, .search
    on   eax, IDOK, .enter
    on   eax, IDCANCEL, .escape
    inv  on_command, eax
    jmp  .zero
.search:
    shr  r12d, 16
    cmp  r12d, EN_CHANGE
    jne  .searchfocus
    api  GetWindowTextW, [g_search], &g_filter, 120
    inv  filter_compile
    cmp  qword [g_search], 0
    je   .zero
    inv  page_ptr
    cmp  qword [rax+PG.hList], 0
    je   .zero
    inv  list_rebuild, rax
    inv  invalidate_header
    jmp  .zero
.searchfocus:                   ; repaint the focus frame
    cmp  r12d, EN_SETFOCUS
    jne  .frame
    mov  dword [g_infilter], 1
.frame:
    inv  invalidate_header
    jmp  .zero
.enter:                         ; Enter comes through IsDialogMessage
    inv  page_ptr
    mov  rsi, rax
    api  GetFocus
    cmp  rax, [g_search]
    jne  .default_action
    api  SetFocus, [rsi+PG.hList]
    jmp  .zero
.default_action:
    mov  ecx, [rsi+PG.action]
    test ecx, ecx
    jz   .zero
    cmp  qword [rsi+PG.selkey], 0
    je   .zero
    inv  on_command, ecx
    jmp  .zero
.escape:
    cmp  word [g_filter], 0
    je   .zero
    api  SetWindowTextW, [g_search], &s_empty
    jmp  .zero

.mousemove:
    cmp  dword [g_tracking], 0
    jne  .tracked
    mov  dword [g_tracking], 1
    mov  dword [%$tme], 24
    mov  dword [%$tme+4], TME_LEAVE
    mov  [%$tme+8], rbx
    mov  dword [%$tme+16], 0
    api  TrackMouseEvent, &%$tme
.tracked:
    movsx ecx, r13w
    mov  edx, r13d
    sar  edx, 16
    inv  hit_test, ecx, edx
    inv  set_hot, eax
    jmp  .zero
.mouseleave:
    mov  dword [g_tracking], 0
    inv  set_hot, 0
    jmp  .zero

.lbutton:
    movsx ecx, r13w
    mov  edx, r13d
    sar  edx, 16
    inv  hit_test, ecx, edx
    mov  edi, eax
    on   edi, HT_NONE, .zero
    on   edi, HT_OPTIONS, .options
    on   edi, HT_MENU, .collapse
    on   edi, HT_GRAPH, .graph
    on   edi, HT_CLEAR, .escape
    on   edi, HT_SEARCH, .search_focus
    cmp  edi, HT_PERF
    jae  .perfitem
    cmp  edi, HT_BUTTON
    jae  .button
    cmp  edi, HT_TILE
    jb   .page
    sub  edi, HT_TILE
    mov  [g_pisel], edi
    mov  dword [g_piscroll], 0
    mov  edi, HT_PAGE+PAGE_PERF
.page:
    lea  ecx, [rdi-HT_PAGE]
    inv  set_page, ecx
    jmp  .zero
.search_focus:
    api  SetFocus, [g_search]
    jmp  .zero
.options:
    inv  options_menu
    jmp  .zero
.collapse:
    xor  dword [set_collapse], 1
    inv  layout
    jmp  .zero
.graph:                         ; double click switches the cpu view
    cmp  esi, WM_LBUTTONDBLCLK
    jne  .zero
    cmp  dword [g_pisel], 0
    jne  .zero
    inv  on_command, ID_CPUVIEW
    jmp  .zero
.perfitem:
    sub  edi, HT_PERF
    mov  [g_pisel], edi
    api  InvalidateRect, rbx, 0, 0
    jmp  .zero
.button:
    sub  edi, HT_BUTTON
    imul edi, edi, BT.size
    lea  rax, [g_btns]
    mov  edi, [rax+rdi+BT.id]
    inv  cmd_enabled, edi
    test eax, eax
    jz   .zero
    inv  on_command, edi
    jmp  .zero

.wheel:                         ; scroll the resource list if it overflows
    cmp  dword [g_page], PAGE_PERF
    jne  .default
    sar  r12d, 16
    mov  eax, r12d
    neg  eax
    sar  eax, 1
    add  [g_piscroll], eax
    inv  perf_clampscroll
    jmp  .zero

.keydown:
    cmp  dword [g_page], PAGE_PERF
    jne  .default
    mov  eax, [g_pisel]
    cmp  r12d, VK_DOWN
    jne  .notdown
    inc  eax
    jmp  .select
.notdown:
    cmp  r12d, VK_UP
    jne  .default
    dec  eax
.select:
    cmp  eax, [g_npi]
    jae  .zero
    mov  [g_pisel], eax
    mov  esi, eax
    sc   eax, 66
    imul esi, eax               ; top of the item
    add  eax, esi
    sub  eax, [g_ch]
    add  eax, [g_sth]
    add  eax, [g_hdrh]          ; scrolled by this much its bottom is in view
    mov  ecx, [g_piscroll]
    cmp  ecx, eax
    cmovl ecx, eax
    cmp  ecx, esi
    cmovg ecx, esi
    mov  [g_piscroll], ecx
    inv  perf_clampscroll
    jmp  .zero

.contextmenu:
    inv  page_ptr
    mov  rsi, rax
    mov  rax, [rsi+PG.hList]
    test rax, rax
    jz   .zero
    cmp  rax, r12
    jne  .default
    mov  dword [g_menukbd], 0
    cmp  r13d, -1               ; Shift+F10 or the menu key
    jne  .menu
    mov  dword [g_menukbd], 1
.menu:
    call [rsi+PG.menu]
    mov  dword [g_menukbd], 0   ; there may have been nothing to show a menu for
    jmp  .zero

.ctlcolor:
    api  SetTextColor, r12, dword [c_text]
    api  SetBkColor, r12, dword [c_edit]
    mov  rax, [br_edit]
    jmp  %$ret

.minmax:
    sc   ecx, 820
    mov  [r13+MINMAXINFO.ptMinTrackSize], ecx
    sc   ecx, 520
    mov  [r13+MINMAXINFO.ptMinTrackSize+4], ecx
    jmp  .zero

.dpichanged:
    mov  r14d, [g_dpi]
    movzx eax, r12w
    mov  [g_dpi], eax
    inv  fonts_create
    xor  edi, edi
.rescale:
    imul ecx, edi, PG.size
    lea  rax, [pages]
    add  rcx, rax
    cmp  qword [rcx+PG.hList], 0
    je   .norescale
    inv  list_rescale, rcx, r14d, dword [g_dpi]
.norescale:
    inc  edi
    cmp  edi, PAGE_COUNT
    jb   .rescale
    api  SendMessageW, [g_search], WM_SETFONT, [f_ui], 1
    mov  r14d, [r13+8]
    sub  r14d, [r13]
    mov  r15d, [r13+12]
    sub  r15d, [r13+4]
    api  SetWindowPos, rbx, 0, dword [r13], dword [r13+4], r14d, r15d, SWP_NOZORDER|SWP_NOACTIVATE
    inv  layout
    jmp  .zero

.setting:
    test r13, r13
    jz   .default
    api  lstrcmpiW, r13, "ImmersiveColorSet"
    test eax, eax
    jnz  .default
    inv  theme_apply
    jmp  .default

.setfocus:                      ; coming back: Del in the filter box must not reach the list
    inv  page_ptr
    mov  rcx, [rax+PG.hList]
    test rcx, rcx
    jz   .zero
    cmp  dword [g_infilter], 0
    cmovne rcx, [g_search]
    api  SetFocus, rcx
    jmp  .zero

.show:                          ; started a second time
    inv  on_command, ID_TRAYSHOW
    jmp  .zero

.endsession:                    ; WM_DESTROY does not come when Windows signs out
    test r12d, r12d
    jz   .zero
    inv  settings_save
    jmp  .zero

.tray:
    movzx eax, r13w
    on   eax, WM_LBUTTONUP, .trayopen
    on   eax, WM_LBUTTONDBLCLK, .trayopen
    cmp  eax, WM_RBUTTONUP
    jne  .zero
    inv  tray_menu
    jmp  .zero
.trayopen:
    inv  on_command, ID_TRAYSHOW
    jmp  .zero

.taskbar:
    mov  dword [g_trayon], 0
    inv  tray_update
    jmp  .zero

.svcdone:                       ; wp = error, lp = command
    mov  dword [g_svcbusy], 0
    mov  dword [g_svcfresh], 1  ; read the start types again as well
    inv  tick
    test r12d, r12d
    jz   .zero
    lstr rcx, "Unable to start the service."
    cmp  r13d, ID_SV_START
    je   .svcerr
    lstr rcx, "Unable to stop the service."
    cmp  r13d, ID_SV_STOP
    je   .svcerr
    lstr rcx, "The service was not restarted. It has not been stopped."
    cmp  r13d, ID_SV_RESTART|SVC_UNTOUCHED
    je   .svcerr
    lstr rcx, "The service was stopped, but could not be started again."
    cmp  r13d, ID_SV_RESTART|SVC_STOPPED
    je   .svcerr
    lstr rcx, "Unable to restart the service."
.svcerr:
    inv  show_error, rcx, r12d
    jmp  .zero

.destroy:
    inv  settings_save
    cmp  dword [g_trayon], 0
    je   .quit
    api  Shell_NotifyIconW, NIM_DELETE, &g_nid
.quit:
    api  PostQuitMessage, 0
    jmp  .zero
endproc

; Keep the resource list within bounds, then repaint.
proc perf_clampscroll
    sc   ebx, 66
    mov  ecx, [g_npi]
    imul ecx, ebx               ; content height
    mov  edx, [g_ch]
    sub  edx, [g_sth]
    sub  edx, [g_hdrh]
    sub  ecx, edx
    jg   .max
    xor  ecx, ecx
.max:
    mov  eax, [g_piscroll]
    cmp  eax, ecx
    cmovg eax, ecx
    xor  edx, edx
    test eax, eax
    cmovs eax, edx
    mov  [g_piscroll], eax
    api  InvalidateRect, [g_hwnd], 0, 0
endproc
