# Kernel fix: run the internal panel at 10 bits per colour, from the first
# boot on.
#
# The panel takes 10 bits per colour (its EDID, docs/display.md), but the
# mainline msm DisplayPort driver picks the link's bit depth before it has
# read an eDP panel's link capabilities, and falls back to 6 bits per colour
# while they are unknown. After a cold boot the 83GH ran at 18 bits per pixel,
# with heavy banding, until the first suspend and resume (measured in earlier
# work with a private fix for the same bug).
#
# This applies Xilin Wu's series "drm/msm/dp: Add static HDR support for DP
# and eDP". It reads an eDP panel's capabilities when the connector is first
# detected, before the first modeset, picks the depth during atomic check,
# and adds the `max bpc`, `Colorspace` and `HDR_OUTPUT_METADATA` connector
# properties. The panel's EDID lists BT.2020 and PQ, so with these GNOME
# offers HDR on it as well (measured, docs/display.md).
# The Surface Pro 11 project carries the same series and measured 30 bits per
# pixel on its eDP panel with it (FadyAckad/fedora-linux-surface-pro-11,
# docs/display.md).
#
# Upstream status: version 2, posted 2026-10-09, not merged; reviewers asked
# for changes. It needs two patches from its first version that are queued in
# linux-next and not in 7.3: HPD state serialization (in msm-next as
# 62c6146e5fde) and the debugfs connector pointer initialization. All 22 apply
# with `patch -p1`, without fuzz, to linux_latest 7.3.4 after
# backlight-cap.nix's patch. Booted on the 83GH: 30 bits per pixel on the
# panel's link from boot, and a 10-bit framebuffer (docs/display.md).
#
# Fetched from the linux-arm-msm archive on lore.kernel.org: its `all` view
# returns each message once per list that carried it, and patch then sees
# every hunk twice.
#
# One patch of our own goes on top, for a monitor on the HDMI port across
# suspend; found in the DRM debug log (docs/display.md), not sent upstream.
#
# - patches/drm-msm-dp-exit-phy-on-runtime-suspend.patch. Without it, every
#   AUX transfer to the DP-to-HDMI bridge timed out after resume
#   (dpu_dp_aux: 0x00102 AUX -> (ret=-110)) until a reboot, and both
#   displays stayed black. An HPD plug handled during suspend entry powers
#   the PHY back on after the stream was disabled; system sleep then forces
#   the runtime suspend, which deinitializes the controller but, for
#   external DP, leaves the PHY marked initialized; after resume the plug
#   handler skips the PHY's initialization. The patch powers the PHY down in
#   runtime suspend for external DP too, as for eDP. The runtime suspend is
#   the same in mainline; the series' HPD ordering is what reaches it with
#   the PHY on. Booted: AUX works after resume, and the stream starts.
{
  config,
  lib,
  pkgs,
  ...
}:

let
  # Message-ID (without "@radxa.com") and hash of each patch, in order.
  series = [
    # Prerequisites, from version 1 (2026-09-30).
    {
      id = "20260930-msm-dp-hdr10-v1-4-dbbf8b2b42bc";
      name = "drm/msm/dp: Serialize HPD state updates";
      hash = "sha256-rskCNDNllD9Kup89GGb2rQbR2sHJB/bQK95ZZM2NSE0=";
    }
    {
      id = "20260930-msm-dp-hdr10-v1-11-dbbf8b2b42bc";
      name = "drm/msm/dp: Initialize the debugfs connector pointer";
      hash = "sha256-FnhMbp1Gt4oJzbNOa3iylZ7O+KBwq/9ouxq1PfZohD8=";
    }
    # Version 2 (2026-10-09), patches 1 to 20.
    {
      id = "20261009-msm-dp-hdr10-v2-1-1835d4966da3";
      name = "drm/atomic: Handle max bpc properties before connector state allocation";
      hash = "sha256-jkOkYkOkubfTuQclEssGoK0yihjyawP/vBeXrLmNbNw=";
    }
    {
      id = "20261009-msm-dp-hdr10-v2-2-1835d4966da3";
      name = "drm/connector: Drop early state allocation for max bpc registration";
      hash = "sha256-cgNR3i/fO2vLJj5S+i4v3IxX1DJ2NPo4q18CPCWS0wI=";
    }
    {
      id = "20261009-msm-dp-hdr10-v2-3-1835d4966da3";
      name = "drm/bridge-connector: Attach max bpc for non-HDMI bridges";
      hash = "sha256-x7XeyEf8X8ciY5u9JMxeAzaCtlb85pOfsxkATfNLqnI=";
    }
    {
      id = "20261009-msm-dp-hdr10-v2-4-1835d4966da3";
      name = "drm/msm/dp: Accept a const SDP header when packing";
      hash = "sha256-AJJIUc5l8Dc00YpoBl119ScjnJEj2VdJpk/04cb7bro=";
    }
    {
      id = "20261009-msm-dp-hdr10-v2-5-1835d4966da3";
      name = "drm/msm/dp: Support multiple generic SDP slots";
      hash = "sha256-CImNBCEb0nrqMJuSFk66gJ0r+RBuswb45Q6ov8sB0XQ=";
    }
    {
      id = "20261009-msm-dp-hdr10-v2-6-1835d4966da3";
      name = "drm/msm/dp: Keep runtime PM calls outside the connection lock";
      hash = "sha256-CIRlelBE5G8p2tUx11cfxH0CN60DWkUYEhgNXLI2vTM=";
    }
    {
      id = "20261009-msm-dp-hdr10-v2-7-1835d4966da3";
      name = "drm/msm/dp: Serialize stream operations with HPD processing";
      hash = "sha256-FAPR5634nX1FGW42oMncyaGBpMYs0h0eYkRlPasNYDM=";
    }
    {
      id = "20261009-msm-dp-hdr10-v2-8-1835d4966da3";
      name = "drm/msm/dp: Track PHY power ownership";
      hash = "sha256-00mG/N/E5/xuwP1wMz+AcwCvXcyc4PSRaPheXzTk8oA=";
    }
    {
      id = "20261009-msm-dp-hdr10-v2-9-1835d4966da3";
      name = "drm/msm/dp: Unwind resources when enabling a stream fails";
      hash = "sha256-Vyr8gVdpwAI6bYTOqFvo5GV4Pe2TEPXBolrSRXL2MH4=";
    }
    {
      id = "20261009-msm-dp-hdr10-v2-10-1835d4966da3";
      name = "drm/msm/dp: Report stream enable failures through link status";
      hash = "sha256-qqnj+It7zJk1Kx4lV3HEd2kdWjwEYJSUKibnk7BDpg0=";
    }
    {
      id = "20261009-msm-dp-hdr10-v2-11-1835d4966da3";
      name = "drm/msm/dp: Cache eDP link capabilities after successful discovery";
      hash = "sha256-DP0IXFtgNisBalKtybt3ZEmJmx6/cYl/VHPyiR/oKW8=";
    }
    {
      id = "20261009-msm-dp-hdr10-v2-12-1835d4966da3";
      name = "drm/msm/dp: Rebuild the eDP stream on modesets leaving self refresh";
      hash = "sha256-J59Efe+XgMxMeM25SjgXJyBdvlDqS1QjxaKl7xVvgxk=";
    }
    {
      id = "20261009-msm-dp-hdr10-v2-13-1835d4966da3";
      name = "drm/msm/dp: Track output bit depth in bridge atomic state";
      hash = "sha256-gD2cRaGC9suKtUgublb0zkH5UFKwV7W/IgPu6twyPpo=";
    }
    {
      id = "20261009-msm-dp-hdr10-v2-14-1835d4966da3";
      name = "drm/msm/dp: Clear stale MSA colorimetry bits";
      hash = "sha256-4IX9n9c68Fixoli0X5o12CZfDy/iGiqL5OZau8iKly4=";
    }
    {
      id = "20261009-msm-dp-hdr10-v2-15-1835d4966da3";
      name = "drm/msm/dp: Flush VSC updates when leaving YUV420";
      hash = "sha256-z1Pv3TmuvVvvMQExa1qTsL4XCwlUa4w7sctU5AsOij8=";
    }
    {
      id = "20261009-msm-dp-hdr10-v2-16-1835d4966da3";
      name = "drm/msm/dp: Disable PSR for YUV420 streams";
      hash = "sha256-KRc+MDFxmoFuMpC+kMVDaAKJGn/BiUciTIFpTvRB3XA=";
    }
    {
      id = "20261009-msm-dp-hdr10-v2-17-1835d4966da3";
      name = "drm/msm/dp: Track VSC packets in bridge atomic state";
      hash = "sha256-YHWiaX36s9zdyFKet5Wqa+CMvD0t4lI4SsQHjil6Gz8=";
    }
    {
      id = "20261009-msm-dp-hdr10-v2-18-1835d4966da3";
      name = "drm/msm/dp: Signal BT.2020 RGB on DP and eDP";
      hash = "sha256-TI46rbAeFikka+pYbHSZfkyvrtYqe1+CkhwyWBAn8VA=";
    }
    {
      id = "20261009-msm-dp-hdr10-v2-19-1835d4966da3";
      name = "drm/msm/dp: Serialize video test state changes";
      hash = "sha256-AmoZEvenHS/Z9IRQJy7uJgLzcRjngJPZloF1YyuKx+I=";
    }
    {
      id = "20261009-msm-dp-hdr10-v2-20-1835d4966da3";
      name = "drm/msm/dp: Add static HDR metadata support for DP and eDP";
      hash = "sha256-NxmbFq+caqzaRjGsUHdzRA44doL64IU/66SIwn4uegA=";
    }
  ];
in
{
  config = lib.mkIf config.hardware.ideapad-83gh.kernel.fixes {
    boot.kernelPatches =
      map (p: {
        inherit (p) name;
        patch = pkgs.fetchpatch {
          url = "https://lore.kernel.org/linux-arm-msm/${p.id}@radxa.com/raw";
          inherit (p) hash;
        };
      }) series
      ++ [
        {
          name = "drm-msm-dp-exit-phy-on-runtime-suspend";
          patch = ./patches/drm-msm-dp-exit-phy-on-runtime-suspend.patch;
        }
      ];
  };
}
