# Keyboard backlight

State on 2026-12-17. Machine: 83GH. The event chain was established on Windows 11, the register and the driver under Linux (7.3.4), both with BIOS Q1CN30WW.

Claims are marked **measured** (observed on the machine), **read** (from the firmware's ACPI tables or from Lenovo's Windows software) or **inferred**.

## Summary

The embedded controller owns the keyboard backlight. On Windows it handles Fn+Space itself and keeps the state in one register. Windows never sets the light: it is only told about a change, so that it can draw the on-screen display. This needs the controller's host mode, which the BIOS switches on for Windows' own boot entry ([`docs/fn-keys.md`](fn-keys.md)).

- **Fn+Space cycles four states** on Windows: off, auto, low, high, in that order. **Measured.**
- **The state is in register `0x08`** of the embedded controller at `0x76` (the controller of [`docs/thermals.md`](thermals.md)). The high nibble is the level, the low nibble the kind of backlight. **Read**, and confirmed under Linux. **Measured.**
- **No Windows software can set the light.** Not the firmware's WMI methods, not Lenovo's Fn-key service, not Lenovo Vantage. **Read.**
- **Under Linux, Fn+Space does nothing unless the host mode is set**, which the embedded controller driver does when the kernel fixes are on ([`docs/fn-keys.md`](fn-keys.md)). Without it, it types a space, and the register does not change. The controller's whole Fn layer is inactive there. **Measured.** The cause is known: the host mode is off ([`docs/fn-keys.md`](fn-keys.md)).
- **Writing the register sets the light.** With the kernel fixes on, the embedded controller driver exposes it as the LED `ideapad::kbd_backlight`, which UPower and the desktops use. See [Under Linux](#under-linux).

## What happens on Fn+Space

On Windows, in order. **Read** from the ACPI tables unless marked.

1. The embedded controller changes the light by itself. Nothing in the tables or in Lenovo's software writes to it (see [What does not control it](#what-does-not-control-it)), and the on-screen display only ever reports a state the controller already has. The controller's own firmware has the code: it moves to the next of the four states, changes the register and queues the event. **Read.** It does so during the Windows logo too, before Windows runs. **Measured.** It only gets there with the host mode on, which the BIOS sets by boot entry ([`docs/fn-keys.md`](fn-keys.md)).
2. The controller raises its interrupt. The tables give it as an edge-triggered, active-low, wake-capable GPIO interrupt on pin `0x140` of the GPIO controller, a number beyond the TLMM's real pins. It stands for TLMM GPIO 66 ([`docs/charging.md`](charging.md) has the derivation).
3. The firmware reads register `0x00`, the pending event ([`docs/sensors.md`](sensors.md)), and gets `0x04`, which means a key event. It then reads the sub-event from register `0x04` and gets `0x86`.
4. The handler for `0x86` reads register `0x08` and turns it into one of four codes (table below). It stores the code in register `0x05`, which the firmware uses as a mailbox, and notifies a WMI device (`PNP0C14`, unit `LSK20`).
5. Windows evaluates that device's event method, which reads the code back from register `0x05`. The code is delivered as the WMI event `LENOVO_UTILITY_EVENT` in `root\WMI`, in its only field, `PressTypeDataVal`.
6. Lenovo's `FnHotkeyUtility.exe` (package "Lenovo Fn and function keys", version 3.0.3.10, installed for the ACPI device `IDEA200E`) subscribes to that event and draws the on-screen display. **Read**, from the query string and event names in the binary.

## The register

Register `0x08`, one byte. **Read**, from the handler for sub-event `0x86`.

- **Low nibble: the kind of backlight.** The firmware knows three kinds: 1 (off and one level), 2 (off and two levels), 3 (off, two levels and auto). This machine cycles four states, so it reads 3. **Inferred**, from the measured cycle.
- **High nibble: the current level.**

| High nibble | State | Code sent to Windows |
|---|---|---|
| `0x0` | off | `0x40` |
| `0x1` | low | `0x41` |
| `0x2` | high | `0x42` |
| anything else | auto | `0x43` |

So the register reads `0x03` for off, `0x13` for low and `0x23` for high. For auto the firmware only tests that the nibble is none of the other three; the controller boots into auto with `0x33`. **Measured** under Linux.

The firmware has an accessor that writes one byte to register `0x08`, next to the one that reads it. Nothing in the tables calls it. **Read.** The controller does accept a write there (see [Under Linux](#under-linux)).

What auto does is not known: whether the controller has a light sensor of its own, or follows something else.

## The live check

**Measured** on 2026-11-18, on Windows, with a PowerShell subscription to `LENOVO_UTILITY_EVENT` (which works without elevation) while Fn+Space was pressed through the cycle twice.

- Nine events arrived, one to two seconds apart: `0x40`, `0x43`, `0x41`, `0x42`, twice round, and `0x40` again.
- The on-screen display showed off, auto, low, high, in that order.
- That matches the table: `0x40` off, `0x43` auto, `0x41` low, `0x42` high.

Register `0x08` itself cannot be read from Windows without a kernel driver, so its values are still the firmware's word, not a measurement.

## What does not control it

Each of these looked like a way to set or read the light. None is. **Read.**

- **`LENOVO_GAMEZONE_DATA`**, the WMI class behind the fan modes ([`docs/thermals.md`](thermals.md)), declares `GetKeyboardLight`, `SetKeyboardLight` and `GetKeyboardfeaturelist`. The firmware's method answers only the three smart-fan calls. The others return nothing.
- **`LENOVO_UTILITY_DATA`**, the class beside the event, has `GetIfSupportOrVersion`, `SetFeature` and `SetFeatureEx`. The first returns constants, the second returns success for two values and does nothing, and the third is not implemented. None of them touches the controller.
- **`LENOVO_OTHER_METHOD`** declares `GetFeatureValue` and `SetFeatureValue`, which the firmware does not answer. It answers only `GetDataByPackage`, a packet interface to the controller through registers `0x10` to `0x13`. Its commands were not worked out; none of the code read for it touches register `0x08`.
- **The ODM's manufacturing interface** (`HUAQIN_MFG_DATA_ULONG`, [`docs/thermals.md`](thermals.md)) reaches registers `0xB0` and above, and the posture register `0x0A`. Its `SetLed` and `GetLed` use register `0xBE`, a factory test whose meaning is not known.
- **Lenovo's Fn-key service** receives the event and draws. Its code that writes HID feature reports is for the LEDs of Lenovo's external keyboards, listed by USB ID.
- **Lenovo Vantage's keyboard add-in** (`IdeaKBDManagerAddin`, 1.0.3.58) handles Fn lock, user-defined keys and the Caps Lock and Num Lock displays. It has no backlight function.

## The keyboard device

**Measured**, by asking Windows for the HID capabilities of each collection, unless marked.

- The keyboard is the ACPI device `QTEC0001`, HID over I2C at address `0x3A`, 400 kHz, on the firmware's `I2C3` (QUP 0 serial engine 2, at `0xB88000`). **Read.**
- Its HID IDs are vendor `0x048D` (ITE), product `0x8987`, version 3. The product ID reads like ITE's IT8987 embedded controller, so the keyboard and the controller at `0x76` are probably one chip on two buses. **Inferred.**
- It has five top-level collections: keyboard (report `0x32`, with the usual LED output), consumer control (`0x33`), wireless radio button (`0x34`), system control (`0x35`), and a vendor-defined one.
- **The vendor-defined collection** is usage page `0xFF83`, usage `0x80`: one feature report, ID `0x5A`, 16 bytes of payload, no input or output reports. Nothing in the ACPI tables or in Lenovo's Fn-key package refers to it, and its purpose is not known. Under Linux it would be reachable through hidraw. It was not read or written.

## Other key events on the same path

The firmware turns eight more sub-events of event `0x04` into codes for the same WMI event, without reading any state. **Read.** They are the Fn-lock change and the keys that send nothing over HID: microphone mute, airplane mode and the star key. [`docs/fn-keys.md`](fn-keys.md) has the table and what was measured. Under Linux none of these reaches anything: the controller's host mode is off there, and nothing answers its interrupt.

## Under Linux

**Measured** on 2026-11-18, kernel 7.3.4 with the kernel fixes on, with `i2ctransfer` from i2c-tools as root on the bus of [`docs/thermals.md`](thermals.md) (`/dev/i2c-2`; check, the number is not stable). The embedded controller driver holds the address, so `-f` is needed.

- **Reading.** `i2ctransfer -f -y 2 w1@0x76 0x08 r1` reads `0x33` after boot: auto, with the kind of backlight 3, as the firmware's table has it.
- **Fn+Space does not work.** Pressed through the cycle twice while the register was polled every 0.2 s: the keyboard light did not change, the register stayed at `0x33`, and the keyboard sent an ordinary Space key over HID. Fn+Space, Fn lock and the Fn shortcuts all fail the same way ([`docs/fn-keys.md`](fn-keys.md)).
- **Writing.** `i2ctransfer -f -y 2 w2@0x76 0x08 <value>` writes one byte. First `0x33`, the value the register already held, then `0x03`, `0x23`, `0x13` and `0x33` again. Each read back as written and the light followed: off, then on, with `0x13` visibly dimmer than `0x23`. The high level is itself not very bright. Nothing else changed: the fan mode register `0x07` and the hwmon readings stayed as they were.

### The driver

With `hardware.ideapad-83gh.kernel.fixes` on, the embedded controller driver (`modules/kernel-fixes/embedded-controller/`) registers the LED `ideapad::kbd_backlight`:

- `brightness`, 0 to 2: off, low, high. Writing it writes `0x03`, `0x13` or `0x23` to register `0x08`. Reading it reads the register; auto reads as 0.
- `auto`: reads 1 while the controller runs the light by itself (`0x33`). Writing 1 selects auto; writing 0 returns to the last brightness set.
- It registers only if the low nibble of `0x08` reads 3, the kind this machine has, so that a controller with another layout is never written.

UPower finds it as the keyboard backlight (`org.freedesktop.UPower.KbdBacklight`, maximum 2), so desktops that use UPower get a keyboard-brightness control. **Measured**, with the module loaded by hand on 7.3.4: each brightness and auto wrote the expected value and switched the light.

What is still open:

- **Fn+Space reaching the desktop.** Fn+Space works once the driver has set the host mode, and the driver tells the LED class about each change ([`docs/fn-keys.md`, The events](fn-keys.md#the-events)). UPower hears of it only on a kernel with `CONFIG_LEDS_BRIGHTNESS_HW_CHANGED`, which the kernel fixes turn on; without it the desktop's slider does not follow the key. With it GNOME's control follows Fn+Space (**measured**). Auto has no brightness of its own and shows as off.
- **Auto.** What it follows is not known. How it behaves under Linux was not observed.
- **Suspend.** Whether the controller keeps the state across suspend was not tested.

## How this was read

- The ACPI tables are the live DSDT, which Windows keeps in the registry under `HKLM\HARDWARE\ACPI\DSDT`, decompiled with `iasl` (ACPICA 20230628). It is the firmware's own copy for this machine, where [`docs/thermals.md`](thermals.md) had to take the one from the BIOS update capsule.
- The WMI classes and their methods are from the class definitions in `root\WMI` (`Get-CimClass`).
- Lenovo's Fn-key programs are native ARM64 code; what is said about them comes from their strings. The Vantage add-in is a .NET assembly and was read as IL.
- None of these files is in the repository.
