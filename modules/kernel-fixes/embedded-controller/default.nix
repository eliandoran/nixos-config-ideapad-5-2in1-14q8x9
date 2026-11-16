# Kernel fix: the embedded controller's fan speed and temperatures, through
# hwmon, so that `sensors` and desktop monitors show them.
#
# The controller runs the fan by itself, under Linux as under Windows, but
# nothing in Linux could read it: the device tree has no node for the
# controller and no driver knows it. Its registers were read from the firmware's
# ACPI tables and confirmed by reading them under Linux (docs/thermals.md).
#
# Two parts:
#
# - A device tree overlay that adds the controller at 0x76 on i2c5. The
#   compatible string is this project's own; no upstream binding exists.
# - driver/ideapad-83gh-ec.c, a read-only hwmon driver, built out of tree
#   against config.boot.kernelPackages. It reports fan1 (RPM, register 0xb9)
#   and five temperatures (bytes 0 to 4 of register 0x0c), labelled with the
#   ACPI thermal zone that reads each. It writes nothing.
#
# Tested on 7.3.4 by loading the module and binding it at 0x76 by hand: its
# readings matched raw reads of the same registers.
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

    hardware.deviceTree.overlays = [
      {
        name = "ideapad-83gh-embedded-controller";
        dtsText = ''
          /dts-v1/;
          /plugin/;

          / {
            compatible = "lenovo,ideapad-5-2in1";
          };

          &i2c5 {
            #address-cells = <1>;
            #size-cells = <0>;

            embedded-controller@76 {
              compatible = "lenovo,ideapad-5-2in1-ec";
              reg = <0x76>;
            };
          };
        '';
      }
    ];
  };
}
