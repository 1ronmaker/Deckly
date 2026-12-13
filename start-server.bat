@echo off
title Deckly server
cd /d "%~dp0server"

set "PY="
where py >nul 2>nul && set "PY=py -3"
if not defined PY (where python >nul 2>nul && set "PY=python")
if not defined PY (
  echo Python 3.10 or newer was not found.
  echo Install it from https://www.python.org/downloads/ and tick "Add python.exe to PATH".
  pause
  exit /b 1
)

if not exist ".deps_ok" (
  echo Installing requirements ^(first run only^)...
  %PY% -m pip install -r requirements.txt
  if errorlevel 1 (
    echo Installing the requirements failed. See the messages above.
    pause
    exit /b 1
  )
  echo ok> .deps_ok
)

%PY% server.py
echo.
echo The server stopped. Press any key to close this window.
pause >nul
