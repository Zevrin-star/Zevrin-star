#!/usr/bin/env bash
# ============================================================================
# RockBox Launcher —— Linux 打包脚本
# 产物：
#   1) .deb（默认，依赖系统 Qt6 / libcurl / OpenSSL）
#   2) AppImage（可选，见脚本末尾说明；本机未装 appimagetool 时不会生成）
#
# 用法：
#   ./tools/package_linux.sh                 # 构建 Release 并打 .deb
#   ROCKBOX_VERSION=0.7.0 ./tools/package_linux.sh
# ============================================================================
set -euo pipefail

# ---- 定位仓库根 ----
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
cd "$ROOT_DIR"

# ---- 版本号：环境变量 > git 标签 > 兜底 ----
VERSION="${ROCKBOX_VERSION:-}"
if [[ -z "$VERSION" ]]; then
    if command -v git >/dev/null 2>&1 && git describe --tags --exact-match >/dev/null 2>&1; then
        VERSION="$(git describe --tags --exact-match)"
    else
        VERSION="0.7.0"
    fi
fi
ARCH="$(dpkg --print-architecture 2>/dev/null || echo amd64)"

BUILD_DIR="build-release"
DIST_DIR="dist"
PKG_DIR="$DIST_DIR/pkg"
DEB_NAME="RockBox_${VERSION}_${ARCH}.deb"

echo "==> 版本 $VERSION  架构 $ARCH"

# ---- 1. Release 构建 ----
echo "==> 配置 Release 构建到 $BUILD_DIR"
cmake -S . -B "$BUILD_DIR" -DCMAKE_BUILD_TYPE=Release >/dev/null
cmake --build "$BUILD_DIR" -j"$(nproc)"

if [[ ! -x "$BUILD_DIR/RockBox" ]]; then
    echo "!! 未找到可执行文件 $BUILD_DIR/RockBox" >&2
    exit 1
fi

# ---- 2. 组装 deb 目录树 ----
echo "==> 组装打包目录 $PKG_DIR"
rm -rf "$PKG_DIR"
mkdir -p "$PKG_DIR/usr/bin" \
         "$PKG_DIR/usr/share/applications" \
         "$PKG_DIR/usr/share/icons/hicolor/1024x1024/applications" \
         "$PKG_DIR/DEBIAN"

install -m 755 "$BUILD_DIR/RockBox" "$PKG_DIR/usr/bin/RockBox"
install -m 644 res/rockbox.desktop  "$PKG_DIR/usr/share/applications/rockbox.desktop"
install -m 644 res/rockbox-1024.png "$PKG_DIR/usr/share/icons/hicolor/1024x1024/applications/rockbox.png"

# ---- 3. DEBIAN/control ----
cat > "$PKG_DIR/DEBIAN/control" <<EOF
Package: rockbox-launcher
Version: ${VERSION}
Section: games
Priority: optional
Architecture: ${ARCH}
Depends: libqt6widgets6, libqt6gui6, libqt6core6, libqt6dbus6, libcurl4, libssl3
Maintainer: Zevrin-star <354517250+Zevrin-star@users.noreply.github.com>
Description: RockBox Launcher 岩匣启动器
 Minecraft 启动器（Linux 版，Qt6 Widgets 界面），支持原版与 Fabric / Forge / NeoForge / Quilt 加载器。
 运行游戏时需自行安装 Java 21（启动器不打包 JRE）。
EOF

# ---- 4. 打包 ----
echo "==> 生成 $DIST_DIR/$DEB_NAME"
dpkg-deb --build --root-owner-group "$PKG_DIR" "$DIST_DIR/$DEB_NAME"

echo
echo "✔ 完成：$ROOT_DIR/$DIST_DIR/$DEB_NAME"
echo "  安装：sudo apt install ./$DIST_DIR/$DEB_NAME"
echo "  卸载：sudo apt remove rockbox-launcher"

# ---- 5. 可选 AppImage（检测到 appimagetool 时额外产出便携单文件）----
collect_libs() {
    local bin="$1"
    ldd "$bin" 2>/dev/null | grep -oE '/[^ ]+\.so[^ ]*' | while read -r lib; do
        case "$lib" in
            */ld-linux-x86-64.so.2|*/libc.so.6|*/libm.so.6|*/libdl.so.2|*/libpthread.so.0|*/librt.so.1) continue ;;
            *) [ -f "$lib" ] && echo "$lib" ;;
        esac
    done
}

if command -v appimagetool >/dev/null 2>&1; then
    echo "==> 组装 AppImage 便携包"
    APPDIR="$DIST_DIR/AppDir"
    rm -rf "$APPDIR"
    mkdir -p "$APPDIR/usr/bin" "$APPDIR/usr/lib" "$APPDIR/usr/plugins/qt6"
    install -m 755 "$BUILD_DIR/RockBox" "$APPDIR/usr/bin/RockBox"
    install -m 644 res/rockbox.desktop  "$APPDIR/rockbox.desktop"
    install -m 644 res/rockbox-1024.png "$APPDIR/rockbox.png"

    # 探测 Qt6 插件目录（先按 Qt6Core 所在目录推导，再回退通用路径）
    QT6CORE="$(ldd "$BUILD_DIR/RockBox" | grep -m1 libQt6Core | awk '{print $3}')"
    QPLUGINS=""
    for cand in "$(dirname "$QT6CORE")/qt6/plugins" /usr/lib/x86_64-linux-gnu/qt6/plugins; do
        [ -d "$cand/platforms" ] && QPLUGINS="$cand" && break
    done

    APP_LIBS=()
    mapfile -t APP_LIBS < <(collect_libs "$BUILD_DIR/RockBox")
    if [[ -n "$QPLUGINS" ]]; then
        for sub in platforms imageformats networkinformation tls; do
            [ -d "$QPLUGINS/$sub" ] || continue
            mkdir -p "$APPDIR/usr/plugins/qt6/$sub"
            cp -n "$QPLUGINS/$sub"/*.so "$APPDIR/usr/plugins/qt6/$sub/" 2>/dev/null || true
            while read -r p; do
                mapfile -t more < <(collect_libs "$p")
                APP_LIBS+=("${more[@]}")
            done < <(find "$APPDIR/usr/plugins/qt6/$sub" -name '*.so')
        done
    fi

    # 去重后拷入依赖库（不打包 glibc / 动态加载器）
    printf '%s\n' "${APP_LIBS[@]}" | sort -u | while read -r lib; do
        [ -f "$lib" ] && cp -n "$lib" "$APPDIR/usr/lib/" 2>/dev/null || true
    done

    cat > "$APPDIR/AppRun" <<'EOF'
#!/bin/sh
HERE=$(dirname "$(readlink -f "$0")")
export APPDIR="$HERE"
export LD_LIBRARY_PATH="$HERE/usr/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export QT_PLUGIN_PATH="$HERE/usr/plugins/qt6"
export QT_QPA_PLATFORM_PLUGIN_PATH="$HERE/usr/plugins/qt6/platforms"
export XDG_DATA_DIRS="$HERE/usr/share${XDG_DATA_DIRS:+:$XDG_DATA_DIRS}"
exec "$HERE/usr/bin/RockBox" "$@"
EOF
    chmod +x "$APPDIR/AppRun"

    APPIMAGE_NAME="RockBox_${VERSION}_${ARCH}.AppImage"
    appimagetool -n "$APPDIR" "$DIST_DIR/$APPIMAGE_NAME"
    echo "✔ AppImage：$ROOT_DIR/$DIST_DIR/$APPIMAGE_NAME"
else
    echo "==> 未安装 appimagetool，跳过 AppImage（仅产出 deb）"
fi
