@echo off
setlocal enabledelayedexpansion
set /a s=0
set params=
:process
	if "%1" == "" goto endprocess
	if "%1" == "-s" set /a s=s+2
	if "%1" == "-o" set /a s=s+1
	if "%1" == "-2" cd v2
	if "%1" == "-h" goto help
	if "%1" == "-p" (
		set params=%params% %2
		shift
		)
	shift
	goto process
:endprocess
if %s% == 0 goto nonsecone
if %s% == 1 goto nonsecpers
if %s% == 2 goto secone
if %s% == 3 goto secpers
goto end
:nonsecpers
rem Opens new window for each:
rem start "" tfqueryd.exe %params%
rem start "" bm25queryd.exe %params%
rem To not open a new window:
start "" /B tfqueryd.exe %params%
start "" /B bm25queryd.exe %params%
goto end
:nonsecone
rem Opens new window for each:
rem start "" tfqueryd.exe -n %params%
rem start "" bm25queryd.exe -n %params%
rem To not open a new window:
start "" /B tfqueryd.exe -n %params%
start "" /B bm25queryd.exe -n %params%
goto end
:secpers
rem Opens new window for each:
rem start "" tfqueryds.exe %params%
rem start "" bm25queryds.exe %params%
rem To not open a new window:
start "" /B tfqueryds.exe %params%
start "" /B bm25queryds.exe %params%
goto end
:secone
rem Opens new window for each:
rem start "" tfqueryds.exe -n %params%
rem start "" bm25queryds.exe -n %params%
rem To not open a new window:
start "" /B tfqueryds.exe -n %params%
start "" /B bm25queryds.exe -n %params%
goto end
:help
echo Usage: startd [-o] [-s] [-2] [-p {parameters}]* [-h]
echo               -o - One persistent socket per session
echo               -s - Secure sockets
echo               -2 - Use proximity version (v2)
echo               -p - Add {parameter} to the query daemon commandline
echo                    (if more than 1 parameter then use another -p)
echo               -h - Help
:end
