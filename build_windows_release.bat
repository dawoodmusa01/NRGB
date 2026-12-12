@echo off
setlocal EnableExtensions
cd /d "%~dp0"

echo ========================================
echo NRGB Windows x64 Release Builder
echo ========================================

where cmake >nul 2>nul || (echo ERROR: CMake 3.20+ not found.& exit /b 1)
where cl >nul 2>nul || (echo ERROR: Run this from VS 2022 x64 Native Tools Command Prompt.& echo Install Visual Studio 2022 Desktop development with C++.& exit /b 1)

if not defined CMAKE_PREFIX_PATH (
  for /d %%Q in (C:\Qt\6.*\msvc2022_64) do if exist "%%Q\lib\cmake\Qt6\Qt6Config.cmake" set "CMAKE_PREFIX_PATH=%%Q"
)
if not defined CMAKE_PREFIX_PATH (
  echo ERROR: Qt 6 MSVC 2022 x64 not found.
  echo Install Qt 6 Widgets for MSVC 2022 x64, then set CMAKE_PREFIX_PATH.
  exit /b 1
)

if not exist build-win64 mkdir build-win64
cmake -S . -B build-win64 -G "NMake Makefiles" -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="%CMAKE_PREFIX_PATH%" || exit /b 1
cmake --build build-win64 --parallel || exit /b 1
ctest --test-dir build-win64 --output-on-failure || exit /b 1

if not exist release\NRGB mkdir release\NRGB
copy /Y build-win64\NRGB.exe release\NRGB\NRGB.exe >nul || (echo ERROR: NRGB.exe was not produced.& exit /b 1)

set "WINDEPLOYQT="
for /f "delims=" %%W in ('where windeployqt 2^>nul') do set "WINDEPLOYQT=%%W"
if not defined WINDEPLOYQT if exist "%CMAKE_PREFIX_PATH%\bin\windeployqt.exe" set "WINDEPLOYQT=%CMAKE_PREFIX_PATH%\bin\windeployqt.exe"
if not defined WINDEPLOYQT (echo ERROR: windeployqt.exe not found.& exit /b 1)
"%WINDEPLOYQT%" --release --compiler-runtime release\NRGB\NRGB.exe || exit /b 1

copy /Y LICENSE release\NRGB\LICENSE.txt >nul 2>nul
copy /Y VERSION release\NRGB\VERSION.txt >nul 2>nul

echo.
echo SUCCESS: Portable Windows build is in:
echo %CD%\release\NRGB\NRGB.exe
echo Keep the Qt DLLs and plugins beside the EXE; do not copy only NRGB.exe.
exit /b 0
