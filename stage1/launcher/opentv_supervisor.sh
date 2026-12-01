#!/bin/sh
# OpenTV supervisor — Phase A (shell) version of the idtv replacement.
#
# Runs in place of stock aurora (exec'd by /conf/opentv_payload after its env
# restore). It keeps the stock aurora as a background liveness child (MCU/STBC
# watchdog + appmgr/privserver contracts) and then execs our OpenTV UI in the
# foreground. This is the LOW-RISK first step toward replacing aurora: nothing
# in ap0 is touched, and rollback is just restoring /conf/opentv_payload.
#
# Config (env, set in opentv_payload before exec'ing this):
#   OTV_STOCK        stock aurora path (default .../com.nvt.idtv/aurora.elf)
#   OTV_UI           our UI launcher  (default /buffer/opentv-port/run-otv.sh)
#   OTV_MAX_BOOTS    crash-loop threshold (default 5)
#   OTV_COUNT        boot counter (default /conf/opentv_boot.count)
#   OTV_SETTLE_SEC   wait for stock display bring-up (default 45)
#   OTV_STABLE_SEC   uptime that resets the counter (default 90)

log() { echo "[opentv-supervisor $(date '+%m%d-%H:%M:%S' 2>/dev/null || echo t)] $*" >> /conf/opentv_aurora.log 2>&1; }

COUNT=${OTV_COUNT:-/conf/opentv_boot.count}
N=${OTV_MAX_BOOTS:-5}
STOCK=${OTV_STOCK:-/mtd_apexe/board/com.nvt.idtv/aurora.elf}
UI=${OTV_UI:-/buffer/opentv-port/run-otv.sh}
SETTLE=${OTV_SETTLE_SEC:-45}
STABLE=${OTV_STABLE_SEC:-90}

log "=== supervisor start pid=$$ ==="

# T1: crash-loop guard. After N failed boots, hand back to stock.
c=$(cat "$COUNT" 2>/dev/null); c=${c:-0}
if [ "$c" -ge "$N" ]; then
    log "too many failed boots ($c >= $N) - staying on stock (delete $COUNT to retry)"
    exec "$STOCK"
fi
c=$((c+1))
echo "$c" > "$COUNT"
log "boot counter -> $c"

# T2: fork stock aurora as the liveness child (keeps WDT + appmgr happy).
if [ -x "$STOCK" ]; then
    "$STOCK" &
    log "forked stock aurora (pid $!) for liveness"
else
    log "WARN: no stock aurora at $STOCK"
fi

# stable-watch: reset the counter only if the UI is STILL up after STABLE s
# (i.e. no crash re-ran this script and bumped the counter in the meantime).
( sleep "$STABLE"; [ "$(cat "$COUNT" 2>/dev/null)" = "$c" ] && echo 0 > "$COUNT" && log "stable-watch: counter reset"; ) &

# settle for the stock display to come up, then exec our UI in the foreground.
log "settling ${SETTLE}s ..."
sleep "$SETTLE"
if [ -x "$UI" ]; then
    log "exec UI $UI"
    exec "$UI"
fi
log "UI $UI not found - idling (never exit)"
while :; do sleep 3600; done
