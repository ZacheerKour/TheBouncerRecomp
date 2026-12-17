@echo off
rem The Bouncer - Recompiled: one file to double-click.
rem First run: asks for your own USA SLUS-20069 disc (iso/zip/7z), builds the launcher
rem (Git Bash + Python 3 required) and opens it; it runs tools/build.sh and shows the progress.
rem Later runs: opens the launcher straight away. Drag a disc onto this file or
rem run "Play.cmd --rebuild [disc]" to rebuild.
setlocal EnableExtensions
set "ROOT=%~dp0"
if "%ROOT:~-1%"=="\" set "ROOT=%ROOT:~0,-1%"
set "RUNNER=%ROOT%\ps2-native-recomp\build\native-bouncer\ps2run.exe"
set "LAUNCHER=%ROOT%\TheBouncerRecomp.exe"
set "DISC="
set "REBUILD=0"

if /i "%~1"=="--rebuild" (
  set "REBUILD=1"
  if not "%~2"=="" set "DISC=%~2"
) else if not "%~1"=="" (
  set "DISC=%~1"
  set "REBUILD=1"
)

if "%REBUILD%"=="1" goto check_disc
if exist "%RUNNER%" if exist "%LAUNCHER%" (
  start "" "%LAUNCHER%"
  exit /b 0
)
goto pick_disc

:check_disc
if not "%DISC%"=="" goto build

:pick_disc
set "PICK="
for /f "usebackq delims=" %%I in (`powershell -NoProfile -Command "Add-Type -AssemblyName System.Windows.Forms; $f=New-Object System.Windows.Forms.OpenFileDialog; $f.Title='Choose your The Bouncer (USA) disc image'; $f.Filter='Disc images (*.iso;*.zip;*.7z)|*.iso;*.zip;*.7z|All files (*.*)|*.*'; if($f.ShowDialog() -eq 'OK'){Write-Output $f.FileName}"`) do set "PICK=%%I"
if not defined PICK (
  echo No disc selected. Nothing was changed.
  pause
  exit /b 2
)
set "DISC=%PICK%"

:build
for %%F in ("%DISC%") do set "DISC=%%~fF"
if not exist "%DISC%" (
  echo Disc image not found: %DISC%
  pause
  exit /b 2
)
set "BASH="
for %%B in ("%ProgramFiles%\Git\bin\bash.exe" "%ProgramFiles(x86)%\Git\bin\bash.exe" "%LOCALAPPDATA%\Programs\Git\bin\bash.exe") do (
  if exist "%%~B" set "BASH=%%~B"
)
if not defined BASH (
  for /f "delims=" %%B in ('where bash.exe 2^>nul') do if not defined BASH set "BASH=%%B"
)
if not defined BASH (
  echo Git Bash was not found. Install Git for Windows, then run Play.cmd again.
  pause
  exit /b 1
)
echo Getting the build tools and building the launcher. The launcher then builds
echo the game from your disc and shows how far it is.
echo Disc: %DISC%
"%BASH%" "%ROOT%\tools\build.sh" --launcher
if errorlevel 1 (
  echo.
  echo Build failed. Read the messages above, fix the problem, close the launcher
  echo if it is open, and run Play.cmd again.
  pause
  exit /b 1
)
if not exist "%LAUNCHER%" (
  echo Build finished but TheBouncerRecomp.exe was not created.
  pause
  exit /b 1
)
start "" "%LAUNCHER%" --setup "%DISC%"
exit /b 0
