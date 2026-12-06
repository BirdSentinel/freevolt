@echo off
rem Builds freevolt.exe (Release). Usage: build-no-tests.cmd [-Architecture Win32^|x64]
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\build.ps1" %*
exit /b %errorlevel%
