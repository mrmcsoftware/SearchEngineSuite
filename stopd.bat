@echo off
set /a s=0
if "%1" == "-s" set /a s=s+2
if "%1" == "-h" goto help
if %s% == 0 goto nonsec
if %s% == 2 goto sec
goto end
:help
echo Usage: stopd [-s] [-h]
echo              -s - Secure sockets
echo              -h - Help
goto end
:nonsec
taskkill /IM tfqueryd.exe /F > NUL: 2>&1
taskkill /IM bm25queryd.exe /F > NUL: 2>&1
goto end
:sec
taskkill /IM tfqueryds.exe /F > NUL: 2>&1
taskkill /IM bm25queryds.exe /F > NUL: 2>&1
:end
