# Keyboard backlight

State on 2026-11-18. Machine: 83GH, BIOS Q1CN30WW. Everything here was established on Windows 11; nothing has been tested under Linux yet.

Claims are marked **measured** (observed on the machine), **read** (from the firmware's ACPI tables or from Lenovo's Windows software) or **inferred**.

## Summary

The embedded controller owns the keyboard backlight. It handles Fn+Space itself and keeps the state in one register. Windows never sets the light: it is only told about a change, so that it can draw the on-screen display.

- **Fn+Space cycles four states**: off, auto, low, high, in that order. **Measured.**
- **The state is in register `0x08`** of the embedded controller at `0x76` (the controller of `docs/thermals.md`). The high nibble is the level, the low nibble the kind of backlight. **Read.**
- **No Windows software can set the light.** Not the firmware's WMI methods, not Lenovo's Fn-key service, not Lenovo Vantage. **Read.**
- **Under Linux nothing reads or sets it**, because the whole chain on Windows runs through ACPI, and this machine boots Linux from a device tree. Reading register `0x08` should give the state, and writing it may set it. Neither has been tried: see [Still to test under Linux](#still-to-test-under-linux).

## What happens on Fn+Space

On Windows, in order. **Read** from the ACPI tables unless marked.

1. The embedded controller changes the light by itself. Nothing in the tables or in Lenovo's software writes to it (see [What does not control it](#what-does-not-control-it)), and the on-screen display only ever reports a state the controller already has. That the controller handles the key without help is **inferred** from this. It follows that Fn+Space should work under Linux with no software at all; that is **inferred** too.
2. The controller raises its interrupt. The tables give it as an edge-triggered, active-low, wake-capable GPIO interrupt on pin `0x140` of the GPIO controller, a number beyond the TLMM's real pins. Which TLMM pin that is has not been established.
3. The firmware reads register `0x00`, the pending event (`docs/sensors.md`), and gets `0x04`, which means a key event. It then reads the sub-event from register `0x04` and gets `0x86`.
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

So the register should read `0x03` for off, `0x13` for low and `0x23` for high. For auto the firmware only tests that the nibble is none of the other three; `0x33` is the natural value. **Inferred.**

The firmware has an accessor that writes one byte to register `0x08`, next to the one that reads it. Nothing in the tables calls it. **Read.** That suggests the controller accepts a write there, and that the firmware's authors never needed one. **Inferred.**

What auto does is not known: whether the controller has a light sensor of its own, or follows something else.

## The live check

**Measured** on 2026-11-18, on Windows, with a PowerShell subscription to `LENOVO_UTILITY_EVENT` (which works without elevation) while Fn+Space was pressed through the cycle twice.

- Nine events arrived, one to two seconds apart: `0x40`, `0x43`, `0x41`, `0x42`, twice round, and `0x40` again.
- The on-screen display showed off, auto, low, high, in that order.
- That matches the table: `0x40` off, `0x43` auto, `0x41` low, `0x42` high.

Register `0x08` itself cannot be read from Windows without a kernel driver, so its values are still the firmware's word, not a measurement.

## What does not control it

Each of these looked like a way to set or read the light. None is. **Read.**

- **`LENOVO_GAMEZONE_DATA`**, the WMI class behind the fan modes (`docs/thermals.md`), declares `GetKeyboardLight`, `SetKeyboardLight` and `GetKeyboardfeaturelist`. The firmware's method answers only the three smart-fan calls. The others return nothing.
- **`LENOVO_UTILITY_DATA`**, the class beside the event, has `GetIfSupportOrVersion`, `SetFeature` and `SetFeatureEx`. The first returns constants, the second returns success for two values and does nothing, and the third is not implemented. None of them touches the controller.
- **`LENOVO_OTHER_METHOD`** declares `GetFeatureValue` and `SetFeatureValue`, which the firmware does not answer. It answers only `GetDataByPackage`, a packet interface to the controller through registers `0x10` to `0x13`. Its commands were not worked out; none of the code read for it touches register `0x08`.
- **The ODM's manufacturing interface** (`HUAQIN_MFG_DATA_ULONG`, `docs/thermals.md`) reaches registers `0xB0` and above, and the posture register `0x0A`. Its `SetLed` and `GetLed` use register `0xBE`, a factory test whose meaning is not known.
- **Lenovo's Fn-key service** receives the event and draws. Its code that writes HID feature reports is for the LEDs of Lenovo's external keyboards, listed by USB ID.
- **Lenovo Vantage's keyboard add-in** (`IdeaKBDManagerAddin`, 1.0.3.58) handles Fn lock, user-defined keys and the Caps Lock and Num Lock displays. It has no backlight function.

## The keyboard device

**Measured**, by asking Windows for the HID capabilities of each collection, unless marked.

- The keyboard is the ACPI device `QTEC0001`, HID over I2C at address `0x3A`, 400 kHz, on the firmware's `I2C3` (QUP 0 serial engine 2, at `0xB88000`). **Read.**
- Its HID IDs are vendor `0x048D` (ITE), product `0x8987`, version 3. The product ID reads like ITE's IT8987 embedded controller, so the keyboard and the controller at `0x76` are probably one chip on two buses. **Inferred.**
- It has five top-level collections: keyboard (report `0x32`, with the usual LED output), consumer control (`0x33`), wireless radio button (`0x34`), system control (`0x35`), and a vendor-defined one.
- **The vendor-defined collection** is usage page `0xFF83`, usage `0x80`: one feature report, ID `0x5A`, 16 bytes of payload, no input or output reports. Nothing in the ACPI tables or in Lenovo's Fn-key package refers to it, and its purpose is not known. Under Linux it would be reachable through hidraw. It was not read or written.

## Other key events on the same path

The firmware turns eight more sub-events of event `0x04` into codes for the same WMI event, without reading any state. **Read.** Which keys raise them was not tested.

| Sub-event (register `0x04`) | Code sent to Windows |
|---|---|
| `0x09` | `0x29` |
| `0x70` | `0x01` |
| `0x71` | `0x02` |
| `0x72` | `0x03` |
| `0x7A` | `0x2A` |
| `0x83` | `0x3D` |
| `0x84` | `0x3E` |
| `0x85` | `0x3F` |

Lenovo's utility names the events it handles: besides the four backlight states they include Fn lock on and off, the performance-mode key, microphone mute, the camera switch and the touchpad switch. **Read.** Which code is which was not worked out. Under Linux none of these reaches anything, for the same reason as the backlight: nobody answers the controller's interrupt.

## Still to test under Linux

Both tests use `i2ctransfer` from i2c-tools as root, on the bus of `docs/thermals.md` (`/dev/i2c-2` so far; check, the number is not stable). With the kernel fixes on, the hwmon driver holds the address, so `-f` is needed.

1. **Read the state.** `i2ctransfer -f -y 2 w1@0x76 0x08 r1` sends the register number and reads one byte. It writes nothing else. Run it, press Fn+Space, and run it again, through all four states. Expected: `0x03`, `0x33`, `0x13`, `0x23`. This also settles whether Fn+Space works under Linux at all.
2. **Write the state**, only once reading works and the values are as expected. `i2ctransfer -f -y 2 w2@0x76 0x08 0x23` writes one byte, `0x23`, to register `0x08`. Then read it back and look at the keyboard.
   - This is the one unknown here. The firmware's unused accessor is the only sign that the controller takes a write at `0x08`.
   - Writes to register `0x07` (the fan mode) have been made on this machine without trouble, and this is the embedded controller, not the ADSP. Even so, a write the controller does not expect could do anything. Save your work first.
   - Write only values that were read from the register in step 1.

If both work, the natural home is the embedded controller driver (`modules/kernel-fixes/embedded-controller/`), as an LED class device named `kbd_backlight`, which UPower and the desktops pick up. Two things would still be open:

- **Changes made with Fn+Space** would go unnoticed unless the driver polls, because the controller's interrupt is not described in the device tree and its pin is not known. Handling the interrupt also means reading register `0x00`, which dequeues events, something the driver deliberately does not do today.
- **Auto** has no place in the LED class's brightness scale and would need its own attribute.

## How this was read

- The ACPI tables are the live DSDT, which Windows keeps in the registry under `HKLM\HARDWARE\ACPI\DSDT`, decompiled with `iasl` (ACPICA 20230628). It is the firmware's own copy for this machine, where `docs/thermals.md` had to take the one from the BIOS update capsule.
- The WMI classes and their methods are from the class definitions in `root\WMI` (`Get-CimClass`).
- Lenovo's Fn-key programs are native ARM64 code; what is said about them comes from their strings. The Vantage add-in is a .NET assembly and was read as IL.
- None of these files is in the repository.
