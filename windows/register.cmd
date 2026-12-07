@echo off
if not exist "%~dp0build\ZijingIME.dll" (
    echo Build not found. Run windows/build.sh first.
    exit /b 1
)
if not exist "%~dp0..\data\flypy.tsv" (
    echo Missing data\flypy.tsv. See README.md.
    exit /b 1
)
"%SystemRoot%\System32\regsvr32.exe" "%~dp0build\ZijingIME.dll"
exit /b %errorlevel%
