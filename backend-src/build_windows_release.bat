@echo off
setlocal EnableExtensions
cd /d "%~dp0"

rem =====================================================================
rem N/RGB Windows x64 release builder
rem
rem   build_windows_release.bat              Release, Win32 standalone
rem   build_windows_release.bat Debug        Debug,   Win32 standalone
rem   build_windows_release.bat Release qt   Release + optional Qt UI
rem   build_windows_release.bat Debug qt     Debug   + optional Qt UI
rem
rem The shipped app is the standalone Win32 build (NRGB.exe +
rem NRGB-core.exe, no Qt, no third-party DLLs). Qt is OPTIONAL and is
rem staged separately in dist\windows-qt\ so it can never overwrite
rem the standalone build in dist\windows\.
rem
rem Outputs (always staged, even for Debug, so the installers and the
rem portable package reference real files):
rem   dist\windows\NRGB.exe        standalone app
rem   dist\windows\NRGB-core.exe   console core check
rem   dist\windows\data\ docs\ LICENSE VERSION CHANGELOG.md
rem   dist\portable\NRGB\          same files + README.txt (portable)
rem   dist\windows-qt\NRGB.exe     only with the "qt" argument, plus the
rem                                Qt DLLs/plugins from windeployqt
rem
rem Prerequisites: CMake 3.20+ and either Visual Studio 2022 (run from
rem the "x64 Native Tools Command Prompt for VS 2022") or MinGW-w64 g++
rem on PATH. Qt 6 Widgets (MSVC 2022 x64) is needed only for "qt".
rem =====================================================================

set "CONFIG=Release"
set "WITH_QT=OFF"
if /I "%~1"=="Debug"   set "CONFIG=Debug"
if /I "%~1"=="Release" set "CONFIG=Release"
if /I "%~1"=="qt"      set "WITH_QT=ON"
if /I "%~2"=="qt"      set "WITH_QT=ON"
if not "%~1"=="" if /I not "%~1"=="Debug" if /I not "%~1"=="Release" if /I not "%~1"=="qt" (
  echo ERROR: unknown argument "%~1". Use: build_windows_release.bat [Release^|Debug] [qt]
  exit /b 1
)

set /p NRGB_VERSION=<VERSION
echo ========================================
echo N/RGB %NRGB_VERSION% Windows x64 builder - %CONFIG%, Qt=%WITH_QT%
echo ========================================

where cmake >nul 2>nul || (echo ERROR: CMake 3.20+ not found on PATH.& exit /b 1)

rem ---- pick a generator: MSVC if cl is present, else MinGW-w64 --------
set "GENERATOR="
where cl >nul 2>nul && set "GENERATOR=NMake Makefiles"
if not defined GENERATOR where x86_64-w64-mingw32-g++ >nul 2>nul && set "GENERATOR=MinGW Makefiles"
if not defined GENERATOR where g++ >nul 2>nul && set "GENERATOR=MinGW Makefiles"
if not defined GENERATOR (
  echo ERROR: no C++ compiler found.
  echo Run this from the "x64 Native Tools Command Prompt for VS 2022",
  echo or put MinGW-w64 g++ on PATH. Qt is NOT required for the
  echo standalone Win32 build.
  exit /b 1
)
echo Generator: %GENERATOR%

rem ---- Qt is optional; only look for it when asked --------------------
if "%WITH_QT%"=="ON" if not "%GENERATOR%"=="NMake Makefiles" (
  echo ERROR: the optional Qt UI needs the MSVC Qt kit, so it must be
  echo built with Visual Studio. Run this from the "x64 Native Tools
  echo Command Prompt for VS 2022", or drop the "qt" argument - the
  echo standalone Win32 build needs no Qt.
  exit /b 1
)
if "%WITH_QT%"=="ON" (
  if not defined CMAKE_PREFIX_PATH (
    for /d %%Q in (C:\Qt\6.*\msvc2022_64) do if exist "%%Q\lib\cmake\Qt6\Qt6Config.cmake" set "CMAKE_PREFIX_PATH=%%Q"
  )
  if not defined CMAKE_PREFIX_PATH (
    echo ERROR: "qt" was requested but Qt 6 MSVC 2022 x64 was not found.
    echo Install Qt 6 Widgets for MSVC 2022 x64, or set CMAKE_PREFIX_PATH
    echo to its folder, e.g. set CMAKE_PREFIX_PATH=C:\Qt\6.8.0\msvc2022_64
    echo The standalone build needs no Qt: run without the "qt" argument.
    exit /b 1
  )
  echo Qt: %CMAKE_PREFIX_PATH%
)

rem ---- configure, build, test -----------------------------------------
if "%WITH_QT%"=="ON" (
  cmake -S . -B build-win64 -G "%GENERATOR%" -DCMAKE_BUILD_TYPE=%CONFIG% ^
        -DNRGB_ENABLE_QT_UI=ON -DCMAKE_PREFIX_PATH="%CMAKE_PREFIX_PATH%" || exit /b 1
) else (
  cmake -S . -B build-win64 -G "%GENERATOR%" -DCMAKE_BUILD_TYPE=%CONFIG% ^
        -DNRGB_ENABLE_QT_UI=OFF || exit /b 1
)
cmake --build build-win64 --parallel || exit /b 1
ctest --test-dir build-win64 -C %CONFIG% --output-on-failure || exit /b 1

rem ---- stage dist\windows (standalone Win32; what the installers use) -
set "WIN32_OUT=build-win64\win32\%CONFIG%"
if not exist "%WIN32_OUT%\NRGB.exe" (
  echo ERROR: %WIN32_OUT%\NRGB.exe was not produced.
  exit /b 1
)
if not exist "%WIN32_OUT%\NRGB-core.exe" (
  echo ERROR: %WIN32_OUT%\NRGB-core.exe was not produced.
  exit /b 1
)
call :stage "dist\windows" "%WIN32_OUT%" || exit /b 1

rem ---- stage dist\portable\NRGB (same standalone files + readme) ------
call :stage "dist\portable\NRGB" "%WIN32_OUT%" || exit /b 1
copy /Y portable\README.txt dist\portable\NRGB\README.txt >nul || exit /b 1

rem ---- optional Qt staging, kept apart from the standalone build ------
if "%WITH_QT%"=="ON" (
  set "QT_OUT=build-win64\qt\%CONFIG%"
  if not exist "%QT_OUT%\NRGB.exe" (
    echo ERROR: %QT_OUT%\NRGB.exe was not produced.
    exit /b 1
  )
  call :stage "dist\windows-qt" "%QT_OUT%" || exit /b 1
  rem The Qt folder gets only the Qt NRGB.exe; NRGB-core.exe belongs to
  rem the standalone package.
  del /Q dist\windows-qt\NRGB-core.exe >nul 2>nul
  set "WINDEPLOYQT="
  for /f "delims=" %%W in ('where windeployqt 2^>nul') do set "WINDEPLOYQT=%%W"
  if not defined WINDEPLOYQT if exist "%CMAKE_PREFIX_PATH%\bin\windeployqt.exe" set "WINDEPLOYQT=%CMAKE_PREFIX_PATH%\bin\windeployqt.exe"
  if not defined WINDEPLOYQT (echo ERROR: windeployqt.exe not found.& exit /b 1)
  if /I "%CONFIG%"=="Debug" (
    "%WINDEPLOYQT%" --debug --compiler-runtime dist\windows-qt\NRGB.exe || exit /b 1
  ) else (
    "%WINDEPLOYQT%" --release --compiler-runtime dist\windows-qt\NRGB.exe || exit /b 1
  )
)

echo.
if /I "%CONFIG%"=="Debug" echo WARNING: a DEBUG build was staged into dist\ - do not ship it. Re-run without "Debug" before building an installer.
echo SUCCESS: N/RGB %NRGB_VERSION% %CONFIG% staged:
echo   %CD%\dist\windows\NRGB.exe        (standalone, installer source)
echo   %CD%\dist\windows\NRGB-core.exe
echo   %CD%\dist\portable\NRGB\NRGB.exe  (portable, zip this folder)
if "%WITH_QT%"=="ON" echo   %CD%\dist\windows-qt\NRGB.exe     (optional Qt build + DLLs)
echo.
echo Next: build an installer from installer\NRGB.nsi or installer\NRGB.iss
echo (see installer\README.md), then scan it with Windows Defender before
echo giving it to anyone. Hardware colour control is not yet verified on
echo real hardware - see docs\KNOWN-LIMITATIONS.md.
exit /b 0

rem =====================================================================
rem :stage <dest-dir> <exe-dir>
rem Copies the two EXEs plus data\, docs\, LICENSE, VERSION and
rem CHANGELOG.md into <dest-dir>. User files already in <dest-dir>
rem (nrgb-settings.json, profiles, logs) are left untouched.
rem =====================================================================
:stage
set "DEST=%~1"
set "EXEDIR=%~2"
if not exist "%DEST%" mkdir "%DEST%" || exit /b 1
if not exist "%DEST%\data" mkdir "%DEST%\data" || exit /b 1
if not exist "%DEST%\docs" mkdir "%DEST%\docs" || exit /b 1
copy /Y "%EXEDIR%\NRGB.exe" "%DEST%\NRGB.exe" >nul || exit /b 1
if exist "%EXEDIR%\NRGB-core.exe" copy /Y "%EXEDIR%\NRGB-core.exe" "%DEST%\NRGB-core.exe" >nul || exit /b 1
copy /Y data\device-database.json "%DEST%\data\" >nul || exit /b 1
copy /Y data\research-catalog.json "%DEST%\data\" >nul || exit /b 1
copy /Y docs\USER-MANUAL.md "%DEST%\docs\" >nul || exit /b 1
copy /Y docs\KNOWN-LIMITATIONS.md "%DEST%\docs\" >nul || exit /b 1
copy /Y docs\BACKENDS-AND-SDK.md "%DEST%\docs\" >nul || exit /b 1
copy /Y docs\HARDWARE-MATRIX.md "%DEST%\docs\" >nul || exit /b 1
copy /Y "docs\RELEASE-NOTES-v%NRGB_VERSION%.md" "%DEST%\docs\" >nul || exit /b 1
copy /Y LICENSE "%DEST%\LICENSE" >nul || exit /b 1
copy /Y VERSION "%DEST%\VERSION" >nul || exit /b 1
copy /Y CHANGELOG.md "%DEST%\CHANGELOG.md" >nul || exit /b 1
exit /b 0
