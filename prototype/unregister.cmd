@echo off
"%SystemRoot%\System32\regsvr32.exe" /u "%~dp0build\FlyCodeEditableAuto.dll"
exit /b %errorlevel%
