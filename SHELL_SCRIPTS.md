# Shell scripts on the MB230 — annotated review

Cross-checked on **2026-11-16** from the live TV (root telnet `192.168.0.111:23`), the unpacked `mtd12_fs0.bin` UBI/SquashFS volumes (`fs0`, `ap0`), and `/buffer` (Cobalt bundle). 53 unique `.sh` files (plus `/conf/opentv_payload`, a shell script without the extension); the same script may appear under several paths because `/mtd_rwarea` → `/buffer` and `/mtd_apdat` → `/conf`.

**Legend**

- 🔑 **CRITICAL** — directly relevant to our work: boot/app launch, root/persistence, USB, watchdog/reboot policy, remote debug, or writable overrides.
- ⚠️ **Notable** — useful context or a secondary hook/knob.
- (no marker) — informational.

Secrets found in these scripts (e.g. the Google API key in `systemproperty_env.sh`) are **redacted** here.

## Boot chain (who calls what)

`inittab` → `rc.local` → `nvt_bootlogo.sh` + `mtdmount.sh` (mount `ap1`/`ap0`/`apdat0`, watchdog 120 s) + `setup_coredump` (core_pattern → `core_helper.sh`) → `startup.sh` → `/vendor/run.sh` → `com.nvt.appmgr` → `aurora.elf` (our shim runs `opentv_payload`, which `exec`s the real aurora).

---

## 1. Rootfs scripts (`fs0`, `/usr/...`)

- 🔑 `usr/script/startup.sh` — **The app launch fork.** Runs `/vendor/run.sh`; if that is absent it waits up to 15 s for `/media/sda[1]/board/run.sh` and runs **"Run AP from USB"** (unsigned app path), then optionally `/oad/oadLoader`. *Remark: this is the original vendor backdoor for running code from a USB stick.*
- 🔑 `usr/script/mtdmount.sh` — **UBI/flash mounting + recovery.** `nvt_ubi_mount` attaches volumes and can `ubiformat -y` + `ubimkvol` (destructive); `mount_apdat` retries `/conf` 3×, then **formats `apdat0` and restores `/conf` from `/buffer/conf_backup`**. *Remark: explains the mirrored config; anything we put in `/conf` can survive via the backup copy.*
- 🔑 `usr/sbin/core_helper.sh` — **Crash/reboot policy.** Kernel `core_pattern` handler. Without `/conf/enable_coredump` it detaches volumes and reboots via `pcbconfig -i -w 1`; `/conf/coredumpnoreset` suppresses the reboot; `/conf/coredumpwaitusb` waits for USB; `omi_worker` is whitelisted; stops watchdog, gdb backtrace, saves core to USB or `/buffer`. *Remark: prime suspect for "unexpected restarts" — the flag files are our switches.*
- 🔑 `lib/modules/install_fpga.sh` — **Driver stack boot.** Loads `ntkdriver*`, `ntkndp*`, `nteec`, writes `/tmp/ntkdriver_completed` and `echo 1 > /proc/nvt_wdt` (watchdog kick). Called from `rc.local` and from `run.sh`/`gstreamer.sh`. *Remark: liveness gate — later scripts wait on its flag file.*
- 🔑 `usr/share/usb/autoscript.sh` — **USB hotplug auto-mount.** Mounts FAT32 `noexec` (then NTFS-3g `ro`) under `/media`; bails out if `/tmp/disable_usb_auto_mount` exists; logs to `/tmp/usbmnt.log`. *Remark: the switch for USB mass-storage access; `install_usb.sh` sets that flag by default.*
- ⚠️ `usr/sbin/nvt_bootlogo.sh` — Inserts `PreInit.ko`, then runs `bootlogo` with xbootdat/logo partition offsets. First visible boot step.
- ⚠️ `usr/script/modinit.sh` — Early `insmod` of `usb-common`, `usbcore`, `usb-storage`, `ehci-hcd`, `xhci-hcd`.
- `usr/script/irq_affinity_config.sh` — Pins UART/USB/NVT IRQs to CPU1 (`smp_affinity_list`).
- `usr/share/nvt/mtd_part_name.sh` — Creates `/dev/nvt-part-name/mtd_<name>` symlinks from `/sys/class/mtd`. *Useful for addressing flash by name.*
- `usr/share/nvt/ubi_part_name.sh` — Same for UBI volumes (`/dev/nvt-part-name/<vol>`), busy-waits for the name.
- `usr/share/nvt/ubiblk_part_name.sh` — Same for ubiblock devices (`ubiblk_<vol>`).
- `usr/share/nvt/mmc_part_name.sh` — Same for `mmcblk0` partitions.
- `usr/share/nvt/part_name.sh` — Stub (only creates `/dev/nvt-part-name`); no body.

## 2. Vendor launchers (`ap0`, `/vendor`)

- 🔑 `run.sh` — **Master launcher / env block.** Sets ~80 exports, starts `install_ump_mali.sh`, `install_usb.sh`, `mount_buffer.sh`, memory monitor, then `com.nvt.appmgr --applist=...`. Key hooks:
  - `/conf/remote.txt` → `nvt.app.debug.ini` (appmgr actually uses the debug ini — visible in `ps`); `run_nfs.sh` would also start `telnetd` after mounting `/dev/pts`, but that file is **absent** on this TV, so the branch is dead;
  - `/conf/standalone_browser.bin` → `RUN_BROWSER_STANDALONE=1` (debug ini, no `trigger_reboot`);
  - `/conf/run_with_dwelf` + `/buffer/aurora.elf` → `nvt.app.dwelf.ini`;
  - `NVT_DISABLE_AUTOMOUNT=1` (disables USB auto-mount);
  - `ulimit -c unlimited` (feeds `core_helper.sh`);
  - **`trigger_reboot()`** waits for `/tmp/trigger_reboot`, kills aurora, detaches partitions, then runs its contents via **`$(${RUN_REBOOT})` — arbitrary root command execution**. *Remark: the single most useful post-boot injection hook.*
- 🔑 `run_aurora.sh` — **Aurora launcher / developer remote-exec path.** Without `/conf/remote.txt` simply execs `aurora.elf`. With it: loads `ntkethmac.ko` + `cifs.ko`, sets MAC `D4:E2:CC:EC:45:E9`, `udhcpc`, then execs `/conf/aurora.elf` (network-free) or fetches `http://<ip>:8123/aurora.elf` with `wget` (our v2.1 patch), or CIFS-mounts it, optionally under `gdbserver <ip>:2345`. *Remark: file-less remote code loading — we patched this file.*
- 🔑 `mount_buffer.sh` — **Writable storage setup.** Mounts/formats `/buffer`, bind-mounts `/mtd_rwarea`, creates `com.nvt.xpca`/`com.nvt.marlin`/`samba` dirs, sets permissions including **`chmod o+rw -R /dev`**, `/sys/power/state` and USB `authorized` nodes; waits on `/tmp/*_ready` flags; optional `en_kblast_msg` debugfs logging. *Remark: why /dev is world-writable; where our tools live.*
- 🔑 `com.nvt.samba/cidclient.sh` — **Keeper with writable-binary override.** Monitors `cidclient` CPU/RSS with exponential backoff and restarts it; if `/buffer/samba/samba_debug` and `/buffer/samba/cidclient/bin/cidclient` exist it **runs that binary instead of the stock one**; uses `eval $CMDLINE`. *Remark: a ready-made persistence hook on a writable partition.*
- ⚠️ `script_network.sh` — Loads `ntkethmac.ko`, brings up `lo`, copies Wi-Fi/P2P configs from `/vendor/etc` to `$WIFI_CONF_DIR=/mtd_apdat/wifi`; optional "hoteltv" bootcaster path gated by `/vendor/html_applications/html_ui` + `/conf/mac.txt`.
- ⚠️ `gstreamer.sh` — **Legacy/alternate launcher** (not active in this boot): sets `LD_PRELOAD`, calls `install_fpga.sh` + `script_network.sh`, inserts `fusion.ko`, configures amixer, and has a USB-app path creating `/mtd_apexe/mtd_usb` + `nvt.app.ini.usb`.
- ⚠️ `modules/install_usb.sh` — `insmod` USB + Bluetooth modules; **creates `/tmp/disable_usb_auto_mount` unless `NVT_DISABLE_AUTOMOUNT=0`**. *Remark: the flag that `autoscript.sh` honours.*
- ⚠️ `TA/load_ta.sh` — Loads all DRM Trusted Applications (`nvtta`, `nflx51`, `marlin`, `nvtsvppr30`, `amzpv`, `cip_ecp`, `ta_nagra`) via `load_ta_sec`, then `nand_tps_daemon`.
- `modules/install_nfs.sh` — loads `sunrpc`, `lockd`, `nfs*`, `dns_resolver`.
- `modules/install_ump_mali.sh` — loads `mali.ko`, creates `/tmp/install_mali_ready`.
- `com.nvt.amazon/setenv.sh` — Amazon env (model DTID, framebuffer `/dev/fb1`, locale); **sources writable `/mtd_rwarea/com.nvt.amazon/customenv.sh`, `/tmp/amazon_model.sh`, `/tmp/amazon_flags.sh`** — shell-injection points.
- `com.nvt.amazon/run.sh` — `LD_PRELOAD=libx.so exec bin/ignition`.
- `com.nvt.amazon/factory_reset.sh` — `rm -rf /mtd_rwarea/com.nvt.amazon`.
- `com.nvt.amazon/env.PANASONIC.sh`, `env.example.sh` — alternate manufacturer/DTID env templates.
- `com.nvt.nflx/run.sh` — sources `setenv.sh`, `mkdir -p ${NF_WDATA_DIR}`, `exec ./netflix`.
- `com.nvt.nflx/setenv.sh` — Netflix paths/libs (writable data dir `/buffer/com.nvt.nflx/data`).
- `com.nvt.nflx/deactivate.sh`, `factory_reset.sh` — wipe `${NF_WDATA_DIR}/*`.
- `etc/p2papp_connected.sh` — Broadcom Wi-Fi Direct "connected" hook: DHCP server/client setup, leases cleanup.
- `etc/p2papp_disconnected.sh` — P2P teardown: kills `udhcpd`/`udhcpc`, zeroes the interface.
- `etc/mtk_wifi_connectap_action.sh` — Logs Wi-Fi connect/password/scan events to `/dev/shm/wifi_*`.

## 3. Cobalt bundle scripts (`/buffer/com.nvt.cobalt`, writable)

- 🔑 `run.sh` — **YouTube launcher.** 15 `OP_MODE` branches (1=YouTubeTV … 15=WidevineGTS). Contains **commented-out debug flags**: `--remote_debugging_port=9222`, `--debug_console=hud`, `--timed_trace`, `--memory_tracker`, and `--csp_mode=disable --allow_http --ignore_certificate_errors`. *Remark: `/buffer` is writable and we are root — uncommenting these here enables DevTools / local HTML without a bundle reflash.*
- 🔑 `cobalt_env.sh` — `OP_MODE=1`, `PERF_MODE=0`. *Remark: the switch that selects the debug branch in `run.sh`.*
- ⚠️ `systemproperty_env.sh` — Platform identity (`FRIENDLY_NAME`, `MODEL_NAME`, …) plus an embedded Google Cloud API key (**redacted here**).
- ⚠️ `update_cobalt_sp.sh` — Unpacks/repacks `com.nvt.cobalt.{gold,qa}.tar.gz` with `systemproperty_env.sh`, regenerates `.sha256`. *The Cobalt update path.*
- `brand_name_env.sh` — `BRAND_NAME=MEDION`, `FIRMWARE_VERSION=V.0.51.19.0`.
- `lang_env.sh` — Maps `/mtd_apdat/bcp47.txt` language to a `LANG` locale (big `case` table).
- `cache_env.sh` — `COBALT_HOME=/mtd_rwarea`.
- `run_nplb.sh` — Runs Cobalt's `nplb` test binary, tees `/tmp/nplb_result.txt`.
- `yt_mem_loop_cobalt.sh` — Infinite PSS/RSS memory monitor loop for Cobalt processes.

## 4. Payload & user-installed scripts (on TV, **not** in stock FW)

- 🔑 `/conf/opentv_payload` — **The jailbreak keeper.** Restores the full `run.sh` environment that the shim dropped, mounts `/dev/pts`, runs a 3 s loop that re-launches `telnetd :23` and `nc :2323`, captures `/tmp/stdout*` logs, heartbeats to `/conf/opentv_wrapper.log`, then `exec`s the real `aurora.elf`. *Remark: central to root persistence and to liveness — edit here first.*
- 🔑 `/conf/dropbear/install.sh` — Installs Dropbear to `/conf/dropbear`, generates RSA/Ed25519 host keys, sets up root password/authorized_keys, mounts `/dev/pts`, starts on :22, writes a `keeper.sh` (telnet :23 untouched).
- 🔑 `/conf/dropbear/start-on-tv.sh` — Starts Dropbear on `${DROPBEAR_PORT:-22}` with the generated host keys; mounts `/dev/pts`, avoids duplicates.
- 🔑 `/conf/dropbear/keeper.sh` — Written by `install.sh` to keep Dropbear alive and re-mount devpts; **not currently present** in `/conf/dropbear` on this TV.
- 🔑 `/conf/opentv-port/installer.sh` — Installs the OpenTV sidecar to `/conf/opentv-port`; `AUTOLOAD=1` appends a guarded `OPENTV_PORT_HOOK_BEGIN/END` block to `/conf/opentv_payload`, starts a keeper (default `MODE=sidecar`).
- 🔑 `/conf/opentv-port/run-on-tv.sh` — Runner: `sidecar` (default, safe) or experimental `takeover` (kills `aurora.elf`/`idtv`, optional `--kick-wdt`; **may reboot in 20–30 s** if liveness fails).
- `/buffer/opt/apt/activate.sh` — Adds `/mtd_rwarea/opt/apt/bin` to `PATH` for APT/dpkg usage.
- `/conf/wifi/{mtk_wifi_connectap_action,p2papp_connected,p2papp_disconnected}.sh` — Persistent copies of the vendor Wi-Fi hooks (restored from `conf_backup`).
- `/tmp/amazon_model.sh` — Runtime-generated override sourced by `com.nvt.amazon/setenv.sh`; volatile (`/tmp`).

## 5. Not `.sh`, but shell-critical

- `/etc/inittab` — `::sysinit:/etc/rc.local`; the commented line directly above would respawn a **root `/bin/sh`** instead of `login`.
- `/etc/rc.local` — The real init: zram swap (350 MB lz4), mounts, `nvt_bootlogo.sh`, `mtdmount.sh` (mount `ap1`/`ap0`/`apdat0`, watchdog 120 s), `setup_coredump` (writes `core_pattern`), `ifplugd eth0`, then `startup.sh`.
- `/proc/sys/kernel/core_pattern` — Set to `| /usr/sbin/core_helper.sh gzip %p %e %t`.

## Top intervention points (quick reference)

| Goal | File / switch |
|---|---|
| Persistent root shell | `/conf/opentv_payload` (telnetd/nc keeper), Dropbear install on :22 |
| Run arbitrary code at boot | `/tmp/trigger_reboot` (executed by `run.sh`), `/conf/remote.txt` + `run_aurora.sh` HTTP fetch |
| USB access | `NVT_DISABLE_AUTOMOUNT=0` in `run.sh` / `install_usb.sh`; `/tmp/disable_usb_auto_mount`; `autoscript.sh` |
| Stop reboot-on-crash | `/conf/enable_coredump` and `/conf/coredumpnoreset` (`core_helper.sh`) |
| Cobalt DevTools / local HTML | `/buffer/com.nvt.cobalt/run.sh` flags + `cobalt_env.sh` `OP_MODE` |
| Replace a running binary from writable storage | `cidclient.sh` → `/buffer/samba/samba_debug` + `cidclient/bin/cidclient` |
| Config survival across `/conf` format | `/buffer/conf_backup` restored by `mtdmount.sh` |
| Watchdog / liveness | `pcbconfig -i -w N` in `rc.local`, `run.sh`, `install_fpga.sh`, `core_helper.sh`; aurora must stay alive |
| USB app launch fallback | `startup.sh` → `/media/sda[1]/board/run.sh` |
