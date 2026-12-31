@echo off
rem Halo 3 for the Switch, made on a Windows PC: double-click this file, or drop your .iso on it.
rem   --terminal [options]   without the page (--terminal --help lists the options)
setlocal
chcp 65001 >nul
title Halo 3 for Switch
set "HERE=%~dp0"
if not exist "%HERE%installer\app.py" (
  echo Extract the whole archive first: right-click, Extract All. Then start this file from the extracted folder.
  pause
  exit /b 1
)
set "PY="
call :try py -3
if not defined PY call :try python
if not defined PY for /d %%D in ("%LocalAppData%\Programs\Python\Python3*") do call :try "%%~D\python.exe"
if defined PY goto ready
echo Python is missing. Windows is about to install it, from python.org, with its own winget.
winget install --id Python.Python.3.12 --exact --source winget --scope user
call :try "%LocalAppData%\Programs\Python\Python312\python.exe"
if defined PY goto ready
echo.
echo Python could not be installed. Install it from https://www.python.org/downloads/ then start again.
pause
exit /b 1

:ready
if "%~1"=="--terminal" goto terminal
%PY% -I -X utf8 "%HERE%installer\app.py" %1
if errorlevel 1 pause
exit /b

:terminal
set "REST="
:next
shift
if "%~1"=="" goto run
set REST=%REST% %1
goto next
:run
%PY% -I -X utf8 "%HERE%installer\build.py" %REST%
exit /b

:try
%* -c "import sys; sys.exit(sys.version_info < (3, 9) or sys.maxsize < 2**32)" >nul 2>&1
if not errorlevel 1 set PY=%*
exit /b
