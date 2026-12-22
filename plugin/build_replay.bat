@echo off
rem Builds the test tool, and the OBS plugin when "plugin" is given.
call "C:\Program Files\Microsoft Visual Studio\18\Professional\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d "%~dp0"
set INC=/I deps\ort\build\native\include /I deps\obs\obs-studio-33.0.3\libobs /I deps\obs\obs-studio-33.0.3\frontend\api /I deps\simde /I deps\gen
set OPT=/nologo /O2 /EHsc /std:c++17 /MD /W3 /wd4996 /utf-8 /fp:fast /arch:AVX2 /DUNICODE /D_UNICODE
if not exist obj2 mkdir obj2
if "%1"=="plugin" (
  cl %OPT% %INC% /LD src\plugin.cpp src\engine.cpp src\text.cpp /Foobj\ /Fe:bin\pinball-vision.dll /link deps\obs.lib deps\obs-frontend-api.lib user32.lib
) else (
  cl %OPT% %INC% src\replay.cpp src\engine.cpp src\text.cpp /Foobj2\ /Fe:run3\replay.exe /link user32.lib
  cl %OPT% %INC% src\readdump.cpp src\engine.cpp src\text.cpp /Foobj2\ /Fe:run3\readdump.exe /link user32.lib
)
