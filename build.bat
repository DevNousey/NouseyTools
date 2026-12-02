@echo off
cd /d "%~dp0"
cmake -S . -B build -A x64 || goto fail
cmake --build build --config Release || goto fail
echo.
echo Fertig: build\Release\NouseyTools.exe
pause
exit /b
:fail
echo Build fehlgeschlagen. Benoetigt: Visual Studio 2022 (Desktopentwicklung mit C++) und CMake.
pause
exit /b 1
