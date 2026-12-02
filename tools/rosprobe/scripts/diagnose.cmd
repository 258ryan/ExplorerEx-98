@echo off
rem Records for 45 seconds what the shell is doing, and saves win98-report.txt on
rem the desktop. Run it as administrator to catch very short-lived programs.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0diagnose.ps1" %*
pause
