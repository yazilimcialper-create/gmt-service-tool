@echo off
rem GMT - LLVM-MinGW 17.0.6 + Qt 6.8.3 llvm-mingw_64 derlemesi
setlocal
set "PATH=C:\Qt\Tools\llvm-mingw1706_64\bin;C:\Qt\Tools\CMake_64\bin;C:\Qt\Tools\Ninja;%PATH%"
cd /d "%~dp0"
cmake -S . -B build-llvm -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_PREFIX_PATH=C:/Qt/6.8.3/llvm-mingw_64 || exit /b 1
cmake --build build-llvm || exit /b 1
C:\Qt\6.8.3\llvm-mingw_64\bin\windeployqt.exe --no-translations build-llvm\gmt.exe || exit /b 1
copy /y "C:\Qt\Tools\llvm-mingw1706_64\x86_64-w64-mingw32\bin\libc++.dll" "build-llvm\" >nul || exit /b 1
copy /y "C:\Qt\Tools\llvm-mingw1706_64\x86_64-w64-mingw32\bin\libunwind.dll" "build-llvm\" >nul || exit /b 1
echo LLVM-MINGW DERLEME TAMAM
