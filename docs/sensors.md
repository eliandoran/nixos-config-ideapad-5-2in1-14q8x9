# Sensors, tablet mode and screen rotation

Written so that someone new can continue the work. The accelerometers are packaged as `hardware.ideapad-83gh.sensors` (`modules/sensors.nix`, with `tools/extract-sensors.sh`), tested on 2026-11-17. Tablet mode is packaged as a switch on GPIO 95 (`modules/tablet-mode.nix`), tested on 2026-12-18. The rest is investigation, last run on 2026-12-18.

Machine: 83GH, BIOS Q1CN30WW, stock kernel 7.3.4, device tree from jglathe/linux_ms_dev_kit, Lenovo ADSP firmware loaded.

Each claim is marked **measured** (observed on the machine), **read** (taken from firmware tables, vendor configuration or another project's notes) or **inferred**.

## Summary

- Both accelerometers work under Linux. They are two Bosch BMI3x0 IMUs, one in the display and one in the keyboard half, and they hang off the ADSP's sensor core, not off a bus Linux can see. **Measured.**
- Getting them needs a file server for the DSP with write support. The stock `hexagonrpcd` 0.4.0 crashes the ADSP, and an ADSP crash freezes this machine. **Measured, twice.** nixpkgs' 0.5.0 still has no write path. **Read**, from its source.
- Packaged: the file server starts at boot, and `iio-sensor-proxy` reports the display's orientation correctly in all four directions. **Measured**, over two boots.
- Lenovo's hinge-angle sensor on the DSP works once it gets its own request (message 512 with the two rigid bodies). It reports the hinge angle and the posture (laptop, flat, tablet, stand, tent) as on-change events. **Measured.**
- With the embedded controller in its host mode ([`docs/fn-keys.md`](fn-keys.md)) the posture also reaches the kernel's side with no hinge subscriber: the DSP puts the posture code on three GPIOs, the controller copies it to its posture register, drives the slate pin (GPIO 95) and sends an event. Without the host mode none of that happens. **Measured**; see [With the host mode on](#with-the-host-mode-on).
- The embedded controller has one status bit that is set at the full fold. **Measured.**
- Packaged: tablet mode, as a `SW_TABLET_MODE` switch on GPIO 95 in the device tree (`modules/tablet-mode.nix`). It needs the file server, the host mode and a kernel fix for interrupts on both edges. GNOME rotates the screen, offers the on-screen keyboard and ignores the keyboard with it. **Measured**, over one boot.
- Not done: suspend with the sensors on, the gyroscopes, any light or proximity sensor.

## Safety: read this first

Two of the three attempts on 2026-11-16 took the machine down.

- Writing `stop` to the ADSP's remoteproc `state` reset the SoC at once, with nothing logged. The Surface Pro 11 project documents the same. Never do it.
- An ADSP firmware crash is followed by the kernel restarting the ADSP, and on this kernel that restart hit a NULL pointer dereference in `clk_q6dsp_prepare` (`snd_q6dsp_common`, reached from the audio clock driver's probe) five seconds later. The desktop froze. This is a kernel bug independent of sensors, and it is unreported.
- Before any attach, the remoteproc `recovery` attribute of the ADSP is set to `disabled` (by hand during the investigation, by the module's guard now), on the theory that a crash would then leave the ADSP down (no battery status or audio until reboot) without reaching the restart path. No crash has happened since, so this safety net is **untested**.
- Do not attach to the sensor domain again in a boot where the kernel log already has `crash detected in adsp`.
- The Surface Pro 11 notes report the CDSP asserting around sensor streams starting and stopping. That was not seen here in about fifteen short streams, and whether a CDSP restart is safe on this kernel is unknown.

Warn whoever is at the keyboard, and have them save their work, before anything in this document is run.

## How the hardware is wired

- The IMUs are on I2C or I3C instances owned by the ADSP's sensor core (protection domain `sensor_pd`). The device tree has no node for them and should not get one. **Read**, from the vendor's sensor configuration, which names `bmi3x0` instances 0 (display) and 1 (keyboard).
- On Windows the client is Qualcomm's sensor driver, bound to two ACPI stubs ("Sensor Platform Device - Display" and "- Keyboard"). **Read.**
- The sibling clamshell, the IdeaPad Slim 5x (83HL), has no sensors at all according to its owner's analysis, which also notes that Lenovo's specification lists an accelerometer only for the 2-in-1. **Read**, from mich-de/ubuntu-ideapad-slim5x-83hl.

## Setting it up

1. Mount the Windows partition (GNOME Files unlocks BitLocker with the recovery key and mounts it under `/run/media/$USER/`), then build the served tree. It reads only the Windows partition and writes only the destination, which must be empty or not exist:

    ```sh
    sudo nix run .#extract-sensors -- /run/media/$USER/Windows /var/lib/ideapad-83gh/sensors
    ```

2. Turn the module on and reboot. Save your work first: the first attach happens during boot.

    ```nix
    hardware.ideapad-83gh.sensors.enable = true;
    ```

3. Check: `systemctl status ideapad-83gh-sensors` shows it running, with only the three refusals listed under step 3 below in its log, and `monitor-sensor --accel` (from `iio-sensor-proxy`) prints an orientation.

What the module does:

- Builds FadyAckad's hexagonrpc fork at `40e5041` (step 3 below), and runs it as an unprivileged `hexagonrpcd` user in the `fastrpc` group, which a udev rule gives access to `/dev/fastrpc-adsp`.
- Starts it from that same udev rule, through `SYSTEMD_WANTS`, when the node appears. The node only appears once the ADSP has booted.
- Runs a guard as `ExecCondition` before every start: no attach once `crash detected in adsp` is in the boot's kernel log, none after 12 attaches in a boot, and ADSP recovery disabled first (see the safety section).
- Skips the service when `/var/lib/ideapad-83gh/sensors` has no registry, so the system builds and boots without the files.
- Adds `ssc-accel` to `IIO_SENSOR_PROXY_TYPE` on the FastRPC node (the proxy's own rule enables only light and compass there), sets the mount matrix, and turns on `hardware.sensor.iio`.

The tree lives in `/var/lib`, not the Nix store. The DSP writes to the registry, and the store sets every modification time to 1, which would make the DSP discard the registry (step 2 below). Running the extraction again needs an empty destination, and the DSP only rereads its files at the next boot.

On the first test, the script's output was byte-identical to the tree that worked by hand, with the same modification times, apart from four registry files the DSP had rewritten during that earlier attach. **Measured.**

## How it works

### 1. Kernel side

Nothing to change. Already present on the stock kernel: `/dev/fastrpc-adsp`, QRTR, and the ADSP advertising QMI service 400 ("Snapdragon Sensor Core"), visible with `qrtr-lookup`. The service is registered whether or not the sensor core has its configuration, so its presence proves nothing. **Measured.**

### 2. Files the DSP asks for

They come from the owner's Windows installation and must never be committed here. `tools/extract-sensors.sh` collects them. Two sources, both on the Windows system partition (BitLocker-encrypted on this unit; it was unlocked read-only with `cryptsetup --type bitlk --readonly` and mounted with `ntfs3`):

| Source on Windows | Content |
|---|---|
| `Windows/System32/DriverStore/FileRepository/qcsensorsconfigcrd8380.inf_arm64_*/` | about 60 sensor configuration JSONs, `json.lst`, `sns_reg_config`, and six platform identity files (`hw_platform`, `soc_id`, ...) |
| `Windows/System32/drivers/DriverData/QUALCOMM/fastRPC/persist/sensors/registry/` | the registry the DSP built under Windows: a `registry/` directory of about 340 entries, plus `sns_reg_version` and `parsed_file_list.csv` beside it. Per unit: it holds the factory calibration of both IMUs. |

This unit has no `fastRPC/vendor/etc/sensors/config` override folder, which the Surface Pro 11 has.

Layout to serve, relative to the directory given to `hexagonrpcd -R`:

```
sensors/config/                 the JSONs and json.lst
sensors/sns_reg.conf            the package's sns_reg_config
sensors/persist/sns_reg_version
sensors/persist/parsed_file_list.csv
sensors/persist/registry/       the registry entries; must be writable
socinfo/                        the six platform identity files
```

Three details decide whether it works. All three were **measured** here, match the Surface Pro 11 notes, and are handled by the script:

- **Line endings.** Every text file in the package is CRLF. `sns_reg.conf`, `json.lst` and the `socinfo` files must be converted to LF, or the DSP asks for a registry path ending in a carriage return and finds nothing. The JSONs and registry entries can stay as they are.
- **Modification times.** Copy with times preserved (`cp -p`), and restore the time after stripping CRs. The registry records a timestamp per configuration file, and the DSP discards and rebuilds the whole registry when they differ. On this unit the recorded stamps equalled the package files' mtimes exactly.
- **The platform identity files are served as Windows ships them**, even though they describe Qualcomm's reference board (`hw_platform` is `CRD`, `soc_id` is not this chip's). The JSONs are matched against those values.

The package also carries three camera tuning files (`.pb`). Windows maps them to `/vendor/lib64/camera`, the sensor core never asks for them, and the script leaves them out. **Read**, from the package's INF, and **measured**: no request for them in the file server's log.

### 3. A file server that can write

The DSP writes to its registry at every attach. Stock `hexagonrpcd` refuses writes, and this firmware treats that as fatal: the kernel logs `PDM: service 'sensor_process' crash` with an assertion in `sns_registry_sensor.c`, and the whole ADSP goes down. The same failure is reported upstream as linux-msm/hexagonrpc issue 29, on the 83HL.

What worked: the `sp11-sensors` branch of FadyAckad/hexagonrpc at commit `40e5041` (upstream `598b591` plus five commits). It adds real writes confined to the registry tree, serves the registry's parent directory, and answers unsupported requests instead of exiting. It is not merged upstream. The module builds it by overriding `src` on nixpkgs' `hexagonrpc` package. Adding `-Dhexagonrpcd_verbose=true` logs every request, which helps when debugging but floods the journal.

```
hexagonrpcd -f /dev/fastrpc-adsp -d adsp -s -R <dir>
```

It only attaches to the existing sensor domain. On a healthy attach the log shows a burst of reads, then writes, then three renames of a temporary file into the registry. Refusals of `oemconfig.so`, `sns_tppe.so` and one Windows test path are normal. The server needs access to `/dev/fastrpc-adsp`, which the module grants through the `fastrpc` group.

The DSP reads its configuration once per ADSP boot. A failed first attempt cannot be retried without a reboot.

### 4. Reading sensors

`ssccli` from libssc, as an unprivileged user:

```
ssccli --sensor accelerometer
```

nixpkgs' libssc was enough for this (0.2.2 on 2026-11-16, 0.4.4 on 2026-11-17). Results, laptop open on a desk, **measured**:

| Sensor | Reading (m/s²) | Meaning |
|---|---|---|
| default accelerometer | X≈1.1, Y≈9.2, Z≈3.3 | the display, upright and leaning back about 20° |
| the other accelerometer | X≈-0.8, Y≈-0.2, Z≈-10.1 | the keyboard half, lying flat |

Both magnitudes are within a few percent of gravity. With the module, the display upright and leaning back less, it read X≈0.1, Y≈9.7, Z≈1.4.

The display's sign convention matches the Surface Pro 11's (Y positive when upright), and that project's `ACCEL_MOUNT_MATRIX="-1,0,0;0,-1,0;0,0,1"` is right here too. With it, `monitor-sensor --accel` reported, **measured**:

| Position | Orientation reported |
|---|---|
| upright | `normal` |
| left edge down | `right-up` |
| right edge down | `left-up` |
| upside down (tent) | `bottom-up` |

`iio-sensor-proxy` found the accelerometer on its own probe at boot, in both boots tested, so the re-probe the Surface Pro 11 needs for late sensors was not needed here. Both libssc and the proxy warn that the firmware's mount matrix is all zero; the one from udev replaces it.

## What the sensor core advertises

Found with a probe build of libssc (see "The probe" below). **Measured.**

| Data type | Count | Notes |
|---|---|---|
| `accel` | 2 | BMI3x0; both stream |
| `gyro` | 2 | BMI3x0; discovered, never streamed |
| `sensor_temperature`, `motion_detect` | 2 each | BMI3x0; discovered only |
| `gravity` | 1 | Qualcomm fusion; streams |
| `tilt`, `amd`, `sig_motion` | 1 each | Qualcomm algorithms; `amd` answered |
| `hinge_angle` | 1 | name `angle`, vendor BOSCH, on-change; refuses to start, see below |
| `angle`, `sns_angle`, `device_orient` | 0 | not advertised under these names |

Light, proximity, magnetometer and pressure sensors were not queried. The package has configuration for such chips, but those files describe the reference board, and whether the 83GH carries any of them is unknown.

libssc asks for the default sensor of a type only, which is the display accelerometer. Reaching the keyboard one needs a lookup that returns every sensor of the type.

## The hinge angle

### Lenovo's design

- The vendor configuration has an algorithm `sns_angle` that takes both accelerometers and has thresholds for the posture: laptop up to 172°, flat up to 200°, stand or tent up to 350°, tablet up to 360°. It names three output GPIOs (224, 232, 234). A second entry, `hingeangle`, names GPIO 174 with thresholds at 170° and 190°. **Read.**
- The embedded controller has a mode register with five values (1 laptop, 2 flat, 3 tablet, 4 stand, 5 tent) and an event for changes of it; the firmware's own description calls the register "Gsensor mode". **Read**, from the ACPI tables.
- Three pins are enough to encode five modes, so the chain is: DSP algorithm, three GPIOs, embedded controller, mode register. **Measured** with the controller in its host mode ([below](#with-the-host-mode-on)); without it the controller ignores the pins.

### What happens under Linux

These were measured with the controller's host mode off, as it was before the embedded controller driver set it.

- With the sensor core running and both accelerometers streaming, the mode register stays at 1 and no event arrives while the screen is folded all the way round. **Measured.**
- libssc's two standard requests get a standard error event (message id 130, error 2, "not supported"): the on-change request (514) and the streaming request (513) with a sample rate. **Measured.**
- The sensor's own request works: message id 512 with the payload `sns_hinge_angle_config { rigid_body: [0, 1] }` (bytes `08 00 08 01`), found in the Windows driver (see below). Tested on 2026-11-17 with the probe's `SSC_PAYLOAD_HEX`, over about 2½ minutes of folding through every posture, with no ADSP crash. **Measured.**
- The Surface Pro 11 project offers nothing here. It takes tablet mode from its keyboard cover's controller and never uses a hinge sensor.

### How Windows uses it

Read from the Windows install on this unit, and not yet tried on Linux:

- **The tablet-mode switch Windows sees is GPIO 95.** The DSDT declares it as device `CIND` (`_HID` `ID9001`, `_CID` `PNP0C60`), an interrupt on both edges of TLMM GPIO 95. Windows binds it to `msgpiowin32`, Microsoft's stock "GPIO Laptop or Slate Indicator" driver, which only reads the pin. So something else drives the pin. The Generic Buttons Device (`ACPI0011`) carries only power and volume, and the keyboard controller's HID descriptor (`048D:8987`) has no slate usage. **Read**, from the DSDT in the BIOS image, Windows' device registry, and the HID descriptor in sysfs.
- **Lenovo ships no posture driver.** The two Lenovo ACPI devices (`IDEA200D`, `IDEA200E`) are its process management and Fn-key services. **Read**, from their INFs.
- **Qualcomm's sensor driver (`qcSensors.dll`) knows the hinge sensor's own request.** It embeds the protobuf definition `sns_hinge_angle.proto`: one message, `sns_hinge_angle_config`, with a single field, `repeated int32 rigid_body = 1` (at most two entries), sent with **message id 512**, not 513 or 514. The INF gives the display device rigid body 0 and the keyboard device rigid body 1, so the request is probably `rigid_body: [0, 1]`. **Read**, from the descriptor in the DLL; the values are **inferred**.
- **The driver handles `hinge_angle` apart from the sensors it registers with Windows.** `lid_angle` is not in the registry list Windows gets, yet device setup looks `hinge_angle` up by name, on the display device only. Whether it then sends the request above was not traced through the disassembly. **Read**, partly; the conclusion is **inferred**.

The likely chain on Windows, **inferred**: the sensor driver starts `hinge_angle` with message 512; the DSP's algorithm sets its posture GPIOs; GPIO 95 (directly or through the embedded controller) tells Windows about tablet mode, and the three other pins give the controller its five modes.

### What the sensor reports

Each event is a standard sensor event (message id 1025) with two floats and a status. **Measured**, about 360 events while folding from laptop through every posture to full fold and back:

- **The hinge angle in degrees**, 0 to 360, one event every 1 to 2 degrees of movement and none while the hinge is still.
- **A posture code**, the same five values as the embedded controller's mode register: 1 laptop, 2 flat, 3 tablet, 4 stand, 5 tent. The changes followed Lenovo's thresholds: 1 below about 172°, 2 from 172° to 200°, 3 from about 351°. Between 200° and 350°, 4 and 5 both occurred, presumably told apart by which half faces down (**inferred**).
- **The status**: 3 (high accuracy) on most events. About one event in seventeen had status 0, with angle and posture both 0. Those are to be ignored.
- **A wrap at full fold**: just past 360° the angle reads 0 to 2° with posture 1 (laptop) for a moment, before going back to 359° and posture 3. A client has to debounce this, or it will flick out of tablet mode at full fold.

While it ran with the controller's host mode off, GPIO 95 stayed low, and the embedded controller's mode register stayed at 1. **Measured**, polled every 0.5 s. The three posture pins were not watched then. Status register `0xB6` bit 1 was set for about 5 s around the full fold, as before.

### With the host mode on

**Measured** on 2026-12-18 under 7.3.4, with the embedded controller driver keeping the controller in its host mode. The posture pins (from debugfs), GPIO 95 and registers `0x0A` and `0xB6` were sampled ten times a second while the laptop was folded through the postures, and the driver's debug messages showed the events it took off the queue. Two runs: one with a client subscribed to the hinge sensor (a daemon this flake had then, which logged each posture the sensor reported), one with that client stopped. The file server and `iio-sensor-proxy` (reading the display accelerometer) ran in both.

| Posture | GPIO 224 / 232 / 234 | Register `0x0A` | GPIO 95 |
|---|---|---|---|
| laptop | high / low / low | `0x01` | low |
| flat | low / high / low | `0x01` | low |
| stand | low / low / high | `0x04` | high |
| tent | high / low / high | `0x05` | high |
| tablet | high / high / low | `0x03` | high |

- **The three pins carry the posture code in binary**: GPIO 224 is bit 0, 232 bit 1, 234 bit 2. The kernel sees them as outputs it did not set, so the DSP drives them. They changed within about 0.1 s of the postures the hinge sensor's client logged.
- **The controller copies the code to register `0x0A`** one or two samples later. Flat is the exception: the register read `0x01` while the pins said flat, also when flat was held for 5 s.
- **GPIO 95 is the tablet switch**: high in stand, tent and tablet, low in laptop and flat, the split a tablet-mode switch wants. It changes with the register, so the controller drives it. **Inferred.**
- **The controller sends event `0x87`** when the register changes. It is an event of its own, not a key event. In the second run each of the four changes gave one. In the first, a change from stand to laptop gave none, though the register and GPIO 95 changed; so the event may be lost, by the controller or on the interrupt.
- **The controller absorbs the wrap at full fold.** There the pins fell back to the laptop code for seconds, as the sensor's readings do, while the register stayed at `0x03` and GPIO 95 high. Bit 1 of `0xB6` was set over the same time.
- **It needs no hinge subscriber.** The second run, with the client stopped, gave the same pins, register, GPIO 95 and events. So did a later boot in which nothing ever subscribed to the hinge sensor ([Tablet mode](#tablet-mode)). Nor does it need `iio-sensor-proxy` reading the accelerometer: with the proxy stopped as well, so that the sensor core had no client at all, the pins, the register and GPIO 95 followed two folds as before. **Measured** on 2026-12-18.
- GPIO 174, the `hingeangle` entry's pin, stayed low throughout.

So with the host mode, tablet mode can reach the kernel with nothing of ours in user space, from GPIO 95 or from event `0x87` and register `0x0A`. Two things stand between GPIO 95 and a plain `gpio-keys` switch. The pin is one of those routed through the PDC (**read**, `x1e80100_pdc_map`), where a both-edges interrupt loses the falling edge ([`docs/lid-switch.md`](lid-switch.md)), so the switch would turn on and never off. **Measured** on 2026-12-18: with the pin claimed from user space for both edges (libgpiod's `gpiomon`) and its level polled alongside, three folds to stand and back gave six level changes and three interrupts, all rising, at the moments the level went high. And the file server still has to run, since the pins come from the DSP's sensor core.

## Tablet mode

`modules/tablet-mode.nix` adds a `SW_TABLET_MODE` switch on GPIO 95 to the device tree's `gpio-keys` node, beside the lid switch. The option `hardware.ideapad-83gh.tabletMode.enable` is on whenever `sensors.enable` and `kernel.fixes` both are. Nothing of ours runs in user space for it.

It rests on three things:

- **The sensor file server**, so that the DSP's sensor core has its configuration and drives the posture pins.
- **The embedded controller's host mode**, which the embedded controller driver sets. Only then does the controller turn the posture pins into GPIO 95 ([With the host mode on](#with-the-host-mode-on)).
- **The both-edges fix** (`modules/kernel-fixes/wakeup-gpio-both-edges.nix`, [`docs/lid-switch.md`](lid-switch.md)), so that the pin's falling edge raises an interrupt too.

The controller does the filtering a client of the hinge sensor would have to do: it keeps the pin high through the false laptop reading at full fold. Flat counts as laptop.

Tested on 2026-12-18 after a boot with the overlay and the fix, in which nothing subscribed to the hinge sensor; the file server and `iio-sensor-proxy` ran:

- The `gpio-keys` input device carries both switches, and GPIO 95's interrupt counted eight edges over the folds made, an even number where the unfixed kernel gave one per fold and return. **Measured.**
- GNOME entered tablet mode and left it again, rotated the screen and brought up the on-screen keyboard. The keyboard did not type in tablet mode, and its backlight went off. Reported by the person testing.

Not tested yet:

- whether a fold wakes the laptop from suspend (the switch is not a wakeup source, but its pin is a wakeup pin). The switch and rotation themselves work after a suspend (reported by the person testing, 2026-12-19);
- what happens while the hinge axis is vertical.

The switch needs no client of the sensor core. With `iio-sensor-proxy` stopped, two folds to stand or tablet and back gave four interrupts on GPIO 95, one per change. **Measured.** So tablet mode does not depend on the desktop running the proxy; only rotation does.

Before the switch was in the device tree, a daemon made one in user space from the hinge sensor's readings. With that one the keyboard kept typing in tablet mode. **Measured.** The cause:

- libinput only suspends a keyboard while a tablet-mode switch is on if it has tagged the keyboard internal, and only a quirk does that.
- Its stock quirks cover PS/2 keyboards and, from ITE, USB ones. This keyboard is ITE `048D:8987` on I2C, so no quirk matches it.
- **Read**, from libinput 1.31's source (`fallback_pair_tablet_mode`, `evdev_tag_keyboard`) and quirks. `libinput quirks list` showed no quirk on the keyboard.

The module therefore adds one to `/etc/libinput/local-overrides.quirks`, matched by bus, vendor, product and this model's DMI name. Checked with `libinput quirks list --data-dir`: it tags the keyboard internal and touches nothing else. With it, the keyboard is ignored in tablet mode (reported by the person testing, 2026-11-18, and again with the device tree switch on 2026-12-18).

The touchpad needs nothing, since libinput pairs any touchpad not tagged external (**read**, from its source). It is ignored in stand and tablet posture (reported by the person testing, 2026-12-18).

Two faults seen on 2026-12-19, both unexplained, in a session about a day old that had been through three suspends and one restart of `iio-sensor-proxy`:

- **GNOME stopped rotating the screen in tablet mode.** The switch was on and the proxy reported each tilt to `monitor-sensor`, yet mutter's `PanelOrientationManaged` stayed false, also after the orientation lock was toggled. **Measured.** Mutter sets it only in touch mode, with an accelerometer known to it and a built-in panel (**read**, `update_panel_orientation_managed`, mutter 51). The proxy sends property changes only to clients that hold a claim on a sensor, and mutter holds none while the orientation is unmanaged (**read**, both sources), so a mutter that missed the accelerometer when the proxy was restarted under it would stay that way. That this is what happened is **inferred**, and not reproduced. A suspend is the less likely cause: after a reboot rotation worked again, and still did after one suspend and wake (reported by the person testing; the kernel log shows the suspend). The accelerometer stream itself survived the earlier suspends too.
- **The touchpad moved the pointer only with two fingers**, for a while after the laptop was unfolded from tablet posture, and then recovered by itself (reported by the person testing). The touchpad's interrupt and the kernel log showed nothing wrong at the time. A touch left stuck from when libinput suspended the touchpad would fit. **Inferred**; not captured.

### Two other ways to get tablet mode

Neither is used. They remain as fallbacks.

1. **The embedded controller's status bit.** Register `0xB6`, bit 1, reads 1 with the screen folded back and 0 otherwise (`0x1e` against `0x1c` on this unit, with bit 2 being AC power). **Measured** once in each direction with the sensor core not running, and again with the hinge sensor running, when it was set only around the full fold. In one fold to tablet without the hinge sensor running it did not change, possibly because the fold did not go all the way round (**inferred**). With the host mode on it was set exactly while the posture pins showed the wrap at full fold. Worth testing further before relying on it. No event announces the change, so it has to be polled. Its origin is unknown; a Hall sensor at full fold would fit. **Inferred.**
2. **Compute the angle** from the two gravity vectors about the hinge axis, with Lenovo's thresholds. The hinge sensor above already does this on the DSP, so this is only worth doing if that sensor turns out too costly. It cannot work while the hinge axis is vertical (the laptop held like an open book), where the bit above can serve as a fallback. Not implemented.

Whatever the source, the result has to reach the desktop as a `SW_TABLET_MODE` switch. This matters for rotation too. With a touchscreen and a touchpad, mutter is in "touch mode", which it needs to rotate the screen, only when a tablet-mode switch is on. **Read**, from mutter's source (`update_touch_mode` and `update_panel_orientation_managed`, GNOME 51).

## The embedded controller

Reached read-only with `i2cget` from i2c-tools. **Measured** unless marked.

- I2C address `0x76` on the controller the device tree calls `i2c5` (`/dev/i2c-2` on the running system; check the bus number, it is not stable). The device tree has no node for it and no driver is bound.
- Registers are read as SMBus byte data. The firmware reads a few as longer blocks. (**Read.**)
- `0x00`: pending event, read to dequeue. `0x04`: sub-event for event 4. `0x0A`: posture mode. `0xB6`: status byte described above. (Meanings **read** from the ACPI tables; `0x0A` and `0xB6` values **measured**.)
- Event 4 is a key event. Its sub-events and the keyboard backlight register (`0x08`) are in [`docs/keyboard-backlight.md`](keyboard-backlight.md). (**Read.**)
- It is not the controller of the X1E reference design or the Yoga Slim 7x: those use event register `0x05`, and their drivers will not fit. The 83HL's controller is different again (another address and protocol). (**Read.**)
- Only reads were ever sent. Writing registers is unexplored and should stay that way without a reason.

The ACPI tables also describe a "laptop or slate indicator" on a GPIO (pin 95). With the controller's host mode off it stayed low with a pull-up applied and produced no interrupt while folding. With the host mode on it follows the posture ([With the host mode on](#with-the-host-mode-on)). **Measured.**

## The probe

[`docs/sensors/libssc-probe.patch`](sensors/libssc-probe.patch) is a diagnostic patch against libssc `main` (0.4.4, Codeberg, DylanVanAssche/libssc). It is not meant for packaging. It makes `ssccli --sensor accelerometer` take its behaviour from the environment:

| Variable | Effect |
|---|---|
| `SSC_DATA_TYPE=<name>` | look up and subscribe to this data type instead of `accel` |
| `SSC_ALL_SUIDS=1` | ask for every sensor of the type, and print them |
| `SSC_SUID_INDEX=<n>` | use the n-th one returned |
| `SSC_FORCE_CONTINUOUS=<Hz>` | send the streaming request with this rate |
| `SSC_MSG_ID=<n>` | send this message id as the on-change request |
| `SSC_PAYLOAD_HEX=<hex>` | send these bytes as that request's payload (empty otherwise) |

The hinge sensor, as tested: `SSC_DATA_TYPE=hinge_angle SSC_MSG_ID=512 SSC_PAYLOAD_HEX=08000801 ssccli --sensor accelerometer --timeout 150`. Without `--timeout` ssccli stops after 10 s. It warns that it cannot unpack the events as accelerometer readings, since they carry two values; the `RAW` lines hold them.

It also prints every event for the chosen sensor as `RAW ... msg_id=... <hex>`. Run with `-v` to see the attributes (name, vendor, stream type). Build it by overriding `src` on nixpkgs' `libssc` with the patched tree and `doCheck = false`.

## Lessons from the Surface Pro 11 packaging

That project runs this stack daily on a related SoC. **Read**, from its [`docs/sensors.md`](https://github.com/FadyAckad/fedora-linux-surface-pro-11/blob/main/docs/sensors.md). The module takes the udev start, the guard, the copy under `/var/lib` and the `fastrpc` group from it. The rest is not used yet:

- **Start from udev, not from a boot target.** `/dev/fastrpc-adsp` only appears once the ADSP has booted, 16 to 25 s into boot there. A udev rule on that node starts the file server through `SYSTEMD_WANTS`, and the attach follows about 0.6 s later. The same rule sets `IIO_SENSOR_PROXY_TYPE` to add `ssc-accel`, and the accelerometer mount matrix.
- **A guard before every attach.** An `ExecCondition` helper refuses to start the file server once `crash detected in adsp` is in the boot's kernel log, and after 12 attaches in one boot. It has to be an `ExecCondition`: an `ExecStartPre` failure is retried until the start limit, and `RestartPreventExitStatus` covers only the main process.
- **Suspend.** The stock unit stops on suspend and nothing restarts it, so a second unit restarts it after wake and resets its start limit; re-attaches after a wake are counted apart from boot attaches. The DSP makes no file requests on a re-attach.
- **A writable copy of the registry** under `/var/lib`, made with modification times kept. Rebuilding it only takes effect at the next boot, because the DSP reads its registry once per ADSP boot.
- **Access without root**: a `fastrpc` system group and a udev rule giving it mode 0660 on the FastRPC nodes.
- **libssc** needed three patches (block in the synchronous wait instead of spinning, keep each request's report handler in its own context, reset the handler on open and close) after the sensor proxy spun at a full core and crashed when KDE claimed and released sensors quickly.
- **iio-sensor-proxy** needed a patch to stop all sensor streams on logind's `PrepareForSleep` and restart them on wake, holding a sleep inhibitor lock meanwhile. Without it an open stream raised an interrupt about once a second and ended every deep sleep. Never restart the proxy around a sleep: that is when the CDSP asserted.
- **Late sensors.** The compass appears a few seconds after the physical sensors, after the proxy has already probed. They send a synthetic udev `add` event for the FastRPC node until the proxy reports it, instead of restarting the proxy.

## Where to go next

In rough order of value:

1. **Suspend.** The module leaves the file server running across sleep, where nixpkgs' stock unit stops it before suspend. On the Surface Pro 11 an open sensor stream woke the machine about once a second, and that project patches `iio-sensor-proxy` to pause across sleep and libssc against a stall. Untested here.
2. **Tablet mode.** Run the remaining tests listed under [Tablet mode](#tablet-mode).
3. **Report the kernel oops** on ADSP restart, with the trace. It makes every ADSP fault a freeze.

## Sources

- FadyAckad/fedora-linux-surface-pro-11, [`docs/sensors.md`](https://github.com/FadyAckad/fedora-linux-surface-pro-11/blob/main/docs/sensors.md) and [`docs/tablet-mode.md`](https://github.com/FadyAckad/fedora-linux-surface-pro-11/blob/main/docs/tablet-mode.md): the same sensor framework on the same SoC family, working, with the reasoning written down. The most useful reference by far.
- FadyAckad/hexagonrpc, branch `sp11-sensors`: the file server that worked.
- linux-msm/hexagonrpc, issues 19 and 29, pull request 21: the read-only registry problem upstream.
- mich-de/ubuntu-ideapad-slim5x-83hl: the sibling 83HL, including its sensor analysis and embedded controller notes.
- jglathe/linux_ms_dev_kit, discussion 37: the 83GH's general Linux status.
- DylanVanAssche/libssc (Codeberg) and linux-msm/hexagonrpc: the client library and the file server.
