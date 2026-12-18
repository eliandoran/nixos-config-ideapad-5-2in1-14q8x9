# Tablet mode: a SW_TABLET_MODE switch on the firmware's slate indicator pin,
# TLMM GPIO 95 (docs/sensors.md).
#
# Without a tablet-mode switch GNOME never rotates the screen and never offers
# the on-screen keyboard on this machine: mutter only does so in "touch mode",
# which needs either a tablet-mode switch that is on or no pointer at all, and
# the touchpad is always there (read from mutter's source).
#
# The pin is the one the ACPI tables give Windows as its laptop-or-slate
# indicator. The chain behind it, measured on the 83GH: the ADSP's sensor core
# puts the posture on three GPIOs, and the embedded controller, in its host
# mode, turns that into this pin: high in tablet, stand and tent, low in laptop
# and flat. The controller also holds the pin through the false "laptop"
# reading the DSP gives at the full fold. So the switch needs three things
# from elsewhere in this flake:
#
# - the sensor file server (modules/sensors.nix), without which the sensor
#   core has no configuration and the pins never move;
# - the embedded controller driver, which keeps the controller in its host
#   mode (modules/kernel-fixes/embedded-controller); with the mode off the pin
#   stayed low in every posture;
# - the both-edges fix (modules/kernel-fixes/wakeup-gpio-both-edges.nix):
#   without it only the pin's rising edge raises an interrupt, and the switch
#   would turn on and never off.
#
# The overlay adds the switch to the device tree's gpio-keys node, next to the
# lid switch, with the pin left without a pull as the firmware leaves it.
#
# libinput ignores the keyboard while the switch is on, but only for a keyboard
# it knows to be built in, and only a quirk tells it so. Its ITE quirk covers
# ITE keyboards on USB; this one (048D:8987) is on I2C, so without the quirk
# below the keyboard kept typing in tablet mode (measured). The quirk was
# checked with `libinput quirks list`: it matches the keyboard and nothing
# else. The touchpad needs none: libinput pairs any touchpad not tagged
# external (read from libinput 1.31's source).
#
# Booted on the 83GH, with nothing subscribed to the DSP's hinge sensor: the
# switch followed the fold in both directions, and GNOME rotated the screen,
# offered the on-screen keyboard and ignored the keyboard and the touchpad. It
# works with no client of the sensor core, iio-sensor-proxy included. A fold
# during suspend is not tested yet.
{
  config,
  lib,
  ...
}:

let
  cfg = config.hardware.ideapad-83gh;
in
{
  options.hardware.ideapad-83gh.tabletMode.enable = lib.mkOption {
    type = lib.types.bool;
    default = cfg.sensors.enable && cfg.kernel.fixes;
    defaultText = lib.literalExpression ''
      config.hardware.ideapad-83gh.sensors.enable
      && config.hardware.ideapad-83gh.kernel.fixes
    '';
    description = ''
      A tablet-mode switch (SW_TABLET_MODE): on in tablet, stand and tent, off
      in laptop and flat. GNOME needs it for automatic rotation and the
      on-screen keyboard. Needs hardware.ideapad-83gh.sensors and
      hardware.ideapad-83gh.kernel.fixes.
    '';
  };

  config = lib.mkIf cfg.tabletMode.enable {
    assertions = [
      {
        assertion = cfg.sensors.enable;
        message = "hardware.ideapad-83gh.tabletMode needs hardware.ideapad-83gh.sensors.enable.";
      }
      {
        assertion = cfg.kernel.fixes;
        message = "hardware.ideapad-83gh.tabletMode needs hardware.ideapad-83gh.kernel.fixes.";
      }
    ];

    hardware.deviceTree.overlays = [
      {
        name = "ideapad-83gh-tablet-mode-switch";
        dtsText = ''
          /dts-v1/;
          /plugin/;

          / {
            compatible = "lenovo,ideapad-5-2in1";
          };

          &tlmm {
            tablet_mode_default: tablet-mode-state {
              pins = "gpio95";
              function = "gpio";
              bias-disable;
            };
          };

          &{/gpio-keys} {
            pinctrl-0 = <&hall_int_n_default>, <&tablet_mode_default>;

            switch-tablet-mode {
              label = "tablet mode";
              /* 0 is GPIO_ACTIVE_HIGH. */
              gpios = <&tlmm 95 0>;
              /* EV_SW, SW_TABLET_MODE. */
              linux,input-type = <5>;
              linux,code = <1>;
            };
          };
        '';
      }
    ];

    environment.etc."libinput/local-overrides.quirks".text = ''
      [Lenovo IdeaPad 5 2-in-1 14Q8X9 (83GH) keyboard]
      MatchUdevType=keyboard
      MatchBus=i2c
      MatchVendor=0x048D
      MatchProduct=0x8987
      MatchDMIModalias=dmi:*svnLENOVO:*pn83GH:*
      AttrKeyboardIntegration=internal
    '';
  };
}
