@echo off
rem Step 1: your copy of the game in, the game file out. Drag the game folder onto this file.
rem   1-make-game-file.bat "C:\path\CUSA01623" ["C:\path\update folder, if it is apart"]
setlocal
cd /d "%~dp0"
for %%i in ("%~dp0..\..") do set "SRC=%%~fi"
docker info >nul 2>&1 || (echo. & echo Docker Desktop is not running. Open it, wait until it says "Engine running", and try again. & goto fail)
if not exist out mkdir out
set "GAME=%~1"
if "%GAME%"=="" set /p "GAME=Drag your game folder (the one with eboot.bin) here and press Enter: "
set GAME=%GAME:"=%
if not exist "%GAME%\eboot.bin" (echo There is no eboot.bin in "%GAME%". & goto fail)
set "UPD="
set "PATCH=%~2"
if "%PATCH%"=="" if exist "%GAME%-patch\eboot.bin" set "PATCH=%GAME%-patch"
if not "%PATCH%"=="" set UPD=-v "%PATCH%:/update:ro"
if not "%PATCH%"=="" echo Update folder: %PATCH%
echo Getting the tools ready. The first time downloads them, which can take a while.
docker build -t gowiiinx2-game "%SRC%\switch2\game_file" || goto fail
docker run --rm -e JOBS=%JOBS% -v gowiiinx2-game:/port -v "%SRC%:/src:ro" -v "%cd%\out:/result" -v "%GAME%:/game:ro" %UPD% gowiiinx2-game bash /src/switch2/kit/run.sh build || goto fail
echo.
echo Next: drag the same game folder onto 2-send-to-switch.bat.
echo.
pause
exit /b 0
:fail
echo.
echo It stopped before the end. Copy the last lines of this window into an issue on GitHub.
pause
exit /b 1
