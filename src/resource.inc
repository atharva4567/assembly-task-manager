; ============================================================================
;  resource.inc - the .rsrc section, assembled by hand
; ----------------------------------------------------------------------------
;  Three level directory (type / id / language) with the application icon in
;  three sizes, the version block and the manifest.  The icon has no source
;  image: the preprocessor computes every pixel below.
; ============================================================================

section .rsrc rdata align=8

%macro rdir 1                   ; directory with n numeric entries
    dd 0, 0
    dw 0, 0, 0, %1
%endmacro
%macro rsub 2                   ; entry: id -> subdirectory
    dd %1, (%2-rsrc) + 0x80000000
%endmacro
%macro rlang 1                  ; language level directory with one leaf
    rdir 1
    dd 1033, %1-rsrc
%endmacro
%macro rdata_entry 2            ; start, end
    dd %1 wrt ..imagebase, %2-%1, 0, 0
%endmacro

rsrc:
    rdir 4
    rsub 3,  r_icons
    rsub 14, r_group
    rsub 16, r_version
    rsub 24, r_manifest
r_icons:
    rdir 3
    rsub 1, r_icon16
    rsub 2, r_icon32
    rsub 3, r_icon48
r_group:
    rdir 1
    rsub 1, r_group1
r_version:
    rdir 1
    rsub 1, r_version1
r_manifest:
    rdir 1
    rsub 1, r_manifest1
r_icon16:    rlang e_icon16
r_icon32:    rlang e_icon32
r_icon48:    rlang e_icon48
r_group1:    rlang e_group
r_version1:  rlang e_version
r_manifest1: rlang e_manifest
e_icon16:    rdata_entry d_icon16, d_icon16_end
e_icon32:    rdata_entry d_icon32, d_icon32_end
e_icon48:    rdata_entry d_icon48, d_icon48_end
e_group:     rdata_entry d_group, d_group_end
e_version:   rdata_entry d_version, d_version_end
e_manifest:  rdata_entry d_manifest, d_manifest_end

; ---------------------------------------------------------------- icon ----
; Coordinates are tenths of a 48 pixel canvas.  A blue rounded square carries
; four usage bars.

%macro icon_image 1             ; size
    dd 40, %1, %1*2
    dw 1, 32
    dd 0, 0, 0, 0, 0, 0
%assign %%y %1-1                ; bitmaps are stored bottom up
%rep %1
    %assign %%py ((2*%%y+1)*240)/%1
    %assign %%x 0
    %rep %1
        %assign %%px ((2*%%x+1)*240)/%1
        ; distance into a corner of the rounded square
        %assign %%dx 0
        %if %%px < 110
            %assign %%dx 110-%%px
        %elif %%px > 370
            %assign %%dx %%px-370
        %endif
        %assign %%dy 0
        %if %%py < 110
            %assign %%dy 110-%%py
        %elif %%py > 370
            %assign %%dy %%py-370
        %endif
        %if %%dx*%%dx + %%dy*%%dy > 104*104
            dd 0
        %else
            %assign %%c 0
            %if %%py < 385
                %if %%px > 95 && %%px < 155 && %%py > 285
                    %assign %%c 0xFFBFE6FF
                %elif %%px > 175 && %%px < 235 && %%py > 195
                    %assign %%c 0xFFBFE6FF
                %elif %%px > 255 && %%px < 315 && %%py > 245
                    %assign %%c 0xFFBFE6FF
                %elif %%px > 335 && %%px < 395 && %%py > 100
                    %assign %%c 0xFFFFFFFF
                %endif
            %endif
            %if %%c == 0        ; vertical gradient 1E88D8 -> 0B4A86
                %assign %%r 0x1E - (%%py*(0x1E-0x0B))/480
                %assign %%g 0x88 - (%%py*(0x88-0x4A))/480
                %assign %%b 0xD8 - (%%py*(0xD8-0x86))/480
                %assign %%c 0xFF000000 + (%%r<<16) + (%%g<<8) + %%b
            %endif
            dd %%c
        %endif
        %assign %%x %%x+1
    %endrep
    %assign %%y %%y-1
%endrep
    times ((%1+31)/32)*4*%1 db 0 ; and-mask, unused with an alpha channel
%endmacro

align 4, db 0
d_icon16: icon_image 16
d_icon16_end:
align 4, db 0
d_icon32: icon_image 32
d_icon32_end:
align 4, db 0
d_icon48: icon_image 48
d_icon48_end:

align 4, db 0
d_group:
    dw 0, 1, 3
    db 16, 16, 0, 0
    dw 1, 32
    dd d_icon16_end-d_icon16
    dw 1
    db 32, 32, 0, 0
    dw 1, 32
    dd d_icon32_end-d_icon32
    dw 2
    db 48, 48, 0, 0
    dw 1, 32
    dd d_icon48_end-d_icon48
    dw 3
d_group_end:

; ------------------------------------------------------------- version ----

%macro ver_string 2
    align 4, db 0
%%start:
    dw %%end-%%start, (%%end-%%value)/2, 1
    dw __utf16__(%1), 0
    align 4, db 0
%%value:
    dw __utf16__(%2), 0
%%end:
%endmacro

align 4, db 0
d_version:
    dw d_version_end-d_version, 52, 0
    dw __utf16__("VS_VERSION_INFO"), 0
    align 4, db 0
    dd 0xFEEF04BD, 0x00010000, 0x00010000, 0, 0x00010000, 0, 0x3F, 0, 0x00040004, 1, 0, 0, 0
    align 4, db 0
v_strings:
    dw v_strings_end-v_strings, 0, 1
    dw __utf16__("StringFileInfo"), 0
    align 4, db 0
v_table:
    dw v_strings_end-v_table, 0, 1
    dw __utf16__("040904B0"), 0
    ver_string "FileDescription", "Task Manager (assembly)"
    ver_string "FileVersion", "1.0.0.0"
    ver_string "InternalName", "taskmgr-asm"
    ver_string "OriginalFilename", "taskmgr.exe"
    ver_string "ProductName", "Task Manager in x64 assembly"
    ver_string "ProductVersion", "1.0.0.0"
v_strings_end:
    align 4, db 0
v_vars:
    dw d_version_end-v_vars, 0, 1
    dw __utf16__("VarFileInfo"), 0
    align 4, db 0
v_trans:
    dw d_version_end-v_trans, 4, 0
    dw __utf16__("Translation"), 0
    align 4, db 0
    dw 0x0409, 1200
d_version_end:

; ------------------------------------------------------------ manifest ----

align 4, db 0
d_manifest:
    db '<?xml version="1.0" encoding="UTF-8" standalone="yes"?>', 10
    db '<assembly xmlns="urn:schemas-microsoft-com:asm.v1" manifestVersion="1.0">', 10
    db '<assemblyIdentity type="win32" name="TaskManager.Assembly" version="1.0.0.0" processorArchitecture="amd64"/>', 10
    db '<dependency><dependentAssembly><assemblyIdentity type="win32" name="Microsoft.Windows.Common-Controls" version="6.0.0.0" processorArchitecture="amd64" publicKeyToken="6595b64144ccf1df" language="*"/></dependentAssembly></dependency>', 10
    db '<trustInfo xmlns="urn:schemas-microsoft-com:asm.v3"><security><requestedPrivileges><requestedExecutionLevel level="asInvoker" uiAccess="false"/></requestedPrivileges></security></trustInfo>', 10
    db '<compatibility xmlns="urn:schemas-microsoft-com:compatibility.v1"><application><supportedOS Id="{8e0f7a12-bfb3-4fe8-b9a5-48fd50a15a9a}"/></application></compatibility>', 10
    db '<application xmlns="urn:schemas-microsoft-com:asm.v3"><windowsSettings><dpiAwareness xmlns="http://schemas.microsoft.com/SMI/2016/WindowsSettings">PerMonitorV2</dpiAwareness></windowsSettings></application>', 10
    db '</assembly>', 10
d_manifest_end:
