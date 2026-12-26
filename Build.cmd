@echo off
setlocal
cd /d "%~dp0"
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
set "BUILDER="
if not exist "%VSWHERE%" goto missing
for /f "usebackq tokens=*" %%a in (`call "%VSWHERE%" -latest -products * -requires Microsoft.Component.MSBuild Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -find MSBuild\**\Bin\MSBuild.exe`) do if not defined BUILDER set "BUILDER=%%a"
if not defined BUILDER goto missing
"%BUILDER%" RPDF.sln /m /p:Configuration=Release /p:Platform=x64 /verbosity:minimal
if errorlevel 1 goto failed
echo Built bin\Release\RPDF.exe
if /i not "%~1"=="--batch" pause
exit /b 0
:missing
echo MSBuild not found. Install Visual Studio 2022 and Desktop development with C++.
:failed
if /i not "%~1"=="--batch" pause
exit /b 1
