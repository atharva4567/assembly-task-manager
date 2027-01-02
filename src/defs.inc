; ============================================================================
;  defs.inc - page numbers, hit test codes, command ids, messages
; ============================================================================

PAGE_NET   equ 6
PAGE_LOG   equ 7
PAGE_COUNT equ 8
PAGE_PROC  equ 0
PAGE_PERF  equ 1
PAGE_APPS  equ 2
PAGE_START equ 3
PAGE_USERS equ 4
PAGE_SVC   equ 5

; hit test codes
HT_NONE    equ 0
HT_PAGE    equ 100              ; + page
HT_MENU    equ 110              ; collapse the sidebar
HT_OPTIONS equ 111
HT_CLEAR   equ 112              ; empty the search box
HT_SEARCH  equ 113
HT_TILE    equ 120              ; + item, above the process list
HT_BUTTON  equ 200              ; + index
HT_PERF    equ 300              ; + item
HT_GRAPH   equ 400

; commands
ID_RUN        equ 100
ID_EXIT       equ 101
ID_ENDTASK    equ 110
ID_ENDTREE    equ 111
ID_SUSPEND    equ 112
ID_RESUME     equ 113
ID_OPENLOC    equ 114
ID_PROPS      equ 115
ID_SEARCHWEB  equ 116
ID_COPY       equ 117
ID_EFFICIENCY equ 118
ID_TOGGLE     equ 119           ; expand or collapse a group of processes
ID_PRIO       equ 120           ; .. 125
ID_SWITCHTO   equ 130
ID_MINIMIZE   equ 131
ID_GOTOPROC   equ 132
ID_ST_ENABLE  equ 140
ID_ST_DISABLE equ 141
ID_US_DISC    equ 150
ID_US_LOGOFF  equ 151
ID_SV_START   equ 160
ID_SV_STOP    equ 161
ID_SV_RESTART equ 162
ID_SV_MMC     equ 163
ID_CPUVIEW    equ 170
ID_ADVCOLS    equ 171           ; show the detail columns of the process list
ID_TREEVIEW   equ 172           ; parents and children instead of groups
ID_NET_ONLY   equ 180
ID_NET_COPYLOC equ 181
ID_NET_COPYREM equ 182
ID_EV_CLEAR   equ 183
UI_MAIN       equ 0             ; for ui_select
UI_DETAILS    equ 1

ID_DETAILS    equ 184           ; window of one process
ID_PAGE       equ 200           ; .. 205
ID_REFRESH    equ 210
ID_SPEED      equ 211           ; .. 214 high, normal, low, paused
ID_ONTOP      equ 220
ID_HIDEMIN    equ 221
ID_CONFIRM    equ 222
ID_THEME      equ 223           ; .. 225 system, light, dark
ID_ADMIN      equ 226
ID_ABOUT      equ 227
ID_FILTERHELP equ 228
ID_HILITE     equ 229           ; colour rows that changed
ID_FIND       equ 230
ID_NEXTPAGE   equ 231
ID_PREVPAGE   equ 232
ID_TRAYSHOW   equ 240
ID_AFF        equ 300           ; .. 363
ID_AFF_ALL    equ 364
ID_SEARCHBOX  equ 900

MI_CHECK   equ 1
MI_GRAY    equ 2

WM_APP_TRAY    equ WM_APP+1
WM_APP_SVCDONE equ WM_APP+2
WM_APP_SHOW    equ WM_APP+3

TIMER_TICK    equ 1
TIMER_RESOLVE equ 2
