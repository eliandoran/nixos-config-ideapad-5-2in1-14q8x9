# Fn and top-row keys

State on 2026-11-18. Machine: 83GH, BIOS Q1CN30WW. Established on Windows 11, then checked under Linux 7.3.4 (see [Under Linux](#under-linux)).

Claims are marked **measured** (observed on the machine), **read** (from the firmware's ACPI tables, Lenovo's Windows software or the Linux source) or **inferred**.

## Summary

The keyboard reports its special keys in two ways, and under Linux only part of one of them works.

- **Most are ordinary HID keys**: mute, volume, screen brightness, calculator, Print Screen, the navigation keys on Fn and the arrows, and several keys that send a Windows shortcut. **Measured.** Under Linux the media keys and the calculator arrive with no help from this flake. **Measured.**
- **Three keys send nothing over HID**: microphone mute, airplane mode and the star key. They exist only as events from the embedded controller, the path the keyboard backlight uses (`docs/keyboard-backlight.md`). **Measured.** Under Linux they do nothing. **Measured.**
- **Fn lock is kept by the controller.** On Windows, Fn+Esc switches the top row between the two sets by itself and reports the change as an event. **Measured.**
- **Under Linux the controller's Fn layer is inactive.** The top row sends F1 to F12 and needs Fn for the media keys, Fn+Esc does nothing and its LED stays off, and Fn+Space, Fn+F7, Fn+F9, Fn+F10, Fn+F11 and the Print Screen key send no HID report at all. **Measured.** On Windows the controller does all of this by itself, so it probably waits for something the ACPI firmware does at boot. **Inferred.**
- **The event codes are the ones mainline already knows.** On x86 IdeaPads the `ideapad-laptop` driver receives the same WMI event and maps the same codes to keys. **Read.** That driver is bound to ACPI and cannot run here, but its table says what each code should become.

## How it was measured

A logger ran on Windows while the keys were pressed left to right. It recorded:

- the firmware's key event, `LENOVO_UTILITY_EVENT` (`docs/keyboard-backlight.md`), and the two fan-mode events;
- raw input from the built-in keyboard: key presses, and the reports of its consumer, system-control and radio collections.

Two limits apply to what follows.

- **Windows consumes the last key of its own shortcuts before raw input sees it.** A key that sends such a shortcut shows only its modifiers. The lock key showed this: pressed on the desktop it logged Left Win alone and locked the screen; pressed again on the lock screen, where the shortcut does nothing, it logged Left Win and L. **Measured.**
- **Which key is which comes from the order of pressing**, anchored at F1 and F4, which were also pressed with Fn lock on and sent plain F1 and F4. The positions from F7 on, and of the keys right of F12, are **inferred** from that order.

## The top row

With Fn lock off, each key pressed alone. With Fn lock on, the same functions need Fn, and the keys alone send F1 to F12. **Measured.**

| Key | What it sends | Path |
|---|---|---|
| Esc | Escape | HID keyboard |
| F1 | Mute (consumer usage `0xE2`) | HID consumer control |
| F2 | Volume down (`0xEA`) | HID consumer control |
| F3 | Volume up (`0xE9`) | HID consumer control |
| F4 | Microphone mute: event code `0x3E` | controller event only |
| F5 | Brightness down (`0x70`) | HID consumer control |
| F6 | Brightness up (`0x6F`) | HID consumer control |
| F7 | Left Win and a key Windows consumed | HID keyboard |
| F8 | Airplane mode: event code `0x3F` | controller event only |
| F9 | Left Win and a key Windows consumed | HID keyboard |
| F10 | Left Win + L (lock) | HID keyboard |
| F11 | Ctrl + Alt and a key Windows consumed | HID keyboard |
| F12 | Calculator (consumer usage `0x192`) | HID consumer control |
| after F12 | The star key: event code `0x01` | controller event only |
| after F12 | Right Win + Shift + S (the consumed key, seen under Linux) | HID keyboard |
| after F12 | Print Screen | HID keyboard |

- The microphone-mute key only reports. Windows does the muting in software, and the key holds no state of its own (`docs/audio.md`).
- The keyboard has a radio-button collection and a system-control collection (`docs/keyboard-backlight.md`). Neither sent a report during the test: the airplane-mode key uses the controller event instead. **Measured.**
- The consumed keys can be read under Linux with `evtest` or `libinput debug-events`, where nothing hides them.

## Fn combinations

**Measured.**

- **Fn+Esc** toggles Fn lock. The controller reports code `0x02` when the top row becomes F1 to F12 (Fn lock on) and `0x03` when it becomes the special functions again.
- **Fn+Space** cycles the keyboard backlight (`docs/keyboard-backlight.md`).
- **Fn + the arrow keys** send Page Up, Page Down, Home and End as ordinary keys.
- **Fn+B** sent the Break scan code. Ctrl may have been held at that moment, which turns Pause into Break, so whether the combination alone is Pause or Break is open.
- **Fn + A, C, D, E, F and G** sent the plain letter.
- **Fn + H to Z was not tried.** That leaves three of the firmware's codes without a key (next section).

## The controller's key events

The firmware turns sub-events of the controller's event `0x04` into codes (`docs/keyboard-backlight.md`). The sub-event numbers are **read** from the ACPI tables. The meaning is **measured** where it says so, and otherwise taken from mainline's `ideapad_keymap` (`drivers/platform/x86/lenovo/ideapad-laptop.c`), which handles the same WMI event (GUID `8FC0DE0C-B4E4-43FD-B0F3-8871711C1294`) on x86. **Read.**

| Sub-event | Code | Meaning | In mainline |
|---|---|---|---|
| `0x70` | `0x01` | star key (**measured**) | `KEY_FAVORITES` |
| `0x71` | `0x02` | Fn lock on (**measured**) | ignored, drives the Fn-lock LED |
| `0x72` | `0x03` | Fn lock off (**measured**) | ignored, drives the Fn-lock LED |
| `0x09` | `0x29` | not seen | `KEY_TOUCHPAD_TOGGLE` |
| `0x7A` | `0x2A` | not seen | `KEY_ROOT_MENU` |
| `0x83` | `0x3D` | not seen | performance mode, Fn+Q there |
| `0x84` | `0x3E` | microphone mute (**measured**) | `KEY_MICMUTE` |
| `0x85` | `0x3F` | airplane mode (**measured**) | `KEY_RFKILL` |
| `0x86` | `0x40` to `0x43` | keyboard backlight state (**measured**) | not in the table |

Whether this keyboard has keys for `0x29`, `0x2A` and `0x3D` is not known. No fan-mode event arrived during the test, but Fn+Q was not pressed.

## The microphone-mute LED call

Mainline's `lenovo-wmi-hotkey-utilities` driver drives the mute LEDs of x86 IdeaPads through `LENOVO_UTILITY_DATA`, the WMI class this firmware also has. Comparing the two, **read**:

- The driver asks `GetIfSupportOrVersion` with 20 for the microphone-mute LED and expects 25. This firmware answers 25.
- It asks with 26 for the audio-mute LED and expects 27. This firmware answers 0: not supported.
- It switches the microphone LED with `SetFeature`, 1 for on and 2 for off. This firmware accepts exactly those two values, returns success, and does nothing: the method never reaches the controller.

So the firmware claims a microphone-mute LED that its own method does not drive. Whether the F4 key has an LED on this machine, and what drives it if so, is not established.

## Under Linux

**Measured** on 2026-11-18, kernel 7.3.4. The keyboard is one HID-over-I2C device (`048D:8987`, `i2c-1` address `0x3a`) with one input device. `evtest` on that input device and a dump of its hidraw node ran while the keys were pressed, and register `0x08` of the embedded controller was polled at the same time.

The keyboard behaves as if Fn lock were on, and the controller's own Fn functions are gone:

- **The top row alone sends F1 to F12.** F1, F4, F8 and F10 pressed alone gave `KEY_F1`, `KEY_F4`, `KEY_F8` and `KEY_F10`.
- **With Fn, the HID functions work**: mute, volume down and up, brightness down and up (consumer usages `0xE2`, `0xEA`, `0xE9`, `0x70`, `0x6F`) and the calculator (`0x192`) arrive as `KEY_MUTE`, `KEY_VOLUMEDOWN`, `KEY_VOLUMEUP`, `KEY_BRIGHTNESSDOWN`, `KEY_BRIGHTNESSUP` and `KEY_CALC`.
- **Fn+Esc does not toggle Fn lock.** It sends a plain Escape, and the Fn-lock LED stays off.
- **Fn+Space sends Space.** The keyboard backlight does not change, nor does its register (`docs/keyboard-backlight.md`).
- **Fn+F7, Fn+F9, Fn+F10 and Fn+F11 send nothing.** Over the five seconds in which they were pressed, the hidraw node received no report at all. On Windows these keys send Windows shortcuts over HID, so the keyboard itself drops them under Linux.
- **The key after F12 that sends Right Win + Shift works**, and Linux shows the key Windows consumed: it is `S`, so the key is Win+Shift+S, the Windows screenshot shortcut. A Print Screen key event was not seen.
- **Fn+F4 (microphone mute), Fn+F8 (airplane mode) and the star key send nothing**, as on Windows, where they are controller events only.
- The arrow keys pressed with Fn gave plain arrows in the log; whether Fn was held at that moment was not checked.

So under Linux the controller keeps Fn lock on and does not run its Fn layer: Fn lock, the keyboard backlight and the Windows-shortcut keys are all handled by the controller on Windows, and all are missing here. The HID keys that remain are the ones whose Fn mapping is fixed. **Inferred**: the controller probably waits for something the ACPI firmware does at boot on Windows and Linux never does, such as a write that announces the operating system. The ACPI tables have not been searched for it yet; the next step is to read the DSDT's `_INI`, `_REG` and `_OSI`-dependent code and the embedded controller's GPIO interrupt setup for writes to the controller at `0x76`.

Nothing is packaged for these keys.

- **The controller's keys** need its events. The interrupt is not in the device tree, its pin is not known, and reading the event register dequeues events, which the embedded controller driver (`modules/kernel-fixes/embedded-controller/`) deliberately never does (`docs/keyboard-backlight.md`). A driver that handled the interrupt could report these codes with mainline's key codes, but only once the controller generates them under Linux.
- **The keyboard backlight** can be set without the keys, through the driver's LED (`docs/keyboard-backlight.md`).

## Still to read on Windows

The question: **what does the host write to the embedded controller after power-on that Linux never writes?** The Fn layer is the test for it, and the microphones may depend on the same write (`docs/audio.md`, What is left). This section is the brief for that search, to be done on Windows with the live tables (the decompiled DSDT and every SSDT, as in `docs/keyboard-backlight.md`, How this was read).

What is known that bears on it:

- Under Linux, after a cold boot, the controller acts as if Fn lock were on and runs none of its Fn functions (see Under Linux). **Measured.**
- Under Linux, register `0x07` (fan mode) reads `0x00`, which is none of the values Windows writes (`docs/thermals.md`). So Windows writes the controller at some point after power-on, and nothing on Linux does. **Measured** on Linux; when Windows makes that write is not known.
- The controller is at I2C address `0x76`, reached through GenericSerialBus fields (`docs/thermals.md`, The embedded controller in the ACPI tables). Its interrupt is GPIO pin `0x140`; event register `0x00`, sub-event `0x04`, mailbox `0x05` (`docs/keyboard-backlight.md`).

### 1. Map every write

List every field in the tables that is backed by the controller at `0x76`: name, register, length. Then every place that stores to one of those fields. For each, give:

- the register and the value written, or where the value comes from;
- the method that writes it, and the condition it sits under (an `_OSI` result, `OSYS`, a flag);
- when that method runs, as far as the tables tell: at boot, on wake, on an event, or only when a driver calls it.

Registers that are written but never read, or written with constants, are the best candidates. So are writes to registers not yet explained in these docs.

### 2. The paths that run without being asked

In order of likelihood:

1. **`_REG`** methods, anywhere, for the GenericSerialBus space (`0x09`). The operating system calls them when it makes the I2C region available. The classic "the OS is ready" write sits here, often with a flag such as `ECAV` that other methods test before touching the controller.
2. **`_INI`** of the controller's device, of its parent I2C controller, of `\_SB`, of the WMI device `LSK20`, of the keyboard (`QTEC0001`), and of the Lenovo devices `IDEA200D` and `IDEA200E`.
3. **`_OSI` and `OSYS`.** Code that sets a variable from the Windows version and later writes it, or something derived from it, to the controller.
4. **`_OSC`** on `\_SB` and on the controller's device.
5. **Modern Standby.** The `_DSM` with UUID `c4eb40a0-6cd2-11e2-bcfd-0800200c9a66` (the low-power S0 idle notifications): Windows calls its display-off, display-on, sleep-entry and sleep-exit functions, and controllers often get a command there. Also `_PS0`, `_PS3`, `_ON`, `_OFF`, `_WAK`, `_PTS`.
6. **The interrupt's setup.** `_AEI` and the `_EVT` (or `_Exx`) handler for pin `0x140`. Look for an event-enable or mask write besides the reads of `0x00`, `0x04` and `0x05`.

### 3. The paths a driver calls

Methods that only run when a Windows driver asks for them:

- every `_DSM` (with its UUID and function numbers) on the keyboard, the controller, `IDEA200D`, `IDEA200E` and the audio codec's device;
- the WMI methods of `LSK20` and the other `PNP0C14` devices (`_WDG`, `WMxx`) that reach the controller, including `GetDataByPackage` through registers `0x10` to `0x13`.

For each one that writes the controller, find which driver binds the device (`pnputil /enum-devices /drivers`) and whether that driver calls it: look for the method name or the UUID in its binaries.

### 4. Audio, while there

Any field, method or comment that ties the controller to audio: names with `MIC`, `AUD`, `DMIC`, `AMP` or `CODEC`, and any GPIO the controller's methods drive. `docs/audio.md` says the tables write no controller register for audio. That was read for the codec's devices; confirm it across the whole of the tables.

### 5. If the tables show nothing

Record which ACPI methods Windows runs during boot, with an ETW boot trace of the kernel's ACPI provider. `logman query providers` gives its exact name. A write made from a method no one would think to read shows up there.

### What to bring back

- A table: register, value, method, condition, when it runs. Mark each line **read**, and say which of them run without a driver.
- No ASL in the repository or in commits. Describe each write; do not paste the method (`CLAUDE.md`, no vendor material).
- The writes to try under Linux, in order, with the values the firmware itself uses. Each is then repeated with `i2ctransfer` from a cold boot. Fn+Space is the first check (the backlight changes, or `0x08` moves). A microphone recording comes second, because it runs the audio graph on the ADSP.
