@echo off
rem Startet das Spiel. Beim ersten Mal wird es gebaut; fehlen die Spieldaten, fragt es nach dem
rem eigenen PS2-Disc-Image.
cd /d "%~dp0"
if not exist build\release\apps\game\garfield.exe call tools\build.cmd release
if not exist build\release\apps\game\garfield.exe (
    echo Build failed. See README.md for the requirements.
    pause
    exit /b 1
)
start "" build\release\apps\game\garfield.exe %*
