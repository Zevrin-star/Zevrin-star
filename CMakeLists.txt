cmake_minimum_required(VERSION 3.16)
project(RockBoxLauncher CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ---------------- 主程序（GUI） ----------------
add_executable(RockBox WIN32
    src/ui.cpp
    src/core.cpp
    src/net.cpp
    src/auth.cpp
    src/jsonmini.cpp
    src/mc_install.cpp
    src/mc_launch.cpp
    src/mod_loader.cpp
    src/modrinth.cpp
    src/zipfix.cpp
    src/instance_pack.cpp
    src/updater.cpp
    src/i18n.cpp
    res/app.rc
)

target_include_directories(RockBox PRIVATE src)

# 全部是 Windows 自带系统库，没有第三方依赖
# crypt32 + advapi32：账号模块的 MD5 / SHA256 / 随机数
target_link_libraries(RockBox PRIVATE
    comctl32 winhttp comdlg32 shell32 ole32 user32 gdi32 advapi32 crypt32
)

# ---------------- 账号模块自测（控制台） ----------------
add_executable(auth_selftest
    tests/auth_selftest.cpp
    src/auth.cpp
    src/core.cpp
    src/net.cpp
    src/jsonmini.cpp
)

add_executable(net_selftest
    tests/net_selftest.cpp
    src/net.cpp
    src/core.cpp
)
add_executable(launch_selftest
    tests/launch_selftest.cpp
    src/auth.cpp
    src/core.cpp
    src/net.cpp
    src/jsonmini.cpp
    src/mc_install.cpp
    src/mc_launch.cpp
    src/mod_loader.cpp
    src/zipfix.cpp
)
target_include_directories(auth_selftest PRIVATE src)
target_link_libraries(auth_selftest PRIVATE
    winhttp advapi32 crypt32 user32 gdi32 shell32 ole32
)

target_include_directories(net_selftest PRIVATE src)
target_include_directories(launch_selftest PRIVATE src)
target_link_libraries(net_selftest PRIVATE
    winhttp advapi32 crypt32 user32 gdi32 shell32 ole32
)
target_link_libraries(launch_selftest PRIVATE
    winhttp advapi32 crypt32 user32 gdi32 shell32 ole32
)

if(MINGW)
    # 交叉编译 / MinGW-w64：宽字符入口 + 完全静态链接（单文件便携的关键）
    target_compile_options(RockBox PRIVATE
        -municode -Wall -Wextra -Wno-unused-parameter
        -finput-charset=UTF-8 -fexec-charset=UTF-8 -O2)
    target_link_options(RockBox PRIVATE
        -municode -mwindows -static -static-libgcc -static-libstdc++ -s)

    target_compile_options(auth_selftest PRIVATE
        -Wall -Wextra -Wno-unused-parameter -finput-charset=UTF-8 -fexec-charset=UTF-8 -O2)
    target_link_options(auth_selftest PRIVATE
        -static -static-libgcc -static-libstdc++)

    target_compile_options(launch_selftest PRIVATE
        -Wall -Wextra -Wno-unused-parameter -finput-charset=UTF-8 -fexec-charset=UTF-8 -O2)
    target_compile_options(net_selftest PRIVATE
        -Wall -Wextra -Wno-unused-parameter -finput-charset=UTF-8 -fexec-charset=UTF-8 -O2)
    target_link_options(net_selftest PRIVATE
        -static -static-libgcc -static-libstdc++)
    target_link_options(launch_selftest PRIVATE
        -static -static-libgcc -static-libstdc++)
endif()

if(MSVC)
    target_compile_options(RockBox PRIVATE /utf-8 /W3 /O2)
    set_target_properties(RockBox PROPERTIES
        LINK_FLAGS "/SUBSYSTEM:WINDOWS /ENTRY:wWinMainCRTStartup")
    target_compile_options(auth_selftest PRIVATE /utf-8 /W3 /O2)
endif()
