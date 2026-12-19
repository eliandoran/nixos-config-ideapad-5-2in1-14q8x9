# Display

State on 2026-11-16: what is known about the internal panel, the kernel fixes made for it, and what the Surface Pro 11 project found on a related panel that matters here.

Claims are marked **measured** (observed on the machine), **read** (from source code, firmware tables or another project) or **inferred**.

## The internal panel

From its EDID (`/sys/class/drm/card1-eDP-1/edid`, decoded with `edid-decode`). **Measured.**

- Samsung OLED, `ATNA40CT01-0` (EDID vendor `SDC`, product 16775), 302 x 189 mm.
- One mode: 1920x1200 at 60 Hz, 154.25 MHz pixel clock.
- 10 bits per colour, DisplayPort interface (eDP), RGB 4:4:4 only.
- EDID 1.4 with one CTA-861 extension block. No DisplayID extension.
- The CTA block lists BT2020RGB colorimetry and HDR static metadata with two transfer functions: traditional SDR gamma and PQ (SMPTE ST 2084). Desired luminance: 617 cd/m² maximum, 400 cd/m² frame average, 0.005 cd/m² minimum.
- Driven by `panel_edp` through the msm DisplayPort controller on two lanes at 5.4 Gbit/s (the driver's `dp_debug`, 2026-11-16).
- `panel_edp` has no entry for this panel and logs a warning with a stack trace at every boot, with the stock kernel too: "Unknown panel SDC 0x4187, using conservative timings". It falls back to conservative power sequencing timings; the panel works with them.

Consequence: mutter, which needs both BT.2020 colorimetry and PQ from the EDID, offers HDR on this panel once the kernel has the connector properties (see "With the HDR series" below).

## Problems found, and the kernel changes made for them

They cost a local kernel build, so they come here behind `hardware.ideapad-83gh.kernel.fixes`, the one switch for all kernel changes. The brightness fix is in this repository; the others were written for, and applied in, a private configuration, and are not here yet.

### The panel turns blue (not a kernel fix)

The display controller hangs on the internal panel, which turns solid blue, with `hw recovery is not complete for ctl:1` and repeated vblank and frame done timeouts in the kernel log. It came from loading the video decoder driver `qcom_iris`, on the stock kernel as well, and stopped once it was blacklisted again; a suspend and resume brings the panel back. The measurements, and the likely mechanism, are in [`docs/video.md`](video.md).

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
- jglathe's tree carries its own patch for the same property (commit `1c8b8cd5b420`). As a side effect it writes the panel's PWM bit count (DPCD 0x724) down to match the cap: 11 for 2047. Writing 11 by hand made no visible difference: 2047 and above still gave the fixed level. **Measured.** For any cap below 2047, such as the one used here, that patch would write 10, which is untested. **Read.**

The fix in this repository is `modules/kernel-fixes/backlight-cap.nix`, one of the kernel fixes behind `hardware.ideapad-83gh.kernel.fixes`, which is off by default because it needs a locally built kernel. It applies the helper patch (`modules/kernel-fixes/patches/drm-dp-aux-backlight-max-brightness.patch`, not sent upstream) and a device tree overlay that sets `max-brightness = <2012>` on the panel node, overriding the 2047 in jglathe's device tree. The value is Lenovo's, from the notes below. Booted on 2026-11-16 with 7.3.4: `max_brightness` reads 2012, the live device tree carries `max-brightness = 2012`, and GNOME's brightness slider works over its whole travel with no drop at the top. **Measured**; the slider by the owner's report.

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
- The series is in this repository as a kernel fix (`modules/kernel-fixes/dp-hdr.nix`, under `hardware.ideapad-83gh.kernel.fixes`), fetched from the linux-arm-msm archive on lore.kernel.org with the two version 1 patches it needs, which are queued in linux-next and not in 7.3. All 22 apply with `patch -p1`, without fuzz, to `linux_latest` 7.3.4 after the brightness patch.

### With the HDR series

Booted on 2026-11-16: `linux_latest` 7.3.4 with the kernel fixes and the trimmed configuration, GNOME on mutter 50.2, an external monitor on HDMI, no suspend since boot. **Measured.**

- eDP-1 has `max bpc` (range 6 to 10, set to 10), `Colorspace` (`Default`, `BT2020_RGB`) and `HDR_OUTPUT_METADATA` (`drm_info`).
- The panel's primary plane scans out an `XRGB2101010` framebuffer: mutter renders 10 bits per colour (`drm_info`).
- The link runs at 30 bits per pixel from boot, on two lanes at 5.4 Gbit/s (`dp_debug` in the msm DisplayPort debugfs directory). Without the series that needed a suspend and resume.
- mutter lists `default, sdr-native, bt2100` for the built-in display (`gdctl show --verbose`): the HDR switch is offered.
- HDR switched on in GNOME Settings: `Colorspace = BT2020_RGB`, an `HDR_OUTPUT_METADATA` blob attached, the link still at 30 bits per pixel and the plane still `XRGB2101010`. mutter set the backlight to its maximum, 2012 with the brightness cap, and dims through its reference white instead. Not yet checked: rotation, suspend and resume, the brightness slider in HDR.
- HDR video works end to end: an HDR10 clip (VP9 profile 2, 10-bit, PQ, BT.2020, 1080p at 60 frames per second) played full screen on the panel with `mpv --vo=gpu-next --target-colorspace-hint=yes`. mutter told mpv the surface's preferred description is PQ with a reference white of 203 cd/m², and the highlights showed clearly brighter than SDR white (owner, by eye). mpv dropped 50 of about 2400 frames: the video was decoded in software, as the hardware decoder was blacklisted at the time; FFmpeg, and so mpv, still cannot use it for 10-bit video ([`docs/video.md`](video.md)).
- YouTube HDR videos have to be fetched with yt-dlp (format filter `dynamic_range=HDR10`); mpv's direct streaming of them, and yt-dlp's ffmpeg-based partial downloads, were refused with HTTP 403.
- mutter announces `wp_color_manager_v1` with PQ and BT.2020; the panel's output reports BT.2020 primaries, PQ and a reference white of 203 cd/m², the HDMI monitor sRGB with gamma 2.2 (`wayland-info`).
- Firefox 152.0.5 (Wayland, `gfx.color_management.hdr` on) does not report an HDR display: `matchMedia('(dynamic-range: high)')` stays false. With `gfx.color_management.hdr.force_enabled` as well, it was disconnected by mutter twice within a minute of starting, for a protocol error: "zwp_linux_buffer_params_v1: mismatching modifier between planes", a multi-plane buffer whose planes declare different modifiers. A Firefox fault on this GPU, not the kernel's. Leave `force_enabled` off.
- External monitors get `max bpc` too (8 to 10 on the HDMI port) and run at 10 bits per colour where the link allows it: a 1920x1080 portable monitor at 60 Hz runs at 30 bits per pixel over HDMI and over USB-C. A Samsung C49J89x at 3840x1080 and 120 Hz runs at 24, as 10 bits do not fit the link at that mode; it lists `default, sdr-native`, without HDR.

Problems found with the series, 2026-11-16. **Measured** unless marked.

- **The displays stay black after a resume or a login, with an HDMI monitor connected.** The kernel resumes and the session runs, but mutter's commits are refused with `Invalid argument` (`Page flip failed`), and as a commit covers both outputs, the panel stays black too. Seen twice after a resume (the machine was switched off; its journal ends at `PM: suspend entry (deep)`, as the resumed system's log never reached the disk), once at a login, with 3840x1080 at 120 Hz saved for the HDMI monitor, and once more after a resume, where it recovered by itself.
    - The DRM debug log (`/sys/module/drm/parameters/debug` = `0x110`) of the last one: for about 10 s after the resume the HDMI output's DisplayPort controller takes a stream of hot-plug interrupts, two reads of the bridge's link capabilities time out (`dpu_dp_aux: 0x00102 AUX -> (ret=-110)`), the driver reports the monitor connected all the same (`msm_dp_hpd_plug_handle … sink_count=1`), and the next commit fails in the bridge's check (`Bridge atomic check failed`, `atomic driver check … failed: -22`). A later commit went through.
    - The refused commits are a consequence: the series' patch 13 adds `if (!dp->panel->link_caps_valid) return -EINVAL;` to the DisplayPort bridge's atomic check, and the capabilities cannot be read while AUX times out. Mainline does not refuse the commit: with no capabilities it falls back to a low depth when the stream is enabled.
    - A second resume with the debug log on, whose log reached the disk: AUX to the bridge timed out for 98 s, every plug attempt holding the controller's lock for 16 s (two 8 s timeouts), so that mutter, waiting on it, sent no commit at all and the desktop froze; only the panel came back, and the HDMI output stayed dead until a reboot, unplugging and plugging included.
    - Cause, **measured** in the PHY trace of that log (`msm_dp_display_host_phy_init/exit`, `host_deinit`, `pm_runtime_resume`): at suspend entry the stream's disable powers the PHY down (`phy_init` 1 → 0), then an HPD plug handled during suspend entry powers it back on (0 → 1). System sleep then forces the runtime suspend (`pm_runtime_force_suspend`), which deinitializes the controller but, for external DP, leaves the PHY marked initialized; the PHY loses its state with the controller. After resume the plug handler's `host_phy_init` sees `phy_init=1`, skips the initialization, and every AUX transfer times out; nothing clears the flag. The runtime suspend is the same in mainline, but there the PHY is off by the time it runs; the series' HPD handling during suspend entry is what turns it back on. Fixed by our patch `drm-msm-dp-exit-phy-on-runtime-suspend.patch` (`modules/kernel-fixes/dp-hdr.nix`), which powers the PHY down in runtime suspend for external DP as for eDP. Booted: after resume the PHY is initialized from scratch, the plug handlers finish within 80 ms, no AUX transfer times out, and the desktop no longer freezes.
    - With that patch the HDMI monitor still stayed dark after resume, **measured** in the debug log: the stream is enabled and the link trains (`link training #1/#2 … successful`), but 0.5 s later the bridge drops HPD (`hpd_link_status=0x0, status=2`), the driver handles a full unplug, and HPD returns 1.5 s later with a clean plug. No modeset follows: mutter sees the connector connected before and after and keeps scanning out to the link the bridge lost when it reset. Plugging the cable in by hand works because mutter then sees a real disconnect. A first attempt reported the link bad (the `link-status` property and a hotplug event, the series' own mechanism for failed enables) when an external sink comes back while its stream is still enabled: booted, it fired after resume, but mutter 50.2 left `link-status` at `Bad` and did no modeset, and the monitor stayed dark. A second attempt, kept out of the repository until it is confirmed, trains the link again under the running stream at that point, with the driver's link maintenance (`msm_dp_ctrl_link_maintenance()`, what the driver does when a sink reports a link status change), and reports the link bad only if that fails. Booted on 2026-11-16: it retrained once during boot (`retrained: 0`); a resume with the Samsung has not been tried with it.
    - The HPD plug during suspend entry, which the first patch is for, does not depend on the monitor: it came 0.1 s after `PM: suspend entry` with the portable monitor on the HDMI port as well (`hpd_notify … status=1`, then `host_phy_init … phy_init=0`), and resume was clean with the patch. On USB-C there was none. **Inferred:** without the patch, any monitor on the HDMI port would hit the dead AUX after resume.
    - The HPD drop after the stream starts comes from the monitor, not the bridge: a portable 1920x1080 monitor resumed cleanly on the same HDMI port and on USB-C, with HPD changing only before the stream started, while the Samsung C49J89x drops it half a second after (2026-11-16, kernel with the series and the first patch). The Samsung also drops HPD several times at boot (five times between 8.7 and 13.9 s), so the second patch acts at boot too.
    - Not caused by `qcom_iris` (loaded in one of the failed resumes only) or by the device tree (identical to the one before, which resumed 18 times). Whether HDR mode also plays a part is untested.
    - Workaround: unplug the HDMI monitor before suspending, and plug it in after login.
- **The login stays black with the HDMI monitor plugged in at boot**: after the password, the screens stay dark; in one case the cursor still moved. The user session's mutter tries to swap the two primary planes between the CRTCs in one commit (`plane-0` from the panel's CRTC to the HDMI one, `plane-1` the other way), and the DRM core refuses every attempt (`[PLANE:58:plane-0] switching CRTC directly`, 114 and 125 times in two boots). The login without the monitor, then plugging it in, works.
    - Not caused by our patches: the kernel with the series alone (no patch of ours) refused commits at login too (16 times, without the debug log), as did the kernels with each of our patches.
    - All five primary planes of the display controller can drive any CRTC (`possible_crtcs` 0xff, `drm_info`), so which plane goes to which display is mutter's choice. The login screen has no monitor configuration of its own (no `monitors.xml` for GDM) and puts the panel first; the user's `monitors.xml` puts the HDMI monitor first. **Inferred:** mutter hands out primary planes in the order of its logical monitors, so the session asks for the planes the other way round from the login screen, and does not free a plane before moving it. Why this starts with the series is not known; one guess is that the series detects the HDMI monitor early enough for the login screen to light it.
    - Untested workaround: give GDM the same layout as the session (`/var/lib/gdm/seat0/config/monitors.xml`, a copy of the user's), a per-machine setting that does not belong in this repository.
- **The desktop froze on unplugging the HDMI monitor** (kernel with the series, the first patch and the second attempt, 2026-11-16). The unplug was handled and the HDMI output disabled cleanly, and the panel's next frame completed; 0.8 s later the display stack went silent: no further commit, no message from gnome-shell, no crash or coredump, while the rest of the system ran on (logind still logged the power key). The machine was switched off after a minute, before the kernel's 120 s hung-task report. **Inferred:** gnome-shell blocked inside the DisplayPort driver, which the series reworks around HPD, `plugged_lock` and runtime PM. Next time: from a text console, `echo w > /proc/sysrq-trigger` (as root) logs the blocked tasks' stacks.
- **Switching HDR off leaves the panel in HDR.** After HDR was turned off in GNOME Settings, the kernel's state was plain SDR (`Colorspace = Default`, no metadata blob), but the panel showed SDR content as if decoded with PQ (whites blown out, everything else grey) and ignored the brightness level. Locking the screen until it blanked, and switching HDR on and off again, did not help; a reboot did. **Inferred:** the series keeps sending, or never stops, the packets that put the panel in HDR mode.

### Dithering

A third change exists as a draft: dither the display pipeline's output to 8 bits per colour on DisplayPort interfaces instead of truncating it, on the grounds that the interface outputs 8-bit RGB. It was never referenced by the configuration or tested, and it may conflict with running the link at 10 bits. Treat it as unverified.

## External displays

HDMI works with a large external monitor (owner's report, 2026-11-16). The resolution and refresh rate reached were not recorded. HDMI goes through a Parade PS185HDM DisplayPort-to-HDMI bridge, and the display driver only binds once that bridge's chain is present, which is why `simple_bridge` and `display_connector` must be in the initrd. HDMI audio works too ([`docs/audio.md`](audio.md)).

## What the Surface Pro 11 project found

FadyAckad/fedora-linux-surface-pro-11, [`docs/display.md`](https://github.com/FadyAckad/fedora-linux-surface-pro-11/blob/main/docs/display.md) and [`docs/kernel-patches.md`](https://github.com/FadyAckad/fedora-linux-surface-pro-11/blob/main/docs/kernel-patches.md). Its panel is a different Samsung OLED (`ATNA30DW01-1`, 2880x1920 at 120 Hz, 10 bits per colour) on the same display hardware. **Read**, unless marked.

- **HDR and 10-bit colour on eDP.** An unmerged upstream series, "drm/msm/dp: Add static HDR support for DP and eDP" by Xilin Wu, second version posted 2026-10-09 (`20261009-msm-dp-hdr10-v2-0-1835d4966da3@radxa.com`). It adds the `max bpc`, `Colorspace` and `HDR_OUTPUT_METADATA` connector properties on eDP and DP, sends the colorimetry and HDR metadata packets, and reworks the output bit depth handling, stream enable and the eDP capability read. Reviewers asked for changes. They carry it as 22 commits (their patches 0090–0111) in kernel 7.3.3 revision 3. Their measured result is a link of four lanes at 8.1 Gbit/s and 30 bits per pixel, with `max bpc` on eDP-1. Their panel is also driven by a different panel driver (`panel-samsung-atna33xc20`), but the series only touches the DisplayPort driver and the DRM core (`drm_bridge_connector`, `drm_atomic`), so nothing in it is specific to their panel. **Read.**
    - It is the fix for our cold-boot colour depth, done in the upstream shape (see "Colour depth after a cold boot" above). It makes 10 bits per colour work with SDR as well; HDR is not needed for that.
    - `bridge->max_bpc` is 10, so the bridge connector attaches `max bpc` with a range of 6 to 10. A new connector state starts at the maximum, so SDR runs at 10 bits per colour unless a compositor lowers it. **Inferred** from the DRM core's default for `max bpc`, not measured.
    - Their link already ran at 30 bits per pixel on revision 2, before the series. This is probably not a separate fix. Revision 2 still chose the depth in `atomic_pre_enable` from capabilities that had not been read yet, and it also carried a patch that forced a full modeset whenever a gamma table changed. mutter's first gamma table therefore caused a second modeset, and by then the capabilities had been read. **Inferred** from their revision 2 source and their record of two modesets before the login screen. On our stock kernel, whether a second modeset happens decides whether a cold boot ends at 18 or 30 bits per pixel.
    - This repository takes it from the mailing list, not from their branch, which carries it adapted to their other patches (`modules/kernel-fixes/dp-hdr.nix`).
- **A black second on every mode set.** On their panel, every full mode set powers it off and on, about a second of black. A compositor's first gamma table used to force a mode set, so the login screen flashed. Fixed by a DPU series from Dmitry Baryshkov (posted 2026-10-24) and one patch of their own that reserves the colour-processing blocks at every mode set. Whether our panel, driven by `panel_edp` with different timings, shows the same black second is not known. If the screen goes black for a moment at the login screen or when Night Light toggles, this is the first place to look.
- **libdisplay-info.** Their panel describes its HDR capabilities in a DisplayID 2.0 block, which libdisplay-info 0.3.0 cannot read, so they backport parts of 0.4.0. Not needed here: our panel uses a CTA-861 block, which 0.3.0 reads.
- **Rotation drops HDR** in mutter 51.0 and 51.1, fixed upstream in merge request 5389. Only relevant if HDR is ever on.

## Open points

1. Measure the link after a cold boot without the colour-depth fix: lanes, rate and bits per pixel, from the DisplayPort driver's debugfs files.
2. The series' problems above: confirm the link retraining on a resume with the Samsung, and report the HDMI resume findings on the series' thread; try GDM's `monitors.xml` against the black login; catch the unplug hang's blocked stacks, and try an HDMI unplug on the stock kernel to tell the series from mainline; find why the panel stays in HDR after HDR is switched off. Until then, keep HDR off on this kernel, and plug the HDMI monitor in after login and out of a suspended or locked machine only.
3. With the HDR series and HDR on, once resume works: rotation (mutter 51.0 and 51.1 drop HDR on rotation; 50.2 is untested), USB-C displays, the brightness slider, and the login screen after an HDR session.
4. Record what an external display reaches over HDMI and over USB-C.
5. Check for a black second at the login screen and when Night Light toggles.
