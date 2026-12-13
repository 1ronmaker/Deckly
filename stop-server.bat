@echo off
title Stop Deckly server
echo Stopping the server...
powershell -NoProfile -Command "$n = 0; Get-CimInstance Win32_Process | Where-Object { ($_.Name -match '^pythonw?\.exe$' -and $_.CommandLine -like '*server.py*') -or ($_.Name -eq 'cmd.exe' -and $_.CommandLine -like '*start-server*') } | ForEach-Object { Stop-Process -Id $_.ProcessId -Force; $n++ }; if ($n) { 'Server stopped. The Switch is disconnected.' } else { 'No running server found.' }"
timeout /t 3 >nul
