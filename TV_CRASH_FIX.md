# TV_CRASH_FIX.md — boot-loop crash & recovery playbook

**Device:** Vestel 17MB230 (Horizon 50HL7530U/B). **Date of incident:** 2026-11-17.
**Result:** recovered via the U-Boot USB channel. This file is the reference for
the next time the TV boot-loops, so we don't re-learn it.

---

## 1. What happened

First attempt at "boot straight into Open TV": a hook in `/conf/opentv_payload`
started a keeper that runs our GLES2 launcher fullscreen after aurora comes up.

- **Symptom:** boot logo → black screen → reboot, forever. **No network/telnet
  ever appears during the loop** (verified by a 20-min listener: zero connects).
- **Root cause (evidence-backed):** the keeper started our launcher ~20 s after
  aurora's PID appeared. That raced aurora's own display/Mali/DirectFB bring-up;
  aurora crashed (SIGABRT class — same failure mode as the old v3.6–v3.10
  empty-env bug) → the **MCU/STBC watchdog** expired → hardware reset → loop.
- The launcher itself is fine: it ran cleanly on the settled system minutes
  earlier (`upload 29 ms / swap 3 ms` on the Mali-G51). The payload/keeper
  scripts were syntax-clean; the bug was purely **timing at boot**.

---

## 2. Hard-won facts (do not forget these)

| Fact | Detail |
|---|---|
| **No `/dev/watchdog`** | The reset path is the **MCU/STBC WDT via NDAL IPC** (`nvt_stbc_ipc`). Only aurora kicks it. Kill aurora → reset in ~10–130 s depending on `pcbconfig -i -w N`. |
| **`reboot` does nothing** | Busybox `reboot` does not reset this SoC. sysrq-b is unreliable too. |
| **`/tmp/trigger_reboot` is one-shot** | `run.sh`'s `trigger_reboot()` waits only ~5 s **at boot**. Writing the file later does nothing. Not a remote-reboot backdoor. |
| **The only working remote reset** | `pcbconfig -i -w 10` then `pkill -f aurora.elf` → MCU WDT fires → hardware reset in ~10 s. Boot scripts restore 120 s. (Unclean: risks UBIFS; use sparingly.) |
| **Boot loop = no network** | A crash before ~40 s into boot means telnetd never armed. Remote recovery is impossible; **always keep the USB recovery stick ready.** |
| **`/conf` can be auto-reformatted** | If the UBIFS is damaged, `mtdmount.sh` formats it at boot — that **wipes opentv_payload → wipes telnet → wipes the OTA killer**. Treat /conf loss as "no remote access + possible OTA update loop". |

---

## 3. The fix that worked (USB recovery)

The **U-Boot USB auto-update channel** — unsigned `kylo_usb_update.scr` runs
when powering on **holding OK**. It wrote back the known-good jailbroken `/conf`.

### Stick layout (FAT32, both files at the root)

| File | Source |
|---|---|
| `kylo_usb_update.scr` | `stage1/uboot/opentv_write_conf_v312.scr` (plain text, ends with `%`) |
| `conf_v312.ubifs` | `/tmp/opencode/mb230-fw/conf_v312.ubifs` (3,809,280 B, **crc32 `155e4c25`**) |

Ready-to-copy kit: **`/tmp/opencode/recovery-stick/`** (includes a README.txt
with the procedure).

### Procedure

1. Copy the two files to a FAT32 stick root.
2. TV off → insert stick → **power on HOLDING OK** (~5–10 s) → `USB AUTO UPDATE!!`.
3. Wait ~2 min: the script does `ubi part apdat0; ubi write … apdat0 0x3a2000`,
   then reads the volume back and verifies the CRC.
4. TV boots normally. Check the stick on a PC:
   - `confv312_began.bin` = `5a5a5a5a` → script ran
   - `v312_conf_ok.bin` = `NVOK` → **success** (this incident: both present ✓)
   - `v312_conf_FAIL.bin` = **stop, don't re-run, reassess**

### What this restores

Payload v3.12 jailbreak: telnet root shell on **:23** (nc fallback **:2323**),
OTA killer, stock aurora fully working. The ap0 shim was never touched, so only
`/conf` needed restoring.

### Post-restore steps (things the v312 image predates)

The `conf_v312.ubifs` image is from **Nov 15** — it does NOT contain the
OTA killer or the `/conf/opentv-port` tools (both were installed Nov 16).
After every v312 restore, re-do:

1. **OTA killer** — upload `ota-killer/install.sh` + `ota-killer.sh` to `/tmp`
   and run `sh install.sh` (re-adds its guarded hook to `opentv_payload`,
   starts the keeper, denies `V.0.51.52.5`).
2. **`/conf/opentv-port` tools** — re-upload `mempatch`, `otv_port`,
   `send_cmd`, `send_key`, `ndal_wdt_keep`, `run-on-tv.sh` (the launcher's
   input tap needs `/conf/opentv-port/mempatch`).
3. Do **NOT** re-add any launcher boot hook until re-validated (see §5).

> Upload trick when the TV is on **WiFi** (client isolation blocks TV→PC):
> push files over the telnet connection itself — base64 chunks via
> `tvsh.push_b64` (`/tmp/opencode/tvsh.py`), MD5-verify each file on the TV.
> There's a ready script: `/tmp/opencode/restore_conf_tools.py`.

### Why it's safe

Writes only `apdat0` (`/conf`, a writable data volume). XBOOT/SECOS/U-Boot/
kernel/FDT are signed and never touched. Factory dump for full rollback:
`/media/dorin/more_data/work/mb230-full-backup/mtd13_apdat0.bin`.

---

## 4. Boot-loop diagnosis checklist (use next time)

1. **Watch the screen.** Fast loop (logo only, ~10–30 s) = WDT/config-level.
   Slow loop (UI appears, resets after 1–2 min) = aurora crashes after init.
2. **Watch the LAN.** If the TV never appears on the network, the crash is
   before telnetd (~40 s) — don't waste time, go straight to the USB stick.
3. **Read the logs once back:** `/conf/opentv_wrapper.log` (heartbeats = payload
   ran), tail of `/tmp/stdout.all` (aurora's crash reason), and
   `/buffer/opentv-port/keeper.log` if the keeper was involved.
4. **Suspects in order:**
   1. The last `/conf` script change (payload, hooks).
   2. Anything racing aurora's boot init — GLES/EGL display init, mempatch,
      DirectFB — started too early.
   3. UBIFS corruption from hard resets → `/conf` auto-reformatted (see §2).
   4. OTA update loop if the OTA killer hook is missing.
5. **Recover with the v3.12 stick.** Then re-verify: telnet, `pidof aurora.elf`,
   wrapper heartbeats, OTA killer present.

---

## 5. Prevention — hardening applied after this incident

- **`launcher-keeper.sh` v0.2** (in `usb-injection/tools/opentv-port/mb230-gateway/`):
  - waits **45 s** after aurora's PID (was 20 s) before starting the launcher;
  - **crash backoff:** 3 fast launcher deaths → 60 s pause (no hot-looping
    EGL re-init against a live aurora);
  - **never runs the UI while aurora is absent** — waits for it to return;
  - kill switches honored from **both** `/conf/opentv-port/disabled` and
    `/buffer/opentv-port/disabled` (`touch` either to stop it permanently);
  - long-press Exit writes a **handback marker** and returns to stock for the
    session.
- **Process rule for any boot-integration change:** validate the binary by
  manual start on a *settled* system first, then enable the boot hook — never
  the other way around.
- Keep the recovery kit (`/tmp/opencode/recovery-stick/`) on a stick and in the
  drawer next to the TV.
