# Charging: the CPU clock and the battery readings

State on 2026-12-18. Machine: 83GH, BIOS Q1CN32WW, embedded controller firmware 1.32. Most of this was established on Windows 11 or read from firmware. Under Linux only the corrupted battery reading has been seen so far ([Seen under Linux](#seen-under-linux)). The other [tests for Linux](#tests-for-linux) are still to do.

Claims are marked **measured** (observed on the machine), **read** (from the live ACPI tables, the controller's firmware, the Linux source or firmware strings), **reported** (by the owner) or **inferred**.

## Summary

While the battery charges from below about 85 %, Windows drops every CPU core to 710 MHz, the lowest clock step. Two separate faults turned up. In the tests, both showed only while the battery took a high charge current.

1. **The clock drop is requested by the embedded controller and carried out by Windows through ACPI.**
    - The controller raises event `0x9E`. The firmware answers by setting the passive trip point of thermal zone TZ43 to 0 °C. No real temperature is below that, so Windows throttles the CPUs and the GPU to the floor and keeps them there until the controller sends `0x9F`. The handlers are **read**, the throttling **measured**.
    - It is not heat, and it is not the charger running out of power. **Measured.**
    - Linux has no ACPI here and nothing handles the controller's events, so this path cannot slow Linux. **Inferred.** Whether the clock drops under Linux for another reason is not known.
2. **The battery gauge's readings arrive corrupted during fast charging.** Single bits read 1 that should be 0: 45.5 V for 12.8 V, 367 Wh for 40 Wh, 50 °C for 37 °C. **Measured.** The values come from the ADSP, which serves Linux too, and the kernel driver passes them on unchecked (**read**). Linux shows them as well: 678 % on 2026-12-18. **Measured.** The owner takes this fault to be specific to their unit, not to the 83GH (**reported**; see the cause below), so the README does not list it as a known problem.

Two findings help elsewhere:

- **The embedded controller's interrupt is TLMM GPIO 66.** It was the missing piece in [`docs/fn-keys.md`](fn-keys.md) and [`docs/keyboard-backlight.md`](keyboard-backlight.md). See [The interrupt pin](#the-interrupt-pin).
- **The controller sends its charging events only in its host mode**, the same switch that runs the Fn layer. Windows started through systemd-boot does not get it, and was not throttled. See [The link to the Fn layer](#the-link-to-the-fn-layer).

## The clock drop

### Symptom

**Reported**: about 700 MHz with the charger in, 2.7 GHz without it, 3.2 GHz when all is well. It happens with every charger, including the original, and unplugging and replugging sometimes brings the clock back.

### Reproduced

The charger was pulled and put back at about 70 % charge while clocks, limits and power were logged every second. **Measured**, 2026-12-16.

| Time | Event | Clock |
|---|---|---|
| before | charging, TZ43 engaged | throttled |
| 14:30:27 | charger unplugged | |
| 14:30:48 | Windows logs TZ43 as released | 3267 MHz (median of the fastest core), limit 100 % |
| 14:32:03 | charger plugged in, 71 % | 3245 to 3300 MHz |
| 14:32:08.7 | TZ43 engages | limit 54 %, falling to 1670 MHz |
| 14:32:14 | second step | limit 8 %, 1.2 GHz, then 710 MHz |
| 14:32:19 | third step | limit 0 %, **710 MHz on every core**, at 25 to 96 % load |
| 14:35:24 | the limit starts to rise, still on the charger | 1440 MHz, then 2976 MHz |
| 14:35:34 | limit back at 100 %, 75 % charge | 3245 to 3300 MHz |

Only TZ43's limit moved. TZ39 to TZ42 stayed at 100 % throughout.

### Mechanism

**Read** from the live DSDT, except where marked.

1. The controller pulls its interrupt line. The firmware reads the pending event from register `0x00` of the controller (`0x76` on `\_SB.I2C6`, which is `i2c5` in the device tree).
2. Event `0x9E` sets TZ43's passive trip to `0x0AAA`, which is 273.0 K or 0 °C, and tells Windows that the trip changed. Event `0x9F` sets it back to `0x0E60`, 94.85 °C. Besides a generic setter that the power-management driver can call, nothing else writes that trip.
3. TZ43 lists all eight CPUs and the GPU as the devices to slow. Its temperature is byte 4 of register `0x0C`.
4. Windows applies the ACPI passive cooling formula every 5 s: the change in the limit is `_TC1` × (the last change in temperature) + `_TC2` × (temperature − trip). Here `_TC1` is 0 and `_TC2` is 1. At 46 °C over a trip of 0 °C that is 46 points per step: 100, 54, 8, 0. On release it climbs 48 points per step: 0, 48, 96, 100. The measured limits match in both directions. **Measured.**

So the trip is used as a switch, not as a temperature. `_MTL`, the lowest limit the zone may impose, is 0, which is why the clock goes all the way down.

Windows logs the zone as released only once the limit is back at 100 %. From a limit of 0 % that is 15 to 20 s after the controller's event. Allow for this when reading the log (`Microsoft-Windows-Kernel-Power/Thermal-Operational`, event 114).

### When the controller does it

The log goes back to 2026-09-12 and has 19 engagements and 18 releases. **Measured**, unless marked.

- **Only on external power.** It engaged between 2 s and 8 min after the charger was connected, with the battery at 19 to 78 % when plugged in.
- **Unplugging ends it at once.** In all six cases where the charger was pulled while throttled, the controller's release falls within about 5 s of the unplugging, allowing for the delay above.
- **On the charger, it usually ends near 80 %.** Most releases without unplugging came at an estimated 78 to 87 %, which matches the owner's "below 85 % or so". The estimates extrapolate from the charge at plug-in and are **inferred**. Today it ended at 75 %.
- **It depends on the charge at plug-in, and is not certain even then.** Counting sessions on the charger with at least 3 min of use, 13 of the 19 that began below 80 % were throttled, and none of the 15 that began above.

**The condition, from the controller's firmware** (1.32; [`docs/fn-keys.md`](fn-keys.md) has how it was read). **Read.** With the host mode on, and while a flag that looks like external power is set, the controller regularly multiplies the battery's current by its voltage:

- It sends `0x9E` when the result reaches 79 W or the current reaches 7.0 A.
- It sends `0x9F` once the result is below 51 W or the current is 5.0 A or less.
- Only current of one sign counts. With current of the other sign it releases.

The units are **inferred** from the division by a million. The thresholds do not fit the 30 W and 2.2 A measured below, if the gauge is right. Two things may explain that, both **inferred**:

- The sign that counts is negative, which in most battery gauges means discharging. The check would then be a guard against draining the battery hard while on the charger.
- The gauge's wrong bits can imitate that. A current of 2124 mA was read as −30644 mA ([The battery readings](#the-battery-readings)), which is 30 A of the sign that counts. So the faulty readings may trigger the throttle. It remains open why it then lasts for minutes, since one good reading should release it.

What was ruled in or out by measurement, on 2026-12-16:

| Candidate | Result |
|---|---|
| Charging at all | No. It charged at 37 W for 4 min 40 s with no throttle (14:23:32 to 14:28:12). |
| Charger near its limit | No. The input sat at 60 W for 13 s without a throttle, and three engagements came at 55 to 59 W. |
| CPU load | No. All cores loaded for 40 s on the charger, at 77 % and about 2.2 A of charge current, held 3245 MHz for 20 s at 60 W. TZ43 did not engage. |
| Temperature | No. TZ43 read 46 to 53 °C, with and without the throttle. |
| High charge current | Fits that day, but is not sufficient. Every throttled period had 30 W or more going into the pack. Once that fell below about 30 W (2.2 A) there was no throttle for the rest of the test, from 75 % to 82 %. |

One older session does not fit the last row: on 2026-10-15 the throttle held for 28 min while the gauge rose by only 1 Wh. Either the current is not the whole condition, or one of those two gauge readings was wrong.

Otherwise the last row would explain the 85 %. At about 75 % today the pack reached 12.83 V and the charger went from constant current to constant voltage: the voltage held while the current fell from 2.25 A to 1.8 A. Where that change comes depends on the charger, the temperature and the load, so the threshold is a current that looks like a percentage. **Inferred**, from one session.

What the throttle is for is not stated anywhere. Keeping the total draw within the charger's rating during fast charging would make sense. **Inferred.**

### A second, ordinary throttle

The same load test also showed TZ39 at work, the case-temperature zone [`docs/thermals.md`](thermals.md) describes. **Measured** on the charger:

- Its trip was 59.85 °C, the balanced-mode value on external power. It was reached 15 s into the load.
- The limit went down to 79 % in small steps. The clock fell to 2976 MHz and then 2707 MHz, and recovered within a minute of the load ending.

On battery the trip is 5 °C lower (**read**), which may be the owner's 2.7 GHz without a charger. **Inferred.** This one is real thermal throttling. It is unrelated to charging.

## The battery readings

### What goes wrong

The battery has no ACPI methods on this machine. Windows talks to the ADSP's battery manager over PMIC GLink, the same service Linux uses through `qcom_battmgr`. **Read.**

While charging at 30 W or more, 19 of 34 distinct updates held at least one impossible value. **Measured.** In most cases clearing a single bit gives a value that fits the readings around it:

| Quantity | Reported | With one bit cleared | Bit |
|---|---|---|---|
| Voltage | 45480, 45339, 45563, 45523 mV | 12712, 12571, 12795, 12755 mV | 15 |
| Voltage | 14826 mV | 12778 mV | 11 |
| Remaining energy | 360940, 367960, 367830 mWh | 33260, 40280, 40150 mWh | 15 |
| Remaining energy | 39550 mWh | 34430 mWh | 9 |
| Current | −30644 mA | 2124 mA | 15 |
| Current | 3965 mA | 2941 mA | 10 |
| Temperature | 50.0 °C | 37.2 °C | 7 |

The energy counts in units of 10 mWh, so its bits refer to that.

- **Bits only go from 0 to 1**, never the other way.
- **Sometimes many bits are set at once.** The current read −28673 mA, which is `0x8FFF`, for 70 s while the meters put it near 2.9 A.
- **Some errors look believable.** 39550 mWh and 50.0 °C pass a range check.
- **The temperature sometimes reads exactly 298.0 K** (24.9 °C) instead. That looks like a default used when the read fails. **Inferred.**
- **Updates can stop.** The values stayed frozen for at least 7 min 30 s once (until 14:21:48) and for 2 min 27 s later (until 14:35:34), while the pack went on charging at 30 to 45 W.
- **It depends on the charge current.** None of 7 updates on battery and none of 25 updates at 2.25 A or less had an impossible value, apart from one left over for a few seconds after unplugging.

What the user sees is a wrong percentage: 100 % with the pack at 69 %, because 367960 mWh is cut off at full. Two older cases are in the Windows logs, on 2026-09-05 and 2026-12-14, both during or just after charging.

### Charging stops for one heartbeat

Twice, at 14:22:11 and 14:35:21, charging stopped for about 14 s with the charger connected, then resumed. **Measured**, from the power meters. The ADSP's battery manager runs on a 15 s heartbeat while charging (**read**, from its settings), so it probably skipped one round. Both stops came with the input at its 60 W ceiling, and near a spell of bad or frozen gauge values.

**Inferred**: the firmware acts on the same corrupted values. Its temperature limit for charging is 60 °C (**read**), and bit 8 set by mistake would put 37 °C at 62.8 °C.

Both stops also followed a temperature that had fallen back to 24.9 °C while the pack was really near 37 °C, and a rise in charge power right after it: from 34 to 40 W the first time, and from 31 to 45 W over 100 s the second. **Measured.** If the charge current depends on temperature, a wrong temperature would make the firmware charge harder than it should. **Inferred**, and not firmly: two other fallbacks, at 14:24:52 and 14:26:06, changed the power by under 2 W.

### Cause

**Inferred.** An I2C line reads 1 when nothing pulls it low. Bits that are only ever lost towards 1, and only at high charge current, suggest that the gauge cannot pull the data line low enough, for example because the charge current lifts its ground. A poor contact in the battery connector would do that, and so would marginal board design. This is one unit: whether other 83GHs do the same is not known, and no report of it was found online.

It may also be what drives the throttle ([When the controller does it](#when-the-controller-does-it)), if the controller reads the same gauge and sees the same errors. Nothing measured confirms or excludes this.

## The interrupt pin

The tables give the controller's interrupt as pin `0x140` of the GPIO controller, edge-triggered, active low, wake-capable, with a pull-up. That number is beyond the TLMM's real pins. It can be resolved:

- Pins from `0x40` up in steps of `0x40` index the list of interrupts in the GPIO controller's `_CRS`. `0x140` is entry 5, GSI `0x2F8`, which is SPI 728. **Read**; the indexing rule is **inferred** and checked below.
- Mainline's `qcom,pdc-ranges` in `hamoa.dtsi` puts SPI 728 at PDC pin 142, and `x1e80100_pdc_map` in `pinctrl-x1e80100.c` puts PDC pin 142 at **GPIO 66**. **Read.**
- **Check:** the same steps for the lid's virtual pin, `0x340`, give SPI 724, PDC pin 138 and GPIO 92, which is the lid's pin as measured in [`docs/lid-switch.md`](lid-switch.md).
- **Support:** Qualcomm's reference laptop has its controller at the same address `0x76`, with `interrupts-extended = <&tlmm 66 IRQ_TYPE_EDGE_FALLING>` (`x1-crd.dtsi`). The ThinkPad T14s uses GPIO 66 as well. **Read.**
- **Confirmed** on 2026-12-17 under Linux: with GPIO 66 claimed as an input, one press of an event key gave a train of edges on it ([`docs/fn-keys.md`, The events](fn-keys.md#the-events)). **Measured.**

The 83GH device tree does not mention GPIO 66. On both of those boards GPIO 65 is the controller's **reset** line, and both reserve it. The 83GH tree does not reserve it. Do not request or drive GPIO 65.

## The link to the Fn layer

The controller sends `0x9E` and `0x9F` only while its host mode is on. That is the mode that also runs the Fn layer, and the BIOS switches it on only for boot entries with a matching name ([`docs/fn-keys.md`](fn-keys.md)). **Read.** The Windows logs agree. **Measured**:

| Windows started | Charging sessions begun below 80 %, with use | Throttled |
|---|---|---|
| from the BIOS, up to 2026-11-13 | 12 | 9 |
| through systemd-boot, 2026-11-18 to 2026-12-09 | 2 (9 % to 99 %, 30 % to full) | 0 |
| from the BIOS, 2026-12-16 | 5 | 4 |

TZ43 does not appear in the log at all between 2026-11-13 and 2026-12-16.

So the throttle and the Fn layer come and go together. A Windows started through an entry the BIOS does not recognise has neither.

## What Linux does with this

- **The throttle.** There is no ACPI, no TZ43 and no handler for `0x9E`. [`docs/thermals.md`](thermals.md) has no Linux zone bound to the CPUs. If the clock does drop under Linux, the cause is elsewhere:
    - the firmware's own limits, which reach Linux as SCMI limit notifications and lower `scaling_max_freq`;
    - the ADSP, whose charging firmware has a component that works out CPU and GPU power budgets from the charger, the battery and the system load. **Read**, from its strings; whether it acts on this machine is not known.
- **The readings.** `qcom_battmgr` has no plausibility checks. **Read**, in mainline. `energy_now`, `voltage_now`, `power_now` and `temp` are passed through. The battery has no `capacity` file on this machine. UPower computes the percentage as 100 × `energy_now` / `energy_full` and hands it to the desktop without clamping it. **Measured.**

### Seen under Linux

On 2026-12-18 at 21:36, while charging at 41 W from a USB PD charger, UPower and GNOME showed **678 %** (677.726). **Measured.** The sysfs values:

| Value | Read | Comment |
|---|---|---|
| `energy_now` | 366040000 µWh | 36604 × 10 mWh, `0x8EFC`. With bit 15 cleared: 38360 mWh, 71 % of `energy_full` (54010 mWh) |
| `voltage_now` | 12547000 µV | plausible |
| `power_now` | 41204000 µW | plausible |
| `temp` | 304 (30.4 °C) | plausible |

This is the same bit 15 as on Windows ([What goes wrong](#what-goes-wrong)). After that, all four values stayed identical for at least 40 s of reads every 5 s, so updates had stopped too. **Measured.** Nobody checked whether the CPU clock dropped at the same time.

## Tests for Linux

In order of value. Test with the battery **below about 70 %** and the charger in: above that, the current tapers and neither fault shows.

1. **Does the clock drop?** Measure it as in [`docs/cpu.md`](cpu.md), since the sysfs readouts are not reliable: on battery, then 10 s, 1 min and 5 min after plugging in.

    ```sh
    sudo perf stat -e cycles,task-clock taskset -c 4 bash -c 'i=0; while (( i < 3000000 )); do (( i++ )); done'
    grep . /sys/devices/system/cpu/cpufreq/policy*/scaling_max_freq
    ```

    About 3.24 GHz each time means Linux is not affected. About 0.71 GHz means a firmware path; then compare `scaling_max_freq` before and after.

2. **Are the battery readings corrupted?** This only reads sysfs. Let it run for 10 minutes of charging.

    ```sh
    cd /sys/class/power_supply/qcom-battmgr-bat
    while sleep 5; do
      echo "$(date +%T) $(cat status energy_now energy_full voltage_now power_now temp | tr '\n' ' ')"
    done | tee ~/battery.log
    ```

    Look for `energy_now` above `energy_full`, `voltage_now` above 13.5 V, or a `temp` of about 249 while the neighbouring readings are near 370. Each read queries the ADSP, as any desktop's battery indicator does.

3. **Is the fault in the gauge or in the ADSP's link to it?** The controller reports the battery by its own route, in registers the manufacturing interface names ([`docs/thermals.md`](thermals.md)): `0xC5` remaining energy, `0xC6` voltage, `0xC7` current, `0xC9` temperature, two bytes each. For the voltage:

    ```sh
    sudo i2ctransfer -y 2 w1@0x76 0xc6 r2
    ```

    - If these stay sane while the ADSP's values jump, the gauge is fine, and the fault is on the ADSP's side.
    - Units and byte order are not known; compare against a good ADSP reading first.
    - Never write to `0xC0`. It sets the battery mode, which includes ship mode.

## If a fix is wanted

None of this is written yet.

- **Handling the controller's interrupt.** Done in the embedded controller driver, with the interrupt in this flake's overlay ([`docs/fn-keys.md`, The events](fn-keys.md#the-events)). It reads `0x00` until the queue is empty on each interrupt and once when it binds.
- **`0x9E` and `0x9F`.** These appear only if the host mode is turned on ([`docs/fn-keys.md`](fn-keys.md)). The driver turns it on, takes these events off the queue and ignores them. **Do not copy the 0 °C trip**: it would bring the Windows fault to Linux.
- **The battery readings.** A filter in `qcom_battmgr` could drop values that are impossible for the pack, but bits 7 to 10 give believable errors, so it would need to compare with the previous reading too. Before patching, run test 2 to see how often it happens under Linux. The proper fix is in the hardware or the ADSP firmware.

## For the owner

- **On Windows**, unplugging for a few seconds releases the throttle, but it can come back within seconds of plugging in. It stops by itself once the charge current tapers off. Starting Windows through systemd-boot avoided it in both sessions on record, at the cost of Fn lock, Fn+Space and the F7, F9, F10 and F11 shortcuts.
- **The gauge errors are worth a hardware check.** Ask for the battery connector to be reseated or inspected, especially under warranty. The sign to show is a sudden 100 % while charging at around 70 %.

## How this was measured

- **Clock, limits and throttle reasons**: the Windows performance counters `Processor Information` and `Thermal Zone Information`, every second.
- **Power**: the `Energy Meter` counters for the USB input, the whole system and the two CPU clusters. Charge power is the input minus the system, so it includes the charger circuit's losses. It served as the reference while the gauge could not be trusted.
- **Battery**: `root\WMI` `BatteryStatus` every 250 ms, and the battery's own device interface for the temperature.
- **ACPI**: the live DSDT from the registry, decompiled with `iasl` ([`docs/keyboard-backlight.md`](keyboard-backlight.md)).
- **History**: the Windows event logs. Other drops of external power on 2026-12-16 were the owner replugging, not a fault.
- All of it ran without elevation. Nothing on the machine was changed. Two of the CPU loads during the test were the measurement's own: a file search at 14:22 and the 40 s load test at 14:38.
