; ============================================================================
;  theme.inc - light/dark palettes, fonts, GDI drawing primitives
; ============================================================================

section .rdata
align 4
; order must match the c_* block below
pal_light:
    dd HEX(0xF3F3F3), HEX(0xFFFFFF), HEX(0x1A1A1A), HEX(0x616161)
    dd HEX(0xE5E5E5), HEX(0xEBEBEB), HEX(0xDCEAF8), HEX(0x005FB8)
    dd HEX(0x3D9BE9), HEX(0x9C9C9C), HEX(0xFFFFFF)
    dd HEX(0x1178B4), HEX(0x8A2DB0), HEX(0x4B8B12), HEX(0xB05A0C), HEX(0x0F7B6C), HEX(0xC42B1C)
pal_dark:
    dd HEX(0x1C1C1C), HEX(0x262626), HEX(0xF5F5F5), HEX(0xABABAB)
    dd HEX(0x383838), HEX(0x333333), HEX(0x2A4057), HEX(0x60CDFF)
    dd HEX(0x3795E0), HEX(0x6E6E6E), HEX(0x2F2F2F)
    dd HEX(0x4CC2FF), HEX(0xCB84F0), HEX(0x8AD152), HEX(0xF2A35A), HEX(0x4FD1B5), HEX(0xFF99A4)
PAL_COUNT equ ($-pal_dark)/4

; mixed into the background of a row in both themes
TINT_GREEN  equ HEX(0x2FA84F)
TINT_RED    equ HEX(0xE04848)
TINT_YELLOW equ HEX(0xE0B020)
TINT_BLUE   equ HEX(0x3D7BE9)
TINT_ORANGE equ HEX(0xF08A24)
TINT_PURPLE equ HEX(0xA050E0)

section .bss
alignb 4
c_bg       resd 1               ; window, sidebar
c_surface  resd 1               ; content area
c_text     resd 1
c_dim      resd 1
c_border   resd 1
c_hover    resd 1
c_sel      resd 1
c_accent   resd 1
c_heat     resd 1
c_off      resd 1               ; disabled text
c_edit     resd 1
c_series   resd 5               ; cpu, memory, disk, network, gpu
c_danger   resd 1               ; ends something

alignb 8
f_ui       resq 1
f_uib      resq 1
f_small    resq 1
f_title    resq 1
f_big      resq 1
f_value    resq 1
f_icon     resq 1
f_iconsm   resq 1
f_chev     resq 1
FONT_COUNT equ 9
g_uifonts  resq FONT_COUNT*2    ; what belongs to the window not being served
br_edit    resq 1
br_bg      resq 1
g_iconface resw 32
g_newface  resd 1               ; 1 = the Windows 11 text font is there

; Decide the effective theme, load the palette, restyle the native controls.
proc theme_apply
    local %$val, 8
    local %$cb, 8
    mov  eax, [set_theme]       ; 0 follow system, 1 light, 2 dark
    cmp  eax, 1
    je   .light
    cmp  eax, 2
    je   .dark
    mov  dword [%$val], 1
    mov  dword [%$cb], 4
    api  RegGetValueW, HKEY_CURRENT_USER, `Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize`, "AppsUseLightTheme", RRF_RT_REG_DWORD, 0, &%$val, &%$cb
    cmp  dword [%$val], 0
    je   .dark
.light:
    mov  dword [g_dark], 0
    lea  rsi, [pal_light]
    jmp  .load
.dark:
    mov  dword [g_dark], 1
    lea  rsi, [pal_dark]
.load:
    lea  rdi, [c_bg]
    mov  ecx, PAL_COUNT
    rep  movsd
    ; high contrast users get the readable light palette
    api  DeleteObject, [br_edit]
    api  DeleteObject, [br_bg]
    api  CreateSolidBrush, dword [c_edit]
    mov  [br_edit], rax
    api  CreateSolidBrush, dword [c_bg]
    mov  [br_bg], rax

    ; Popup menus follow uxtheme's preferred app mode (ordinal 135, exported by
    ; every build since 1903).  Older builds simply keep light menus.
    mov  rax, [p_SetPreferredAppMode]
    test rax, rax
    jz   .menus_done
    mov  ecx, 3                 ; ForceLight
    cmp  dword [g_dark], 0
    je   .mode
    mov  ecx, 2                 ; ForceDark
.mode:
    call rax
    mov  rax, [p_FlushMenuThemes]
    test rax, rax
    jz   .menus_done
    call rax
.menus_done:
    cmp  qword [g_hwnd], 0
    je   %$ret
    inv  theme_window, [g_hwnd]
    inv  theme_control, [g_search]
    inv  theme_control, [g_tip]
    xor  ebx, ebx
.lists:
    imul esi, ebx, PG.size
    lea  rax, [pages]
    add  rsi, rax
    cmp  qword [rsi+PG.hList], 0
    je   .nextlist
    inv  list_theme, rsi
.nextlist:
    inc  ebx
    cmp  ebx, PAGE_COUNT
    jb   .lists
    inv  dtl_theme
    api  RedrawWindow, [g_hwnd], 0, 0, RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN|RDW_FRAME
endproc

proc theme_window               ; rcx = top level window: dark or light caption
    local %$v, 8
    mov  eax, [g_dark]
    mov  [%$v], eax
    mov  rbx, rcx
    api  DwmSetWindowAttribute, rbx, 20, &%$v, 4
    mov  eax, [c_bg]            ; the caption continues the window below it;
    cmp  rbx, [g_hwnd]          ; Windows 10 does not know this one
    je   .caption
    mov  eax, [c_surface]
.caption:
    mov  [%$v], eax
    api  DwmSetWindowAttribute, rbx, 35, &%$v, 4
endproc

proc theme_control              ; rcx = control: matching scroll bars / borders
    mov  rbx, rcx
    cmp  dword [g_dark], 0
    je   .light
    api  SetWindowTheme, rbx, "DarkMode_Explorer", 0
    jmp  %$ret
.light:
    api  SetWindowTheme, rbx, "Explorer", 0
endproc

proc theme_init
    api  LoadLibraryW, "uxtheme.dll"
    mov  rbx, rax
    api  GetProcAddress, rbx, 135
    mov  [p_SetPreferredAppMode], rax
    api  GetProcAddress, rbx, 136
    mov  [p_FlushMenuThemes], rax
endproc

; ecx = tenths of a point, edx = weight, r8 = face  ->  rax = HFONT
proc make_font
    mov  r12d, edx
    mov  r13, r8
    imul ecx, [g_dpi]
    api  MulDiv, ecx, 1, 720
    neg  eax
    movsxd rbx, eax
    api  CreateFontW, rbx, 0, 0, 0, r12, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, r13
endproc

proc fonts_free
    lea  rbx, [f_ui]
    mov  esi, FONT_COUNT
.kill:
    mov  rcx, [rbx]
    test rcx, rcx
    jz   .nokill
    api  DeleteObject, rcx
.nokill:
    mov  qword [rbx], 0
    add  rbx, 8
    dec  esi
    jnz  .kill
endproc

; The two top level windows can be on monitors with different scaling.  g_dpi and
; the fonts are those of the window whose message is being handled; its window
; procedure selects them on the way in and puts back the others on the way out.
; ecx = UI_MAIN or UI_DETAILS  ->  eax = what was selected before
proc ui_select
    mov  eax, [g_uictx]
    cmp  eax, ecx
    je   %$ret
    mov  [g_uictx], ecx
    lea  rdx, [g_uidpi]
    mov  r8d, [g_dpi]
    mov  [rdx+rax*4], r8d
    mov  r8d, [rdx+rcx*4]
    mov  [g_dpi], r8d
    lea  rdx, [g_uifonts]
    imul r8d, eax, FONT_COUNT*8
    add  r8, rdx                ; keep these
    imul r9d, ecx, FONT_COUNT*8
    add  r9, rdx                ; use those
    lea  rdx, [f_ui]
    mov  ecx, FONT_COUNT
.font:
    mov  r10, [rdx]
    mov  [r8], r10
    mov  r10, [r9]
    mov  [rdx], r10
    add  rdx, 8
    add  r8, 8
    add  r9, 8
    dec  ecx
    jnz  .font
endproc

proc fonts_create
    local %$face, 128
    inv  fonts_free
    ; Fluent icons on Windows 11, MDL2 on Windows 10 - same code points
    cmp  word [g_iconface], 0
    jne  .face_known
    inv  make_font, 120, 400, "Segoe Fluent Icons"
    mov  rbx, rax
    api  GetDC, 0
    mov  rsi, rax
    api  SelectObject, rsi, rbx
    mov  rdi, rax
    api  GetTextFaceW, rsi, 60, &%$face
    api  SelectObject, rsi, rdi
    api  ReleaseDC, 0, rsi
    api  DeleteObject, rbx
    lstr r12, "Segoe Fluent Icons"
    api  lstrcmpiW, &%$face, r12
    test eax, eax
    jz   .face_ok
    lstr r12, "Segoe MDL2 Assets"
.face_ok:
    inv  str_copy, &g_iconface, r12, 32
    ; the same question for the text font
    inv  make_font, 90, 400, "Segoe UI Variable Text"
    mov  rbx, rax
    api  GetDC, 0
    mov  rsi, rax
    api  SelectObject, rsi, rbx
    mov  rdi, rax
    api  GetTextFaceW, rsi, 60, &%$face
    api  SelectObject, rsi, rdi
    api  ReleaseDC, 0, rsi
    api  DeleteObject, rbx
    api  lstrcmpiW, &%$face, "Segoe UI Variable Text"
    test eax, eax
    jnz  .face_known
    mov  dword [g_newface], 1
.face_known:
    lstr r12, "Segoe UI"        ; small, plain
    lstr r13, "Segoe UI"        ; semibold
    lstr r14, "Segoe UI"        ; large, plain
    lstr r15, "Segoe UI"        ; large, semibold
    cmp  dword [g_newface], 0
    je   .faces
    lstr r12, "Segoe UI Variable Text"
    lstr r13, "Segoe UI Variable Text Semibold"
    lstr r14, "Segoe UI Variable Display"
    lstr r15, "Segoe UI Variable Display Semibold"
.faces:
    inv  make_font, 90, 400, r12
    mov  [f_ui], rax
    inv  make_font, 95, 600, r13
    mov  [f_uib], rax
    inv  make_font, 82, 400, r12
    mov  [f_small], rax
    inv  make_font, 150, 600, r15
    mov  [f_title], rax
    inv  make_font, 200, 600, r15
    mov  [f_big], rax
    inv  make_font, 145, 400, r14
    mov  [f_value], rax
    inv  make_font, 115, 400, &g_iconface
    mov  [f_icon], rax
    inv  make_font, 60, 400, &g_iconface
    mov  [f_iconsm], rax
    inv  make_font, 75, 400, &g_iconface
    mov  [f_chev], rax
endproc

; ------------------------------------------------------------- primitives ----

proc fill                       ; rcx = hdc, rdx = RECT*, r8d = colour
    mov  rbx, rcx
    mov  rsi, rdx
    api  SetBkColor, rbx, r8d
    api  ExtTextOutW, rbx, 0, 0, ETO_OPAQUE, rsi, 0, 0, 0
endproc

; Outline with round corners.   rcx = RECT*, edx = diameter  ->  rax = path or 0
proc round_path
    local %$p, 8
    mov  rsi, rcx
    mov  r12d, edx
    mov  edi, [rsi+8]           ; where the arcs on the right and below start
    sub  edi, r12d
    mov  r13d, [rsi+12]
    sub  r13d, r12d
    mov  qword [%$p], 0
    api  GdipCreatePath, 0, &%$p
    mov  rbx, [%$p]
    test rbx, rbx
    jz   .done
    ; the angles are floats: 90, 180, 270
    api  GdipAddPathArcI, rbx, dword [rsi], dword [rsi+4], r12d, r12d, 0x43340000, 0x42B40000
    api  GdipAddPathArcI, rbx, edi, dword [rsi+4], r12d, r12d, 0x43870000, 0x42B40000
    api  GdipAddPathArcI, rbx, edi, r13d, r12d, r12d, 0, 0x42B40000
    api  GdipAddPathArcI, rbx, dword [rsi], r13d, r12d, r12d, 0x42B40000, 0x42B40000
    api  GdipClosePathFigure, rbx
.done:
    mov  rax, rbx
endproc

proc round_fill                 ; rcx = hdc, rdx = RECT*, r8d = colour, r9d = diameter
    local %$g, 8
    local %$b, 8
    mov  rbx, rcx
    mov  rsi, rdx
    mov  r12d, r8d
    mov  r13d, r9d
    mov  eax, [rsi+8]           ; no rounder than it is wide or tall
    sub  eax, [rsi]
    jle  %$ret
    cmp  r13d, eax
    cmovg r13d, eax
    mov  eax, [rsi+12]
    sub  eax, [rsi+4]
    jle  %$ret
    cmp  r13d, eax
    cmovg r13d, eax
    cmp  r13d, 2
    jl   .plain
    mov  qword [%$g], 0
    api  GdipCreateFromHDC, rbx, &%$g
    test eax, eax
    jnz  .plain
    api  GdipSetSmoothingMode, [%$g], 4
    api  GdipSetPixelOffsetMode, [%$g], 4
    inv  round_path, rsi, r13d
    mov  rdi, rax
    inv  argb, r12d, 255
    api  GdipCreateSolidFill, eax, &%$b
    api  GdipFillPath, [%$g], [%$b], rdi
    api  GdipDeleteBrush, [%$b]
    api  GdipDeletePath, rdi
    api  GdipDeleteGraphics, [%$g]
    jmp  %$ret
.plain:
    inv  fill, rbx, rsi, r12d
endproc

; outlined rounded box: rcx = hdc, rdx = RECT*, r8d = fill, r9d = border, [5] = diameter
proc round_box
    local %$rc, 16
    mov  rbx, rcx
    mov  rsi, rdx
    mov  r12d, r8d
    mov  r13d, r9d
    mov  r14d, [SARG5]
    inv  round_fill, rbx, rsi, r13d, r14d
    mov  eax, [rsi]
    inc  eax
    mov  [%$rc], eax
    mov  eax, [rsi+4]
    inc  eax
    mov  [%$rc+4], eax
    mov  eax, [rsi+8]
    dec  eax
    mov  [%$rc+8], eax
    mov  eax, [rsi+12]
    dec  eax
    mov  [%$rc+12], eax
    sub  r14d, 2
    inv  round_fill, rbx, &%$rc, r12d, r14d
endproc

; rcx = hdc, rdx = text, r8 = RECT*, r9d = DT_ flags, [5] = colour, [6] = font
proc dtext
    mov  rbx, rcx
    mov  rsi, rdx
    mov  rdi, r8
    mov  r12d, r9d
    api  SelectObject, rbx, [SARG6]
    api  SetTextColor, rbx, dword [SARG5]
    api  DrawTextW, rbx, rsi, -1, rdi, r12d
endproc

; rcx = hdc, rdx = text, r8d = x, r9d = y, [5] = colour, [6] = font
proc textxy
    mov  rbx, rcx
    mov  rsi, rdx
    mov  edi, r8d
    mov  r12d, r9d
    api  SelectObject, rbx, [SARG6]
    api  SetTextColor, rbx, dword [SARG5]
    api  lstrlenW, rsi
    api  TextOutW, rbx, edi, r12d, rsi, eax
endproc

; rcx = hdc, edx = code point, r8 = RECT*, r9d = colour, [5] = font
proc glyph
    local %$s, 8
    mov  [%$s], edx             ; one UTF-16 unit plus terminator
    mov  r12d, r9d
    mov  r13, [SARG5]
    inv  dtext, rcx, &%$s, r8, DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX, r12d, r13
endproc
