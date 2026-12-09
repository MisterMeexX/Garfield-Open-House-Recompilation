@echo off
rem Konfiguriert, baut und testet das Projekt. Aufruf: tools\build.cmd [debug^|release]
setlocal
set "PRESET=%~1"
if "%PRESET%"=="" set "PRESET=debug"

set "VSWHERE_DIR=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer"
set "PATH=%VSWHERE_DIR%;%PATH%"
set "VSDIR="
for /f "usebackq delims=" %%i in (`vswhere.exe -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDIR=%%i"
if not defined VSDIR (
    echo Keine Visual-Studio-C++-Werkzeuge gefunden.
    exit /b 1
)
call "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1

pushd "%~dp0.."
cmake --preset %PRESET% && cmake --build --preset %PRESET% && ctest --preset %PRESET%
set "RESULT=%ERRORLEVEL%"
popd
exit /b %RESULT%
