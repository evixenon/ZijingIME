@echo off
if not exist "%~dp0build\FlyCodeEditableAuto.dll" (
    echo Build not found. Run prototype/build.sh first.
    exit /b 1
)
if not exist "%~dp0flypy.tsv" (
    echo Missing flypy.tsv. See README.md.
    exit /b 1
)
"%SystemRoot%\System32\regsvr32.exe" "%~dp0build\FlyCodeEditableAuto.dll"
exit /b %errorlevel%
