@echo off
rem  Installs taskmgr.exe for the current user: a program folder, a Start menu
rem  entry and an entry under Settings, Apps.  Needs no administrator rights.
rem  Run it again after a rebuild to update.   install.bat /uninstall removes it.
setlocal
set "NAME=Assembly Task Manager"
set "DIR=%LOCALAPPDATA%\Programs\%NAME%"
set "LNK=%APPDATA%\Microsoft\Windows\Start Menu\Programs\%NAME%.lnk"
set "KEY=HKCU\Software\Microsoft\Windows\CurrentVersion\Uninstall\AssemblyTaskManager"
set "PS=%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe -NoProfile -Command"

rem  an installed copy that is running keeps its file locked: ask it to close
%PS% "Get-Process taskmgr -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq ($env:DIR + '\taskmgr.exe') } | ForEach-Object { [void]$_.CloseMainWindow(); if (-not $_.WaitForExit(5000)) { exit 2 } }; exit 0"
if errorlevel 2 (echo %NAME% is running. Close it, also from the notification area, and try again. & exit /b 1)
if /i "%~1"=="/uninstall" goto uninstall

if not exist "%~dp0taskmgr.exe" (echo taskmgr.exe was not found. Run build.bat first. & exit /b 1)
if not exist "%DIR%" mkdir "%DIR%" || exit /b 1
copy /y "%~dp0taskmgr.exe" "%DIR%\taskmgr.exe" >nul || exit /b 1
copy /y "%~f0" "%DIR%\uninstall.bat" >nul || exit /b 1
%PS% "$s = (New-Object -ComObject WScript.Shell).CreateShortcut($env:LNK); $s.TargetPath = $env:DIR + '\taskmgr.exe'; $s.WorkingDirectory = $env:DIR; $s.Description = 'Task Manager written in assembly'; $s.Save()" || exit /b 1
reg add "%KEY%" /f /v DisplayName /d "%NAME%" >nul || exit /b 1
reg add "%KEY%" /f /v DisplayIcon /d "%DIR%\taskmgr.exe" >nul
reg add "%KEY%" /f /v InstallLocation /d "%DIR%" >nul
reg add "%KEY%" /f /v UninstallString /d "\"%DIR%\uninstall.bat\" /uninstall" >nul
reg add "%KEY%" /f /v NoModify /t REG_DWORD /d 1 >nul
reg add "%KEY%" /f /v NoRepair /t REG_DWORD /d 1 >nul
echo Installed in %DIR%
exit /b 0

:uninstall
rem  removes only what was installed; saved preferences stay
if exist "%LNK%" del "%LNK%"
if exist "%DIR%\taskmgr.exe" del "%DIR%\taskmgr.exe"
reg delete "%KEY%" /f >nul 2>nul
echo %NAME% was removed.
cd /d "%TEMP%"
if exist "%DIR%\uninstall.bat" (goto) 2>nul & del "%DIR%\uninstall.bat" & rd "%DIR%"
