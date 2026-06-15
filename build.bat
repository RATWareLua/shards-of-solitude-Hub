@echo off
setlocal
set "ROOT_DIR=%~dp0"
if "%ROOT_DIR:~-1%"=="\" set "ROOT_DIR=%ROOT_DIR:~0,-1%"
set "CONFIG=%~1"
if not defined CONFIG set "CONFIG=Release"

echo [sos_internal] Config=%CONFIG%

cmake -S "%ROOT_DIR%" -B "%ROOT_DIR%\build" -A x64
if errorlevel 1 exit /b %errorlevel%

cmake --build "%ROOT_DIR%\build" --config %CONFIG%
if errorlevel 1 exit /b %errorlevel%

echo [sos_gl] Output: %ROOT_DIR%\build\%CONFIG%\sos_gl.dll
endlocal
exit /b 0
