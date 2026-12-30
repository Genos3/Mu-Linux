@echo off
setlocal
rem Clean and rebuild the pc-basic branch.
call "%~dp0build.cmd" clean
exit /b %errorlevel%
