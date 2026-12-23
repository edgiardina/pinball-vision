@echo off
rem Builds the test tool, or the OBS plugin when "plugin" is given. Run setup.ps1 first.
setlocal
cd /d "%~dp0"
set "VSW=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq delims=" %%i in (`"%VSW%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS=%%i"
if not defined VS echo error: Visual Studio with the C++ tools is not installed& exit /b 1
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
set INC=/I deps\ort\build\native\include /I deps\obs\obs-studio-33.0.3\libobs /I deps\obs\obs-studio-33.0.3\frontend\api /I obs-exports
set OPT=/nologo /O2 /EHsc /std:c++17 /MD /W3 /wd4996 /utf-8 /fp:fast /arch:AVX2 /DUNICODE /D_UNICODE
if not defined PV_VERSION set PV_VERSION=0.0.0
set VER=/DPV_VERSION=\"%PV_VERSION%\"
rem Only for a test of the update button: PV_TEST_FEED is a local web address with a fake release
if defined PV_TEST_FEED set VER=%VER% /DPV_UPDATE_API=\"%PV_TEST_FEED%/latest.json\" /DPV_UPDATE_FILES=\"%PV_TEST_FEED%/\"
if not exist obj mkdir obj
if not exist bin mkdir bin
if "%1"=="plugin" (
  rem Import libraries made from OBS's list of functions, so the plugin links without building OBS
  lib /nologo /def:obs-exports\obs.def /name:obs.dll /machine:x64 /out:obj\obs.lib || exit /b 1
  lib /nologo /def:obs-exports\obs-frontend-api.def /name:obs-frontend-api.dll /machine:x64 /out:obj\obs-frontend-api.lib || exit /b 1
  cl %OPT% %VER% %INC% /LD src\plugin.cpp src\engine.cpp src\heat.cpp src\text.cpp src\cards.cpp src\update.cpp src\tape.cpp src\playback.cpp /Foobj\ /Fe:bin\pinball-vision.dll /link obj\obs.lib obj\obs-frontend-api.lib user32.lib gdiplus.lib ole32.lib oleaut32.lib winhttp.lib bcrypt.lib windowscodecs.lib shlwapi.lib gdi32.lib comdlg32.lib || exit /b 1
) else if "%1"=="tools" (
  rem Score replay and text dump, for work on the score reader
  cl %OPT% %INC% src\replay.cpp src\engine.cpp src\heat.cpp src\text.cpp src\cards.cpp /Foobj\ /Fe:bin\replay.exe /link user32.lib gdiplus.lib ole32.lib || exit /b 1
  cl %OPT% %INC% src\readdump.cpp src\engine.cpp src\heat.cpp src\text.cpp src\cards.cpp /Foobj\ /Fe:bin\readdump.exe /link user32.lib gdiplus.lib ole32.lib || exit /b 1
) else (
  cl %OPT% %INC% src\cli.cpp src\engine.cpp src\heat.cpp src\text.cpp src\cards.cpp /Foobj\ /Fe:bin\pinball_cli.exe /link user32.lib gdiplus.lib ole32.lib || exit /b 1
)
