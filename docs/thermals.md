# Thermals

State on 2026-11-16. Machine: 83GH, stock kernel 7.3.4, device tree from jglathe/linux_ms_dev_kit (root `compatible`: `lenovo,ideapad-5-2in1`, `lenovo,thinkpad-t14s`, `qcom,x1p42100`).

Claims are marked **measured** (observed on the machine), **read** (from source code, firmware tables or another project) or **inferred**.

## Summary

Linux sees plenty of temperature sensors but acts on few of them. It throttles only the GPU itself, and leaves the CPU, the fan and the case temperature to the firmware. Nothing in this repository changes thermal behaviour yet. Nothing has been load-tested.

- The SoC and PMIC sensors all report, and the readings are plausible. **Measured.**
- The CPU cooling devices exist but are bound to no thermal zone. Linux never slows the CPU for heat. The CPU zones only have a critical trip at 115 °C, which shuts the machine down. **Measured.**
- The GPU is the one part Linux throttles, from 95 °C. **Measured.**
- The fan is invisible: no hwmon device exposes a fan speed or a PWM. **Measured.** The embedded controller presumably runs it on its own. **Inferred.**
- There is no skin or chassis temperature sensor. **Measured.**

## Sensors

The thermal zones, from `/sys/class/thermal`. **Measured.**

| Zones | Source | Trips | Bound cooling |
|---|---|---|---|
| `cpu0-*`, `cpu1-*` (top and bottom per core, 16), `cpuss0/1-top/btm` (4) | TSENS | critical 115 °C | none |
| `gpuss-0` to `gpuss-3` | TSENS | passive 95 °C, critical 115 °C | `devfreq-3d00000.gpu` |
| `aoss0-2`, `mem`, `video`, `nsp0-3`, `camera0-1` | TSENS | hot 90 °C, critical 115 °C | none |
| `pm8550`, `pm8550ve-2/8/9`, `pmc8380-3/4/5` | PMIC temperature alarms | passive 95 °C, hot 115 °C | none |
| `qcom-battmgr-bat` | battery, through the battery manager | none | none |

- The TSENS zones come from three controllers, `c271000`, `c272000` and `c273000.thermal-sensor`. Each has its interrupts in `/proc/interrupts`, through both the PDC and the GIC. **Measured.**
- These trip points are the generic X1E80100/X1P42100 values, not settings for the 83GH. **Inferred**: the trips match across every zone of a kind, and the device tree falls back to the ThinkPad T14s's compatible.
- `nsp0-3` are the compute DSP. Reading its temperature goes through TSENS, not the DSP, so it is safe. **Inferred** from the driver path; it was read without incident. **Measured.**

Temperatures that hwmon reports outside any thermal zone. **Measured.**

| hwmon | Reading |
|---|---|
| `nvme` | Composite, Sensor 1, Sensor 2. Composite has max 82.85 °C and crit 84.85 °C. `temp1_alarm` was 0. The kernel logs that these are not attached to a thermal zone. |
| `ath12k_hwmon` | Wi-Fi chip. It also registers a cooling device, `ath12k_thermal` (100 states), which is bound to nothing. |
| `wsa884x` (two) | Speaker amplifiers. Both read 0 at rest (see `docs/audio.md`). |
| `qcom_battmgr_bat` | Battery, the same value as the thermal zone. |

## Snapshot

One reading after 1 h 30 of desktop use. Load average 11 to 13, falling, with nothing busy at the time, probably after a build. **Measured.**

| Sensor | °C |
|---|---|
| CPU cores and clusters | 58 to 64 |
| GPU | 52 to 54 |
| NSP, camera, video, memory, AOSS | 53 to 56 |
| PMICs | 50 to 69 (pm8550ve-9 69, pmc8380-3 and -5 67) |
| Battery | 30.5 |
| Wi-Fi | 54 |
| NVMe Composite / Sensor 1 / Sensor 2 | 70 / 91 to 92 / 70 |

NVMe Sensor 1 sat at 91 to 92 °C over several reads, above the drive's Composite crit. Composite was 70 °C, inside the limits, and no alarm was raised. On this unit the drive is a Samsung OEM SSD (MZAL8 series); other units may have a different drive. A secondary sensor reading well above Composite is common on Samsung controllers, and the drive throttles on Composite. **Inferred**, not checked against the drive's documentation. The SMART log (warning and critical temperature time, throttle counters) has not been read. It needs root.

## CPU frequency and throttling

- The cpufreq driver is `scmi`. **Measured.** CPU frequency is requested from the SoC's own firmware over SCMI rather than programmed by Linux. **Read**, from the mainline X1E device tree and driver.
- No LMh or DCVS (hardware limit) interrupts appear in `/proc/interrupts`. **Measured.** Upstream has no LMh driver for this SoC family. The CPU throttles itself in firmware, which is why upstream removed the CPU passive trips (commit 06eadce93697, 2025: they were "redundant anyway because the CPU is throttled automatically"). The scmi cpufreq driver takes the firmware's limit-change notifications and applies them as a frequency cap (commit 34059ed0f30f, in 6.14). **Read.** Neither has been seen acting on this machine.
- Two policies with 12 frequencies each, governor `schedutil`. **Measured.**
  - `policy0` (CPUs 0 to 3): 710.4 MHz to 3244.8 MHz.
  - `policy4` (CPUs 4 to 7): 710.4 MHz to 3417.6 MHz. 3417.6 MHz is listed in `scaling_boost_frequencies`.
- The global `cpufreq/boost` and both policies' `boost` read 0. `policy4`'s `scaling_max_freq` still reads 3417.6 MHz, and it was seen running at that frequency. **Measured.** How the two fit together has not been looked into.
- The cooling devices `cpufreq-cpu0` (11 states) and `cpufreq-cpu4` (12 states) exist, at state 0, with no zone bound to them. **Measured.**

## Fan

- No hwmon device has `fan*` or `pwm*` attributes. **Measured.**
- The `yogafan` driver is in the kernel and bound to nothing. It is an ACPI driver, and this machine boots from a device tree (`/sys/firmware/acpi` does not exist). **Measured.** It would not apply here anyway. **Inferred.**
- The embedded controller (I2C `0x76`, see `docs/sensors.md`) is the likely owner of the fan. **Inferred.** Its registers for fan speed or thermal policy, if any, have not been identified. The ACPI tables have not been read for fan or thermal-zone methods.
- Whether the fan responds to load under Linux has not been tested.

## What others have done

State in November 2026. **Read** unless marked. Nothing thermal exists for the 83GH anywhere.

Upstream (mainline):

- **CPU.** The CPU passive trips were removed on purpose (commit 06eadce93697), and throttling is left to the firmware. Commit 408b79c097d0 (7.1) gave the CPUs `#cooling-cells`, which is why the cpufreq cooling devices exist. Its author meant them for userspace thermal daemons, not for device-tree cooling maps.
- **GPU.** It does not throttle by itself, so commit 5ba21fa11f47 (6.16) added the 95 °C passive trip bound to the GPU. Before that, X1E GPUs were reported reaching about 120 °C (Phoronix, as reported).
- **Skin temperature.** Only Qualcomm's reference laptop has it, in 7.4-rc1 (commit 4d80ac275534, series "hamoa-crd: Introduce thermistor-based CPU throttling"). Thermistors on the `pmk8550_vadc` PMIC ADC feed thermal zones. The keyboard zone throttles the CPUs from 53 °C, and the back cover zone throttles the GPU from 64 °C.
  - It needs the ADC5 Gen3 driver (7.1) and the ADC_TM5 Gen3 driver (7.3), so the stock kernel already has what it needs.
  - It is the template for an 83GH device tree, which would need the thermistor channels this machine uses. These could perhaps be found in its ACPI tables. **Inferred.**
- **Embedded controller drivers** in `drivers/platform/arm64/`:
  - `asus-glymur-ec` (Zenbook A14/A16) and `lenovo-yoga-slim7x-gen11-ec` (Snapdragon X2), both 7.4-rc1, and `huawei-gaokun-ec` expose fan speed or temperatures through hwmon.
  - `qcom-hamoa-ec` (7.2) is for Qualcomm's reference boards only.
  - None fits the 83GH.
- **Under review:**
  - Hardware-binned trip points, which pick the trip temperatures from fuses.
  - Throttling of the compute DSP from the NSP zone.
  - An RFC that reads the Yoga Slim 7x's fan speed and one temperature from its embedded controller at `0x76`, using commands `0x22` and `0x29` (September 2026, not merged).

Other projects:

- **jglathe/linux_ms_dev_kit.**
  - The 83GH device tree has no thermal zones, ADC channels or embedded controller node.
  - The ThinkPad T14s device tree is the only Lenovo one with thermal wiring. Its embedded controller provides keyboard and charging zones, and the charging zone throttles every CPU from 55 °C. That embedded controller is different hardware from the 83GH's, but the cooling map is the pattern.
- **kuruczgy/x1e-nixos-config.** Its README marks thermal throttling as unsupported on every device.
- **mich-de/ubuntu-ideapad-slim5x-83hl (83HL).** Read from its docs and source, not verified there.
  - It finds the 83HL's Lenovo embedded controller at I2C `0x60` on the same bus, behind ACPI device `I2C6`. It finds a Qualcomm placeholder (`QCOM0C87`) at `0x76`.
  - Three ACPI thermal zones (TZ39 to TZ41) read their temperature from that embedded controller.
  - Its read-only hwmon driver for that embedded controller probes, but reads only zeros so far.
  - On the 83GH, `0x76` answers with live data (see `docs/sensors.md`), so it is not a dead placeholder here.
  - It also found that `qcom-hamoa-ec`'s cooling state 0 turns the fan off.
- **FadyAckad/fedora-linux-surface-pro-11.** Its fan and platform-profile patches go through the Surface Aggregator, so they do not apply to the 83GH.
- **Tokor0/x1p42100-nixos.** Nothing thermal.

People report thermal shutdowns under long full load on the ThinkPad T14s and the Acer Swift 14, and cap their build parallelism as a workaround. **Read**, from forum and Phoronix reports, not verified.

## Not yet done

- A sustained load, logging the CPU clusters, the GPU, the NVMe and the clock speeds, to find where the frequency drops and whether the fan responds. Safe: it does not involve the ADSP.
- The thermal and fan parts of the ACPI tables, and what the embedded controller exposes for them.
- The NVMe SMART log.
