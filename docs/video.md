# Video decoding

State on 2026-11-17: the hardware video decoder (Iris), what it decodes, how it was tested, and what can use it.

Claims are marked **measured** (on the 83GH), **read** (from source code or another project) or **inferred**.

## The decoder

- The SoC's video block is at `aa00000`, `video-codec@aa00000` in the device tree, compatible `qcom,x1p42100-iris`, enabled, with `firmware-name` pointing at `qcvss8380_pa.mbn` under the Lenovo firmware directory (`docs/firmware.md`). **Measured** (`/proc/device-tree`).
- The stock kernel's `qcom_iris` (7.3.4) matches `qcom,x1p42100-iris`, along with `qcom,sm8550-iris` and `qcom,sm8650-iris`; not `qcom,x1e80100-iris`. **Read** (`modinfo`).
- It registers two V4L2 memory-to-memory devices, `Iris Decoder` and `Iris Encoder`. The decoder takes H.264, HEVC, VP9 and AV1, and outputs `NV12`, `P010` (10-bit) and Qualcomm's compressed `Q08C` and `Q10C`. **Measured** (`v4l2-ctl --list-formats-out` and `--list-formats`).
- The driver loads its firmware on the first open of a device, not at probe (`iris_vidc.c` → `iris_core_init()` → `iris_fw_load()`). Without the firmware the devices appear and opening them fails; boot is not affected. **Read** in the 7.3.4 source.
- `platform.nix` used to blacklist `qcom_iris`, carried over from x1e-nixos-config, which reports kernel crashes with it on the X1E80100 laptops. It no longer does.

## How it was tested

On the 83GH, kernel 7.3.4 (with the kernel fixes and the trimmed configuration; neither touches the video driver), 2026-11-16 and 17. **Measured.**

- Correctness: short clips decoded by Iris and by FFmpeg in software, and the frames compared byte for byte. Through FFmpeg's V4L2 decoders (`*_v4l2m2m`), with per-frame checksums: H.264, HEVC and VP9 in 8 bits, 300 frames each, all identical. Through GStreamer's (`v4l2h264dec`, `v4l2h265dec`, `v4l2vp9dec`, `v4l2av1dec`), with the output converted to planar 10-bit with `videoconvert dither=none` (its default dithering changes the low bit of luma): H.264, VP9 and AV1 in 8 bits and HEVC, VP9 and AV1 in 10 bits, all identical.
- Load: the first 57 s of an HDR10 VP9 stream (1080p, 60 frames per second, 3445 frames) decoded ten times in a row through GStreamer, without an error: 2.0 s of CPU per run against 15.2 s for FFmpeg in software, at four times real time.
- Suspend: two suspends (`deep`) with the module loaded, the second with the firmware running, each followed by H.264 8-bit, VP9 10-bit and AV1 10-bit decodes, all identical to software. Nothing from the driver in the kernel log, at any point.
- FFmpeg logged "driver decode error" four times on the 8-bit VP9 clip, with every frame still correct; GStreamer, on the same clip, logged nothing. Not explained.

## What uses it

- FFmpeg, and mpv with `--hwdec=v4l2m2m-copy`, for 8-bit H.264, HEVC and VP9. On an 8-bit H.264 clip in mpv, CPU time fell from 8.2 s to 2.4 s over 30 s of 1080p at 60 frames per second. **Measured.**
- Not FFmpeg for 10 bits: its V4L2 wrapper asks for `NV12` whatever the stream's depth, the driver refuses a 10-bit stream in that format ("capture buffer initialization (Invalid argument)"), and FFmpeg falls back to software. So HDR video in mpv is still decoded in software. **Measured.**
- GStreamer's V4L2 decoders handle 10 bits (they negotiate `P010`). Whether GNOME's video players pick them over software decoding by default is not checked.
- FFmpeg (8.1 and 9.0) has no V4L2 decoder for AV1; GStreamer does.
- Browsers: not checked.

## Open points

1. Whether GStreamer-based players use the V4L2 decoders by default, and how to make them.
2. The 10-bit path in FFmpeg's V4L2 wrapper (requesting `P010`), upstream.
3. Power: with the driver bound, the interconnects that waited on the video block can finish their `sync_state`; whether that lowers idle power is not measured.
