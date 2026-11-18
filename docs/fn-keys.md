# Fn and top-row keys

State on 2026-11-18. Machine: 83GH, BIOS Q1CN30WW. Everything here was established on Windows 11; nothing has been tested under Linux yet.

Claims are marked **measured** (observed on the machine), **read** (from the firmware's ACPI tables, Lenovo's Windows software or the Linux source) or **inferred**.

## Summary

The keyboard reports its special keys in two ways, and only one of them can reach Linux today.

- **Most are ordinary HID keys**: mute, volume, screen brightness, calculator, Print Screen, the navigation keys on Fn and the arrows, and several keys that send a Windows shortcut. **Measured.** These need nothing from this flake. **Inferred**; not checked under Linux.
- **Three keys send nothing over HID**: microphone mute, airplane mode and the star key. They exist only as events from the embedded controller, the path the keyboard backlight uses (`docs/keyboard-backlight.md`). **Measured.** Under Linux nobody answers that controller's interrupt, so these keys do nothing there. **Inferred.**
- **Fn lock is kept by the controller.** Fn+Esc switches the top row between the two sets by itself and reports the change as an event. **Measured.**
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
| after F12 | Right Win + Shift and a key Windows consumed | HID keyboard |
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

Nothing is packaged for any of this.

- **The HID keys** should arrive as key events without help. Worth one pass with `evtest` to confirm, and to read the keys Windows hid.
- **The controller's keys** need its events. The interrupt is not in the device tree, its pin is not known, and reading the event register dequeues events, which the hwmon driver (`modules/kernel-fixes/embedded-controller/`) deliberately never does (`docs/keyboard-backlight.md`). A driver that handled the interrupt could report these codes with mainline's key codes.
