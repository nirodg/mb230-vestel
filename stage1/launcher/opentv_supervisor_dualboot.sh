#!/bin/sh
# OpenTV supervisor — DUAL BOOT (stock | opentv) + crash-guard.
#
# The mode comes ONLY from /conf/opentv_mode ("stock" | "opentv"; default
# "opentv"). It is flipped via the U-Boot "hold OK" channel — see
# stage1/uboot/make_mode_image.sh, which builds a /conf image with the chosen
# mode and an armed kylo_usb_update.scr that writes it back. No runtime USB
# probing here (that was the timing-fragile option a).
#
#   stock  -> exec stock aurora.elf (clean stock TV, no OpenTV).
#   opentv -> crash-guard, fork aurora (liveness: panel/WDT/appmgr), exec
#             OpenTV UI in the foreground (the Phase A flow).
#
# Recovery (crashes / broken /conf) is the same U-Boot "hold OK" channel:
# stage1/uboot/conf_restore.scr restores /conf from a saved dump.
#
# Config (env, set in /conf/opentv_payload before exec'ing this):
#   OTV_STOCK / OTV_UI / OTV_MAX_BOOTS / OTV_COUNT / OTV_SETTLE_SEC /
#   OTV_STABLE_SEC

log() { echo "[opentv-dualboot $(date '+%m%d-%H:%M:%S' 2>/dev/null || echo t)] $*" >> /conf/opentv_aurora.log 2>&1; }

COUNT=${OTV_COUNT:-/conf/opentv_boot.count}
N=${OTV_MAX_BOOTS:-5}
STOCK=${OTV_STOCK:-/mtd_apexe/board/com.nvt.idtv/aurora.elf}
UI=${OTV_UI:-/buffer/opentv-port/run-otv.sh}
SETTLE=${OTV_SETTLE_SEC:-45}
STABLE=${OTV_STABLE_SEC:-90}
MODE_FILE=/conf/opentv_mode

MODE=$(cat "$MODE_FILE" 2>/dev/null); MODE=${MODE:-opentv}

log "=== dualboot start mode=$MODE pid=$$ ==="

if [ "$MODE" = "stock" ]; then
    log "booting STOCK aurora"
    exec "$STOCK"
fi

# ---- opentv mode (Phase A flow) ----
c=$(cat "$COUNT" 2>/dev/null); c=${c:-0}
if [ "$c" -ge "$N" ]; then
    log "too many failed boots ($c >= $N) - falling back to stock"
    exec "$STOCK"
fi
c=$((c+1))
echo "$c" > "$COUNT"
log "boot counter -> $c"

if [ -x "$STOCK" ]; then
    "$STOCK" &
    log "forked stock aurora (pid $!) for liveness"
else
    log "WARN: no stock aurora at $STOCK"
fi

( sleep "$STABLE"; [ "$(cat "$COUNT" 2>/dev/null)" = "$c" ] && echo 0 > "$COUNT" && log "stable-watch: counter reset"; ) &

log "settling ${SETTLE}s ..."
sleep "$SETTLE"
if [ -x "$UI" ]; then
    log "exec UI $UI"
    exec "$UI"
fi
log "UI $UI not found - idling (never exit)"
while :; do sleep 3600; done
