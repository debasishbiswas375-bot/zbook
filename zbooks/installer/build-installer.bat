@echo off
rem Builds ZBooks-Setup.exe on your own Windows PC.
rem Needs: Visual Studio 2022 (C++), Qt 6 (MSVC 64-bit), vcpkg, Inno Setup 6.
rem Run from the project folder in "x64 Native Tools Command Prompt for VS 2022" after setting:
rem   set QT_DIR=C:\Qt\6.7.2\msvc2019_64
rem   set VCPKG_ROOT=C:\vcpkg
if "%QT_DIR%"=="" (echo Set QT_DIR first, e.g. set QT_DIR=C:\Qt\6.7.2\msvc2019_64 & exit /b 1)
if "%VCPKG_ROOT%"=="" (echo Set VCPKG_ROOT first, e.g. set VCPKG_ROOT=C:\vcpkg & exit /b 1)

if not exist "%VCPKG_ROOT%\installed\x64-windows\bin" "%VCPKG_ROOT%\vcpkg.exe" install sqlcipher:x64-windows
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DCMAKE_TOOLCHAIN_FILE=%VCPKG_ROOT%/scripts/buildsystems/vcpkg.cmake -DCMAKE_PREFIX_PATH=%QT_DIR% || exit /b 1
cmake --build build --config Release || exit /b 1

if exist dist\ZBooks rmdir /s /q dist\ZBooks
mkdir dist\ZBooks
copy build\Release\zbooks.exe dist\ZBooks\ >nul
"%QT_DIR%\bin\windeployqt.exe" --release --no-translations --compiler-runtime dist\ZBooks\zbooks.exe || exit /b 1
copy "%VCPKG_ROOT%\installed\x64-windows\bin\*.dll" dist\ZBooks\ >nul

if exist "C:\Program Files (x86)\Inno Setup 6\ISCC.exe" (
  "C:\Program Files (x86)\Inno Setup 6\ISCC.exe" installer\zbooks.iss && echo. && echo Done: dist\ZBooks-Setup.exe
) else (
  echo Inno Setup 6 not found. Install it from jrsoftware.org for the single-file installer.
  echo The folder dist\ZBooks already runs on its own: dist\ZBooks\zbooks.exe
)
