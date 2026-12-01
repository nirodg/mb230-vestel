# Replace `aurora.elf` with OpenTV — plan + runbook

**End goal:** the OpenTV launcher runs natively on the TV **instead of** the
stock `aurora.elf` app. **Worst case:** boot-loop, recovered with the USB
stick (see `../TV_CRASH_FIX.md`).

The strategy is a drop-in binary **named `aurora.elf`** so the stock launch
path runs it unchanged and rollback is just re-writing the stock `ap0` volume.
It is done in two milestones:

- **T2 (Phase A here):** our UI is the foreground `idtv` process; the stock
  aurora is kept alive **in the background** purely for liveness (MCU/STBC
  watchdog + appmgr/privserver/semaphore contracts).
- **T3/T4/T5 (later):** replace that background aurora with our own NDAL
  watchdog kicker, native UART-IR decoder, and NDAL video pipeline — then the
  stock aurora is gone entirely and our `aurora.elf` runs alone (T6).

---

## 1. Two supervisor forms

| | `opentv_supervisor.sh` (shell) | `aurora.elf` (C, static) |
|---|---|---|
| Used in | **Phase A** (first, low-risk test) | **Phase E / T6** (bake into ap0) |
| Where it lives | `/conf` (writable) | inside ap0, as `com.nvt.idtv/aurora.elf` |
| Crash-loop guard | yes | yes |
| Keeps stock aurora for liveness | yes | yes (forks `aurora_stock.elf`) |
| Needs ap0 rebuild | **no** | yes |

Both do the same thing: crash-loop guard → fork stock aurora (liveness) →
settle 45 s → exec our UI. The shell one is for the reversible first step; the
C one is the final drop-in binary.

---

## 2. Phase A — first test, shell supervisor, NO ap0 rebuild

This is a **`/conf`-only change** (writable UBIFS, no flash, no boot-chain
risk). The stock `aurora.elf` stays untouched.

1. **Put the supervisor on the TV.** From a root shell (telnet :23 / ssh :22),
   copy `stage1/launcher/opentv_supervisor.sh` to `/conf/opentv_supervisor.sh`
   and `chmod 755` it (base64 chunks over telnet, or `wget` from a PC HTTP
   server — see `../TV_CRASH_FIX.md` §3 for the WiFi push trick).

2. **Edit `/conf/opentv_payload`** (the v3.12 shell script):
   - Remove the opentv-port keeper hook (the `# --- OPENTV_PORT_HOOK_BEGIN`
     … `END ---` block) so it doesn't launch a duplicate UI.
   - Replace the final `exec /mtd_apexe/board/com.nvt.idtv/aurora.elf` with:
     ```sh
     exec /conf/opentv_supervisor.sh
     ```
     (the supervisor's defaults already point at the real aurora.elf and
     `/buffer/opentv-port/run-otv.sh`).

3. **Reboot** the TV.

4. **Verify** (telnet/ssh, or read `/conf/opentv_aurora.log`):
   - Our OpenTV UI is on screen.
   - `pidof aurora.elf` = the stock aurora liveness child.
   - `pidof otv-launcher` = our UI.
   - `/conf/opentv_boot.count` resets to 0 after ~90 s stable.

**Rollback:** restore the original `/conf/opentv_payload` (or delete the
supervisor + re-add the keeper) and reboot. Or write `conf_v312.ubifs` back.

---

## 3. Phase E — bake our `aurora.elf` into ap0 (the "same-name" drop-in, T6)

Once T3 (NDAL watchdog) and T4 (native IR) have removed the need for the
stock aurora, bake our binary in at the stock path:

```sh
cd stage1/launcher && make aurora.elf          # static ARM wrapper (see below)
cd ../uboot
./make_ap0_replace.sh \
    --base usb_backup/fix/Inject/ap0_patched_v321.squashfs \
    --wrapper ../launcher/aurora.elf
```

This produces `ap0_replace.squashfs` (our wrapper **replacing** the 28.7 MB
stock app) and the armed `ap0_write_replace.scr`. Stage on the stick:

```sh
cp ap0_replace.squashfs ap0_factory.squashfs <STICK>/
cp ap0_write_replace.scr <STICK>/kylo_usb_update.scr
```

Boot **holding OK** → `USB AUTO UPDATE!!` → wait for the read-back CRC
marker. Check the stick: `ap0_replace_ok.bin` = `NVOK`.

> **Space note:** ap0 is at ~607-LEB capacity, so the 28.7 MB stock app and a
> second binary do **not** both fit. This tool therefore *drops* the stock app
> (correct for T6, where our liveness has replaced it). In T6 the crash-guard
> has no stock to fall back to, so recovery is USB-only.

### Build the C wrapper

```sh
docker run --rm --network host -v "$PWD":/w -w /w ubuntu:16.04 sh -c \
  'apt-get update -qq && apt-get install -y -qq gcc-arm-linux-gnueabihf && \
   cd /w/stage1/launcher && make aurora.elf'
file stage1/launcher/aurora.elf   # expect: ELF 32-bit ARM, static
```

Configuration (env, all optional): `OTV_UI`, `OTV_STOCK`, `OTV_MAX_BOOTS`
(5), `OTV_COUNT` (`/conf/opentv_boot.count`), `OTV_SETTLE_SEC` (45),
`OTV_STABLE_SEC` (90). Defaults are in the source header.

---

## 4. Recovery (always keep this ready)

| Failure | Recovery |
|---|---|
| Boot loop / black screen | Power on **holding OK** with `ap0_restore.scr` as `kylo_usb_update.scr` + `ap0_factory.squashfs` on the stick |
| `/conf` corruption | `opentv_write_conf_v312.scr` + `conf_v312.ubifs` |
| Stuck on stock after N crashes | Delete `/conf/opentv_boot.count` (via telnet, if reachable) and reboot |

Never write XBOOT/SECOS/U-Boot/kernel/FDT/`nvt_sign`. Only `ap0` / `apdat0`
userspace volumes are written, and every write is read-back CRC-verified.

---

## 5. T3 — own the watchdog (drop stock aurora entirely)

To run with **no stock `aurora.elf`**, our keeper must kick the MCU/STBC
hardware watchdog that aurora kicks today. RE findings (on-device, read-only):

- **Kick:** `NDAL_VideoExt_STBC_FreshWDT` lives in **`/vendor/lib/libNDAL_EX.so`**
  (dlopen + dlsym both **OK** from a foreign process). Also present:
  `NDAL_VideoExt_STBC_SetWDT/StopWDT/GetMcuWatchDogTimeout`.
- **Base init:** `NDAL_Video_Init` lives in **`/vendor/lib/libNDAL3.so`** — its
  `dlopen` **fails** with `undefined symbol: gs32Ndp_PQ_fd` (a global fd for
  `/dev/ndp_hwmem`, referenced by both NDAL libs but defined by some other lib
  aurora loads). So the full init needs that dependency loaded first.
- **Device node:** `/dev/ntkstbc` (char 246,0) = the STBC/MCU channel.
- aurora's call order (strings): `NDAL_Video_Init` → `NDAL_VideoExt_OpenDevice`
  → `NDAL_VideoExt_STBC_FreshWDT` (loop).

**Keeper tool:** `stage1/launcher/wdt_keeper.c` (built as `wdt_keeper`, dynamic
ARM — a static binary cannot dlopen). Modes: `--dry-run` (default, resolve+log
only, **no NDAL calls**), `--kick` (init + FreshWDT loop, **RISKY**).

**Open questions (resolve before `--kick`):**
1. Does `FreshWDT` work from libNDAL_EX.so **without** the libNDAL3 base init?
   (Prior `ndal_wdt_keep` note: an uninitialised FreshWDT test was followed by
   a reboot — causality unproven.)
2. Which lib defines `gs32Ndp_PQ_fd`? (Load it `RTLD_GLOBAL` first, then
   `NDAL_Video_Init` should link.)

**Experiment result (2026-12-02, on-device):** `--kick` (dlopen libNDAL_EX
`RTLD_LAZY|GLOBAL` + `NDAL_VideoExt_OpenDevice()` + `FreshWDT`) **rebooted the
TV immediately** — the log's "entering FreshWDT loop" line never hit flash, so
the crash is in `OpenDevice()`/`FreshWDT()` (or the lazy libNDAL3 resolution it
triggers). Confirms: the STBC WDT functions need aurora's full NDAL init
context (libNDAL3 + libasound + NDP/TEE deps + the symbols aurora's own binary
exports), not a bare dlopen. The supervisor self-healed (TV rebooted back to
OpenTV + aurora liveness). **T3 remains blocked on replicating the full NDAL
init sequence** — a deep RE task. Phase A (aurora as liveness slave) is the
stable interim state.

**Safe experiment (self-healing — worst case is a ~120 s reboot back to the
current working state, because the supervisor re-forks aurora on boot):**

```sh
# on the TV, from /buffer/opentv-port:
./wdt_keeper --kick --interval-ms 1000 >/tmp/wdt_kick.log 2>&1 &   # start kicker
sleep 5
killall aurora.elf                                                  # drop liveness
# watch: if the TV stays up >130 s, the keeper owns the WDT -> T3 done.
# if it reboots, the keeper's FreshWDT wasn't enough -> back to square one.
```

Run this only when a recovery stick is ready and a reboot is acceptable.
