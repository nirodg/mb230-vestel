#!/usr/bin/env bash
# build_recovery.sh — rebuild the OpenTV-aware recovery /conf image + armed .scr.
#
# The recovery image restores /conf to a working dual-boot state in one shot:
#   - opentv_payload patched to exec /conf/opentv_supervisor.sh (fallback aurora)
#   - opentv_supervisor.sh  = the dual-boot supervisor (stock|opentv)
#   - opentv_mode           = "opentv"
#   - the jailbreak shell   (telnetd + nc 2323)  [carried in conf_v312.ubifs]
#
# Built from usb_backup/fix/Inject/conf_v312.ubifs (the proven jailbreak /conf).
# Output: <OUT>/conf_opentv.ubifs + <OUT>/kylo_usb_update.scr (hold OK + USB).
#
#   build_recovery.sh [out_dir]   # default: /tmp/opencode
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO="$(cd "$HERE/../.." && pwd)"
OUT="${1:-/tmp/opencode}"
BASE="$REPO/usb_backup/fix/Inject/conf_v312.ubifs"
SUPERVISOR="$REPO/stage1/launcher/opentv_supervisor_dualboot.sh"

command -v ubireader_extract_files >/dev/null || { echo "need ubi_reader" >&2; exit 1; }
command -v mkfs.ubifs >/dev/null || { echo "need mtd-utils (mkfs.ubifs)" >&2; exit 1; }
[ -f "$BASE" ] || { echo "missing $BASE" >&2; exit 1; }
[ -f "$SUPERVISOR" ] || { echo "missing $SUPERVISOR" >&2; exit 1; }

mkdir -p "$OUT"
work="$(mktemp -d)"; trap 'rm -rf "$work"' EXIT

echo "[*] extracting conf_v312.ubifs ..."
ubireader_extract_files -k -o "$work/x" "$BASE" >/dev/null 2>&1
root="$work/x"
[ -f "$root/opentv_payload" ] || { echo "opentv_payload not found in extraction" >&2; exit 1; }

echo "[*] patching opentv_payload to exec the supervisor ..."
python3 - "$root/opentv_payload" <<'PY'
import sys
p = sys.argv[1]
s = open(p).read()
old = '''# hand off: become real idtv with stock env
if [ -x "$AURORA" ]; then
  echo "exec aurora (env restored)" >> "$L" 2>&1
  exec "$AURORA" "$@"
fi'''
new = '''# hand off: exec the OpenTV dual-boot supervisor, fall back to aurora
if [ -x /conf/opentv_supervisor.sh ]; then
  echo "exec supervisor (dual boot)" >> "$L" 2>&1
  exec /conf/opentv_supervisor.sh "$@"
fi
if [ -x "$AURORA" ]; then
  echo "exec aurora (env restored)" >> "$L" 2>&1
  exec "$AURORA" "$@"
fi'''
assert old in s, "anchor not found in opentv_payload"
open(p, 'w').write(s.replace(old, new))
print("  patched")
PY

echo "[*] adding supervisor + opentv_mode ..."
cp -f "$SUPERVISOR" "$root/opentv_supervisor.sh"
chmod 755 "$root/opentv_supervisor.sh"
printf 'opentv\n' > "$root/opentv_mode"

echo "[*] repacking /conf (mkfs.ubifs m=4096 e=253952 c=31 lzo) ..."
IMG="$OUT/conf_opentv.ubifs"
mkfs.ubifs -m 4096 -e 253952 -c 31 -x lzo -r "$root" -o "$IMG" >/dev/null 2>&1

SIZE=$(stat -c %s "$IMG")
SIZE_HEX=$(printf '0x%x' "$SIZE")
CRC=$(python3 -c "import zlib; print('%08x' % (zlib.crc32(open('$IMG','rb').read()) & 0xffffffff))")
echo "[*] built $IMG ($SIZE bytes = $SIZE_HEX, crc32 $CRC)"

echo "[*] generating armed kylo_usb_update.scr ..."
SCR="$OUT/kylo_usb_update.scr"
cat > "$SCR" <<EOF
# OpenTV recovery — restore /conf with the OpenTV-aware image (dual boot).
echo OPENTV-CONF: begin (restore OpenTV /conf)

mw.l 0x5000000 0x5a5a5a5a
fatwrite usb 0:auto 0x5000000 opentv_conf_began.bin 4

fatload usb 0:auto 0x3300000 conf_opentv.ubifs
ubi part apdat0
ubi write 0x3300000 apdat0 $SIZE_HEX

mw.l 0x3300000 0x00000000 1
ubi read 0x3300000 apdat0 $SIZE_HEX
if crc32 0x3300000 $SIZE_HEX $CRC; then
    echo OPENTV-CONF: VERIFIED (crc32 $CRC)
    mw.l 0x3300000 0x4b4f564e
    fatwrite usb 0:auto 0x3300000 opentv_conf_ok.bin 4
else
    echo OPENTV-CONF: *** CRC MISMATCH ***
    mw.l 0x3300000 0x4641494c
    fatwrite usb 0:auto 0x3300000 opentv_conf_FAIL.bin 4
fi

echo OPENTV-CONF: done
%
EOF
echo "[*] wrote $SCR"

echo ""
echo "[done] Deploy (boot TV HOLDING OK with the stick):"
echo "  cp $IMG $SCR   <FAT32 stick>/"
