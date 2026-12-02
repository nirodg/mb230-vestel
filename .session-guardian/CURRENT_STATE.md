# Current State (VERIFIED vs planned)

## VERIFIED (on-device, Dec 2026)
- **Phase A boot**: `/conf/opentv_supervisor.sh` is the drop-in idtv replacement — forks stock `aurora.elf` (liveness) + `exec`s `run-otv.sh` → `otv-launcher` (OpenTV UI). Deployed via editing `/conf/opentv_payload` final exec. Crash-guard (`/conf/opentv_boot.count`) self-heals boot-loops.
- **Native FPS → 25 FPS** (from 15): `display_gles2.c` damage-rect upload + `eglSwapInterval(1)`. Committed + pushed.
- **Audio**: ALSA music works (`audio_alsa.c`); DSP offload `off` (kernel `EPERM` on compr START).
- **Input**: IR via `mempatch` (ptrace hook of `aurora.elf` `FUN_00761cf8`) → `/tmp/otv_port.sock` → `input_uart.c`. Works but FRAGILE (volatile, re-applied on aurora restart).
- **Display**: Mali-G51 EGL/GLES2 on fbdev, fullscreen over aurora.

## RE findings (Ghidra 12.1.4 headless, direct — REA MCP provider is version-mismatched)
- **WDT (T3)**: stock kicks it via `ioctl(fd, VIDIOC_S_EXT_CTRLS 0xc0185647, {ctrl_class=0xf170000, ctrl id=0x0f170f0e, size=1, ptr→byte0})`. `libNDAL_EX.so` `NDAL_VideoExt_OpenDevice` opens **`/dev/video%i`** (only device-path format string in the lib) and stores the fd; the STBC functions send the ioctl on that fd. BUT: QUERYCTRL of 0xf170f0e on every `/dev/video*` node returns EINVAL, while `/dev/ntkstbc`+`/dev/ndp_hwmem` return OK-with-empty-data (stub). Native `S_EXT_CTRLS` on `/dev/ntkstbc` returns 0 but does NOT hold the WDT (TV rebooted ~120s after aurora kill, twice). **Still open: which exact `/dev/videoN` owns the real control, and whether `SetWDT`(0xf170f13) must run first.**
- **IR (T4) — FULLY RE'd**: protocol =
  - `open("/dev/ttyS2", O_RDWR)`, serial `c_cflag=0x18b2` = 115200 8N1 CLOCAL CREAD.
  - frames `FF FF <cmd> <4-byte BE value>`; `cmd='P'`(0x50)=press, `'^'`(0x5e)=release.
  - `FUN_00761880(protocol=1, raw)`: `command = raw&0xff`, `address = (raw>>8)&0xff`.
  - `mapVestelKey(command)` → key id; its table is **runtime-built** (pointer 0x18768ec → `.bss`), i.e. populated from `ice_keymapping_db.xml` (KeyString→KeyValue; KeyValue=key id, e.g. VolumeUp=544, Exit=528). So a native decoder reads `/dev/ttyS2` + parses frames + maps via the XML — no aurora/mempatch.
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
