@echo off
setlocal
chcp 65001 >nul
cd /d "%~dp0.."

rem MSYS2 ucrt64 工具链（若已设置 MSYS2_ROOT 则自动加入 PATH）
if defined MSYS2_ROOT set "PATH=%MSYS2_ROOT%\ucrt64\bin;%PATH%"

where cmake >nul 2>nul || (echo [EDS] 未找到 cmake。请安装 MSYS2 并在其终端执行：pacman -S mingw-w64-ucrt-x86_64-toolchain mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja & exit /b 1)
where ninja >nul 2>nul || (echo [EDS] 未找到 ninja。请安装 MSYS2 并执行：pacman -S mingw-w64-ucrt-x86_64-ninja & exit /b 1)

cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
if errorlevel 1 exit /b 1
cmake --build build
if errorlevel 1 exit /b 1
build\eds_tests.exe
if errorlevel 1 exit /b 1
echo [EDS] 构建与单元测试完成。运行 start.bat 启动本地服务。
endlocal
