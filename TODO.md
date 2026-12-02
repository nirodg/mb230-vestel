# TODO

## Map all remote IR buttons — DONE (firmware-derived keytable)

**Status:** complete — the authoritative keytable was reverse-engineered from the
firmware (not empirical mapping), which is better than pressing buttons.

The full Vestel RC decode chain was RE'd (Ghidra 12.1.4) and the live
`mapVestelKey` table was dumped from `aurora.elf` via ptrace: 50 command bytes →
ice key id (512..653) + name, cross-referenced with `ice_keymapping_db.xml` and
the key-name array @ `0x016ea904`.

- **Command byte → key id → name table:** `stage1/launcher/vestel_keys.h`
  (142-entry `VESTEL_KEY_TABLE` + `VESTEL_KEY_NAMES`, plus `vestel_cmd_to_keyid()`).
- **Native decoder:** `stage1/launcher/ir_probe.c` (opens `/dev/ttyS2`, parses
  `FF FF <cmd> <v0..v3>` frames, maps command → key name). Full protocol in
  `.session-guardian/CURRENT_STATE.md`.
- **Integration** (fold into the launcher's `input_uart.c`, drop mempatch) is
  tracked as the remaining step — see the *OpenTV tasks* list below.

E.g. Up=0x14, Down=0x13, Left=0x15, Right=0x16, Select/OK=0x35, Power=0x0c,
VolUp=0x10, VolDown=0x11, Mute=0x0d, Menu=0x30, Exit=0x0a, Info=0x12, EPG=0x2f,
0-9=0x00-0x09.

## OpenTV remaining tasks (ordered least → most effort)

- [x] Refresh stale docs (this file + `.session-guardian/CURRENT_STATE.md`)
- [x] **Verify video playback on-device** — `media.c` is compiled+linked; just
      run `promo.mp4` and confirm decode/display (test-only).
- [x] **Integrate WDT keeper into the launcher** — fold the `FreshWDT` ioctl on
      `/dev/video28` (`wdt_native.c`) into the launcher main loop (tiny loop).
- [x] **Integrate native IR decoder** — wire `/dev/ttyS2` + `vestel_keys.h` into
      `input_uart.c` (replace mempatch); add ice-key-id → `GWK_*` mapping. T6-
      coupled (aurora owns `/dev/ttyS2` until it is gone).
- [ ] **Settings / network backend** — replace `sys.c`/network `mock`; PQ/panel/
      power need NDAL (below).
- [ ] **NDAL display bring-up** — replicate `_hal_video_drm_kms_init` (DRM/KMS
      mode-set on `/dev/dri/card0`) so OpenTV modes the panel itself (kills the
      45 s aurora settle). The T6 blocker + dependency for live TV / PQ / power.
- [ ] **Live TV** — `/dev/dvb/adapter*` tuner + `Hal_Demux_CI_Init` demux +
      decode-to-panel (blocked on NDAL bring-up).

## Optional / deferred

- [ ] **Reverse the proprietary GPU stack for hardware rendering** — the Open TV
      UI currently rasterises on the CPU (software, XRGB8888 into a DirectFB
      surface). The SoC has a Novatek NVTGA GPU (DirectFB/Graphics: "Novatek
      NVTGA GPU 1.0" + `libmali` GLES blobs in the vendor image). Goal: a
      `kms-gles2`-style gateway backend that renders the UI through the vendor
      GLES (GBM/EGL or DirectFB GL) so frames are composited on the GPU.
      Sub-tasks:
      - [ ] Inventory the vendor GL stack (`libmali.so`, `libEGL`/`libGLESv2`,
            `/dev/ntkgpu`, DirectFB `gfxdrivers`) in `squash_ap0`.
      - [ ] Determine the render path aurora uses (DirectFB GL surface? EGL on
            DirectFB? raw ntkgpu ioctls?).
      - [ ] Prototype an EGL-on-DirectFB / GLES context that blits the UI
            texture, benchmark vs the CPU rasteriser.
      - [ ] Implement `gw_display` GLES backend behind the same API
            (`device.conf [display] backend = gles2`), keeping the CPU path as
            fallback.
      - [ ] No proprietary blobs may be *required* — keep CPU rendering the
            default; GLES is an optional accelerator (Open TV design rule).

### Notes / constraints

- The mempatch is in-memory only and address-pinned to this firmware build
  (`aurora.elf` sha256 `c7f1c7b5…6084b`); re-apply after aurora restart.
- Keep `mempatch restore` / reboot as the recovery path while testing.
- DVB/HDMI-CEC and the front-panel keypad may generate codes through other
  paths (`ice_LocalKeyEventGetThread`); the remote table above is UART-IR only.
