@echo off
setlocal
cd /d "%~dp0"
if defined VSCMD_VER goto compile
set "FINDER=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%FINDER%" exit /b 1
for /f "usebackq tokens=*" %%i in (`"%FINDER%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSROOT=%%i"
if not defined VSROOT exit /b 1
call "%VSROOT%\Common7\Tools\VsDevCmd.bat" -no_logo -arch=x64 -host_arch=x64
if errorlevel 1 exit /b 1
:compile
set "PSModulePath=%SystemRoot%\System32\WindowsPowerShell\v1.0\Modules;%ProgramFiles%\WindowsPowerShell\Modules;%PSModulePath%"
if not exist build mkdir build
powershell.exe -NoProfile -File tools\deps.ps1 || exit /b 1
set "WV=build\webview-1.0.3719.77\build\native"
set "FLAGS=/nologo /std:c++20 /utf-8 /EHsc /O2 /MT /W4 /permissive- /DUNICODE /D_UNICODE /DNOMINMAX /DWIN32_LEAN_AND_MEAN"
cl %FLAGS% tests\core.cpp /Fo:build\tests.obj /Fe:build\tests.exe || exit /b 1
build\tests.exe || exit /b 1
powershell.exe -NoProfile -File tools\icon.ps1 || exit /b 1
cl %FLAGS% /Ibuild src\broker.cpp /Fo:build\broker.obj /Fe:build\WslPulseService.exe /link advapi32.lib bcrypt.lib user32.lib ole32.lib powrprof.lib wtsapi32.lib iphlpapi.lib pdh.lib psapi.lib || exit /b 1
if not exist build\fixtures mkdir build\fixtures
cl %FLAGS% /Ibuild tests\broker.cpp /Fo:build\broker-test.obj /Fe:build\fixtures\WslPulse.exe /link advapi32.lib bcrypt.lib user32.lib ole32.lib powrprof.lib wtsapi32.lib iphlpapi.lib pdh.lib psapi.lib || exit /b 1
build\fixtures\WslPulse.exe || exit /b 1
rc /nologo /fo build\app.res src\app.rc || exit /b 1
set "FLAGS=%FLAGS% /bigobj /Ibuild /I%WV%\include"
set "LIBS=user32.lib gdi32.lib shell32.lib iphlpapi.lib advapi32.lib ntdll.lib ole32.lib uuid.lib gdiplus.lib %WV%\x64\WebView2LoaderStatic.lib shlwapi.lib pdh.lib dwmapi.lib comdlg32.lib"
cl %FLAGS% src\pulse.cpp build\app.res /Fo:build\pulse.obj /Fe:build\WslPulse.exe /link /SUBSYSTEM:WINDOWS %LIBS% || exit /b 1
cl %FLAGS% tests\widget.cpp build\app.res /Fo:build\widget.obj /Fe:build\widget.exe /link /SUBSYSTEM:CONSOLE %LIBS% || exit /b 1
build\widget.exe || exit /b 1
build\widget.exe --cache-smoke || exit /b 1
echo Built build\WslPulse.exe
if /I not "%~1"=="live" exit /b 0
cl %FLAGS% tests\live.cpp /Fo:build\live.obj /Fe:build\live.exe /link iphlpapi.lib ntdll.lib || exit /b 1
build\live.exe || exit /b 1
