@echo off
rem Deep Current: build (Release) and run.
rem Needs Visual Studio 2022 (or Build Tools) with "Desktop development with C++".
setlocal
cd /d "%~dp0"

set "CMAKE_EXE="
where cmake >nul 2>nul && set "CMAKE_EXE=cmake"
if not defined CMAKE_EXE (
  for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -property installationPath`) do (
    if exist "%%i\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" set "CMAKE_EXE=%%i\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
  )
)
if not defined CMAKE_EXE (
  echo Could not find CMake. Install Visual Studio 2022 with "Desktop development with C++".
  pause
  exit /b 1
)

if not exist build\CMakeCache.txt (
  "%CMAKE_EXE%" -S . -B build -G "Visual Studio 17 2022" -A x64 || goto :fail
)
"%CMAKE_EXE%" --build build --config Release --parallel || goto :fail

if /i "%1"=="norun" exit /b 0
start "" "build\Release\DeepCurrent.exe"
exit /b 0

:fail
echo Build failed.
pause
exit /b 1
