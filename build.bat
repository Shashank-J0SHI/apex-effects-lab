@echo off
setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1
set PATH=C:\Qt\6.9.2\msvc2022_64\bin;%PATH%
cd /d "%~dp0"
qmake EffectsLab.pro || exit /b 1
nmake /nologo %* || exit /b 1
if not exist build\Qt6Widgets.dll windeployqt --release --no-translations build\EffectsLab.exe >nul || exit /b 1
echo Built build\EffectsLab.exe
