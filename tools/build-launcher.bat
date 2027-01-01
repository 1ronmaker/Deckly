@echo off
rem Builds Deckly.exe (tray launcher for the PC server). Needs nothing but Windows itself.
cd /d "%~dp0.."
set "CSC=%WINDIR%\Microsoft.NET\Framework64\v4.0.30319\csc.exe"
if not exist "%CSC%" set "CSC=%WINDIR%\Microsoft.NET\Framework\v4.0.30319\csc.exe"
set "ICO="
if exist "tools\deckly.ico" set "ICO=/win32icon:tools\deckly.ico"
"%CSC%" /nologo /target:winexe /optimize+ /codepage:65001 %ICO% /resource:icon.jpg,logo /out:Deckly.exe /r:System.Windows.Forms.dll /r:System.Drawing.dll /r:System.Management.dll tools\DecklyLauncher.cs
if errorlevel 1 (echo Build failed. & pause & exit /b 1)
echo Built Deckly.exe
