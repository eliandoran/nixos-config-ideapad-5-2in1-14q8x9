# Camera

State on 2026-11-16. Machine: 83GH, BIOS Q1CN30WW, stock kernel 7.3.4, device tree from jglathe/linux_ms_dev_kit.

Claims are marked **measured** (observed on the machine), **read** (from source code, firmware tables, device descriptors or another project) or **inferred**.

## Summary

The built-in webcam works with the stock kernel and needs nothing from this flake. It is a USB video class (UVC) camera, not a MIPI sensor on the SoC's camera subsystem, so the generic `uvcvideo` driver handles it. The 83GH has no IR camera in any configuration, so face sign-in (Howdy and similar) is not possible. The privacy shutter is purely mechanical, and software cannot see whether it is closed.

## Why this one is easy

Many Snapdragon X laptops connect a MIPI sensor (often an OmniVision `ov02c10` or `ov02e10`) to the SoC's camera subsystem (CAMSS). Using such a sensor needs the CAMSS and sensor drivers, device tree nodes and libcamera's software image processing, and support for it is still partial. The 83GH does not use that path. Its camera module has its own image processor and sits on a USB 2.0 port of the SoC. This is why [`docs/platform-settings.md`](platform-settings.md) leaves out the libcamera tuning file for `ov02c10`.

## The hardware

- The camera is a Chicony "Integrated Camera", USB ID `04f2:b81b`, firmware revision `20.03` in `bcdDevice`. It reports as fixed, not removable. **Measured**, from sysfs.
- It is on the `usb_2` controller (`usb@a200000`), which the device tree enables. **Measured.** The camera depends on that node: a device tree without it would have no camera.
- The device has three USB interfaces: UVC 1.5 video control, video streaming, and a "Camera DFU Device" (an application-specific interface for firmware updates, with no driver bound to it). **Read**, from the USB descriptors.
- It exposes a single video function with one camera-sensor input terminal. **Read.** A hybrid RGB and IR module would normally expose a second video function or a second streaming interface for the IR sensor. There is none.
- Lenovo's PSREF spec sheet for the 14Q8X9 lists one camera for every configuration: "FHD 1080p, with privacy shutter, fixed focus". For sign-in it lists a touch fingerprint reader on the palm rest, not face recognition. **Read.** No configuration has an IR camera.

## Formats

**Measured**, with `v4l2-ctl --list-formats-ext`:

| Format | Sizes | Frame rate |
|---|---|---|
| MJPEG | 320×180 to 1920×1080 (seven sizes) | 30 fps at every size |
| YUYV 4:2:2 | 640×480 and smaller | 30 fps |
| YUYV 4:2:2 | 960×540 / 1280×720 / 1920×1080 | 15 / 10 / 5 fps |

The YUYV rates drop because of USB 2.0 bandwidth: uncompressed 1080p at 30 fps needs about 1 Gbit/s, and the bus carries 480 Mbit/s. **Inferred.** Applications should use MJPEG for HD.

`/dev/videoN` gives the capture node, and the next number gives a metadata node (UVC payload headers) that applications do not use.

## Testing

A 1920×1080 MJPEG capture with ffmpeg returned a clear image. **Measured.** The picture looked washed out, but the room was dark, so colour accuracy is not established. One earlier attempt to open the device failed with "Device or resource busy" while no process had it open, and the retry succeeded. The cause is unknown and the failure has not happened again.

```sh
nix shell nixpkgs#v4l-utils nixpkgs#ffmpeg
v4l2-ctl --list-devices
v4l2-ctl -d /dev/video0 --list-formats-ext
ffmpeg -f v4l2 -input_format mjpeg -video_size 1920x1080 -i /dev/video0 -frames:v 30 -update 1 frame.jpg
```

## Controls and the privacy shutter

The camera offers the usual UVC controls: brightness, contrast, saturation, hue, gamma, sharpness, white balance (automatic by default), power-line frequency (default 50 Hz), backlight compensation, a region of interest for auto exposure, and auto or manual exposure. **Measured**, with `v4l2-ctl --list-ctrls-menus`. Focus is fixed.

The camera terminal advertises the UVC Privacy control (bit 18 of its `bmControls`), and V4L2 shows it as a read-only `privacy` control. It does not follow the shutter. With the shutter closed the image was black (mean brightness 1 out of 255), and `privacy` still read 0 before and after streaming. **Measured.** The shutter only covers the lens.
