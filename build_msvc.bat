@echo off
REM RockBox Launcher —— Visual Studio 构建脚本
REM 用法：在「x64 Native Tools Command Prompt for VS 2022」里执行 build_msvc.bat
setlocal

if not exist build mkdir build
if not exist dist  mkdir dist

echo [1/3] 编译资源（manifest）
rc /nologo /fo build\app.res res\app.rc || goto :fail

echo [2/3] 编译并链接
cl /nologo /utf-8 /EHsc /O2 /W3 /MD ^
   /Isrc ^
   /Fo:build\ ^
   src\ui.cpp src\core.cpp src\net.cpp src\auth.cpp ^
   src\jsonmini.cpp src\mc_install.cpp src\mc_launch.cpp src\mod_loader.cpp ^
   /link /SUBSYSTEM:WINDOWS ^
   build\app.res ^
   user32.lib gdi32.lib comctl32.lib winhttp.lib comdlg32.lib shell32.lib ole32.lib advapi32.lib crypt32.lib ^
   /OUT:dist\RockBox.exe || goto :fail

echo [3/3] 完成
echo 产物：dist\RockBox.exe
exit /b 0

:fail
echo 构建失败，请检查上方错误信息
exit /b 1
