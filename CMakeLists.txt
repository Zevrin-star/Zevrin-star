cmake_minimum_required(VERSION 3.16)
project(RockBoxLauncher CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

# 版本号：可用 -DROCKBOX_VERSION=x.y.z 覆盖，默认跟 tag 对齐
if(NOT DEFINED ROCKBOX_VERSION)
    set(ROCKBOX_VERSION "0.7.0")
endif()

# ------------------------------------------------------------------
# 平台中立的业务模块（文件系统 / 配置 / 账号 / 安装 / 启动 / 模组 / 语言）
# 这些模块只调 PAL（pal.h），不直接碰 Win32 / POSIX。
set(BUSINESS_SOURCES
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
)

if(WIN32)
    # Windows：旧 Win32 GDI 界面 + WinHTTP 网络层
    set(PLATFORM_SOURCES
        src/net_win32.cpp
        src/pal_win32.cpp
        src/ui.cpp
        res/app.rc
    )
    set(NET_PLATFORM_SOURCES src/net_win32.cpp src/pal_win32.cpp)
    set(PLATFORM_LIBS
        comctl32 winhttp comdlg32 shell32 ole32 user32 gdi32 advapi32 crypt32
    )
    set(SELFTEST_LIBS
        winhttp advapi32 crypt32 user32 gdi32 shell32 ole32
    )
else()
    # Linux / 桌面：Qt 6 Widgets 界面 + libcurl 网络层 + POSIX PAL
    find_package(Qt6 COMPONENTS Widgets REQUIRED)
    find_package(OpenSSL REQUIRED)
    find_package(CURL)
    set(PLATFORM_SOURCES
        src/net_posix.cpp
        src/pal_posix.cpp
        src/qt_main.cpp
        src/main_window.cpp
    )
    set(NET_PLATFORM_SOURCES src/net_posix.cpp src/pal_posix.cpp)

    if(TARGET CURL::libcurl)
        set(CURL_LIB CURL::libcurl)
    else()
        set(CURL_LIB curl)
    endif()

    if(APPLE)
        # macOS：Qt 6 Widgets + 系统 libcurl + Homebrew OpenSSL，打包成 .app
        set(PLATFORM_LIBS Qt6::Widgets OpenSSL::Crypto ${CURL_LIB})
        set(SELFTEST_LIBS OpenSSL::Crypto ${CURL_LIB})

        # .app 图标：构建期由 PNG 生成 icns（sips + iconutil，只在 macOS 上有）
        set(ROCKBOX_ICNS "${CMAKE_BINARY_DIR}/RockBox.icns")
        add_custom_command(
            OUTPUT "${ROCKBOX_ICNS}"
            COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/tools/make_icns.sh"
                    "${CMAKE_CURRENT_SOURCE_DIR}/res/rockbox-1024.png" "${ROCKBOX_ICNS}"
            DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/res/rockbox-1024.png"
                    "${CMAKE_CURRENT_SOURCE_DIR}/tools/make_icns.sh"
            COMMENT "生成 macOS 应用图标 RockBox.icns"
            VERBATIM)
        list(APPEND PLATFORM_SOURCES "${ROCKBOX_ICNS}")
        set_source_files_properties("${ROCKBOX_ICNS}" PROPERTIES
            MACOSX_PACKAGE_LOCATION "Resources")
    else()
        # Linux：Qt 6 Widgets + libcurl + POSIX 线程
        set(PLATFORM_LIBS Qt6::Widgets OpenSSL::Crypto ${CURL_LIB} pthread dl)
        set(SELFTEST_LIBS OpenSSL::Crypto ${CURL_LIB} pthread dl)
    endif()
endif()

add_executable(RockBox ${BUSINESS_SOURCES} ${PLATFORM_SOURCES})
target_include_directories(RockBox PRIVATE src)
target_link_libraries(RockBox PRIVATE ${PLATFORM_LIBS})

# ------------------------------------------------------------------
# 控制台自测（账号 / 网络 / 安装启动），不参与 GUI 打包
add_executable(auth_selftest
    tests/auth_selftest.cpp
    src/auth.cpp src/core.cpp src/net.cpp src/jsonmini.cpp
    ${NET_PLATFORM_SOURCES})
target_include_directories(auth_selftest PRIVATE src)
target_link_libraries(auth_selftest PRIVATE ${SELFTEST_LIBS})

add_executable(net_selftest
    tests/net_selftest.cpp
    src/net.cpp src/core.cpp
    ${NET_PLATFORM_SOURCES})
target_include_directories(net_selftest PRIVATE src)
target_link_libraries(net_selftest PRIVATE ${SELFTEST_LIBS})

add_executable(launch_selftest
    tests/launch_selftest.cpp
    src/auth.cpp src/core.cpp src/net.cpp src/jsonmini.cpp
    src/mc_install.cpp src/mc_launch.cpp src/mod_loader.cpp
    src/modrinth.cpp src/zipfix.cpp src/instance_pack.cpp
    src/updater.cpp src/i18n.cpp
    ${NET_PLATFORM_SOURCES})
target_include_directories(launch_selftest PRIVATE src)
target_link_libraries(launch_selftest PRIVATE ${SELFTEST_LIBS})

# ------------------------------------------------------------------
# 编译选项
if(MINGW)
    target_compile_options(RockBox PRIVATE
        -municode -Wall -Wextra -Wno-unused-parameter
        -finput-charset=UTF-8 -fexec-charset=UTF-8 -O2)
    target_link_options(RockBox PRIVATE
        -municode -mwindows -static -static-libgcc -static-libstdc++ -s)
endif()

if(MSVC)
    target_compile_options(RockBox PRIVATE /utf-8 /W3 /O2)
    set_target_properties(RockBox PROPERTIES
        LINK_FLAGS "/SUBSYSTEM:WINDOWS /ENTRY:wWinMainCRTStartup")
endif()

if(APPLE)
    target_compile_options(RockBox PRIVATE
        -Wall -Wextra -Wno-unused-parameter -finput-charset=UTF-8 -fexec-charset=UTF-8 -O2)

    # macOS：打成 RockBox.app（Info.plist + icns + 版本号），由 tools/package_macos.sh 再封 dmg
    set_target_properties(RockBox PROPERTIES
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_BUNDLE_NAME "RockBox Launcher"
        MACOSX_BUNDLE_GUI_IDENTIFIER "io.github.zevrinstar.rockbox"
        MACOSX_BUNDLE_BUNDLE_VERSION "${ROCKBOX_VERSION}"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${ROCKBOX_VERSION}"
        MACOSX_BUNDLE_ICON_FILE "RockBox.icns"
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/res/Info.plist.in")

    install(TARGETS RockBox BUNDLE DESTINATION . RUNTIME DESTINATION bin)
elseif(NOT WIN32)
    target_compile_options(RockBox PRIVATE
        -Wall -Wextra -Wno-unused-parameter -finput-charset=UTF-8 -fexec-charset=UTF-8 -O2)

    # 安装到系统：二进制 + 桌面条目 + 图标（与 tools/package_linux.sh 的 deb 目录树一致）
    install(TARGETS RockBox RUNTIME DESTINATION bin)
    install(FILES res/rockbox.desktop DESTINATION share/applications)
    install(FILES res/rockbox-1024.png
        RENAME rockbox.png
        DESTINATION share/icons/hicolor/1024x1024/applications)
endif()
