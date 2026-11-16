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

They cost a local kernel build, so under the rules in `CLAUDE.md` they can only come here behind the opt-in `hardware.ideapad-83gh.kernel.fixes`. The brightness fix is in this repository; the others were written for, and applied in, a private configuration, and are not here yet.

### Brightness range

What the panel advertises, from its eDP DPCD (registers 0x700 to 0x72F, read over `/dev/drm_dp_aux2`). **Measured.**

- eDP 1.4b. Brightness is set over AUX, 16 bits wide (MSB and LSB registers). No luminance (nits) control: the capability bit in register 0x703 is clear.
- PWM generator bit count 16, allowed range 10 to 16. Mainline derives its maximum from that bit count, so it reports `max_brightness` 65535. That number is what the panel claims; the kernel is not misreading it.

What the panel does with each level, stepped by hand with `nix run .#backlight-step` and judged by eye. **Measured.**

- 0 is off. From 1 to 2046 it gets brighter, and 2046 is full brightness.
- 2047 and every level above it, up to 65535, give one fixed brightness, about the same as 1279.

So the usable range is 0 to 2046. With the stock range, GNOME's slider only did anything in its bottom 3 %, the rest sat at the 1279-like level, and a fade crossed full brightness on its way through 2046.

- Mainline does not know this panel: `panel-edp` logs "Unknown panel SDC 0x4187, using conservative timings", with a warning from the probe. **Measured.**
- The device tree from jglathe's tree sets `max-brightness = <2047>` on the panel node. That value is one too high: at 2047 the panel drops to its fixed level. Mainline's DisplayPort AUX backlight helper (`drivers/gpu/drm/display/drm_dp_helper.c`) does not read the property anyway. **Read**, and measured as above.
- Earlier change, in the private configuration: make the helper cap its range at the `max-brightness` property. It inherited the off-by-one from the device tree, so the top step of the slider was dimmer than the one below it.
- jglathe's tree carries its own patch for the same property (commit `1c8b8cd5b420`). As a side effect it writes the panel's PWM bit count (DPCD 0x724) down to match the cap: 11 for 2047. Writing 11 by hand made no visible difference: 2047 and above still gave the fixed level. **Measured.** For any cap below 2047, such as the one used here, that patch would write 10, which is untested. **Read.**

The fix in this repository is `modules/kernel-fixes/backlight-cap.nix`, one of the kernel fixes behind `hardware.ideapad-83gh.kernel.fixes`, which is off by default because it needs a locally built kernel. It applies the helper patch (`modules/kernel-fixes/patches/drm-dp-aux-backlight-max-brightness.patch`, not sent upstream) and a device tree overlay that sets `max-brightness = <2012>` on the panel node, overriding the 2047 in jglathe's device tree. The value is Lenovo's, from the notes below. The patch applies to 7.3.4, and the overlay was checked against this machine's live device tree. Not yet booted.

### What Windows is told about the panel

The firmware's ACPI tables give the Windows display driver a panel configuration (an XML document returned by `\_SB.GPU0._ROM`, in the DSDT of BIOS Q1CN30WW). It is labelled a generic OLED panel and carries this panel's EDID (`SDC 0x4187`, `ATNA40CT01-0`). Its backlight section says, **read**:

- AUX brightness size: **11 bits**, so a range of 0 to 2047 rather than the 16 bits the panel advertises.
- Brightness from **1 to 400 nits** (written as millinits, 1000 to 400000). The EDID's 617 cd/m² is therefore above what Windows is configured to use.
- Adaptive brightness enabled, a backlight type of 5 (meaning not known; **inferred** to be eDP AUX, since the panel offers no other control), and range and offset fields whose meaning is not known.

The machine keeps Qualcomm's reference-design subsystem ID (`CRD08380`), so Windows also loads Qualcomm's reference-design display extension. It overrides nothing about the panel. **Read.**

The panel offers no vendor brightness interface besides the standard one: the DPCD range Intel's driver uses for Samsung OLEDs in nits (from 0x340) reads as zeros. **Measured.** Windows must therefore use the same registers as Linux. Which values it writes, and whether it changes the bit count register, was not found: the driver binary has no symbols, and following its brightness path was not attempted.

### Lenovo's notes on this panel, in the IdeaPad Slim 5x firmware

The firmware of the clamshell sibling, the IdeaPad Slim 5x (83HL), has a panel configuration for this same panel (`SDC 0x4187`, `ATNA40CT01`) among several others. Its ACPI tables are published in mich-de/ubuntu-ideapad-slim5x-83hl (`acpi/DSDT1.dsl`, `\_SB.GPU0._ROM`). Its backlight values match the 83GH's. It also carries comments by Lenovo's engineers that explain them. **Read:**

- At 99 to 100 % the panel "turns dark then light". This is the drop to the fixed level measured above. Their fix is a high offset of 7 nits, which stops Windows at DPCD level `0x7DC` (2012).
- At 0 % they wanted level `0x1F` (31). Their fix is a low offset of 6 nits.
- The 11-bit AUX size is noted as a workaround for adjusting this OLED's brightness.
- A 40 ms wait after eDP power-up fixes brightness control after resume from Modern Standby.

The two levels in the comments fit a linear map of 400 nits onto 11 bits, `level = nits × 2047 / 400`: 6 nits gives 30.7, and 393 nits gives 2011.2. **Inferred**, from that match. Windows therefore drives this panel from 31 to 2012 and treats the 11-bit maximum as about 400 nits. That contradicts an earlier guess, made here before these notes were found, that 2046 was near the EDID's 617 cd/m².

Lenovo's top level, 2012, is 34 levels below the 2046 measured here. Switching between 2012 and 2046 shows no visible difference on the 83GH (**measured**, by eye), so the fix uses 2012. Why Lenovo kept that margin is not stated. The comments mention early ("CS") samples, so panels may vary. **Inferred.**

An upstream fix would more likely be keyed on the panel's EDID identity in `panel-edp` than on a device tree property. That needs the panel entry mainline lacks, with its power sequencing delays, which is its own change.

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
