@echo off
rem Makes import libraries for the installed OBS, so the plugin links without building OBS.
call "C:\Program Files\Microsoft Visual Studio\18\Professional\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d "%~dp0deps"
for %%d in (obs obs-frontend-api) do (
  dumpbin /exports "C:\Program Files\obs-studio\bin\64bit\%%d.dll" > %%d.txt
  echo EXPORTS> %%d.def
  for /f "skip=19 tokens=1,4" %%a in (%%d.txt) do if not "%%b"=="" echo %%b>> %%d.def
  lib /nologo /def:%%d.def /machine:x64 /out:%%d.lib
)
