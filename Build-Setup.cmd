@echo off
setlocal
cd /d "%~dp0"
set "COMPILER=%ProgramFiles(x86)%\Inno Setup 6\ISCC.exe"
if not exist "%COMPILER%" set "COMPILER=%LOCALAPPDATA%\Programs\Inno Setup 6\ISCC.exe"
if not exist "%COMPILER%" for %%i in (ISCC.exe) do set "COMPILER=%%~$PATH:i"
if not exist "%COMPILER%" (
    echo Install Inno Setup 6.3 or newer 6.x with the Russian language file.
    goto failed
)
call Build.cmd --batch
if errorlevel 1 goto failed
"%COMPILER%" Setup.iss
if errorlevel 1 goto failed
echo Built dist\RPDF-Setup-x64.exe
if /i not "%~1"=="--batch" pause
exit /b 0
:failed
if /i not "%~1"=="--batch" pause
exit /b 1
