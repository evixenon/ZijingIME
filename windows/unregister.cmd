@echo off
"%SystemRoot%\System32\regsvr32.exe" /u "%~dp0build\ZijingIME.dll"
exit /b %errorlevel%
