# Project: OpenTV on Vestel MB230 (Horizon 50HL7530U/B)

## Purpose
Run the OpenTV launcher (an open-source Android-TV-style UI) natively on a Vestel 17MB230 TV (Novatek NT72671/NT72673, 4× Cortex-A7 ARMv7, Linux 4.9 "Kylo", Mali GPU) — eventually replacing the stock `aurora.elf` app. Debloat + custom apps + longer device life.

## Users / outcomes
- Owner (nirodg/dorin) — hack their own TV; share the method with the community.
- Outcome wanted: OpenTV boots as the TV experience, apps work (video, music, live TV), settings actually drive hardware.

## Current phase
**Phase A deployed** — OpenTV runs as the foreground idtv app; stock aurora is kept alive in the background purely for liveness (MCU watchdog + appmgr). Native FPS achieved (25 FPS). Next: remove aurora entirely (T3/T4/T5) and wire the real apps (video/live-TV/settings).

## Architecture (CyanogenMod model)
- **Portable core** `usb-injection/tools/opentv-port/open-tv-launcher` — the whole GUI (QEMU-verified). Untouched per-device.
- **Porting layer** `usb-injection/tools/opentv-port/mb230-gateway` — the only per-device code: implements `gateway.h` against stock vendor libs (libmali, NDAL, ALSA, ffmpeg).
- **Kernel/vendor libs** — locked (secure boot). Reused in place.
