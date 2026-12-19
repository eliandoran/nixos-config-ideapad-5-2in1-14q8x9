# Lid switch

State on 2026-12-18. Machine: 83GH, BIOS Q1CN30WW, kernel 7.3.4, device tree from jglathe/linux_ms_dev_kit.

Claims are marked **measured** (observed on the machine), **read** (from source code, firmware tables or another project) or **inferred**.

## Summary

Without the kernel fix, opening the lid is detected and closing it is not, so closing the lid does not suspend the laptop. The sensor and the pin are fine. The interrupt for the closing edge is lost between the GPIO controller and the SoC's wakeup interrupt controller. A one-line kernel change fixes it. It is one of the kernel fixes (`modules/kernel-fixes/wakeup-gpio-both-edges.nix`); with it, closing the lid suspends the laptop and opening it wakes it. **Measured**, once.

## The hardware

- The lid Hall sensor is on TLMM GPIO 92, active low: the line reads low with the lid shut and high with it open. **Measured**, by sampling the pin state in debugfs while closing and opening the lid.
- Folding the screen all the way round into tablet mode does not change GPIO 92. **Measured.** So the lid switch does not fire in tablet mode, which a 2-in-1 needs.
- The device tree describes it as a `gpio-keys` switch with `linux,code = <SW_LID>`, a wakeup source, on `tlmm 92` with `GPIO_ACTIVE_LOW`. It is the same node as in the other Lenovo X1 device trees in jglathe's tree. **Read.**
- The firmware's ACPI tables read the lid state from the same pin (a GPIO field on pin `0x5C`, which is 92). **Read**, from the DSDT shipped in the BIOS update capsule.

## What goes wrong

- `gpio-keys` registers its interrupt on GPIO 92 as edge, both directions. The interrupt counter in `/proc/interrupts` rose by one per close-and-open cycle where it should rise by two. Correlated with the pin level, the increment happened only on opening (low to high). **Measured.**
- No `SW_LID` event reached `/dev/input/event0`, and logind never logged "Lid closed". **Measured.** Opening produced no event either, because the reported state never changed from open.

## Why

**Read**, from the 7.3.4 sources:

- GPIO 92 is one of the pins the X1E80100 pin controller driver (`drivers/pinctrl/qcom/pinctrl-x1e80100.c`, also used for the X1P42100) maps to the PDC, the always-on wakeup interrupt controller (`{ 92, 138 }` in `x1e80100_pdc_map`).
- For such a pin, `msm_gpio_irq_set_type()` in `pinctrl-msm.c` passes the requested type to the PDC unchanged, including `IRQ_TYPE_EDGE_BOTH`.
- The pin controller framework already handles PDCs that cannot do both edges: when a SoC sets `wakeirq_dual_edge_errata`, it programs one edge at a time and flips the polarity after each interrupt according to the line's current level. The X1E80100 driver does not set that flag. Among the drivers checked, sc7180, sm8150, sdm845 and sm6350 set it; sc8280xp, sm8550, sm8650 and x1e80100 do not.

So the PDC on this chip appears to catch only the rising edge of a both-edges request. **Inferred** from the measurements and the code; not confirmed against documentation.

A second PDC pin behaves the same. GPIO 95, the tablet indicator ([`docs/sensors.md`](sensors.md)), was claimed from user space for both edges on 2026-12-18 while its level was polled: six level changes gave three interrupts, all rising. **Measured.**

## The fix

Set the flag for the X1E80100 pin controller:

```diff
--- a/drivers/pinctrl/qcom/pinctrl-x1e80100.c
+++ b/drivers/pinctrl/qcom/pinctrl-x1e80100.c
@@ -1837,6 +1837,7 @@
 	.ngpios = 239,
 	.wakeirq_map = x1e80100_pdc_map,
 	.nwakeirq_map = ARRAY_SIZE(x1e80100_pdc_map),
+	.wakeirq_dual_edge_errata = true,
 	.egpio_func = 9,
 };
```

Status: applied by `modules/kernel-fixes/wakeup-gpio-both-edges.nix`, behind `hardware.ideapad-83gh.kernel.fixes`. Not sent upstream.

Booted on 2026-12-18, **measured**:

- One close and open of the lid raised two interrupts on GPIO 92. logind logged "Lid closed." and suspended; the kernel entered suspend (`deep`) a second later, and the suspend counted as successful.
- The laptop slept for 14 s and resumed at the moment logind logged "Lid opened.". That the lid woke it is **inferred** from that timing.
- Folding to tablet in the same boot did not suspend it: logind logged no lid event before that close.
- GPIO 95, the tablet indicator, raised interrupts on both edges too ([`docs/sensors.md`](sensors.md)).

Not tested: a longer sleep, and the lid with an external monitor or on mains, where logind's other lid settings apply.

Effects to keep in mind:

- It changes how every both-edges wakeup GPIO is handled on every X1E80100 and X1P42100 machine, not only the lid. Those were presumably losing the same edge, but this is untested beyond reasoning.
- The tablet-mode switch on GPIO 95 depends on it ([`docs/sensors.md`](sensors.md)).
- If it works, it is a candidate for upstream (linux-arm-msm, pinctrl maintainers), where it would need testing on an X1E80100 machine too.

## How to verify

After booting a kernel with the change (all four were seen on 2026-12-18, above):

1. `/proc/interrupts`: the `gpio_keys` line for GPIO 92 must rise by two per close-and-open cycle.
2. `journalctl -u systemd-logind` must show "Lid closed." and "Lid opened.", and closing the lid must suspend the laptop.
3. Opening the lid must wake it from suspend.
4. Folding into tablet mode must not suspend it.

## Fallback without a kernel change

Describe the switch with `gpio-keys-polled` instead of `gpio-keys`, a device tree change only. The cost: no interrupt, so opening the lid would no longer wake the laptop from suspend.
