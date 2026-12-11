@echo off
rem GMT - MSVC 2022 + Qt 6.8.3 msvc2022_64 derlemesi
setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
set "PATH=C:\Qt\Tools\CMake_64\bin;C:\Qt\Tools\Ninja;%PATH%"
cd /d "%~dp0"
cmake -S . -B build-msvc -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=C:/Qt/6.8.3/msvc2022_64 || exit /b 1
cmake --build build-msvc || exit /b 1
C:\Qt\6.8.3\msvc2022_64\bin\windeployqt.exe --release --no-translations build-msvc\gmt.exe || exit /b 1
echo MSVC DERLEME TAMAM
