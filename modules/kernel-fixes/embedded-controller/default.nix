# Kernel fix: the embedded controller's fan speed and temperatures, through
# hwmon, so that `sensors` and desktop monitors show them, the keyboard
# backlight, as an LED class device that UPower and the desktops control, and
# the controller's host mode, which brings the keyboard's Fn layer to life.
#
# The controller runs the fan by itself, under Linux as under Windows, but
# nothing in Linux could read it: the device tree has no node for the
# controller and no driver knows it. Its registers were read from the firmware's
# ACPI tables and confirmed by reading them under Linux (docs/thermals.md).
# The controller runs its Fn layer (Fn lock, Fn+Space for the keyboard
# backlight, the shortcut keys on F7 and F9 to F11) only in a host mode that
# the BIOS switches on for boot entries named like Windows' and for no other.
# Without the driver, under Linux, those keys are dead and the backlight stays
# in whatever state it booted in. Read in the BIOS and the controller's
# firmware; setting the mode by hand brought the keys back (docs/fn-keys.md,
# docs/keyboard-backlight.md).
#
# Three parts:
#
# - A device tree overlay that adds the controller at 0x76 on i2c5, with its
#   interrupt on TLMM GPIO 66, falling edge, pulled up. The pin was derived
#   from the ACPI tables (docs/charging.md) and confirmed by watching it: one
#   press of an event key gave a train of short low pulses. The pull-up is the
#   ACPI tables'. The compatible string is this project's own; no upstream
#   binding exists.
# - driver/ideapad-83gh-ec.c, built out of tree against
#   config.boot.kernelPackages. Through hwmon it reports fan1 (RPM, register
#   0xb9) and five temperatures (bytes 0 to 4 of register 0x0c), labelled with
#   the ACPI thermal zone that reads each. As `ideapad::kbd_backlight` it sets
#   the keyboard backlight (register 0x08): brightness 0 to 2 for off, low and
#   high, and an `auto` attribute for the controller's automatic mode. It sets
#   the host mode (bit 0 of register 0x01) when it binds and after a resume,
#   and clears it when it unbinds and at shutdown. With it, it selects the
#   performance fan mode (0x15 in register 0x07): that is the curve the
#   controller uses without the host mode, and the other curves have not been
#   measured under Linux, which does not throttle the CPUs by case
#   temperature (docs/thermals.md). These three are the only registers it
#   writes.
#   With the interrupt, it reads the controller's event queue and reports the
#   keys that exist only as events (microphone mute, airplane mode, the star
#   key) through an input device, and tells the LED class when Fn+Space
#   changed the backlight (docs/fn-keys.md).
# - A kernel configuration option, LEDS_BRIGHTNESS_HW_CHANGED, without which
#   that last report goes nowhere.
#
# Tested on 7.3.4 by loading the module: the hwmon readings matched raw reads
# of the same registers, and each brightness and auto wrote the expected value
# to 0x08 and switched the light. UPower picked the LED up as the keyboard
# backlight.
# The host mode was tested the same way: loading set both registers, the
# controller kept the fan mode, and unloading cleared the mode bit. After a
# boot with the driver, Fn lock and Fn+Space worked with nothing set by hand.
# The events were tested after a rebuild and a boot: one tap of each of the
# three keys gave one key event, and a held key did not repeat. A suspend and
# a shutdown are not tested yet.
#
# Upstream status: not sent. An upstream driver would need a device tree
# binding for this controller, and would likely also cover the tablet-mode bit
# it reports (docs/sensors.md).
{
  config,
  lib,
  ...
}:

let
  driver = config.boot.kernelPackages.callPackage ./package.nix { };
in
{
  config = lib.mkIf config.hardware.ideapad-83gh.kernel.fixes {
    boot.extraModulePackages = [ driver ];

    # Lets an LED report a brightness change the hardware made by itself. The
    # driver reports Fn+Space that way, and UPower, and through it the
    # desktop's keyboard brightness control, learns of it only through the
    # `brightness_hw_changed` file this option adds. It is off unless a driver
    # in the kernel selects it, which on arm64 none does, and a module built
    # out of tree cannot.
    boot.kernelPatches = [
      {
        name = "ideapad-83gh-led-hw-changed";
        patch = null;
        structuredExtraConfig.LEDS_BRIGHTNESS_HW_CHANGED = lib.kernel.yes;
      }
    ];

    hardware.deviceTree.overlays = [
      {
        name = "ideapad-83gh-embedded-controller";
        dtsText = ''
          /dts-v1/;
          /plugin/;

          / {
            compatible = "lenovo,ideapad-5-2in1";
          };

          &tlmm {
            ec_int_n_default: ec-int-n-state {
              pins = "gpio66";
              function = "gpio";
              bias-pull-up;
            };
          };

          &i2c5 {
            #address-cells = <1>;
            #size-cells = <0>;

            embedded-controller@76 {
              compatible = "lenovo,ideapad-5-2in1-ec";
              reg = <0x76>;

              /* 2 is IRQ_TYPE_EDGE_FALLING. */
              interrupts-extended = <&tlmm 66 2>;

              pinctrl-0 = <&ec_int_n_default>;
              pinctrl-names = "default";
            };
          };
        '';
      }
    ];
  };
}
