@echo off
setlocal
cd /d "%~dp0"
call build.cmd || exit /b 1
call "%ProgramFiles%\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat" -arch=x64 >nul || exit /b 1
python tools\package.py || exit /b 1

