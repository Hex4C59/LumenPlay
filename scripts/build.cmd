@echo off
setlocal

if not defined QT_ROOT set "QT_ROOT=D:\Dev\SDKs\Qt\6.8.3\msvc2022_64"
if not defined VCVARS64 set "VCVARS64=D:\APP\code\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat"
if /i not "%VSCMD_ARG_TGT_ARCH%"=="x64" (
    call "%VCVARS64%" || exit /b 1
)
set "PATH=%QT_ROOT%\bin;%PATH%"

if not exist "%~dp0..\build\" mkdir "%~dp0..\build" || exit /b 1
pushd "%~dp0..\build" || exit /b 1
qmake ..\playerdemo.pro && nmake /nologo release && windeployqt --no-translations --no-compiler-runtime ..\bin\playerdemo.exe
set "result=%errorlevel%"
popd
exit /b %result%
