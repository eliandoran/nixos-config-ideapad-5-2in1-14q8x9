# Kernel fix: interrupts on both edges of a GPIO that can wake the machine.
#
# Some TLMM pins are routed through the PDC, the always-on interrupt controller
# that wakes the SoC. For those, the pin controller driver hands a request for
# both edges to the PDC unchanged, and on this chip only the rising edge then
# arrives. Measured on the 83GH on two such pins, with the level polled
# alongside: the lid sensor (GPIO 92), whose interrupt came on opening and
# never on closing, so that closing the lid was not detected
# (docs/lid-switch.md); and the tablet indicator (GPIO 95), where six level
# changes gave three interrupts, all rising (docs/sensors.md). That the PDC is
# the cause is inferred from those measurements and the driver's source.
#
# The pin controller framework has a workaround for PDCs like that,
# `wakeirq_dual_edge_errata`: it asks the PDC for one edge at a time, chosen
# from the pin's level, and switches to the other after each interrupt. Other
# Qualcomm SoCs' drivers set it (sc7180, sdm845, sm8150, sm6350); the
# X1E80100's, which the X1P42100 uses too, does not. The patch sets it.
#
# It changes every both-edges interrupt on a PDC pin, not only those two. The
# tablet-mode switch (modules/tablet-mode.nix) depends on it.
#
# Booted on the 83GH: GPIO 95 then raised interrupts on both edges, and the
# tablet-mode switch turned on and off; closing the lid suspended the laptop
# and opening it woke it.
#
# Upstream status: not sent. It would need a test on an X1E80100 machine too.
{ config, lib, ... }:

{
  config = lib.mkIf config.hardware.ideapad-83gh.kernel.fixes {
    boot.kernelPatches = [
      {
        name = "pinctrl-x1e80100-wakeirq-dual-edge";
        patch = ./patches/pinctrl-x1e80100-wakeirq-dual-edge.patch;
      }
    ];
  };
}
