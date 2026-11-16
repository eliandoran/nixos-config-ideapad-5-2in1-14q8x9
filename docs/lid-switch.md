# Lid switch

State on 2026-11-16. Machine: 83GH, BIOS Q1CN30WW, stock kernel 7.3.4, device tree from jglathe/linux_ms_dev_kit.

Claims are marked **measured** (observed on the machine), **read** (from source code, firmware tables or another project) or **inferred**.

## Summary

Opening the lid is detected; closing it is not, so closing the lid does not suspend the laptop. The sensor and the pin are fine. The interrupt for the closing edge is lost between the GPIO controller and the SoC's wakeup interrupt controller. A one-line kernel change is the likely fix. It has been written but never booted.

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

Status: written against 7.3.4, applied in a private configuration, never built or booted. Not sent upstream.

Effects to keep in mind:

- It changes how every both-edges wakeup GPIO is handled on every X1E80100 and X1P42100 machine, not only the lid. Those were presumably losing the same edge, but this is untested beyond reasoning.
- It costs a local kernel build. Here it would go behind `hardware.ideapad-83gh.kernel.fixes`, with the other kernel fixes.
- If it works, it is a candidate for upstream (linux-arm-msm, pinctrl maintainers), where it would need testing on an X1E80100 machine too.

## How to verify

After booting a kernel with the change:

1. `/proc/interrupts`: the `gpio_keys` line for GPIO 92 must rise by two per close-and-open cycle.
2. `journalctl -u systemd-logind` must show "Lid closed." and "Lid opened.", and closing the lid must suspend the laptop.
3. Opening the lid must wake it from suspend.
4. Folding into tablet mode must not suspend it.

## Fallback without a kernel change

Describe the switch with `gpio-keys-polled` instead of `gpio-keys`, a device tree change only. The cost: no interrupt, so opening the lid would no longer wake the laptop from suspend.
