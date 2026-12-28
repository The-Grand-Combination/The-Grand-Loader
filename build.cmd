@echo off
setlocal
rem Builds the drop-in layout into build\, runs the unit tests and, for x86-release, writes the two release zips into
rem out\release\, both ready to extract into the game folder. From any shell.
rem   the-grand-loader-<version>.zip             the loader, Performance Patch and Script Extender
rem   the-grand-loader-other-mods-<version>.zip  the mods that need them: Direct Immigration, Treaty System
rem Usage: build.cmd [version] [x86-release|x86-debug]
rem   version   what the zip names and the log lines say, e.g. 3.2.0 or 3.2.0b; "dev" when not given
set PRESET=x86-release
set VERSION=dev
for %%a in (%*) do (
    if /i "%%~a"=="x86-release" (set PRESET=x86-release) else if /i "%%~a"=="x86-debug" (set PRESET=x86-debug) else set VERSION=%%~a
)

for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -property installationPath`) do set VSDIR=%%i
if not defined VSDIR (
    echo Visual Studio Build Tools not found.
    exit /b 1
)

call "%VSDIR%\VC\Auxiliary\Build\vcvarsall.bat" x86 >nul || exit /b 1
cd /d "%~dp0"
cmake --preset %PRESET% -D "TGL_RELEASE_VERSION=%VERSION%" || exit /b 1
cmake --build --preset %PRESET% || exit /b 1
ctest --test-dir out\%PRESET% --output-on-failure || exit /b 1
if /i not "%PRESET%"=="x86-release" exit /b 0
if exist out\release\the-grand-loader-*.zip del /q out\release\the-grand-loader-*.zip
cpack --preset %PRESET% -D "CPACK_COMPONENTS_ALL=loader;other_mods" || exit /b 1
