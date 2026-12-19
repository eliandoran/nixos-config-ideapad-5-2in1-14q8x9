# Video decoding

State on 2026-11-17: the hardware video decoder (Iris), what it decodes, how it was tested, and what can use it. Its driver, `qcom_iris`, is blacklisted: with it loaded, the display controller hangs on the internal panel (see "The display hang" below). Everything else here was measured before the blacklist was restored, and describes what the driver does when it is allowed to load.

Claims are marked **measured** (on the 83GH), **read** (from source code or another project) or **inferred**.

## The decoder

- The SoC's video block is at `aa00000`, `video-codec@aa00000` in the device tree, compatible `qcom,x1p42100-iris`, enabled, with `firmware-name` pointing at `qcvss8380_pa.mbn` under the Lenovo firmware directory ([`docs/firmware.md`](firmware.md)). **Measured** (`/proc/device-tree`).
- The stock kernel's `qcom_iris` (7.3.4) matches `qcom,x1p42100-iris`, along with `qcom,sm8550-iris` and `qcom,sm8650-iris`; not `qcom,x1e80100-iris`. **Read** (`modinfo`).
- It registers two V4L2 memory-to-memory devices, `Iris Decoder` and `Iris Encoder`. The decoder takes H.264, HEVC, VP9 and AV1, and outputs `NV12`, `P010` (10-bit) and Qualcomm's compressed `Q08C` and `Q10C`. **Measured** (`v4l2-ctl --list-formats-out` and `--list-formats`).
- The driver loads its firmware on the first open of a device, not at probe (`iris_vidc.c` → `iris_core_init()` → `iris_fw_load()`). Without the firmware the devices appear and opening them fails; boot is not affected. **Read** in the 7.3.4 source.
- `platform.nix` blacklists `qcom_iris`. x1e-nixos-config does the same, for kernel crashes on the X1E80100 laptops; here the reason is the display hang below. The blacklist was lifted on 2026-11-17 after the tests in the next section, and restored the same day.

## How it was tested

On the 83GH, kernel 7.3.4 (with the kernel fixes and the trimmed configuration; neither touches the video driver), 2026-11-16 and 17. **Measured.**

- Correctness: short clips decoded by Iris and by FFmpeg in software, and the frames compared byte for byte. Through FFmpeg's V4L2 decoders (`*_v4l2m2m`), with per-frame checksums: H.264, HEVC and VP9 in 8 bits, 300 frames each, all identical. Through GStreamer's (`v4l2h264dec`, `v4l2h265dec`, `v4l2vp9dec`, `v4l2av1dec`), with the output converted to planar 10-bit with `videoconvert dither=none` (its default dithering changes the low bit of luma): H.264, VP9 and AV1 in 8 bits and HEVC, VP9 and AV1 in 10 bits, all identical.
- Load: the first 57 s of an HDR10 VP9 stream (1080p, 60 frames per second, 3445 frames) decoded ten times in a row through GStreamer, without an error: 2.0 s of CPU per run against 15.2 s for FFmpeg in software, at four times real time.
- Suspend: two suspends (`deep`) with the module loaded, the second with the firmware running, each followed by H.264 8-bit, VP9 10-bit and AV1 10-bit decodes, all identical to software. Nothing from the driver in the kernel log, at any point.
- FFmpeg logged "driver decode error" four times on the 8-bit VP9 clip, with every frame still correct; GStreamer, on the same clip, logged nothing. Not explained.
- These tests watched the decoder, not the display. The display hang below was not seen during them; it was found once the driver loaded at every boot.

## The display hang

With `qcom_iris` loaded, the display controller hangs on the internal panel at a random time after boot, whether or not anything decodes. **Measured.**

- What is seen: the panel turns solid blue and stays so; the rest of the system runs on. Blue is the display controller's underrun colour. **Inferred** from the colour and the log.
- What the kernel logs, repeating until reboot: `hw recovery is not complete for ctl:1`, `[dpu error]enc48 intf5 ctl 1 reset failure: -22`, `vblank timeout`, `wait for commit done returned -110`, `enc48 frame done timeout`. The first line means the control block of the panel's pipeline is stuck in hardware error recovery, which is how the display controller reacts to an underrun on its interface.
- How often: of the 15 boots with the driver loaded, 12 hung, between 16 and 419 s after boot; the 3 that did not were ended after 55 to 84 s. Of the 8 boots with it blacklisted, none hung, the longest running 35 minutes. Every hang was on generations built after the blacklist was lifted, and the first came 21 minutes after that change. 2026-11-16 and 17, kernel 7.3.4.
- Not the cause, each ruled out by a hang without it: the kernel fixes and the trimmed configuration (it hung on the stock kernel from the binary cache), a Plymouth boot splash, the accelerometers (`hardware.ideapad-83gh.sensors`, and GNOME's automatic brightness with them), the BIOS and the Lenovo firmware (the same in boots that hung and boots that did not).
- Unloading the driver (`modprobe -r qcom_iris`) in a running session did not help: the display hung 77 s later. It has to be kept from binding at boot.
- What recovers the screen without a reboot: a suspend and resume. Switching to another virtual terminal and back does not, and mutter's own blanking cannot be asked for, as mutter is blocked waiting on the hung display. The display controller's register snapshot (devcoredump) at a hang was kept outside the repository.

Why, **inferred**, not tested. When the driver binds the video block, the providers that waited for it can run their `sync_state`, and Qualcomm's interconnect, clock and RPMh power-domain providers keep their boot-time maximum votes until then. With the driver blacklisted, the kernel logs seven providers still waiting on `aa00000.video-codec`: the interconnects `interconnect-1`, `1600000`, `1780000` and `26400000`, the global and video clock controllers, and the RPMh power domains, which include the multimedia rail the display controller runs on. In the boots with the driver loaded, none waited on it. So the likely sequence is: the driver binds, the boot-time floors are dropped, the display controller is left with its own bandwidth and voltage votes, and on this machine those are not always enough, so the panel's interface underruns. If that holds, the fault is in the display driver's votes on this SoC, and Iris only exposes it.

To test that: keep the driver blacklisted and let `sync_state` run anyway, with `fw_devlink.sync_state=timeout` on the kernel command line. If the panel then hangs the same way, the dropped floors are the cause.

## What uses it

With the driver blacklisted, nothing: decoding is in software. What follows is what used it while it loaded.

- FFmpeg, and mpv with `--hwdec=v4l2m2m-copy`, for 8-bit H.264, HEVC and VP9. On an 8-bit H.264 clip in mpv, CPU time fell from 8.2 s to 2.4 s over 30 s of 1080p at 60 frames per second. **Measured.**
- Not FFmpeg for 10 bits: its V4L2 wrapper asks for `NV12` whatever the stream's depth, the driver refuses a 10-bit stream in that format ("capture buffer initialization (Invalid argument)"), and FFmpeg falls back to software. So HDR video in mpv is still decoded in software. **Measured.**
- GStreamer's V4L2 decoders handle 10 bits (they negotiate `P010`). Whether GNOME's video players pick them over software decoding by default is not checked.
- FFmpeg (8.1 and 9.0) has no V4L2 decoder for AV1; GStreamer does.
- Browsers: not checked.

## Open points

1. The display hang: test the `sync_state` explanation (`fw_devlink.sync_state=timeout` with the driver blacklisted); if it holds, find which floor the display controller needs (the multimedia rail's level, or the multimedia interconnect's bandwidth) and report it upstream. Until then the driver stays blacklisted.
2. Whether GStreamer-based players use the V4L2 decoders by default, and how to make them.
3. The 10-bit path in FFmpeg's V4L2 wrapper (requesting `P010`), upstream.
4. Power: with the driver blacklisted, the providers that wait on the video block keep their boot-time maximum votes, which probably costs idle power. Not measured.
