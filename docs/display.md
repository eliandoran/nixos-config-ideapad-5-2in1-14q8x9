# Display

State on 2026-11-16: what is known about the internal panel, the kernel fixes made for it, and what the Surface Pro 11 project found on a related panel that matters here.

Claims are marked **measured** (observed on the machine), **read** (from source code, firmware tables or another project) or **inferred**.

## The internal panel

From its EDID (`/sys/class/drm/card1-eDP-1/edid`, decoded with `edid-decode`). **Measured.**

- Samsung OLED, `ATNA40CT01-0` (EDID vendor `SDC`, product 16775), 302 x 189 mm.
- One mode: 1920x1200 at 60 Hz, 154.25 MHz pixel clock.
- 10 bits per colour, DisplayPort interface (eDP), RGB 4:4:4 only.
- EDID 1.4 with one CTA-861 extension block. No DisplayID extension.
- The CTA block lists BT2020RGB colorimetry and HDR static metadata, but the only transfer function it supports is traditional SDR gamma: **no PQ (SMPTE ST 2084)**. Desired luminance: 617 cd/m² maximum, 400 cd/m² frame average, 0.005 cd/m² minimum.
- Driven by `panel_edp` through the msm DisplayPort controller on four lanes.

Consequence: GNOME will probably not offer HDR on this panel even with kernel support, since mutter needs both BT.2020 colorimetry and the PQ transfer function from the EDID (see the Surface Pro 11 notes below). **Inferred.** 10 bits per colour in SDR is still worth having.

## Problems found, and the kernel changes made for them

None of these changes is in this repository. They were written for, and applied in, a private configuration. They cost a local kernel build, so under the rules in `CLAUDE.md` they can only come here as an opt-in module.

### Brightness range

- The panel's DisplayPort AUX backlight advertises a 16-bit brightness range but ignores every value above 2047. GNOME's slider therefore only did anything in its bottom 3 %, and its fade passed through full brightness. **Measured** in earlier work.
- The device tree from jglathe's tree already sets `max-brightness = <2047>` on the panel node, but mainline's DisplayPort AUX backlight helper (`drivers/gpu/drm/display/drm_dp_helper.c`) does not read it. **Read.**
- Change: make the helper cap its range at the `max-brightness` property. Booted and working; not sent upstream.

### Colour depth after a cold boot

- After a cold boot the panel ran at 18 bits per pixel (6 bits per colour), with heavy banding, until the first suspend and resume, after which it ran at 30. **Measured** in earlier work.
- Cause: the msm DisplayPort driver (`drivers/gpu/drm/msm/dp/dp_display.c`) chooses the link's bits per pixel in its `atomic_pre_enable` step but only reads an eDP sink's link capabilities later, in `atomic_enable`. On the first enable those capabilities are still zero, and it falls back to the minimum. **Read.**
- Change: read the eDP link capabilities before the bits per pixel are chosen. Booted and working; not sent upstream.
- The upstream HDR series below fixes the same bug in a different place, so ours should not be sent. Its patch 11, "drm/msm/dp: Cache eDP link capabilities after successful discovery", adds a `detect` callback to the eDP bridge, `msm_edp_bridge_detect()`. It powers the panel briefly, reads the link capabilities and caches them, all before the first modeset. The cache also survives suspend. Its patch 13, "Track output bit depth in bridge atomic state", picks the depth during atomic check and rejects a commit while the capabilities are still unknown. Without that check, the driver drops silently to 18 bits per pixel. **Read** (FadyAckad/linux-sp11, branch `sp11/7.3.3`, commits `5af5727` and `94854b6`).

### Dithering

A third change exists as a draft: dither the display pipeline's output to 8 bits per colour on DisplayPort interfaces instead of truncating it, on the grounds that the interface outputs 8-bit RGB. It was never referenced by the configuration or tested, and it may conflict with running the link at 10 bits. Treat it as unverified.

## External displays

HDMI works with a large external monitor (owner's report, 2026-11-16). The resolution and refresh rate reached were not recorded. HDMI goes through a Parade PS185HDM DisplayPort-to-HDMI bridge, and the display driver only binds once that bridge's chain is present, which is why `simple_bridge` and `display_connector` must be in the initrd. HDMI audio works too (`docs/audio.md`).

## What the Surface Pro 11 project found

FadyAckad/fedora-linux-surface-pro-11, `docs/display.md` and `docs/kernel-patches.md`. Its panel is a different Samsung OLED (`ATNA30DW01-1`, 2880x1920 at 120 Hz, 10 bits per colour) on the same display hardware. **Read**, unless marked.

- **HDR and 10-bit colour on eDP.** An unmerged upstream series, "drm/msm/dp: Add static HDR support for DP and eDP" by Xilin Wu, second version posted 2026-10-09 (`20261009-msm-dp-hdr10-v2-0-1835d4966da3@radxa.com`). It adds the `max bpc`, `Colorspace` and `HDR_OUTPUT_METADATA` connector properties on eDP and DP, sends the colorimetry and HDR metadata packets, and reworks the output bit depth handling, stream enable and the eDP capability read. Reviewers asked for changes. They carry it as 22 commits (their patches 0090–0111) in kernel 7.3.3 revision 3. Their measured result is a link of four lanes at 8.1 Gbit/s and 30 bits per pixel, with `max bpc` on eDP-1. Their panel is also driven by a different panel driver (`panel-samsung-atna33xc20`), but the series only touches the DisplayPort driver and the DRM core (`drm_bridge_connector`, `drm_atomic`), so nothing in it is specific to their panel. **Read.**
  - It is the fix for our cold-boot colour depth, done in the upstream shape (see "Colour depth after a cold boot" above). It makes 10 bits per colour work with SDR as well; HDR is not needed for that.
  - `bridge->max_bpc` is 10, so the bridge connector attaches `max bpc` with a range of 6 to 10. A new connector state starts at the maximum, so SDR runs at 10 bits per colour unless a compositor lowers it. **Inferred** from the DRM core's default for `max bpc`, not measured.
  - Their link already ran at 30 bits per pixel on revision 2, before the series. This is probably not a separate fix. Revision 2 still chose the depth in `atomic_pre_enable` from capabilities that had not been read yet, and it also carried a patch that forced a full modeset whenever a gamma table changed. mutter's first gamma table therefore caused a second modeset, and by then the capabilities had been read. **Inferred** from their revision 2 source and their record of two modesets before the login screen. On our stock kernel, whether a second modeset happens decides whether a cold boot ends at 18 or 30 bits per pixel.
  - Packaging it here would mean a kernel build, so it could only be an opt-in module under the rules in `CLAUDE.md`. It would replace our colour-depth fix, not sit beside it. Pin by commit: FadyAckad/linux-sp11 `sp11/7.3.3` carries it adapted to their other patches, so for this machine take the posting from the mailing list, not their branch.
- **A black second on every mode set.** On their panel, every full mode set powers it off and on, about a second of black. A compositor's first gamma table used to force a mode set, so the login screen flashed. Fixed by a DPU series from Dmitry Baryshkov (posted 2026-10-24) and one patch of their own that reserves the colour-processing blocks at every mode set. Whether our panel, driven by `panel_edp` with different timings, shows the same black second is not known. If the screen goes black for a moment at the login screen or when Night Light toggles, this is the first place to look.
- **libdisplay-info.** Their panel describes its HDR capabilities in a DisplayID 2.0 block, which libdisplay-info 0.3.0 cannot read, so they backport parts of 0.4.0. Not needed here: our panel uses a CTA-861 block, which 0.3.0 reads.
- **Rotation drops HDR** in mutter 51.0 and 51.1, fixed upstream in merge request 5389. Only relevant if HDR is ever on.

## Open points

1. Measure the link after a cold boot without the colour-depth fix, and with the HDR series if it is tried: lanes, rate and bits per pixel, from the DisplayPort driver's debugfs files.
2. Try the upstream HDR series on this machine in place of our colour-depth fix: a cold boot, `max bpc` on eDP-1 and the link's bits per pixel. It is the likely replacement (see the Surface Pro 11 notes).
3. Record what an external display reaches over HDMI and over USB-C.
4. Check for a black second at the login screen and when Night Light toggles.
