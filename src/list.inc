; ============================================================================
;  list.inc - generic sortable, filterable, custom drawn virtual list
; ----------------------------------------------------------------------------
;  Every list page is described by a PG record.  Items live in a flat array of
;  fixed size records that start with a unique 64-bit key and an icon index;
;  the page supplies callbacks for text, ordering and heat.  Selection follows
;  the key, so it survives re-sorting and refreshes.
; ============================================================================

struc PG
    .hList   resq 1
    .title   resq 1
    .glyph   resq 1
    .cols    resq 1             ; COL[]
    .ncols   resq 1
    .base    resq 1             ; item array
    .stride  resq 1
    .count   resq 1             ; items in the array
    .rows    resq 1             ; visible items, sorted (pointers)
    .nrows   resq 1
    .text    resq 1             ; (item, col, buf)
    .compare resq 1             ; (a, b, col) -> eax <0 =0 >0
    .heat    resq 1             ; (item, col) -> eax 0..256, or null
    .hdr     resq 1             ; (col, buf) summary above the title, or null
    .refresh resq 1             ; (page) reload items, or null
    .menu    resq 1             ; () show the context menu
    .action  resq 1             ; command run on double click / Enter
    .buttons resq 1             ; word list of command ids, 0 terminated
    .selkey  resq 1
    .sortcol resd 1
    .sortdir resd 1             ; 1 ascending, -1 descending
    .group   resq 1             ; (page) turn the sorted rows into a tree, or null
    .tree    resq 1             ; (item) -> eax = TREE_ flags, or null
    .expand  resq 1             ; (item, 1 open / 0 close / -1 flip / -2 double click) -> eax = handled
    .tint    resq 1             ; (item, background) -> eax = background, or null
    .match   resq 1             ; (item, FT*) -> eax = 1 / 0 / -1 not a field here, or null
    .iconcol resq 1             ; the column that carries the icon
    .parent  resq 1             ; window it is on, null for the main window; those
                                ; elsewhere ignore the search box and the Del key
    .pick    resq 1             ; (item) -> eax = 1 to list it, or null
    .left    resq 1             ; items the array had no room for
    .size:
endstruc

struc COL
    .title resq 1
    .width resd 1
    .fmt   resd 1               ; 0 left, 1 right aligned
    .size:
endstruc

ITEM_KEY  equ 0
ITEM_ICON equ 8

MAXROWS   equ 4096 + 512 + 64   ; processes, group headers, and those just ended

TREE_GROUP equ 1                ; has rows of its own below it
TREE_OPEN  equ 2                ; and they are showing
TREE_STEP  equ 22               ; indentation per level, the level is in bits 8..15

section .bss
alignb 16
g_cell     resw 4096            ; scratch for one cell (UI thread only)
g_sorttmp  resq MAXROWS
g_filter   resw 128
g_insync   resd 1               ; we are changing the selection ourselves

LIST_STYLE equ WS_CHILD|WS_TABSTOP|LVS_REPORT|LVS_OWNERDATA|LVS_SINGLESEL|LVS_SHOWSELALWAYS|LVS_SHAREIMAGELISTS
LIST_EX    equ LVS_EX_FULLROWSELECT|LVS_EX_DOUBLEBUFFER

proc list_addcol                ; rcx = page, edx = column index
    local %$lvc, LVCOLUMNW.size
    mov  rbx, rcx
    mov  edi, edx
    imul r12d, edi, COL.size
    add  r12, [rbx+PG.cols]
    inv  mzero, &%$lvc, LVCOLUMNW.size
    mov  dword [%$lvc+LVCOLUMNW.mask], LVCF_TEXT|LVCF_WIDTH|LVCF_FMT
    mov  eax, [r12+COL.fmt]
    mov  [%$lvc+LVCOLUMNW.fmt], eax
    sc   eax, [r12+COL.width]
    mov  [%$lvc+LVCOLUMNW.cx], eax
    mov  rax, [r12+COL.title]
    mov  [%$lvc+LVCOLUMNW.pszText], rax
    api  SendMessageW, [rbx+PG.hList], LVM_INSERTCOLUMNW, rdi, &%$lvc
endproc

; Show only the first edx columns.  Hidden ones are left out of filtering,
; copying and sorting as well, so the list never reacts to unseen text.
proc list_setcols               ; rcx = page, edx = number of columns
    mov  rbx, rcx
    mov  esi, edx
.more:
    mov  rdi, [rbx+PG.ncols]
    cmp  edi, esi
    jae  .fewer
    inv  list_addcol, rbx, edi
    inc  qword [rbx+PG.ncols]
    jmp  .more
.fewer:
    mov  rdi, [rbx+PG.ncols]
    cmp  edi, esi
    jbe  %$ret
    dec  rdi
    mov  [rbx+PG.ncols], rdi
    api  SendMessageW, [rbx+PG.hList], LVM_DELETECOLUMN, rdi, 0
    jmp  .fewer
endproc

proc list_create                ; rcx = page
    mov  rbx, rcx
    mov  rdi, [rbx+PG.parent]
    test rdi, rdi
    jnz  .create
    mov  rdi, [g_hwnd]
.create:
    api  CreateWindowExW, 0, "SysListView32", [rbx+PG.title], LIST_STYLE, 0, 0, 10, 10, rdi, 0, [g_inst], 0
    mov  [rbx+PG.hList], rax
    mov  rsi, rax
    api  SendMessageW, rsi, LVM_SETEXTENDEDLISTVIEWSTYLE, 0, LIST_EX
    api  SendMessageW, rsi, WM_SETFONT, [f_ui], 0
    xor  edi, edi
.col:
    inv  list_addcol, rbx, edi
    inc  edi
    cmp  rdi, [rbx+PG.ncols]
    jb   .col
    api  SendMessageW, rsi, LVM_GETHEADER, 0, 0
    api  SetWindowSubclass, rax, &hdr_proc, 1, rbx
    inv  list_rowheight, rbx
    inv  list_theme, rbx
endproc

proc list_rowheight             ; rcx = page.  A report row is as tall as its image.
    mov  rbx, rcx
    sc   esi, 30
    api  ImageList_Create, 1, esi, ILC_COLOR32, 1, 1
    api  SendMessageW, [rbx+PG.hList], LVM_SETIMAGELIST, LVSIL_SMALL, rax
    test rax, rax
    jz   %$ret
    api  ImageList_Destroy, rax
endproc

proc list_theme                 ; rcx = page
    mov  rbx, [rcx+PG.hList]
    inv  theme_control, rbx
    api  SendMessageW, rbx, LVM_SETBKCOLOR, 0, dword [c_surface]
    api  SendMessageW, rbx, LVM_SETTEXTBKCOLOR, 0, dword [c_surface]
    api  SendMessageW, rbx, LVM_SETTEXTCOLOR, 0, dword [c_text]
endproc

; rescale column widths after a dpi change: rcx = page, edx = old, r8d = new dpi
proc list_rescale
    mov  rbx, rcx
    mov  esi, edx
    mov  edi, r8d
    xor  r12d, r12d
.col:
    api  SendMessageW, [rbx+PG.hList], LVM_GETCOLUMNWIDTH, r12, 0
    api  MulDiv, eax, edi, esi
    api  SendMessageW, [rbx+PG.hList], LVM_SETCOLUMNWIDTH, r12, rax
    inc  r12d
    cmp  r12, [rbx+PG.ncols]
    jb   .col
    inv  list_rowheight, rbx
    api  SendMessageW, [rbx+PG.hList], WM_SETFONT, [f_ui], 1
endproc

; ------------------------------------------------------------ rows/sorting ----

proc cmp_rows                   ; rcx = a, rdx = b, r8 = page  ->  eax
    mov  rsi, rcx
    mov  rdi, rdx
    mov  rbx, r8
    inv  [rbx+PG.compare], rsi, rdi, dword [rbx+PG.sortcol]
    test eax, eax
    jz   .tie
    imul eax, [rbx+PG.sortdir]
    jmp  %$ret
.tie:                           ; a total order keeps rows from trading places
    mov  rax, [rsi+ITEM_KEY]
    xor  edx, edx
    cmp  rax, [rdi+ITEM_KEY]
    seta dl
    sbb  edx, 0
    mov  eax, edx
endproc

; Bottom-up merge sort of the row pointers.   rcx = page
proc sort_rows
    local %$left, 8
    local %$mid, 8
    local %$hi, 8
    mov  rbx, rcx
    mov  r12, [rbx+PG.nrows]
    mov  rsi, [rbx+PG.rows]
    lea  rdi, [g_sorttmp]
    mov  r13d, 1                ; run width
.pass:
    cmp  r13, r12
    jae  .sorted
    xor  r14d, r14d             ; output index, runs left to right
.pair:
    cmp  r14, r12
    jae  .copyback
    lea  rax, [r14+r13]
    cmp  rax, r12
    cmova rax, r12
    mov  [%$mid], rax
    mov  r15, rax               ; right cursor
    add  rax, r13
    cmp  rax, r12
    cmova rax, r12
    mov  [%$hi], rax
    mov  rcx, r14               ; left cursor
.merge:
    cmp  rcx, [%$mid]
    jae  .take_right
    cmp  r15, [%$hi]
    jae  .take_left
    mov  [%$left], rcx
    inv  cmp_rows, [rsi+rcx*8], [rsi+r15*8], rbx
    mov  rcx, [%$left]
    test eax, eax
    jg   .put_right
.take_left:
    mov  rax, [rsi+rcx*8]
    inc  rcx
    jmp  .put
.take_right:
    cmp  r15, [%$hi]
    jae  .pair
.put_right:
    mov  rax, [rsi+r15*8]
    inc  r15
.put:
    mov  [rdi+r14*8], rax
    inc  r14
    jmp  .merge
.copyback:
    ; Alternate source and destination. Only an odd pass count needs a copy.
    xchg rsi, rdi
    add  r13, r13
    jmp  .pass
.sorted:
    cmp  rsi, [rbx+PG.rows]
    je   %$ret
    mov  rcx, r12
    rep  movsq
endproc

; Rebuild the visible rows from the item array and resync the control.
proc list_rebuild               ; rcx = page
    mov  rbx, rcx
    mov  rsi, [rbx+PG.base]
    mov  r12, [rbx+PG.count]
    mov  rdi, [rbx+PG.rows]
    xor  r13d, r13d
.item:
    test r12, r12
    jz   .collected
    cmp  r13, MAXROWS
    jae  .collected
    cmp  qword [rbx+PG.parent], 0
    je   .search
    cmp  qword [rbx+PG.pick], 0
    je   .take
    inv  [rbx+PG.pick], rsi
    jmp  .judge
.search:
    cmp  word [g_filter], 0
    je   .take
    inv  row_matches, rbx, rsi
.judge:
    test eax, eax
    jz   .skip
.take:
    mov  [rdi+r13*8], rsi
    inc  r13
.skip:
    add  rsi, [rbx+PG.stride]
    dec  r12
    jmp  .item
.collected:
    lea  rax, [pages]           ; processes that just ended are listed as well
    cmp  rbx, rax
    jne  .gathered
    lea  rsi, [g_ghosts]
    xor  r12d, r12d
.ghost:
    cmp  r12d, [g_nghost]
    jae  .gathered
    cmp  r13, MAXROWS
    jae  .gathered
    inv  row_matches, rbx, rsi
    test eax, eax
    jz   .noghost
    mov  [rdi+r13*8], rsi
    inc  r13
.noghost:
    add  rsi, PR.size
    inc  r12d
    jmp  .ghost
.gathered:
    mov  [rbx+PG.nrows], r13
    inv  sort_rows, rbx
    cmp  qword [rbx+PG.group], 0
    je   .grouped
    inv  [rbx+PG.group], rbx
    mov  r13, [rbx+PG.nrows]
.grouped:
    mov  dword [g_insync], 1
    api  SendMessageW, [rbx+PG.hList], LVM_GETITEMCOUNT, 0, 0
    cmp  rax, r13
    je   .samecount
    api  SendMessageW, [rbx+PG.hList], LVM_SETITEMCOUNT, r13, LVSICF_NOINVALIDATEALL|LVSICF_NOSCROLL
.samecount:
    inv  list_findkey, rbx, [rbx+PG.selkey]
    movsxd r14, eax
    api  SendMessageW, [rbx+PG.hList], LVM_GETNEXTITEM, -1, LVNI_SELECTED
    movsxd rax, eax
    cmp  rax, r14
    je   .selected
    inv  list_select, rbx, r14d, 0
.selected:
    cmp  r14, 0
    jge  .kept
    cmp  word [g_filter], 0     ; hidden by the filter: keep remembering it
    jne  .kept
    mov  qword [rbx+PG.selkey], 0
.kept:
    mov  dword [g_insync], 0
    api  InvalidateRect, [rbx+PG.hList], 0, 0
    api  SendMessageW, [rbx+PG.hList], LVM_GETHEADER, 0, 0
    api  InvalidateRect, rax, 0, 0
endproc

proc list_findkey               ; rcx = page, rdx = key  ->  eax = row or -1
    mov  rsi, [rcx+PG.rows]
    mov  r8, [rcx+PG.nrows]
    test rdx, rdx
    jz   .none
    xor  eax, eax
.next:
    cmp  rax, r8
    jae  .none
    mov  r9, [rsi+rax*8]
    cmp  [r9+ITEM_KEY], rdx
    je   %$ret
    inc  eax
    jmp  .next
.none:
    mov  eax, -1
endproc

proc list_select                ; rcx = page, edx = row or -1, r8d = scroll into view
    local %$lvi, LVITEMW.size
    mov  rbx, [rcx+PG.hList]
    movsxd rsi, edx
    mov  edi, r8d
    mov  dword [%$lvi+LVITEMW.stateMask], LVIS_SELECTED|LVIS_FOCUSED
    mov  dword [%$lvi+LVITEMW.state], 0
    api  SendMessageW, rbx, LVM_SETITEMSTATE, -1, &%$lvi
    test rsi, rsi
    js   %$ret
    mov  dword [%$lvi+LVITEMW.stateMask], LVIS_SELECTED|LVIS_FOCUSED
    mov  dword [%$lvi+LVITEMW.state], LVIS_SELECTED|LVIS_FOCUSED
    api  SendMessageW, rbx, LVM_SETITEMSTATE, rsi, &%$lvi
    test edi, edi
    jz   %$ret
    api  SendMessageW, rbx, LVM_ENSUREVISIBLE, rsi, 0
endproc

proc page_selected              ; rcx = page  ->  rax = selected item or 0
    mov  rbx, rcx
    inv  list_findkey, rbx, [rbx+PG.selkey]
    test eax, eax
    js   .none
    mov  rdx, [rbx+PG.rows]
    mov  rax, [rdx+rax*8]
    jmp  %$ret
.none:
    xor  eax, eax
endproc

; Copy the selected row as tab separated text.   rcx = page
proc list_copy_row
    mov  rbx, rcx
    inv  page_selected, rbx
    test rax, rax
    jz   %$ret
    mov  rsi, rax
    lea  r12, [g_copybuf]
    xor  edi, edi
.col:
    mov  word [g_cell], 0
    inv  [rbx+PG.text], rsi, rdi, &g_cell
    inv  str_copy, r12, &g_cell, 1024
    mov  r12, rax
    inc  edi
    cmp  rdi, [rbx+PG.ncols]
    jae  .done
    mov  word [r12], 9
    add  r12, 2
    jmp  .col
.done:
    inv  copy_text, &g_copybuf
endproc

section .bss
g_copybuf resw 16*1024

; ------------------------------------------------------------ WM_NOTIFY ----

; rcx = page, rdx = NMHDR*  ->  rax = result
proc list_notify
    local %$rc, 16
    mov  rbx, rcx
    mov  rsi, rdx
    mov  eax, [rsi+NMHDR.code]
    on   eax, NM_CUSTOMDRAW, .draw
    on   eax, LVN_GETDISPINFOW, .dispinfo
    on   eax, LVN_ITEMCHANGED, .changed
    on   eax, LVN_COLUMNCLICK, .column
    on   eax, NM_CLICK, .click
    on   eax, NM_DBLCLK, .activate
    on   eax, NM_RETURN, .activate
    on   eax, LVN_KEYDOWN, .key
    on   eax, LVN_ODFINDITEMW, .find
.zero:
    xor  eax, eax
    jmp  %$ret

.draw:
    mov  eax, [rsi+NMLVCUSTOMDRAW.nmcd+NMCUSTOMDRAW.dwDrawStage]
    cmp  eax, CDDS_PREPAINT
    jne  .draw_item
    mov  eax, CDRF_NOTIFYITEMDRAW|CDRF_NOTIFYPOSTPAINT
    jmp  %$ret
.draw_item:
    cmp  eax, CDDS_POSTPAINT
    jne  .draw_row
    inv  list_rest, rbx, [rsi+NMLVCUSTOMDRAW.nmcd+NMCUSTOMDRAW.hdc]
    jmp  .zero
.draw_row:
    cmp  eax, CDDS_ITEMPREPAINT
    jne  .zero
    inv  list_drawrow, rbx, rsi
    mov  eax, CDRF_SKIPDEFAULT
    jmp  %$ret

.dispinfo:                      ; used by accessibility and tooltips
    lea  rdi, [rsi+NMLVDISPINFOW.item]
    test dword [rdi+LVITEMW.mask], LVIF_TEXT
    jz   .zero
    cmp  qword [rdi+LVITEMW.pszText], 0
    je   .zero
    movsxd rax, dword [rdi+LVITEMW.iItem]
    cmp  rax, [rbx+PG.nrows]
    jae  .zero
    mov  rcx, [rbx+PG.rows]
    mov  r12, [rcx+rax*8]
    mov  word [g_cell], 0
    inv  [rbx+PG.text], r12, dword [rdi+LVITEMW.iSubItem], &g_cell
    inv  str_fit, [rdi+LVITEMW.pszText], &g_cell, dword [rdi+LVITEMW.cchTextMax]
    jmp  .zero

.changed:
    cmp  dword [g_insync], 0
    jne  .zero
    api  SendMessageW, [rbx+PG.hList], LVM_GETNEXTITEM, -1, LVNI_SELECTED
    movsxd rax, eax
    xor  ecx, ecx
    test rax, rax
    js   .setkey
    cmp  rax, [rbx+PG.nrows]
    jae  .setkey
    mov  rcx, [rbx+PG.rows]
    mov  rcx, [rcx+rax*8]
    mov  rcx, [rcx+ITEM_KEY]
.setkey:
    mov  [rbx+PG.selkey], rcx
    inv  invalidate_header
    jmp  .zero

.column:
    mov  eax, [rsi+NMLISTVIEW.iSubItem]
    cmp  rax, [rbx+PG.ncols]
    jae  .zero
    cmp  eax, [rbx+PG.sortcol]
    jne  .newcol
    neg  dword [rbx+PG.sortdir]
    jmp  .resort
.newcol:
    mov  [rbx+PG.sortcol], eax
    imul ecx, eax, COL.size
    add  rcx, [rbx+PG.cols]
    mov  edx, 1
    cmp  dword [rcx+COL.fmt], 0
    je   .dir
    mov  edx, -1                ; numbers start with the largest
.dir:
    mov  [rbx+PG.sortdir], edx
.resort:
    inv  list_rebuild, rbx
    jmp  .zero

.click:                         ; on the arrow in front of a group
    cmp  qword [rbx+PG.expand], 0
    je   .zero
    movsxd rdi, dword [rsi+NMLISTVIEW.iItem]
    cmp  rdi, [rbx+PG.nrows]
    jae  .zero
    mov  dword [%$rc], LVIR_BOUNDS
    api  SendMessageW, [rbx+PG.hList], LVM_GETITEMRECT, rdi, &%$rc
    mov  rcx, [rbx+PG.rows]
    mov  r12, [rcx+rdi*8]
    inv  [rbx+PG.tree], r12
    movzx eax, ah
    imul eax, eax, TREE_STEP
    call scale_eax
    add  eax, [%$rc]
    mov  r13d, eax
    cmp  [rsi+NMLISTVIEW.ptAction], r13d
    jl   .zero
    sc   ecx, 28
    add  ecx, r13d
    cmp  [rsi+NMLISTVIEW.ptAction], ecx
    jge  .zero
    inv  [rbx+PG.expand], r12, -1
    jmp  .zero

.activate:
    cmp  qword [rbx+PG.expand], 0
    je   .action
    inv  page_selected, rbx
    test rax, rax
    jz   .zero
    inv  [rbx+PG.expand], rax, -2
    test eax, eax
    jnz  .zero
.action:
    mov  rax, [rbx+PG.action]
    test rax, rax
    jz   .zero
    cmp  qword [rbx+PG.selkey], 0
    je   .zero
    inv  on_command, eax
    jmp  .zero

.key:
    movzx eax, word [rsi+NMLVKEYDOWN.wVKey]
    cmp  eax, VK_DELETE
    jne  .notdel
    cmp  qword [rbx+PG.parent], 0
    jne  .zero
    inv  on_command, ID_ENDTASK
    jmp  .zero
.arrow:                         ; edi = 1 right, 0 left
    cmp  qword [rbx+PG.expand], 0
    je   .zero
    inv  page_selected, rbx
    test rax, rax
    jz   .zero
    inv  [rbx+PG.expand], rax, edi
    jmp  .zero
.notdel:
    mov  edi, 1
    cmp  eax, VK_RIGHT
    je   .arrow
    xor  edi, edi
    cmp  eax, VK_LEFT
    je   .arrow
    cmp  eax, 'C'
    jne  .zero
    api  GetKeyState, VK_CONTROL
    test ax, ax
    jns  .zero
    inv  list_copy_row, rbx
    jmp  .zero

.find:                          ; type-ahead over the first column
    test dword [rsi+NMLVFINDITEMW.lvfi+LVFINDINFOW.flags], LVFI_STRING|LVFI_PARTIAL
    jz   .notfound
    mov  r12, [rsi+NMLVFINDITEMW.lvfi+LVFINDINFOW.psz]
    api  lstrlenW, r12
    mov  r13d, eax
    movsxd r14, dword [rsi+NMLVFINDITEMW.iStart]
    mov  r15, [rbx+PG.nrows]    ; rows left to try, wrapping around
.try:
    test r15, r15
    jz   .notfound
    cmp  r14, [rbx+PG.nrows]
    jb   .inrange
    xor  r14d, r14d
.inrange:
    mov  rcx, [rbx+PG.rows]
    mov  rdi, [rcx+r14*8]
    mov  word [g_cell], 0
    inv  [rbx+PG.text], rdi, 0, &g_cell
    api  StrCmpNIW, &g_cell, r12, r13d
    test eax, eax
    jz   .found
    inc  r14
    dec  r15
    jmp  .try
.found:
    mov  rax, r14
    jmp  %$ret
.notfound:
    mov  rax, -1
endproc

; ------------------------------------------------------------- painting ----

CDDS_POSTPAINT       equ 2
CDRF_NOTIFYPOSTPAINT equ 16

proc list_rest                  ; rcx = page, rdx = hdc: below the rows; without any, say why
    local %$rc, 16
    local %$row, 16
    mov  rbx, rcx
    mov  rsi, rdx
    api  GetClientRect, [rbx+PG.hList], &%$rc
    ; the theme continues the columns with lines of its own below the rows
    api  SendMessageW, [rbx+PG.hList], LVM_GETHEADER, 0, 0
    api  GetClientRect, rax, &%$row
    mov  eax, [%$row+12]
    mov  r12, [rbx+PG.nrows]
    dec  r12
    js   .below
    mov  dword [%$row], LVIR_BOUNDS
    api  SendMessageW, [rbx+PG.hList], LVM_GETITEMRECT, r12, &%$row
    mov  eax, [%$row+12]
.below:
    mov  [%$rc+4], eax
    cmp  eax, [%$rc+12]
    jge  .covered
    inv  fill, rsi, &%$rc, dword [c_surface]
.covered:
    cmp  qword [rbx+PG.nrows], 0
    jne  %$ret
    api  SetBkMode, rsi, TRANSPARENT
    lstr r12, "Nothing to show"
    lea  r13, [s_empty]
    cmp  qword [rbx+PG.parent], 0
    jne  .text                  ; the search box is not for these
    cmp  word [g_filter], 0
    je   .text
    lstr r12, "No matches"
    lstr r13, "Press Esc to clear the filter"
.text:
    mov  eax, [%$rc+12]
    sar  eax, 1
    mov  [%$rc+4], eax
    sc   ecx, 24
    sub  [%$rc+4], ecx
    inv  dtext, rsi, r12, &%$rc, DT_SINGLELINE|DT_CENTER|DT_NOPREFIX, dword [c_text], [f_uib]
    sc   ecx, 24
    add  [%$rc+4], ecx
    inv  dtext, rsi, r13, &%$rc, DT_SINGLELINE|DT_CENTER|DT_NOPREFIX, dword [c_dim], [f_ui]
endproc

proc list_drawrow               ; rcx = page, rdx = NMLVCUSTOMDRAW*
    local %$rc, 16
    local %$cell, 16
    local %$chev, 16
    local %$bg, 8
    local %$x, 8
    local %$sel, 8
    local %$pill, 16
    local %$dim, 8
    mov  rbx, rcx
    mov  rsi, rdx
    mov  r12, [rsi+NMLVCUSTOMDRAW.nmcd+NMCUSTOMDRAW.dwItemSpec]
    cmp  r12, [rbx+PG.nrows]
    jae  %$ret
    mov  r13, [rsi+NMLVCUSTOMDRAW.nmcd+NMCUSTOMDRAW.hdc]
    mov  rax, [rbx+PG.rows]
    mov  r14, [rax+r12*8]
    mov  dword [%$rc], LVIR_BOUNDS
    api  SendMessageW, [rbx+PG.hList], LVM_GETITEMRECT, r12, &%$rc
    api  SendMessageW, [rbx+PG.hList], LVM_GETITEMSTATE, r12, LVIS_SELECTED
    mov  [%$sel], eax
    mov  ecx, [c_sel]
    test eax, eax
    jnz  .bg
    mov  ecx, [c_hover]
    test dword [rsi+NMLVCUSTOMDRAW.nmcd+NMCUSTOMDRAW.uItemState], CDIS_HOT
    jnz  .bg
    mov  ecx, [c_surface]
.bg:
    mov  [%$bg], ecx
    cmp  dword [%$sel], 0
    jne  .tinted
    cmp  qword [rbx+PG.tint], 0
    je   .tinted
    inv  [rbx+PG.tint], r14, dword [%$bg]
    mov  [%$bg], eax
.tinted:
    inv  fill, r13, &%$rc, dword [c_surface]
    api  SetBkMode, r13, TRANSPARENT
    mov  eax, [%$rc]            ; selected, hovered and coloured rows are pills
    mov  [%$pill], eax
    mov  eax, [%$rc+4]
    inc  eax
    mov  [%$pill+4], eax
    mov  eax, [%$rc+8]
    mov  [%$pill+8], eax
    mov  eax, [%$rc+12]
    dec  eax
    mov  [%$pill+12], eax
    mov  eax, [%$bg]
    cmp  eax, [c_surface]
    je   .nopill
    sc   r9d, 8
    inv  round_fill, r13, &%$pill, dword [%$bg], r9d
.nopill:
    mov  eax, [%$rc]
    mov  [%$x], eax
    xor  edi, edi               ; column
.col:
    api  SendMessageW, [rbx+PG.hList], LVM_GETCOLUMNWIDTH, rdi, 0
    mov  ecx, [%$x]
    mov  [%$cell], ecx
    add  ecx, eax
    mov  [%$cell+8], ecx
    mov  [%$x], ecx
    mov  eax, [%$rc+4]
    mov  [%$cell+4], eax
    mov  eax, [%$rc+12]
    mov  [%$cell+12], eax
    api  RectVisible, r13, &%$cell
    test eax, eax
    jz   .nextcol

    mov  eax, [c_dim]           ; the name and what is in use stand out
    mov  [%$dim], eax
    cmp  qword [rbx+PG.heat], 0
    je   .noheat
    inv  [rbx+PG.heat], r14, rdi
    test eax, eax
    jz   .noheat
    inv  blend, dword [%$bg], dword [c_heat], eax
    mov  r15d, eax
    mov  eax, [c_text]
    mov  [%$dim], eax
    sc   ecx, 2
    mov  eax, [%$cell]
    add  eax, ecx
    mov  [%$pill], eax
    mov  eax, [%$cell+8]
    sub  eax, ecx
    mov  [%$pill+8], eax
    mov  eax, [%$cell+4]
    add  eax, ecx
    mov  [%$pill+4], eax
    mov  eax, [%$cell+12]
    sub  eax, ecx
    mov  [%$pill+12], eax
    sc   r9d, 8
    inv  round_fill, r13, &%$pill, r15d, r9d
.noheat:
    cmp  rdi, [rbx+PG.iconcol]
    jne  .text
    mov  eax, [c_text]
    mov  [%$dim], eax
    sc   ecx, 12
    add  [%$cell], ecx
    cmp  qword [rbx+PG.tree], 0
    je   .icon
    inv  [rbx+PG.tree], r14
    mov  r15d, eax
    movzx eax, ah
    imul eax, eax, TREE_STEP
    call scale_eax
    add  [%$cell], eax
    test r15d, TREE_GROUP
    jz   .noarrow
    sc   ecx, 6
    mov  eax, [%$cell]
    sub  eax, ecx
    mov  [%$chev], eax
    sc   ecx, 18
    add  ecx, [%$chev]
    mov  [%$chev+8], ecx
    mov  eax, [%$cell+4]
    mov  [%$chev+4], eax
    mov  eax, [%$cell+12]
    mov  [%$chev+12], eax
    mov  edx, 0xE76C            ; right: closed
    test r15d, TREE_OPEN
    jz   .arrowhead
    mov  edx, 0xE70D            ; down: open
.arrowhead:
    inv  glyph, r13, edx, &%$chev, dword [c_dim], [f_chev]
.noarrow:
    sc   ecx, 16
    add  [%$cell], ecx
.icon:
    mov  eax, [%$cell+12]
    sub  eax, [%$cell+4]
    sub  eax, [g_iconcx]
    sar  eax, 1
    add  eax, [%$cell+4]
    mov  r15d, eax
    mov  eax, [%$cell]
    add  eax, [g_iconcx]
    cmp  eax, [%$cell+8]
    jg   .noicon
    api  ImageList_Draw, [g_sysimg], dword [r14+ITEM_ICON], r13, dword [%$cell], r15d, ILD_TRANSPARENT
.noicon:
    mov  eax, [g_iconcx]
    add  [%$cell], eax
.text:
    sc   ecx, 8
    add  [%$cell], ecx
    sub  [%$cell+8], ecx
    lea  rax, [pages]           ; the state of a process gets a dot
    cmp  rbx, rax
    jne  .nodot
    cmp  edi, PC_STATUS
    jne  .nodot
    mov  ecx, [r14+PR.flags]
    mov  r15d, [c_off]
    test ecx, PF_GONE
    jnz  .dot
    mov  r15d, TINT_RED
    test ecx, PF_HUNG
    jnz  .dot
    mov  r15d, TINT_YELLOW
    test ecx, PF_SUSPENDED
    jnz  .dot
    mov  r15d, TINT_GREEN
.dot:
    sc   ecx, 7
    mov  eax, [%$cell]
    mov  [%$pill], eax
    add  eax, ecx
    mov  [%$pill+8], eax
    mov  eax, [%$cell+4]
    add  eax, [%$cell+12]
    sub  eax, ecx
    sar  eax, 1
    mov  [%$pill+4], eax
    add  eax, ecx
    mov  [%$pill+12], eax
    sc   r9d, 7
    inv  round_fill, r13, &%$pill, r15d, r9d
    sc   ecx, 14
    add  [%$cell], ecx
.nodot:
    mov  word [g_cell], 0
    inv  [rbx+PG.text], r14, rdi, &g_cell
    imul eax, edi, COL.size
    add  rax, [rbx+PG.cols]
    mov  r9d, DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX|DT_END_ELLIPSIS
    cmp  dword [rax+COL.fmt], 0
    je   .left
    or   r9d, DT_RIGHT
.left:
    mov  r10d, [%$dim]
    inv  dtext, r13, &g_cell, &%$cell, r9d, r10d, [f_ui]
.nextcol:
    inc  edi
    cmp  rdi, [rbx+PG.ncols]
    jb   .col

    cmp  dword [%$sel], 0
    je   %$ret
    sc   ecx, 3                 ; accent bar on the selected row
    add  ecx, [%$rc]
    mov  [%$rc+8], ecx
    sc   ecx, 7
    add  [%$rc+4], ecx
    sub  [%$rc+12], ecx
    sc   r9d, 3
    inv  round_fill, r13, &%$rc, dword [c_accent], r9d
endproc

; Header subclass: taller header with a summary line, fully custom painted so
; that it follows our palette in both themes.
proc hdr_proc                   ; rcx = hwnd, edx = msg, r8 = wp, r9 = lp, [5] = id, [6] = page
    mov  rbx, rcx
    mov  esi, edx
    mov  r12, r8
    mov  r13, r9
    mov  r15, [SARG6]
    xor  ecx, ecx               ; UI_MAIN, or UI_DETAILS for lists over there
    cmp  qword [r15+PG.parent], 0
    setne cl
    inv  ui_select, ecx
    mov  edi, eax
    inv  hdr_message, rbx, esi, r12, r13, 0, r15
    mov  rbx, rax
    inv  ui_select, edi
    mov  rax, rbx
endproc

proc hdr_message
    local %$ps, PAINTSTRUCT.size
    local %$rc, 16
    local %$it, 16
    local %$dc, 8
    local %$bmp, 8
    local %$old, 8
    mov  rbx, rcx
    mov  esi, edx
    mov  r12, r8
    mov  r13, r9
    mov  r15, [SARG6]
    on   esi, HDM_LAYOUT, .layout
    on   esi, WM_PAINT, .paint
    on   esi, WM_ERASEBKGND, .one
.default:
    api  DefSubclassProc, rbx, esi, r12, r13
    jmp  %$ret
.one:
    mov  eax, 1
    jmp  %$ret

.layout:
    api  DefSubclassProc, rbx, esi, r12, r13
    mov  rdi, rax
    mov  eax, 30
    cmp  qword [r15+PG.hdr], 0
    je   .h
    mov  eax, 50
.h:
    call scale_eax
    mov  rcx, [r13+HDLAYOUT.pwpos]
    mov  [rcx+WINDOWPOS.cy], eax
    mov  rcx, [r13+HDLAYOUT.prc]
    mov  [rcx+4], eax
    mov  rax, rdi
    jmp  %$ret

.paint:
    api  BeginPaint, rbx, &%$ps
    api  GetClientRect, rbx, &%$rc
    api  CreateCompatibleDC, [%$ps+PAINTSTRUCT.hdc]
    mov  [%$dc], rax
    mov  r14, rax
    api  CreateCompatibleBitmap, [%$ps+PAINTSTRUCT.hdc], dword [%$rc+8], dword [%$rc+12]
    mov  [%$bmp], rax
    api  SelectObject, r14, rax
    mov  [%$old], rax
    inv  fill, r14, &%$rc, dword [c_surface]
    api  SetBkMode, r14, TRANSPARENT
    xor  edi, edi
.item:
    cmp  rdi, [r15+PG.ncols]
    jae  .rule
    api  SendMessageW, rbx, HDM_GETITEMRECT, rdi, &%$it
    ; column separator
    mov  r12d, [%$it]
    mov  eax, [%$it+8]
    dec  eax
    mov  [%$it], eax
    lea  eax, [rdi+1]           ; short, and none after the last
    cmp  rax, [r15+PG.ncols]
    jae  .noline
    mov  r13d, [%$it+12]
    sc   ecx, 9
    sub  [%$it+12], ecx
    sc   ecx, 12
    mov  eax, [%$it+12]
    sub  eax, ecx
    mov  [%$it+4], eax
    inv  fill, r14, &%$it, dword [c_border]
    mov  dword [%$it+4], 0
    mov  [%$it+12], r13d
.noline:
    mov  [%$it], r12d
    ; sort arrow, centred along the top edge
    cmp  edi, [r15+PG.sortcol]
    jne  .noarrow
    mov  r13d, [%$it+12]
    sc   ecx, 11
    mov  [%$it+12], ecx
    mov  edx, 0xE70E            ; chevron up
    cmp  dword [r15+PG.sortdir], 0
    jg   .arrow
    mov  edx, 0xE70D
.arrow:
    inv  glyph, r14, edx, &%$it, dword [c_dim], [f_iconsm]
    mov  [%$it+12], r13d
.noarrow:
    sc   ecx, 8
    add  [%$it], ecx
    sub  [%$it+8], ecx
    imul eax, edi, COL.size
    add  rax, [r15+PG.cols]
    mov  r12, rax
    mov  r13d, DT_SINGLELINE|DT_NOPREFIX|DT_END_ELLIPSIS
    cmp  dword [r12+COL.fmt], 0
    je   .leftcol
    or   r13d, DT_RIGHT
.leftcol:
    cmp  qword [r15+PG.hdr], 0
    je   .titleonly
    mov  word [g_cell], 0
    inv  [r15+PG.hdr], rdi, &g_cell
    sc   ecx, 6
    mov  [%$it+4], ecx
    inv  dtext, r14, &g_cell, &%$it, r13d, dword [c_text], [f_value]
.titleonly:
    sc   ecx, 6
    sub  [%$it+12], ecx
    mov  dword [%$it+4], 0
    or   r13d, DT_BOTTOM
    inv  dtext, r14, [r12+COL.title], &%$it, r13d, dword [c_dim], [f_ui]
    inc  edi
    jmp  .item
.rule:
    mov  eax, [%$rc+12]
    dec  eax
    mov  [%$rc+4], eax
    inv  fill, r14, &%$rc, dword [c_border]
    api  GetClientRect, rbx, &%$rc
    api  BitBlt, [%$ps+PAINTSTRUCT.hdc], 0, 0, dword [%$rc+8], dword [%$rc+12], r14, 0, 0, SRCCOPY
    api  SelectObject, r14, [%$old]
    api  DeleteObject, [%$bmp]
    api  DeleteDC, r14
    api  EndPaint, rbx, &%$ps
    xor  eax, eax
endproc
