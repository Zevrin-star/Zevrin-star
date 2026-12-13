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
 支持原版与 Fabric 的 Minecraft 启动器（Linux 版，Qt6 Widgets 界面）。
 运行游戏时需自行安装 Java 21（启动器不打包 JRE）。
EOF

# ---- 4. 打包 ----
echo "==> 生成 $DIST_DIR/$DEB_NAME"
dpkg-deb --build --root-owner-group "$PKG_DIR" "$DIST_DIR/$DEB_NAME"

echo
echo "✔ 完成：$ROOT_DIR/$DIST_DIR/$DEB_NAME"
echo "  安装：sudo apt install ./$DIST_DIR/$DEB_NAME"
echo "  卸载：sudo apt remove rockbox-launcher"

# ============================================================================
# 可选：AppImage（便携单文件，把 Qt6 运行库一并打进去）
#
# 依赖：appimagetool、linuxdeploy（或 linuxdeployqt）。示例流程：
#   mkdir -p AppDir/usr/bin
#   cp build-release/RockBox AppDir/usr/bin/
#   linuxdeploy --appdir AppDir --desktop-file res/rockbox.desktop \
#               --icon-file res/rockbox-1024.png
#   appimagetool AppDir RockBox_${VERSION}_${ARCH}.AppImage
#
# 说明：AppImage 不依赖系统 Qt6，适合不装开发库的发行版；
# deb 体积更小、走系统库升级。两种产物二选一即可。
# ============================================================================
