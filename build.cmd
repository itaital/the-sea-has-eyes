@echo off
rem Wrapper so build.ps1 runs even where PowerShell script execution is disabled.
rem   build.cmd          build      build.cmd -Test     build + tests      build.cmd -Probe   build + tuning table
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0build.ps1" %*
exit /b %ERRORLEVEL%
