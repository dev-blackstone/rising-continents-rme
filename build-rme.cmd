@echo off
rem Builds RME into C:\rme-build (outside OneDrive) and copies rme.exe with its DLLs into this folder,
rem next to data\, so rme.exe can be started from here directly.
rem Needs Visual Studio 2022 Build Tools (C++) and vcpkg in C:\vcpkg.
setlocal
set "RME_DIR=%~dp0"
set "BUILD_DIR=C:\rme-build"

call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" || exit /b 1
set VCPKG_ROOT=C:\vcpkg
set VCPKG_DISABLE_METRICS=1

rem CMP0091 and the runtime: RME's CMakeLists replaces the release flags (and with them /MD), which
rem would mix the static C runtime with vcpkg's DLLs. WIN32_EXECUTABLE: RME is a GUI program (WinMain).
cmake -S "%RME_DIR%." -B "%BUILD_DIR%" -G Ninja ^
  -DCMAKE_BUILD_TYPE=Release ^
  -DCMAKE_TOOLCHAIN_FILE=C:\vcpkg\scripts\buildsystems\vcpkg.cmake ^
  -DVCPKG_TARGET_TRIPLET=x64-windows ^
  -DCMAKE_POLICY_DEFAULT_CMP0091=NEW ^
  -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreadedDLL ^
  -DCMAKE_WIN32_EXECUTABLE=ON || exit /b 2
cmake --build "%BUILD_DIR%" --config Release || exit /b 3

rem Copy the program next to data\ (fails if an rme.exe started from here is still running).
copy /Y "%BUILD_DIR%\rme.exe" "%RME_DIR%rme.exe" >nul || (
  echo Could not replace %RME_DIR%rme.exe: close RME started from this folder and run the script again.
  exit /b 4
)
copy /Y "%BUILD_DIR%\*.dll" "%RME_DIR%" >nul || exit /b 4
echo BUILD OK: %RME_DIR%rme.exe
