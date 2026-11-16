# Kernel fix: limit the internal panel's brightness range to the levels it
# actually responds to.
#
# The Samsung ATNA40CT01 OLED advertises a 16-bit DisplayPort AUX brightness
# range, so the stock kernel offers 0..65535. The panel responds to 0..2046
# and shows one fixed, dimmer level (about that of 1279) for every value from
# 2047 up. Measured on the 83GH by stepping the level by hand. Without this,
# a desktop brightness slider only works in its bottom 3 %.
#
# The cap is 2012, the top level Windows uses on this panel. Lenovo's
# firmware notes describe the same drop at 99-100 % and stop at 0x7DC
# (docs/display.md). 2012 and 2046 look the same on the 83GH (compared by
# eye), so the margin costs nothing and covers panels whose drop starts lower.
#
# The patch makes mainline's DP AUX backlight helper honour a "max-brightness"
# property on the panel node; the overlay sets that property. The overlay is
# needed even though the device tree already sets the property: the one this
# flake builds (modules/device-tree.nix, from jglathe/linux_ms_dev_kit) sets
# 2047, where this panel already shows the dimmer level.
#
# Booted on the 83GH: max_brightness reads 2012 and the slider works over its
# whole travel.
#
# Upstream status: not sent. jglathe's tree carries a different patch for the
# same property, which also rewrites the panel's PWM bit count; that rewrite
# made no visible difference here.
{ config, lib, ... }:

{
  config = lib.mkIf config.hardware.ideapad-83gh.kernel.fixes {
    boot.kernelPatches = [
      {
        name = "drm-dp-aux-backlight-max-brightness";
        patch = ./patches/drm-dp-aux-backlight-max-brightness.patch;
      }
    ];

    hardware.deviceTree.overlays = [
      {
        name = "panel-max-brightness";
        dtsText = ''
          /dts-v1/;
          /plugin/;

          / {
            compatible = "lenovo,ideapad-5-2in1";

            fragment@0 {
              target-path = "/soc@0/display-subsystem@ae00000/displayport-controller@aea0000/aux-bus/panel";
              __overlay__ {
                max-brightness = <2012>;
              };
            };
          };
        '';
      }
    ];
  };
}
