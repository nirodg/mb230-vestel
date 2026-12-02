#!/usr/bin/env bash
# make_ap0_replace.sh — build the "same-name" ap0 image where OUR wrapper is
# com.nvt.idtv/aurora.elf, fully replacing the stock app (T6 end goal).
#
# This only builds a LOCAL image + an armed .scr. Nothing here touches the TV;
# the actual flash write happens when you boot the TV holding OK with the
# staged stick (see stage1/REPLACE_AURORA.md).
#
#   make_ap0_replace.sh --base ap0_patched_v321.squashfs --wrapper aurora.elf [--out DIR]
#
# `--base` is the ap0 image to modify: use the CURRENT jailbroken image
# (ap0_patched_v321.squashfs, which already has the shim + debug.ini chain),
# NOT the raw factory image. The factory image is the RESTORE reference.
#
# NOTE (space): the ap0 volume is at ~607-LEB capacity, so the 28.7 MB stock
# app and a second binary do NOT both fit. This tool REPLACES the stock app
# (drops it), which is correct for T6 where our own liveness (NDAL WDT) has
# already replaced the stock aurora. The wrapper's crash-guard fallback then
# has no stock to fall back to -> recovery is USB-only (see REPLACE_AURORA.md).
#
# Requires: unsquashfs, mksquashfs (squashfs-tools), python3 (for crc32).
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"

BASE= WRAPPER= OUT=
while [ $# -gt 0 ]; do case "$1" in
  --base) BASE="$2"; shift 2;;
  --wrapper) WRAPPER="$2"; shift 2;;
  --out) OUT="$2"; shift 2;;
  *) echo "unknown arg: $1" >&2; exit 2;;
esac; done

[ -n "$BASE" ] && [ -f "$BASE" ] || { echo "need --base <ap0 image to modify>" >&2; exit 2; }
[ -n "$WRAPPER" ] && [ -f "$WRAPPER" ] || { echo "need --wrapper <aurora.elf wrapper binary>" >&2; exit 2; }
OUT="${OUT:-$HERE}"
command -v unsquashfs >/dev/null || { echo "need unsquashfs" >&2; exit 1; }
command -v mksquashfs  >/dev/null || { echo "need mksquashfs"  >&2; exit 1; }
command -v python3     >/dev/null || { echo "need python3"     >&2; exit 1; }

# The stock image carries a `security.capability` xattr on aurora.elf, but
# the jailbroken launch chain runs apps as ROOT (enableMultiuser=n), so file
# capabilities are irrelevant here and we drop xattrs (`-no-xattrs`) so the
# rebuild works unprivileged. If you ever need to preserve them, run as root.
# ap0 volume capacity: 607 LEBs @ 253952 B (the exact factory image size)
CAP=$((607 * 253952))     # 154,148,864 = 0x9302000

work="$(mktemp -d)"; trap 'rm -rf "$work"' EXIT
echo "[*] extracting base ap0 ..."
unsquashfs -no-xattrs -d "$work/root" "$BASE" >/dev/null

SRC="$work/root/com.nvt.idtv/aurora.elf"
[ -f "$SRC" ] || { echo "[!] com.nvt.idtv/aurora.elf not found in base image" >&2; exit 2; }

echo "[*] installing our wrapper as com.nvt.idtv/aurora.elf (replacing stock)"
cp -f "$WRAPPER" "$work/root/com.nvt.idtv/aurora.elf"

echo "[*] mksquashfs (gzip, 256 KiB blocks, all-root — matches the factory)"
IMG="$OUT/ap0_replace.squashfs"
mksquashfs "$work/root" "$IMG" \
    -comp gzip -b 262144 -all-root -noappend -no-exports >/dev/null

SIZE=$(stat -c %s "$IMG")
echo "[*] built $IMG ($SIZE bytes)"
if [ "$SIZE" -gt "$CAP" ]; then
    echo "[!] image $SIZE > volume capacity $CAP — will NOT fit. Aborting." >&2
    exit 2
fi
SIZE_HEX=$(printf '0x%x' "$SIZE")
CRC=$(python3 -c "import zlib,sys; print('%08x' % (zlib.crc32(open('$IMG','rb').read()) & 0xffffffff))")
echo "[*] size=$SIZE_HEX  crc32=$CRC"

echo "[*] generating armed write script $OUT/ap0_write_replace.scr"
sed -e "s/__IMG_NAME__/ap0_replace.squashfs/" \
    -e "s/__IMG_SIZE_HEX__/$SIZE_HEX/" \
    -e "s/__IMG_CRC__/$CRC/" \
    "$HERE/ap0_write_replace.scr.TEMPLATE" > "$OUT/ap0_write_replace.scr"

echo ""
echo "[done] Deploy (boot TV HOLDING OK with the stick):"
echo "  cp $IMG $OUT/ap0_write_replace.scr   <STICK>/"
echo "  mv <STICK>/ap0_write_replace.scr <STICK>/kylo_usb_update.scr"
echo "  (also copy ap0_factory.squashfs to the stick for rollback)"
echo "Rollback: boot holding OK with ap0_restore.scr as kylo_usb_update.scr"
