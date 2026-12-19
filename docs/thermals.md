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
| `wsa884x` (two) | Speaker amplifiers. Both read 0 at rest (see [`docs/audio.md`](audio.md)). |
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
    - `policy4` (CPUs 4 to 7): 710.4 MHz to 3244.8 MHz, plus a single-core boost step at 3417.6 MHz (`scaling_boost_frequencies`).
- Boost is off after boot. How to turn it on, what it gains, and why `scaling_cur_freq` reports 3417.6 MHz on CPUs 4 to 7 even when they run at 3244.8 MHz are in [`docs/cpu.md`](cpu.md).
- The cooling devices `cpufreq-cpu0` (11 states) and `cpufreq-cpu4` (12 states) exist, at state 0, with no zone bound to them. **Measured.**

## Fan

Under Linux:

- **On the stock kernel nothing exposes the fan.** No hwmon device has `fan*` or `pwm*` attributes. **Measured.**
- **`hardware.ideapad-83gh.kernel.fixes`** changes that, with the rest of the kernel fixes (`modules/kernel-fixes/embedded-controller/`):
    - A device tree overlay adds the embedded controller at `0x76` on `i2c5`, with this project's own compatible, `lenovo,ideapad-5-2in1-ec`.
    - A driver, `ideapad-83gh-ec`, built out of tree, binds to it. Through hwmon it reports `fan1_input` (register `0xB9`) and `temp1` to `temp5` (bytes 0 to 4 of `0x0C`), labelled `tz39` to `tz43` after the ACPI zone that reads each. It also runs the keyboard backlight ([`docs/keyboard-backlight.md`](keyboard-backlight.md)).
    - The driver writes three registers: the keyboard backlight's, `0x08`; the host mode in `0x01`, which the Fn layer needs ([`docs/fn-keys.md`](fn-keys.md)); and with it the fan mode `0x07`, set to performance (`0x15`) so that the fan keeps the curve it has without the host mode. It never touches the other fan registers, and never reads `0x00`.
    - Byte 6 of the block is left out because no thermal zone reads it.
    - Tested on 7.3.4:
        - The module was loaded and bound at `0x76` by hand, on the running system.
        - `sensors` showed the fan and the five temperatures. They matched forced raw reads of the same registers taken at the same time: the temperatures exactly, and the fan to within the change between the two reads.
        - The overlay was applied with `fdtoverlay` to the booted device tree, and placed the node beside the four redrivers on `i2c@b94000`.
        - Booted with the option on, on 2026-11-16. The node was in the live device tree, the module loaded by itself at about 4.7 s, and the driver bound to `2-0076` and registered hwmon. `sensors` lists it as `ideapad_83gh_ec-i2c-2-76`.
        - **Measured.**
- The `yogafan` driver is in the kernel and bound to nothing. It is an ACPI driver, and this machine boots from a device tree (`/sys/firmware/acpi` does not exist). **Measured.** It would not apply here anyway. **Inferred.**
- Whether the fan responds to load under Linux has not been tested.

## The embedded controller in the ACPI tables

**Read**, from the DSDT in the BIOS update capsule. It has the lid on pin `0x5C` and differs from the 83HL's DSDT, so it is taken to be the 83GH's. The capsule names no model. Windows reaches all of this through ACPI; under Linux, nothing does.

- **The device.** ACPI device `\_SB.I2C6` is QUP 0 serial engine 5 at `0xB94000`, the controller the device tree calls `i2c5` (`/dev/i2c-2` on the running system).
    - The embedded controller sits on it at address `0x76`, 400 kHz: the same controller as in [`docs/sensors.md`](sensors.md). There is no second controller at `0x60` as on the 83HL.
    - Each register is a GenericSerialBus field: a write of the register number, then a read of a fixed length.
- **Temperatures.** Register `0x0C` is an 8-byte block of temperatures, one byte each, in °C.
    - The firmware's thermal zones TZ39 to TZ43 read bytes 0 to 4.
    - TZ39 throttles all eight CPUs and the GPU. Its passive trip defaults to 64.85 °C, and its critical trip is 99.85 °C.
    - TZ40 acts on the Wi-Fi, TZ41 on the battery device `PMBM`, and TZ42 and TZ43 on all eight CPUs and the GPU. All four are at 94.85 °C, passive and critical.
    - TZ43 is also a switch. Two controller events, `0x9E` and `0x9F`, move its passive trip to 0 °C and back, which makes Windows drop the CPUs to 710 MHz during fast charging ([`docs/charging.md`](charging.md)).
    - TZ44 and TZ45 read the embedded controller another way, but their `_STA` is 0, so they are disabled.
- **Fan speed.**
    - A WMI device (`\_SB.I2C6.AMW0`, class `HUAQIN_MFG_DATA_ULONG`, a manufacturing interface from the ODM) exposes the controller's registers `0xB0` to `0xFE` one method each. Its MOF names them; it was decompressed with bmfdec.
    - `GetFan1Speed` reads `0xB9` and `GetFan2Speed` reads `0xBA`, two bytes each. `SetFan1Speed` writes `0xBB` and `SetFan2Speed` writes `0xBC`, one byte each.
    - The same interface's `GetEventStatus` reads `0xB6`, the status byte [`docs/sensors.md`](sensors.md) measured, which supports the mapping.
    - It also has `GetTypecTemperature` (`0xD6`) and battery readings (`0xC2` to `0xCA`).
    - The units of the fan speed are not stated.
- **Fan mode.**
    - A second WMI device (`\_SB.GZFD`) implements Lenovo's `LENOVO_GAMEZONE_DATA` interface (GUID `887B54E3-DDDC-4B2C-8B88-68A26A8835D0`). Its MOF lists fan speed methods, but the code implements only the smart fan mode, methods 43 to 45.
    - Setting a mode writes register `0x07`: `0x11` quiet, `0x14` balanced, `0x15` performance.
    - It also moves TZ39's passive trip. With AC power, which is bit 2 of `0xB6`, the trip is 53.85 °C for quiet, 59.85 °C for balanced and 62.85 °C for performance. On battery each is 5 °C lower. All are lower again when byte 6 of the temperature block reads below 10 °C.
    - `0x07` is read back for the current mode, and a change raises WMI event `0xE3`.
- **Measured under Linux**, on 2026-11-16, on AC power:
    - How it was read: as root with `i2ctransfer -y 2 w1@0x76 <reg> r<len>`, the same transaction the ACPI fields describe. Register `0x00` was never read.
    - The run: one sample, then all 8 cores loaded for 90 s, then 60 s of cooling. It started straight after a kernel build: the load average was 12 to 16, and the fan was audibly still running high (observed by the owner). So the "idle" values below are not idle.
    - `0xB9` read `0x0E92` to `0x0EC0`, little-endian, which is 3730 to 3776. It barely changed through the run, which matches a fan already near its top speed from the build. The run says nothing about whether the speed can change.
    - `0xBA` read 0 throughout: there is one fan.
    - `0x07` read `0x00`, which is none of the three modes. Nothing has set it since boot.
    - `0xB6` read `0x1c`: AC power, laptop posture.
    - The temperature block at the start was 60, 51, 66, 45, 62, 0, 29, 0 °C.
        - Under load, byte 0 (TZ39) rose to 74 °C and byte 2 (TZ41) to 79 °C, and both fell again in the cool-down.
        - Bytes 1, 3 and 4 moved by a few degrees.
        - Byte 6 stayed at 29 °C. That is close to the battery's 30.5 °C, but whether it is the battery is unconfirmed.
    - The CPU sensor `cpu0-3-btm` reached 93 °C.
    - A second run sampled every 15 s while the build continued. When the load fell from 13 to 10 and byte 0 dropped to 52 °C, `0xB9` fell to 3327 and then 3180. It went back to about 3740 when the load returned.
        - So `0xB9` is the live fan speed, in RPM. **Inferred**, from the values.
        - The controller varies the fan with temperature under Linux, with no mode set and nothing from the operating system. **Measured.**
    - 25 minutes of sampling every 15 s followed, through several builds and the pauses between them:
        - The speed moved in steps, about 2170, 2370, 2570, 2770, 3180, 3480 and 3740 RPM.
        - The top step, about 3740, held whenever byte 0 was at 59 °C or above. The bottom step, 2170, held with byte 0 at 42 to 46 °C and a load average near 2.5.
        - It moved up within a few samples of the load rising, and came down over about a minute once it fell.
        - The fan never stopped in that run, which never reached true idle.
        - `0x07` stayed `0x00` throughout.
    - **The fan stops at idle.** This was measured after a fresh boot, through the driver and with forced raw reads of `0xB9`.
        - Two minutes after boot, at a load average of about 1, `0xB9` read 0 and byte 0 read 40 °C.
        - Loading all 8 cores, the fan started within 10 s, at 1515 RPM with byte 0 at 51 °C. It climbed by 250 to 400 RPM per 5 s sample, to 3717 RPM at 72 °C within 45 s, and held there as the temperature fell back.
        - So the steps seen before were probably the speeds the fan settled at, not the only speeds it can run. **Inferred.**
- **The fan modes make no measurable difference under Linux**, because the controller ignores them there. It looks at `0x07` only in its host mode, which the BIOS does not switch on for a Linux boot entry ([`docs/fn-keys.md`](fn-keys.md)). Without it the controller always uses the curve of the performance mode. **Read**, in the controller's firmware. With the host mode on, a value that is none of the three modes counts as balanced. The test that showed it, on 2026-11-17, on AC power:
    - How it was tested: each of Windows' three values was written to `0x07`, as a single I2C write of the register and the value, and read back. Each mode then got the same test: 60 s of all-core load, then 60 s of recovery, sampled every 5 s through the driver.
    - These were the first writes ever made to this controller. None caused a problem.
    - Baseline `0x00` against performance `0x15`, both starting with the fan stopped at 38 °C:
        - The fan matched within 30 RPM at every sample: about 1750 RPM at 15 s, 2850 at 30 s, 3700 at 45 s and 3750 at 60 s.
        - Peak byte 0 was 72 °C in both, and the CPU sensors peaked at 93 to 94 °C in both.
        - Both clusters held 3.0 to 3.24 GHz during the load in both.
        - After the load, the fan was back at 2170 and 2370 RPM respectively.
    - Balanced `0x14` and quiet `0x11` started warm, with the fan already near 2200 RPM. Both also reached about 3730 RPM at 60 s, with peak byte 0 at 73 and 74 °C. Quiet does not cap the fan.
    - The mode does not survive a reboot: it read `0x00` after the system was restarted with `0x15` set.
    - On Windows, started from its own entry, each mode selects its own fan curve (**read**) and moves the TZ39 throttling threshold. What the curves are was not worked out.
- **Inferred**, and not tested:
    - TZ39 is the case-temperature zone Windows throttles on, the counterpart of the keyboard zone on Qualcomm's reference laptop.

## What Windows does

**Read**, from the laptop's own Windows installation (driver store, registry hives exported read-only with hivex, and strings in Lenovo's binaries). Nothing was run on Windows.

- **The dispatcher sets the mode.** Lenovo's dispatcher service (`LenovoProcessManagement`, binary `LNVDispatcherService.exe`, from the `lnvprocessmanagement` driver package) sets the fan mode at run time.
    - It calls `LENOVO_GAMEZONE_DATA` on instance `ACPI\PNP0C14\GMZN_0`, which is `\_SB.GZFD` above.
    - Its log strings show it choosing modes from detected usage scenarios and from the Windows power slider, not from a fixed setting.
    - It also logs `fanSpeed1` and `fanSpeed2`.
- **The saved state** is under `Services\LenovoProcessManagement\Performance\PowerSlider`: `ITS_CurrentSetting` 3, `ITS_AutomaticModeSetting` 4, `PowerSlider` 4.
    - The firmware's `SetSmartFanMode` accepts 0x11 to 0x15. So setting 3 is most likely 0x13, which the firmware writes to the controller as balanced (`0x14`). **Inferred**, from the method's arguments; the mapping is not documented.
- **Not installed:** Lenovo's older thermal service (`LITSSVC`), and Vantage's settings for this.
- **Microsoft's own thermal drivers** are generic and carry no fan settings for this machine: `mptfthermalpolicy`, `mptfpowerlimitclient` and `c_thermal`, the Microsoft Platform Tuning Framework and the thermal class filter.
- **Also found:** the dispatcher reads `LENOVO_GSENSOR_DATA` on `ACPI\PNP0C14\YMC_0`. This is a WMI interface for the posture sensor, relevant to [`docs/sensors.md`](sensors.md).

Compared with Linux:

- The fan itself is under the controller's control on both. On Windows a mode is set; on Linux the controller runs with mode `0x00`. That is the performance curve, whatever the mode says (see above).
- Windows also throttles CPU and GPU on TZ39 from 49 to 63 °C, depending on mode and power source. On the charger, with the trip at 59.85 °C, all-core load reached it in 15 s and took the clock to 2.7 GHz. **Measured** on Windows, on 2026-12-16 ([`docs/charging.md`](charging.md)). Linux has nothing that does this, so under sustained load the case can run hotter than on Windows. **Inferred.**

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
    - On the 83GH, `0x76` answers with live data (see [`docs/sensors.md`](sensors.md)), so it is not a dead placeholder here.
    - It also found that `qcom-hamoa-ec`'s cooling state 0 turns the fan off.
- **FadyAckad/fedora-linux-surface-pro-11.** Its fan and platform-profile patches go through the Surface Aggregator, so they do not apply to the 83GH.
- **Tokor0/x1p42100-nixos.** Nothing thermal.

People report thermal shutdowns under long full load on the ThinkPad T14s and the Acer Swift 14, and cap their build parallelism as a workaround. **Read**, from forum and Phoronix reports, not verified.

## Not yet done

- A sustained load, logging the CPU clusters, the GPU, the NVMe and the clock speeds, to find where the frequency drops and whether the fan responds. Safe: it does not involve the ADSP.
- The NVMe SMART log.
