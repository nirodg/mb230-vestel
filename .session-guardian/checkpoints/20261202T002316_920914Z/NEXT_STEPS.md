# Next Steps (prioritized)

## Now (goal: "TV runs smoothly")
1. **Native IR (T4)** — remove the fragile mempatch/aurora dependency. Decompile `libdirectfb_nvt_uart_ir.so` to find the `/dev/ttyS2` reader; then reuse it (dlopen) OR read raw + run our own `FUN_00761880` + `mapVestelKey`. Replaces `input_uart.c`'s mempatch.
2. **Video decode (Phase 1)** — wire real `ui/media.c` (FFmpeg) instead of `media_stub.c`, build against `/lib/opera/libavcodec.so.58` + ffmpeg-4.0.2 headers (in `/tmp/opencode/vendor-ffmpeg`). "Video actually plays."
3. **Custom app launch (Phase 2)** — `act.c` `act_fire("open:X")` → fork/exec from `/buffer/opentv-port/apps/`.

## Then (needs NDAL init)
4. **Working settings** — NDAL-free: network (ntkethmac.ko/mt7662u_sta.ko + udhcpc/wpa_supplicant), sound routing, storage. NDAL: resolution/picture/backlight (PQ), power/sleep (STBC).
5. **Live TV (Phase 5)** — HDMI pass-through (simpler) or DVB (harder). NDAL video pipeline RE.
6. **WDT (T3) finish** — pin the exact STBC control encoding so the native ioctl actually holds the WDT.

## Tooling / infra
- **REA/Ghidra fix**: point MCP Ghidra at 12.1.4 (`~/.zshrc` PATH has 12.2; also `~/.config/opencode/opencode.json` `rea-agents@6.5.0`). I've been using `analyzeHeadless` (12.1.4) directly with `JAVA_HOME=java-21`.

## Parking lot (out of scope for now)
- On-screen keyboard (core Task 17).
- Store app / F-Droid-style sources.
- DRM (PlayReady/Marlin) — out of scope permanently.
