@echo off
setlocal
rem Run from "x86 Native Tools Command Prompt for VS".
rem Builds 32-bit main.exe with the course GLUT bundled in third_party\glut.
cd /d "%~dp0"
set GLUT_ROOT=%~dp0third_party\glut

cl /nologo /EHsc /utf-8 /D_CRT_SECURE_NO_WARNINGS /DNOMINMAX /DGLUT_DISABLE_ATEXIT_HACK ^
   /I"%GLUT_ROOT%\INCLUDE" main.cpp glut_extra_win32.cpp ^
   /Fe:main.exe /link /LIBPATH:"%GLUT_ROOT%\LIB" opengl32.lib glu32.lib glut32.lib
if errorlevel 1 (
  echo [build failed]
  exit /b 1
)
copy /Y "%GLUT_ROOT%\DLL\GLUT32.DLL" . >nul
if not exist assets (
  echo [warn] assets folder not found next to main.exe
)
echo [build ok] main.exe
