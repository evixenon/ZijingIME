@echo off
setlocal
set "dll=%~dp0build\ZijingIME.dll"
set "table=%~dp0..\data\default.tsv"
set "result=1"

if not exist "%dll%" (
    echo Registration failed. The DLL was not found:
    echo "%dll%"
    goto failed
)
if not exist "%table%" (
    echo Registration failed. The code table was not found:
    echo "%table%"
    goto failed
)
start "" /wait "%SystemRoot%\System32\regsvr32.exe" "%dll%"
set "result=%errorlevel%"
if "%result%"=="0" exit /b 0

echo Registration failed. regsvr32 exit code: %result%
echo DLL: "%dll%"
echo Run this script from an administrator Command Prompt and check the Windows error dialog.

:failed
pause
exit /b %result%
