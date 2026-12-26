@echo off
setlocal
rem Builds and copies the drop-in layout into the game folder.
rem Usage: deploy.cmd [version] [x86-release|x86-debug]
rem The game folder comes from V2_GAME_DIR, which deploy.local.cmd (git-ignored) may set, e.g.:
rem     set "V2_GAME_DIR=C:\Program Files (x86)\Steam\steamapps\common\Victoria 2"

cd /d "%~dp0"
if exist "%~dp0deploy.local.cmd" call "%~dp0deploy.local.cmd"
if not defined V2_GAME_DIR (
    echo V2_GAME_DIR is not set. Create deploy.local.cmd next to this script or set the variable.
    exit /b 1
)
if not exist "%V2_GAME_DIR%\v2game.exe" (
    echo v2game.exe not found in "%V2_GAME_DIR%".
    exit /b 1
)

call "%~dp0build.cmd" %* || exit /b 1

echo.
echo Deploying to "%V2_GAME_DIR%"
rem Old layout (before the .mod descriptors): the ini files sat in mod\ itself. The loader ignores them now.
for %%f in (performance_patch script_extender) do (
    if exist "%V2_GAME_DIR%\mod\%%f.ini" del /q "%V2_GAME_DIR%\mod\%%f.ini"
    if exist "build\mod\%%f.ini" del /q "build\mod\%%f.ini"
)
xcopy /E /Y /I "build\*" "%V2_GAME_DIR%\" >nul || exit /b 1
echo Done.
