@echo off
rem After a crash: brings the logs to out\logs. OunceShell's FTP must be open on the console.
setlocal
cd /d "%~dp0"
for %%i in ("%~dp0..\..") do set "SRC=%%~fi"
docker info >nul 2>&1 || (echo. & echo Docker Desktop is not running. Open it, wait until it says "Engine running", and try again. & goto fail)
if not exist out mkdir out
set /p IP=<console-ip.txt
docker build -q -t gowiiinx2-game "%SRC%\switch2\game_file" >nul || goto fail
docker run --rm -e JOBS=%JOBS% -v gowiiinx2-game:/port -v "%SRC%:/src:ro" -v "%cd%\out:/result" gowiiinx2-game bash /src/switch2/kit/run.sh logs %IP% || goto fail
echo.
pause
exit /b 0
:fail
echo.
echo It stopped before the end. Copy the last lines of this window into an issue on GitHub.
pause
exit /b 1
