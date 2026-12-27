@echo off
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars32.bat" >nul
cd /d "%~dp0"
set O=..\build\release
set OUT=..\build\dinput8.dll
set DEF=
set EXTRA=
if "%1"=="test" (
  set O=..\build\test
  set OUT=..\build\test\dinput8.dll
  set DEF=/DDFJP_TEST
  set EXTRA=testio.c
)
if not exist %O% mkdir %O%
rc /nologo %DEF% /fo %O%\dfjp.res dfjp.rc || exit /b 1
cl /nologo /O2 /MT /W3 /utf-8 /LD /D_CRT_SECURE_NO_WARNINGS %DEF% /Fo%O%\ proxy.c main.c files.c font.c movie.c %EXTRA% %O%\dfjp.res /Fe%OUT% /link /DEF:dinput8.def kernel32.lib user32.lib gdi32.lib || exit /b 1
