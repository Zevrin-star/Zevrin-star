#!/usr/bin/env bash
# 把一张 1024x1024 的 PNG 转成 macOS 用的 .icns（sips + iconutil，必须在 macOS 上跑）
# 用法：./tools/make_icns.sh res/rockbox-1024.png build/RockBox.icns
set -euo pipefail

SRC="${1:-res/rockbox-1024.png}"
OUT="${2:-RockBox.icns}"

if [[ "$(uname -s)" != "Darwin" ]]; then
    echo "!! .icns 只能在 macOS 上生成（需要 sips / iconutil）" >&2
    exit 1
fi
if [[ ! -f "$SRC" ]]; then
    echo "!! 找不到源图 $SRC" >&2
    exit 1
fi

WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

ICONSET="$WORK/RockBox.iconset"
mkdir -p "$ICONSET"

# iconutil 要求的固定尺寸组合
for spec in "16 icon_16x16" "32 icon_16x16@2x" "32 icon_32x32" "64 icon_32x32@2x" \
            "128 icon_128x128" "256 icon_128x128@2x" "256 icon_256x256" \
            "512 icon_256x256@2x" "512 icon_512x512" "1024 icon_512x512@2x"; do
    size="${spec%% *}"
    name="${spec##* }"
    sips -z "$size" "$size" "$SRC" --out "$ICONSET/$name.png" >/dev/null
done

mkdir -p "$(dirname "$OUT")"
iconutil -c icns "$ICONSET" -o "$OUT"
echo "==> 图标已生成：$OUT"
