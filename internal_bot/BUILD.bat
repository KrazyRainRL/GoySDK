@echo off
setlocal enabledelayedexpansion
echo =========================================
echo GoySDK Internal Bot - Build Script
echo =========================================

REM ---- Locate MSVC Automatically ----
for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do (
  set InstallDir=%%i
)
if exist "!InstallDir!\VC\Auxiliary\Build\vcvars64.bat" (
  call "!InstallDir!\VC\Auxiliary\Build\vcvars64.bat"
) else (
  echo [WARNING] Could not find vcvars64.bat
)

REM ---- Configuration ----
REM Set these paths before building:
REM   LIBTORCH_DIR = path to extracted libtorch-win-shared-with-deps CPU package
REM   VIGEM_DIR    = path to extracted ViGEmClient release

if not defined LIBTORCH_DIR (
    set LIBTORCH_DIR=C:\libtorch-cpu
)
if not defined VIGEM_DIR (
    set VIGEM_DIR=%CD%\deps\ViGEmClient
)

echo.
echo LibTorch: %LIBTORCH_DIR%
echo ViGEm:    %VIGEM_DIR%
echo.

REM ---- Build ----
if exist build rmdir /s /q build
mkdir build
cd build

cmake -G Ninja ^
    -DCMAKE_BUILD_TYPE=Release ^
    -DCMAKE_PREFIX_PATH="%LIBTORCH_DIR%" ^
    -DVIGEM_DIR="%VIGEM_DIR%" ^
    ..

if %ERRORLEVEL% neq 0 (
    echo [ERROR] CMake configure failed.
    pause
    exit /b %ERRORLEVEL%
)

cmake --build . --config Release
if %ERRORLEVEL% neq 0 (
    echo [ERROR] Build failed.
    pause
    exit /b %ERRORLEVEL%
)

echo.
echo =========================================
echo BUILD SUCCESSFUL
echo =========================================
echo Output: build\GoySDK.dll
echo.
echo Deployment:
echo   1. Copy build\GoySDK.dll to your injector directory
echo   2. Copy models\SHARED_HEAD.lt + POLICY.lt next to the DLL
echo   3. Copy torch DLLs (*.dll from build\) next to the DLL
echo   4. Copy ViGEmClient.dll next to the DLL
echo   5. Install ViGEmBus driver if not already installed
echo   6. Inject into RocketLeague.exe in a PRIVATE MATCH
echo   7. Press HOME to toggle bot on/off
echo =========================================
cd ..
pause
