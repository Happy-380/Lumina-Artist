@echo off
REM Convenience build script for Lumina-Artist (MSVC + Ninja).
REM Usage: scripts\build_lumina.bat [build_dir] [target...]
REM The executables are written to Lumina-Artist-Bin\ at the repository root.
setlocal
set "SCRIPT_DIR=%~dp0"
set "VCVARS=D:\VS2026\VC\Auxiliary\Build\vcvars64.bat"
call "%VCVARS%" >nul || (echo [build] failed to initialize MSVC environment & exit /b 1)

set "BUILD_DIR=%~1"
if "%BUILD_DIR%"=="" set "BUILD_DIR=build-lumina"
shift

set "TARGETS="
:collect
if "%1"=="" goto collected
set "TARGETS=%TARGETS% %1"
shift
goto collect
:collected

cd /d "%SCRIPT_DIR%.."
cmake -S . -B "%BUILD_DIR%" -G Ninja -DCMAKE_BUILD_TYPE=Release -DSD_BUILD_EXAMPLES=ON -DSD_BUILD_TRAINING=ON -DSD_BUILD_DESKTOP=ON
if errorlevel 1 exit /b 1

if "%TARGETS%"=="" (
    cmake --build "%BUILD_DIR%" -j 6
) else (
    cmake --build "%BUILD_DIR%" --target%TARGETS% -j 6
)
if errorlevel 1 exit /b 1
echo [build] done. Executables are in Lumina-Artist-Bin\ (build dir: %BUILD_DIR%)
endlocal
