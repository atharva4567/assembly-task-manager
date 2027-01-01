@echo off
rem  Builds taskmgr.exe with NASM and GNU ld (both part of a MinGW-w64 install).
rem  No compiler and no C runtime are involved.
setlocal
cd /d "%~dp0"

where nasm >nul 2>nul || (echo nasm.exe was not found on the PATH. & exit /b 1)
where ld   >nul 2>nul || (echo ld.exe was not found on the PATH. Install MinGW-w64. & exit /b 1)

rem  import libraries live next to the linker
for /f "delims=" %%i in ('where ld') do if not defined MINGW set "MINGW=%%~dpi.."
set "LIBDIR=%MINGW%\x86_64-w64-mingw32\lib"
if not exist "%LIBDIR%\libkernel32.a" set "LIBDIR=%MINGW%\lib"

if not exist build mkdir build

echo Assembling...
nasm -f win64 -O2 -I src/ -o build\taskmgr.obj src\taskmgr.asm || exit /b 1

echo Linking...
ld -s -subsystem windows -e start --dynamicbase --high-entropy-va --nxcompat ^
   -L "%LIBDIR%" -o taskmgr.exe build\taskmgr.obj ^
   -lkernel32 -luser32 -lgdi32 -lcomctl32 -lcomdlg32 -lshell32 -lshlwapi -ladvapi32 ^
   -lole32 -lntdll -luxtheme -ldwmapi -lgdiplus -liphlpapi -lwtsapi32 -lversion || exit /b 1

for %%i in (taskmgr.exe) do echo Built %%~fi (%%~zi bytes)
