# Available binaries — MB230 / Horizon 50HL7530U/B

Cross-checked on **2026-11-16** from two independent sources:

- **Live TV** — root telnet `192.168.0.111:23` (`ls`, `cat`, `ps`, `find -perm -111` on `/vendor`, `/vendor2`, `/buffer`, `/conf`, `/mtd_rwarea`, `/tmp`).
- **Unpacked FW** — NAND backup `mtd12_fs0.bin` → UBI volumes `fs0` / `ap0` / `ap1` → SquashFS (`ubireader_extract_images` + `unsquashfs`).

Three groups are distinguished:

- **Stock** — present in the unpacked FW image *and* on the TV, on read-only SquashFS.
- **Payload** — added by the USB-injection jailbreak (on TV, not in stock FW).
- **User-installed** — added afterwards over telnet (SSH, OpenTV port, APT/dpkg).

Paths are the TV's: `/vendor` = `ap0`, `/vendor2` = `ap1`, `/` = `fs0`, `/buffer` = Cobalt's writable UBI volume. `/mtd_rwarea`, `/mtd_apdat` are aliases of `/buffer`, `/conf`. All ELFs are 32-bit ARM EABI5 unless noted.

---

## 1. Stock — application layer

- `com.nvt.appmgr/com.nvt.appmgr` — Application manager. Reads `data/nvt.app.ini`, starts/switches apps, handles hotkeys, cursor and app lifecycle. **Running** (PID 1641, `--applist=/vendor/data/nvt.app.debug.ini`).
- `com.nvt.idtv/aurora.elf` — Main TV application ("IDTV", 28.7 MB): DVB tuner/EPG, channel zapping, OSD/settings, IR input, DHCP. Default foreground app. **Running** (PID 1764).
- `com.nvt.cobalt/cobalt` — Google **Cobalt** (Chromium-based) YouTube TV app, in `/buffer`. `run.sh` launches it with `--url=https://www.youtube.com/tv?...`; also the YouTube DIAL target. On demand.
- `com.nvt.nflx/netflix` — Native Netflix client (9.8 MB), launched with DIAL args; own `lib/` + `rodata/`, PlayReady DRM. On demand.
  - `com.nvt.nflx/get_splash` — Picks the best Netflix splash image for the current resolution and stages it under `/tmp/splash`.
- `com.nvt.amazon/run.sh` → `install/nova-2019-72671/bin/ignition` — Amazon **Ignition** runtime for Prime Video (11.7 MB); `run.sh` sets device/locale/HDR env then `exec`s `ignition` with `libmozjs45.so` / `libamazon_playready.so`.
  - `install/.../bin/ignition-device-layer-test` — GoogleTest suite for Amazon Ignition's device layer (display setup, input create/destroy, secure storage, TTS).
- `com.nvt.dial/com.nvt.dialserver` — DIAL (Discovery and Launch) server: lets phones/tablets discover the TV and launch YouTube/Netflix via `localhost:56789/apps/...`.
- `com.nvt.privserver/com.nvt.privserver` — Privileged helper with `CAP_SYS_ADMIN`, `CAP_NET_ADMIN`, `CAP_SYS_MODULE`, … for operations other apps cannot do. **Running**.
- `com.nvt.samba/cidclient` — Poco C++ HTTP daemon from the "Samba" bundle; notifiers report volume, call-sign, UHD and app events to the OTT layer. Runs via `cidclient.sh`. **Running**.
  - `com.nvt.samba/api_stress_test` — Samba API test tool: sanity/stress/fps modes against `get_video_info()`, `get_frame_buffer()` etc. (QA leftover).
- `browser_dir/omi_worker` — Opera/OMI browser engine (Blink-based, "Opera TV"). Runs as zygote + renderer; provides HbbTV, TV store and web apps. **Running**.
- `TA/load_ta_sec` — Trusted-Application loader into the secure world (TEE); prints `Load <name> ok!` / `Load fail!`.
- `TA/nand_tps_daemon` — NAND TPS daemon; opens a TEE client context and invokes the NAND TPS manager.
- `vendor2/html_applications/digital_ib/` — HTML/JS "Digital IB" (interactive broadcast / HbbTV) app served by the browser. Data, not an ELF.

## 2. Stock — GStreamer / media tools

- `lib/gstreamer/bin/gst-launch-1.0` — Builds and runs GStreamer pipelines from a textual description (media playback/testing).
- `lib/gstreamer/bin/gst-inspect-1.0` — Lists GStreamer plugins, elements and their capabilities.
- `lib/gstreamer/bin/gst-discoverer-1.0` — Probes a media file/URI and reports streams, duration and metadata.
- `lib/gstreamer/bin/gst-typefind-1.0` — Detects the media type of a file/URI.
- `lib/gstreamer/bin/gst-play-1.0` — Simple playbin-based media player.
- `lib/gstreamer/bin/gst-device-monitor-1.0` — Monitors media devices (hotplug) via GStreamer.
- `lib/gstreamer/bin/nvt-mmplayer` — Interactive GStreamer playback test tool: keyboard controls for play/pause/resume/stop/speed and a dual-decoder mode.
- `lib/gstreamer/libexec/gstreamer-1.0/gst-plugin-scanner` — Helper that scans and caches the GStreamer plugin registry.
- `gstreamer.sh` — Launcher that sets up the GStreamer environment and starts `script_network.sh`.

## 3. Stock — network, flash & system tools

- `bsa_server` — Bluetooth BSA stack daemon: opens `/dev/btusb0` and `bt-hh`/`bt-avk` FIFOs; registers HID/PAN/HFP services.
- `bcmdl` — Broadcom firmware-download utility for USB dongles; loads `BCM20702_configdata_10dBm_BT_5.0.hcd` into the BT adapter.
- `hostapd` — Wi-Fi access-point / WPA2 authenticator (v2.8), for AP / Wi-Fi Direct mode.
- `wpa_supplicant` + `wpa_cli` — Wi-Fi client supplicant and its CLI (station mode).
- `iptables` — Linux packet-filter / firewall tool used by the network setup scripts.
- `nvt_trigger_update` — Static Novatek firmware-update trigger (strings reference `sfup`/SPI-flash registers).
- `nvt_reboot` — Novatek reboot helper (`-k` new kernel, Ctrl-Alt-Del toggles).
- `bin/iperf` — Network bandwidth/throughput benchmark (client and server modes).
- `bin/ntfs-3g` — FUSE driver for read/write NTFS (e.g. USB sticks).
- `bin/rpm` / `usr/bin/rpm2cpio` — RPM package query / archive extraction (BusyBox applets).
- `sbin/mkfs.ext4` — Standalone ext4 filesystem formatter.
- `usr/sbin/bootlogo` — Fast-boot logo tool: JPEG decode to the framebuffer (`Closed_JPEG_Decode`, `FastLogoInfo_*`, `FLB_*`).
- `usr/sbin/pcbconfig` — Reads/writes the PCB version via `/dev/mem` and register-map access (`-p /conf/pcbver`).
- `bin/gdbserver` — GNU remote debugging stub (rootfs copy; `vendor/gdb` is the full debugger).
- `gdb` (in `/vendor`) — Full GNU debugger shipped on device.
- `ldconfig` — Dynamic linker cache updater (run at boot).
- `dwelf` / `rmelf` — Developer scripts to install / remove a replacement `aurora.elf` from USB (MD5-checked).
- `sbin/fbsplash` — BusyBox framebuffer splash; draws directly to `/dev/fb0..2` from a root shell.

### MTD / UBI / NAND utilities (rootfs)

- `usr/sbin/flash_erase` — Erases NAND flash eraseblocks.
- `usr/sbin/nanddump` — Reads NAND flash (raw/OOB) to a file.
- `usr/sbin/nandwrite` — Writes data to NAND flash.
- `usr/sbin/mtdinfo` — Reports MTD device/partition geometry.
- `usr/sbin/mkfs.ubifs` — Builds a UBIFS image.
- `usr/sbin/ubinize` — Builds a UBI image from UBIFS sections.
- `usr/sbin/ubiattach` / `usr/sbin/ubidetach` — Attaches / detaches a UBI device to an MTD partition.
- `usr/sbin/ubiblock` — Creates a read-only block device from a UBI volume (how `/vendor` is mounted).
- `usr/sbin/ubinfo` — Reports UBI devices and volumes.
- `usr/sbin/ubiformat` — Formats an MTD partition for UBI.
- `usr/sbin/ubimkvol` / `usr/sbin/ubirmvol` — Creates / removes UBI volumes.
- `usr/sbin/ubirename` — Renames UBI volumes.
- `usr/sbin/ubiupdatevol` — Writes a UBI volume (used by the USB update scripts).
- `usr/sbin/ubicrc32` — Computes/verifies UBI CRC32 checksums.

### BusyBox userland

- `busybox` — One 708,460-byte ELF; ~340 names in `/bin`, `/sbin`, `/usr/bin`, `/usr/sbin` are **symlinks to it**, not separate binaries (`busybox --list` shows them all).
  - Shells / scripts: `sh`, `ash`, `hush`, `awk`, `sed`, `grep`, `find`, `xargs`, `sort`, `tee`, `seq`, `timeout`, `crontab`.
  - Files / archives: `ls`, `cp`, `mv`, `rm`, `dd`, `tar`, `gzip`, `gunzip`, `bzip2`, `xz`, `unzip`, `cpio`, `rpm`, `md5sum`, `sha256sum`, `hexdump`, `od`, `strings`.
  - Network: `wget`, `nc`, `telnet`, `tftp`, `ftpget`, `ftpput`, `ping`, `traceroute`, `nslookup`, `netstat`, `ifconfig`, `ip`, `route`, `udhcpc`, `udhcpd`, `httpd`, `ftpd`, `tftpd`, `telnetd`, `inetd`, `brctl`, `arp`, `arping`.
  - System: `mount`, `umount`, `losetup`, `mdev`, `insmod`, `modprobe`, `lsmod`, `depmod`, `sysctl`, `dmesg`, `ps`, `top`, `kill`, `killall`, `pkill`, `pgrep`, `chroot`, `pivot_root`, `switch_root`, `run-parts`, `start-stop-daemon`, `watchdog`, `reboot`, `halt`, `poweroff`.
  - Hardware/media: `fbset`, `fbsplash`, `setfont`, `loadfont`, `beep`, `i2cdetect`, `i2cget`, `i2cset`, `i2cdump`, `hdparm`, `fdisk`, `mkfs.vfat`, `mke2fs`, `swapon`, `blockdev`, `blkid`, `devmem`, `lspci`, `lsusb`.
  - `init` / `linuxrc` — symlinks to BusyBox; the system's PID 1 and installer entry point.

### Kernel modules (`.ko` — binary, not executable)

- Display/GPU: `mali.ko`, `fusion.ko`, `PreInit.ko`, `PreTcon.ko`, `ntkdriver_dovi.ko` (Dolby Vision, in `ap1`), `kteeclient.ko`.
- NVT media: `ntkndp_pq.ko`, `ntkndpalsa.ko`, `ntkndpci.ko`, `ntkndpcodec.ko`, `ntkndpdemod.ko`, `ntkndpdrm.ko`, `ntkndpextin.ko`, `ntkndphdmi.ko`, `ntkndphdmiswitch.ko`, `ntkndptsd.ko`, `ntkndptuner.ko` — demux/codec/HDMI/tuner/DRM/PQ blocks.
- Network: `ntkethmac.ko` (Synopsys MAC), `mt7662u_sta.ko` (MediaTek Wi-Fi), `cifs.ko`, `nfs.ko`/`nfsv2.ko`/`nfsv3.ko`/`nfsv4.ko`, `sunrpc.ko`, `lockd.ko`, `dns_resolver.ko`, `bridge` helpers.
- Bluetooth: `btusb.ko`, `bthid.ko`.
- USB/storage: `usbcore.ko`, `usb-common.ko`, `ehci-hcd.ko`, `xhci-hcd.ko`, `xhci-nvt.ko`, `usb-storage.ko`, `usbhid.ko`.
- Audio: `snd-hwdep.ko`, `snd-usb-audio.ko`, `snd-usbmidi-lib.ko`.

## 4. Payload — added by the USB-injection jailbreak

- `opentv_shim` — Tiny shim launched in place of `idtv`; restores the environment and `exec`s the real `aurora.elf` (in `/vendor`, so baked into the local backup).
- `opentv_payload` — Keeper script: restores ~80 env exports, mounts `/dev/pts`, starts `telnetd` on :23 and `nc` on :2323. **Running**.
- `opentv_payload.bin` — Staged 374 KB ELF build of the payload; **not** executable (`-rw-rw-rw-`) — the active `opentv_payload` is the 6.3 KB shell script.
- `usr/sbin/telnetd` + `usr/bin/nc` — The root-shell listeners. **Running** (PIDs 1807, 1827).

## 5. User-installed — Dropbear SSH (`/conf/dropbear`, mirrored in `/buffer/conf_backup`)

- `dropbear` — Small SSH server; listens on :22 (telnet :23 left untouched).
- `dbclient` — SSH client.
- `scp` — File copy over SSH.
- `dropbearkey` — Generates host/user SSH keys.
- `install.sh` — Installs to `/conf/dropbear`, generates keys, installs `authorized_keys`, starts server + keeper.
- `start-on-tv.sh` — Starts/restarts Dropbear on the TV.
- `README-dropbear.md` — Bundled usage notes.

## 6. User-installed — OpenTV port (`/conf/opentv-port`, mirrored in `/buffer/conf_backup`)

- `otv_port` — Experimental OpenTV userspace sidecar; renders a DirectFB/sawman overlay (or `--fbdev`) alongside stock `aurora.elf`, probes UART IR and optionally kicks `/dev/watchdog`.
- `ndal_wdt_keep` — Experimental NDAL STBC watchdog helper (dlsym-only; `--kick` is risky without proper context).
- `send_cmd` — Sends commands to the running `otv_port` via a Unix datagram socket at `/tmp/otv_port.sock`.
- `probe_dfb` — Minimal DirectFB probe: joins the existing fusion/DirectFB session by symbol lookup.
- `probe_dfb_draw` — Draws a test pattern through DirectFB.
- `probe_dfb_overlay` / `probe_dfb_overlay2` — Tests DirectFB overlay surfaces (two iterations).
- `probe_dfb_v2` / `probe_dfb_v3` — Later revisions of the DirectFB init/probe test.
- `probe_dfb_window` / `probe_dfb_window2` / `probe_dfb_window3` — Creates and draws into DirectFB windows (successive variants).
- `probe_dfb_window_desc` — Probes the `DFBWindowDescription` struct layout used for the on-top overlay.
- `probe_dfb_window_draw` / `probe_dfb_window_draw2` — Draws into a DirectFB window (two variants).
- `probe_dfb_window_safe` — Conservative window variant that avoids the observed reboot states.
- `probe_dfb_window_vis` — Checks window visibility/stacking on the primary layer.
- `probe_ndal` / `probe_ndal_v2` / `probe_ndal_v3` — Probe the Novatek NDAL platform libraries (three iterations).
- `installer.sh` — Installs the kit to `/conf/opentv-port` and can add a guarded auto-load hook to `opentv_payload`.
- `run-on-tv.sh` — Manual runner for sidecar / takeover modes.

## 7. User-installed — APT / dpkg (`/mtd_rwarea/opt/apt`, mirrored in `/buffer/opt/apt`)

The `bin/` entries are wrappers; `bin/.real/` holds the actual ELF binaries. `*.tv` are TV-specific wrapper variants.

- `apt` / `apt.tv` — Package-management front-end (wrapper + TV variant).
- `apt-get` / `apt-get.tv` — Installs/removes/updates packages.
- `apt-cache` / `apt-cache.tv` — Queries the package cache.
- `apt-config` / `apt-config.tv` — Reads APT configuration.
- `apt-cdrom` — Adds a CD-ROM source.
- `apt-extracttemplates` — Extracts debconf templates from `.deb` files.
- `apt-ftparchive` / `apt-ftparchive.tv` — Generates package indexes.
- `apt-mark` / `apt-mark.tv` — Marks packages manual/auto/hold.
- `apt-sortpkgs` — Sorts package index files.
- `apt-run` — Convenience wrapper that runs APT with the bundled environment.
- `apt-helper` (in `lib/apt/`) — Internal APT helper.
- `dpkg` / `dpkg.tv` — Low-level `.deb` package installer.
- `dpkg-deb` / `dpkg-deb.tv` — Packs/unpacks/inspects `.deb` archives.
- `dpkg-query` / `dpkg-query.tv` — Queries the installed-package database.
- `dpkg-split` — Splits/merges large `.deb` packages.
- `dpkg-trigger` — Fires dpkg triggers.
- `gpgv` / `gpgv.tv` — Verifies OpenPGP signatures of package indexes.
- `bin/.real/apt`, `apt-get`, `apt-cache`, `apt-cdrom`, `apt-config`, `apt-extracttemplates`, `apt-ftparchive`, `apt-mark`, `apt-sortpkgs`, `dpkg`, `dpkg-deb`, `dpkg-query`, `dpkg-split`, `dpkg-trigger` — The 14 actual statically/bundled-linked binaries behind the wrappers.
- `lib/apt/methods/` — APT transport helpers: `cdrom`, `copy`, `file`, `ftp`, `gpgv`, `gzip`, `http`, `mirror`, `rred`, `rsh` (one per source scheme).
- `lib/apt/solvers/` — `apt` (internal dependency solver), `dump` (solver dump/debug tool).
- `lib/dpkg/methods/apt/` — `install`, `setup`, `update` (dpkg/APT integration helpers).
- `activate.sh` — Adds `/mtd_rwarea/opt/apt/bin` to `PATH` for the current shell.

## 8. Referenced in `nvt.app.ini` but NOT available

- `com.nvt.ntts/nvttts` — Audio/TTTS service; `ntts=n` (disabled) and the binary is absent from FW and TV.
- `com.nvt.dfb_demo1` / `com.nvt.dfb_demo2` — `demo1=n`, `demo2=n`; demo binaries absent.

## Cross-check summary

| Group | In unpacked FW | On live TV | Notes |
|---|---|---|---|
| appmgr, aurora (idtv), privserver | yes | yes | running |
| opera browser (omi_worker), samba/cidclient | yes | yes | running |
| netflix, amazon/ignition, cobalt/youtube, dialserver | yes | yes | on demand |
| GStreamer utilities, MTD/UBI tools, BusyBox, `.ko` modules | yes | yes | stock |
| `opentv_shim` | yes (post-jailbreak backup) | yes | payload |
| `opentv_payload`, `telnetd`, `nc` | no | yes | payload |
| Dropbear SSH tools | no | yes | user-installed |
| OpenTV port tools + probes | no | yes | user-installed |
| APT / dpkg bundle | no | yes | user-installed |
| ntts, demo1, demo2 | no | no | disabled, absent |
