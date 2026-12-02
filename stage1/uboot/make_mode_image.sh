#!/usr/bin/env bash
# make_mode_image.sh — build a /conf UBIFS with opentv_mode injected, for the
# U-Boot "hold OK" set-mode channel (dual boot, "option b").
#
# The dual-boot supervisor reads /conf/opentv_mode ("stock" | "opentv"). To
# flip it WITHOUT a shell (i.e. via a USB stick), this tool rebuilds the whole
# apdat0 (/conf) UBIFS = current /conf + the chosen mode, and emits the armed
# kylo_usb_update.scr that writes it back via `ubi write` (same proven channel
# as conf_write.scr, Track-B).
#
#   make_mode_image.sh <apdat0_dump.bin> <stock|opentv> <out_dir>
#
# Requires: mtd-utils (mkfs.ubifs), ubi_reader (ubireader_extract_files).
# This DOES NOT touch the TV — it only builds images + an armed .scr locally.
# Deploy: copy <out_dir>/conf_<mode>.ubifs + <out_dir>/kylo_usb_update.scr to
# the FAT32 stick root, then boot the TV HOLDING OK.
set -euo pipefail

PEB=262144; LEB=253952; MINIO=4096; MAXLEB=31; COMPR=lzo

DUMP="${1:?apdat0 dump}"; MODE="${2:?stock|opentv}"; OUT="${3:?out_dir}"
case "$MODE" in stock|opentv) ;; *) echo "mode must be stock|opentv" >&2; exit 2;; esac

command -v mkfs.ubifs >/dev/null || { echo "need mtd-utils (mkfs.ubifs)" >&2; exit 1; }
command -v ubireader_extract_files >/dev/null || { echo "need ubi_reader" >&2; exit 1; }

mkdir -p "$OUT"
work="$(mktemp -d)"; trap 'rm -rf "$work"' EXIT

echo "[*] extracting current /conf from dump ..."
ubireader_extract_files -k -o "$work/x" "$DUMP" >/dev/null 2>&1 || true
root="$(find "$work/x" -type d -name apdat0 | head -1)"
[ -n "$root" ] || { echo "could not find apdat0 root in extraction" >&2; exit 1; }

echo "[*] injecting opentv_mode=$MODE -> /conf/opentv_mode"
printf '%s\n' "$MODE" > "$root/opentv_mode"

IMG="$OUT/conf_${MODE}.ubifs"
echo "[*] mkfs.ubifs (m=$MINIO e=$LEB c=$MAXLEB x=$COMPR) ..."
mkfs.ubifs -m "$MINIO" -e "$LEB" -c "$MAXLEB" -x "$COMPR" -r "$root" -o "$IMG"
SIZE=$(stat -c %s "$IMG")
SIZE_HEX=$(printf '0x%x' "$SIZE")
CRC=$(python3 -c "import zlib,sys; print('%08x' % (zlib.crc32(open('$IMG','rb').read()) & 0xffffffff))")
echo "[*] built $IMG ($SIZE bytes = $SIZE_HEX, crc32 $CRC)"

echo "[*] generating armed kylo_usb_update.scr"
sed -e "s/__IMG_NAME__/conf_${MODE}.ubifs/" \
    -e "s/__IMG_SIZE_HEX__/$SIZE_HEX/" \
    "$(dirname "$0")/conf_write.scr.TEMPLATE" > "$OUT/kylo_usb_update.scr"

echo ""
echo "[done] Deploy (boot TV HOLDING OK with the stick):"
echo "  cp $IMG $OUT/kylo_usb_update.scr   <STICK>/"
echo "  (this sets opentv_mode=$MODE on next normal boot)"
