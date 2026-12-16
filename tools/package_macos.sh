#!/usr/bin/env bash
# ============================================================================
# RockBox Launcher —— macOS 打包脚本
# 产物：dist/RockBox_<版本>_macos-<arch>.dmg（内含自签名的 RockBox.app）
#
# 用法（必须在 macOS 上）：
#   brew install qt openssl@3
#   ROCKBOX_VERSION=0.7.0 ./tools/package_macos.sh
#
# 说明：
#   - Qt 运行时与插件由 macdeployqt 拷进 app 包，体积大但开箱即用；
#   - 没有 Apple 开发者证书，因此做 ad-hoc 签名（Apple Silicon 上必须签名才能跑）；
#   - 只做了本机架构的包（arm64 / x86_64），不做 universal2。
# ============================================================================
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
cd "$ROOT_DIR"

if [[ "$(uname -s)" != "Darwin" ]]; then
    echo "!! 本脚本只能在 macOS 上执行（需要 macdeployqt / hdiutil / codesign）" >&2
    exit 1
fi

VERSION="${ROCKBOX_VERSION:-0.7.0}"
case "$(uname -m)" in
    arm64)  ARCH="arm64" ;;
    x86_64) ARCH="x86_64" ;;
    *)      ARCH="$(uname -m)" ;;
esac

BUILD_DIR="build-release"
DIST_DIR="dist"
APP="$BUILD_DIR/RockBox.app"
DMG="$DIST_DIR/RockBox_${VERSION}_macos-${ARCH}.dmg"

echo "==> 版本 $VERSION  架构 $ARCH"

# ---- 1. 依赖位置（Homebrew 的 Qt / OpenSSL 都是 keg-only，需要显式给出）----
QT_PREFIX="${QT_PREFIX:-$(brew --prefix qt 2>/dev/null || true)}"
OPENSSL_PREFIX="${OPENSSL_PREFIX:-$(brew --prefix openssl@3 2>/dev/null || true)}"
MACDEPLOYQT="${MACDEPLOYQT:-$QT_PREFIX/bin/macdeployqt}"

if [[ -z "$QT_PREFIX" || ! -x "$MACDEPLOYQT" ]]; then
    echo "!! 找不到 macdeployqt，请先 brew install qt" >&2
    exit 1
fi

PREFIX_PATH="$QT_PREFIX"
[[ -n "$OPENSSL_PREFIX" ]] && PREFIX_PATH="$PREFIX_PATH;$OPENSSL_PREFIX"

# ---- 2. Release 构建 ----
echo "==> 配置 Release 构建到 $BUILD_DIR"
cmake -S . -B "$BUILD_DIR" \
      -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0 \
      -DROCKBOX_VERSION="$VERSION" \
      -DCMAKE_PREFIX_PATH="$PREFIX_PATH"
cmake --build "$BUILD_DIR" -j"$(sysctl -n hw.ncpu)"

if [[ ! -d "$APP" ]]; then
    echo "!! 未找到 $APP" >&2
    exit 1
fi

# ---- 3. 把 Qt 运行时 / 插件 / 翻译拷进 app ----
echo "==> macdeployqt 打包 Qt 运行时"
"$MACDEPLOYQT" "$APP" -always-overwrite -verbose=1

# ---- 4. ad-hoc 签名（改了包内容后必须重签，否则 arm64 上直接拒绝启动）----
echo "==> ad-hoc 签名"
codesign --force --deep --sign - "$APP"
codesign --verify --verbose=2 "$APP"

# ---- 5. 封 dmg ----
echo "==> 生成 $DMG"
rm -rf "$DIST_DIR/dmg-root"
mkdir -p "$DIST_DIR/dmg-root" "$DIST_DIR"
cp -R "$APP" "$DIST_DIR/dmg-root/"
ln -s /Applications "$DIST_DIR/dmg-root/Applications"

rm -f "$DMG"
hdiutil create -volname "RockBox Launcher $VERSION" \
               -srcfolder "$DIST_DIR/dmg-root" \
               -ov -format UDZO "$DMG" >/dev/null

echo
echo "✔ 完成：$ROOT_DIR/$DMG"
echo "  首次打开：右键 RockBox.app →「打开」，或执行"
echo "  xattr -dr com.apple.quarantine /Applications/RockBox.app"
echo "  数据目录：~/Library/Application Support/RockBox"
