# Current State (VERIFIED vs planned)

## VERIFIED (on-device, Dec 2026)
- **Phase A boot**: `/conf/opentv_supervisor.sh` is the drop-in idtv replacement — forks stock `aurora.elf` (liveness) + `exec`s `run-otv.sh` → `otv-launcher` (OpenTV UI). Deployed via editing `/conf/opentv_payload` final exec. Crash-guard (`/conf/opentv_boot.count`) self-heals boot-loops.
- **Native FPS → 25 FPS** (from 15): `display_gles2.c` damage-rect upload + `eglSwapInterval(1)`. Committed + pushed.
- **Audio**: ALSA music works (`audio_alsa.c`); DSP offload `off` (kernel `EPERM` on compr START).
- **Input**: IR via `mempatch` (ptrace hook of `aurora.elf` `FUN_00761cf8`) → `/tmp/otv_port.sock` → `input_uart.c`. Works but FRAGILE (volatile, re-applied on aurora restart).
- **Display**: Mali-G51 EGL/GLES2 on fbdev, fullscreen over aurora.

## RE findings (Ghidra 12.1.4 headless, direct — REA MCP provider is version-mismatched)
- **WDT (T3) — RESOLVED**: `NDAL_VideoExt_STBC_FreshWDT` = `ioctl(fd, 0xc0185647 /* G_EXT_CTRLS */, {ctrl_class=0xf170000, count=1, controls=[{id=0x0f170f0e, size=1, ptr→0}]})`. **The real STBC node is `/dev/video28`** — VERIFIED on-device: killing aurora + looping this ioctl on `/dev/video28` keeps the TV up past the ~120s window (uptime 138→319s). `/dev/ntkstbc` and `/dev/ndp_hwmem` also accept the control (QUERYCTRL=0) but kicking ONLY those does NOT hold the WDT (reboots). The kernel side is the `[PLAT_WDT]` thread. `StopWDT`=ctrl 0xf170f12, `SetWDT(timeout)`=ctrl 0xf170f13 (S_EXT_CTRLS 0xc0185648, size=1+2). `wdt_native.c` now defaults to `/dev/video28`; struct is 20-byte ext_control + 24-byte ext_controls (modern V4L2, request_fd).
- **IR (T4) — FULLY RE'd + keytable extracted**: decode chain (complete) =
  - `open("/dev/ttyS2", O_RDWR)`, serial `c_cflag=0x18b2` = 115200 8N1 CLOCAL CREAD.
  - frame `FF FF <cmd> <v0 v1 v2 v3>` (7 bytes); `cmd='P'`(0x50)=press, `'^'`(0x5e)=release.
  - `raw = v0<<24|v1<<16|v2<<8|v3`; `command = raw&0xff = v3`; `address = (raw>>8)&0xff = v2`.
  - `mapVestelKey(command)` → key id (512..653) or 753. Table `uint16_t[654]` @ **0x18768ec** (`.bss`), populated at runtime by `_profileloadkeydefinitions` (0x761580): `memset(0xff,1308)` then `table[key] = reverse_byte(Profile_GetRemoteControllerCode(name))` for key 512..653 (142 keys; name array @ 0x016ea904). `reverse_byte` (0x7613cc) = 8-bit bit-reversal. `Profile_GetRemoteControllerCode` (0xc34c88) = `sprintf("RemoteControl/%s",name)` → `getProfile("hwprofile", ...)`.
  - **Live table dumped** via ptrace (`dump_mem 1829 0x18768ec 1308`) → 50 non-0xff command bytes. Full command→key table is in `stage1/launcher/vestel_keys.h` (command byte → key id + name). E.g. Up=0x14, Down=0x13, Left=0x15, Right=0x16, Select/OK=0x35, Power=0x0c, VolUp=0x10, VolDown=0x11, Mute=0x0d, Menu=0x30, Exit=0x0a, Info=0x12, EPG=0x2f, 0-9=0x00-0x09. Native decoder (`ir_probe.c` + `vestel_keys.h`) is complete — no aurora/mempatch needed.
- **NDAL init (libNDAL3.so)**: `Hal_Video_Init` → `Hal_Video_DrmInit` → `_hal_video_drm_kms_init` (DRM/KMS mode-set over `/dev/dri/card0`: GetResources→GetConnector→GetEncoder→SetPlaneInfo×9). This is the **display bring-up** the 45s settle waits for. Live TV = `/dev/dvb/adapter*` + `Hal_Demux_CI_Init`. Audio DSP = `/dev/snd/comprC*`.

## BLOCKED / gaps
- **Video decode**: ✅ WIRED — `media.c` (FFmpeg) is compiled + `otv-launcher` links `libavcodec.so.58`/`libavformat`/`libswscale` (rpath `/lib/opera`); `media_stub.c` is dead code. Test file `promo.mp4` present in `/buffer/opentv-port/media`. Needs on-device playback verify.
- **Live TV**: no NDAL video pipeline yet (tuner/HDMI → panel).
- **Settings**: `sys.c` mock; network backend `mock`. PQ/panel/power need NDAL.
- **NDAL init**: the shared blocker for WDT/PQ/live-TV.

## Files touched (recent)
- `stage1/launcher/`: aurora.c (supervisor), wdt_*.c, stbc_ctrls.c, opentv_supervisor.sh, wdt_probe/native binaries.
- `stage1/REPLACE_AURORA.md`, `stage1/uboot/make_ap0_replace.sh`, `ap0_write_replace.scr.TEMPLATE`.
- submodule `mb230-gateway/display_gles2.c`, `Makefile` (`-DMESA_EGL_NO_X11_HEADERS`), `deploy.py` (nc stdin+timeout fix), `docs/PERFORMANCE.md`.
- nested `open-tv-launcher`: `act.c`/`sys.c` (`g_dirty`→`scene_mark_dirty`), `main.c`/`gfx.c`/`scene.c`/`ui.h` (damage-rect).

## Git
Pushed: main `opentv-stage1` @ 839a696; submodule `mb230-tools` @ 43c6b71; nested `open-tv-launcher` @ 46e98c7 (branch mb230-gles).

## TV access
`telnet 192.168.0.177 23` or one-shot `nc 192.168.0.177 2323` (root shell). Recovery: U-Boot USB (hold OK) + `stage1/uboot/*.scr`. Rollback: `/conf/opentv_payload.bak.preopentv`.
