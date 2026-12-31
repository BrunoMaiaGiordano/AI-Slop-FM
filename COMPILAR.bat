@echo off
setlocal
cd /d "%~dp0"
set "CC=gcc"
set "RC=windres"
where x86_64-w64-mingw32-gcc.exe >nul 2>&1 && set "CC=x86_64-w64-mingw32-gcc"
where x86_64-w64-mingw32-windres.exe >nul 2>&1 && set "RC=x86_64-w64-mingw32-windres"
where %CC%.exe >nul 2>&1 || goto missing
where %RC%.exe >nul 2>&1 || goto missing
%CC% -dumpmachine | findstr /i "x86_64-w64-mingw32" >nul || goto missing
echo Incorporando os icones Crystal...
%RC% -c 65001 app.rc -O coff -o AI_Slop_FM-res.o
if errorlevel 1 goto fail
echo Compilando AI Slop FM...
%CC% -std=c11 -Wall -Wextra -O2 -municode -mwindows -s AI_Slop_FM.c AI_Slop_FM-res.o -o AI_Slop_FM.exe -lcomctl32 -lshell32 -lshlwapi -lole32 -luuid -luxtheme -lgdi32 -luser32 -lcomdlg32 -lwindowscodecs -ldwmapi
if errorlevel 1 goto fail
del /q AI_Slop_FM-res.o
echo Pronto. Abra "%CD%\AI_Slop_FM.exe".
exit /b 0
:missing
echo Precisa do MinGW-w64 x64 com GCC e windres no PATH.
echo Consulte LEIA-ME.txt para configurar o CMD.
exit /b 2
:fail
echo Falha ao compilar. Feche AI_Slop_FM.exe e confira a mensagem acima.
exit /b 1
