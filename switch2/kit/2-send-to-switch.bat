@echo off
rem Step 2: everything to the console over Wi-Fi. Run it again to go on after a cut.
rem   2-send-to-switch.bat "C:\path\CUSA01623" ["C:\path\update"]      the console's address is in console-ip.txt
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
if not exist "out\sd\switch\gow3\game.nro" (echo Run 1-make-game-file.bat first. & goto fail)
set /p IP=<console-ip.txt
echo Sending to %IP%. Open the FTP server of OunceShell and keep the console awake.
docker build -q -t gowiiinx2-game "%SRC%\switch2\game_file" >nul || goto fail
docker run --rm -e JOBS=%JOBS% -v gowiiinx2-game:/port -v "%SRC%:/src:ro" -v "%cd%\out:/result" -v "%GAME%:/game:ro" %UPD% gowiiinx2-game bash /src/switch2/kit/run.sh send %IP% || goto fail
echo.
echo On the console: close OunceShell, hold R while starting an installed game, and pick GowIIINx2.
echo.
pause
exit /b 0
:fail
echo.
echo It stopped before the end. Copy the last lines of this window into an issue on GitHub.
pause
exit /b 1
