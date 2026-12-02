# Current State (VERIFIED vs planned)

## VERIFIED (on-device, Dec 2026)
- **Phase A boot**: `/conf/opentv_supervisor.sh` is the drop-in idtv replacement — forks stock `aurora.elf` (liveness) + `exec`s `run-otv.sh` → `otv-launcher` (OpenTV UI). Deployed via editing `/conf/opentv_payload` final exec. Crash-guard (`/conf/opentv_boot.count`) self-heals boot-loops.
- **Native FPS → 25 FPS** (from 15): `display_gles2.c` damage-rect upload + `eglSwapInterval(1)`. Committed + pushed.
- **Audio**: ALSA music works (`audio_alsa.c`); DSP offload `off` (kernel `EPERM` on compr START).
- **Input**: IR via `mempatch` (ptrace hook of `aurora.elf` `FUN_00761cf8`) → `/tmp/otv_port.sock` → `input_uart.c`. Works but FRAGILE (volatile, re-applied on aurora restart).
- **Display**: Mali-G51 EGL/GLES2 on fbdev, fullscreen over aurora.

## RE findings (Ghidra 12.1.4 headless, direct — REA MCP provider is version-mismatched)
- **WDT (T3)**: stock kicks it via `ioctl(/dev/ntkstbc, VIDIOC_S_EXT_CTRLS 0xc0185647, {ctrl_class=0xf170000, ctrl id=0x0f170f0e})` (from `libNDAL_EX.so`). Native ioctl returns 0 but does NOT hold the WDT (TV reboots ~120s after aurora kill) — STBC `QUERYCTRL` is a stub; exact control encoding/device still unknown.
- **IR (T4)**: decode chain mapped — `DEV_Uart_GetKey` (FIFO pop) → `FUN_00761880` (protocol→command/address) → `mapVestelKey` (654-entry cmd→key table) → `FUN_00761cf8` (dispatch). Remaining unknown: the raw UART reader `libdirectfb_nvt_uart_ir.so` (`/dev/ttyS2` → protocol/raw).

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
