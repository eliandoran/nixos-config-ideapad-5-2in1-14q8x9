# Fn and top-row keys

State on 2026-11-18. Machine: 83GH, BIOS Q1CN30WW. Established on Windows 11, then checked under Linux 7.3.4 (see [Under Linux](#under-linux)).

Claims are marked **measured** (observed on the machine), **read** (from the firmware's ACPI tables, Lenovo's Windows software or the Linux source) or **inferred**.

## Summary

The keyboard reports its special keys in two ways, and under Linux only part of one of them works.

- **Most are ordinary HID keys**: mute, volume, screen brightness, calculator, Print Screen, the navigation keys on Fn and the arrows, and several keys that send a Windows shortcut. **Measured.** Under Linux the media keys and the calculator arrive with no help from this flake. **Measured.**
- **Three keys send nothing over HID**: microphone mute, airplane mode and the star key. They exist only as events from the embedded controller, the path the keyboard backlight uses (`docs/keyboard-backlight.md`). **Measured.** Under Linux they do nothing. **Measured.**
- **Fn lock is kept by the controller.** On Windows, Fn+Esc switches the top row between the two sets by itself and reports the change as an event. **Measured.**
- **Under Linux the controller's Fn layer is inactive.** The top row sends F1 to F12 and needs Fn for the media keys, Fn+Esc does nothing and its LED stays off, and Fn+Space, Fn+F7, Fn+F9, Fn+F10, Fn+F11 and the Print Screen key send no HID report at all. **Measured.** Since that evening it is inactive on Windows too, across restarts and a sleep, so the state is held in the controller and is not something Linux fails to set up at boot (see [The same state on Windows](#the-same-state-on-windows)). **Measured.** The firmware's ACPI tables make no boot-time write to the controller at all. **Read.**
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

So under Linux the controller keeps Fn lock on and does not run its Fn layer: Fn lock, the keyboard backlight and the Windows-shortcut keys are all handled by the controller on Windows, and all are missing here. The HID keys that remain are the ones whose Fn mapping is fixed. This was first read as the controller waiting for a write the ACPI firmware makes at boot. The tables make no such write, and the same state has since been seen on Windows; the sections after this one have both.

Nothing is packaged for these keys.

- **The controller's keys** need its events. The interrupt is not in the device tree (its pin is TLMM GPIO 66, see `docs/charging.md`), and reading the event register dequeues events, which the embedded controller driver (`modules/kernel-fixes/embedded-controller/`) deliberately never does (`docs/keyboard-backlight.md`). A driver that handled the interrupt could report these codes with mainline's key codes, but only once the controller generates them under Linux.
- **The keyboard backlight** can be set without the keys, through the driver's LED (`docs/keyboard-backlight.md`).

## The same state on Windows

**Measured** on 2026-11-18, late evening, on Windows 11, unless marked.

- **The Fn layer worked on Windows that afternoon** (the measurements above), and has been inactive there since the evening's Linux sessions: no Fn lock, no Fn+Space. Windows had been booted at 16:29, and its System log shows each of its three shutdowns after that as a restart (18:12, 22:42, 22:54). How the Linux sessions in between ended was not recorded, so the controller may not have lost power since the afternoon.
- **No key event arrives.** A subscription to `LENOVO_UTILITY_EVENT` recorded nothing while Fn+Space was pressed.
- **A sleep does not bring it back.** The display was turned off, which on this machine is Modern Standby: the System log has the entry and, 26 s later, the exit. Fn+Space did nothing before, during or after. The firmware rewrites the controller's standby flags on that path (next section), so those flags are not what holds the Fn layer off.
- **The posture event does not seem to arrive either.** The firmware removes the touchpad device while the controller reports the screen folded back, and re-checks it only when the controller's posture event is handled. **Read.** With the screen folded into the tablet position for several seconds, the touchpad device stayed present. Whether it normally disappears on Windows has not been observed, so this is weak evidence on its own.

So the state is not something Linux fails to set up at boot. It is held in the controller, it survives a restart, and Windows does not clear it by booting or by sleeping.

## What the tables write to the controller

The search the Linux findings called for: every write the firmware can make to the controller at `0x76`. **Read**, from the live DSDT. It is the only ACPI table with code; the firmware has no SSDT.

| Register | What is written | By | When |
|---|---|---|---|
| `0x01` | bit 1 set | Windows' Modern Standby notification, screen off | when the display turns off |
| `0x01` | bit 2 set | the same, standby entry | on entering standby |
| `0x01` | bit 1 cleared | the same, standby exit | on leaving standby |
| `0x01` | bits 1 and 2 cleared | the same, screen on | when the display turns on |
| `0x01` | `0x00` | the region handler's `_REG`, on disconnect | when the operating system detaches from the bus region |
| `0x05` | the event code | every key-event handler | on each key event (`docs/keyboard-backlight.md`) |
| `0x07` | the fan mode | `SetSmartFanMode` | only when a driver calls it (`docs/thermals.md`) |
| `0x10`, `0x12` | a command and its argument | `GetDataByPackage` | only when a driver calls it |
| `0xB2` to `0xFD` | the caller's argument | the ODM's manufacturing interface | only when a program calls it |

- **Nothing announces the operating system.** There is no `_INI` and no `_OSI` anywhere in the table. `_REG`, on connect, sets a flag the other methods test and asks Windows to re-check the touchpad; it writes nothing to the controller.
- **The standby notification** is Microsoft's (`_DSM` UUID `11e00d56-ce64-47ce-837b-1f898f9aa461` on the power-management device), functions 3, 4, 7 and 8. Register `0x01` is read before each of these writes, so it holds the host's sleep state as two flags.
- **On each interrupt** the firmware reads `0x00`, then `0x04` when the event is a key event. Nothing in the tables enables, masks or acknowledges events in any other way.
- **Write accessors exist for `0x08`, `0x0A`, `0xB8` and `0xD8`** and are never called.
- **No GPIO carries the host's state.** Two output-only pins are declared (`0x22` and `0x5A`) and no method drives them.
- **The keyboard has no vendor driver.** It runs on Windows' own HID-over-I2C driver with no filter, and no driver package names it. The keyboard's own ACPI device has only the standard HID descriptor method.

## What may hold the Fn layer off

**Inferred.** Nothing below has been tested.

The controller's interrupt is edge-triggered and active low, and each interrupt reads one event. Under Linux nothing reads events at all. If the controller keeps the line low while an event is unread, an event left behind under Linux stays there through a restart, because a restart does not power the controller down, and Windows then waits for a falling edge that cannot come. That fits the timeline, the missing key events, the posture event that did not arrive, and a sleep making no difference. It does not by itself explain why an unread event would stop Fn lock and Fn+Space, which the controller does on its own; the controller may refuse a function whose event it cannot queue.

Charging is a likely source of such events: on Windows the controller sends `0x9E` and `0x9F` during fast charges, and under Linux nothing reads them. The Windows logs also suggest that those events stopped arriving over the same weeks as the key events, and that they were arriving again on 2026-12-16 (`docs/charging.md`).

**A waiting event is not what holds it off at idle.** **Measured** on 2026-12-17 under Linux 7.3.4, 56 minutes after boot, on external power with the battery full and not charging, with the embedded controller driver loaded:

- Fn+Space typed a space.
- GPIO 66 read high against the SoC's internal pull-down (`/sys/kernel/debug/gpio`), so the interrupt line was idle.
- Register `0x00` read `0x00` on the first read: the queue was empty.
- Register `0x01` read `0x00`: both standby flags clear, the value Windows leaves with the screen on.
- Register `0x08` read `0x03`, backlight off, where the controller boots into `0x33`. The desktop had set it through the LED.

So the Fn layer can be inactive with nothing queued and the line released. An unread event may still be how it gets into that state; the line has not been watched during a fast charge (`docs/charging.md`).

The other possibility is a state inside the controller that something done under Linux that evening left behind: the writes to `0x08`, or the reads of every register the tables name, which include the event register, the packet interface and the manufacturing interface's test registers. Those reads were taken to be passive. On a controller whose registers are commands, that is not certain.

## What other owners report

Taken from other projects, not checked on this machine.

- **The boot path decides it, on another 83GH.** Jens Glathe, who owns one, reports that starting Windows directly from the firmware gives a working Fn lock and Fn layer, and that starting it through GRUB kills them, as does booting Linux (jglathe/linux_ms_dev_kit, discussion 37, 2026-09-28). No mechanism is given. The machine measured here starts both systems through systemd-boot, which would fit; how Windows was started on the afternoon the Fn layer worked was not recorded.
- **A hard reset of the controller repaired the same unit earlier**: battery disabled and unplugged, power button held for 60 s (same discussion, 2026-07-16).
- **The same report names the internal microphones as gated by the controller** (`docs/audio.md`).
- **On the 83HL**, one owner reports Fn lock stuck on under Linux while Fn with the navigation keys works, and working on Windows; another reports it dead on both (discussion 36, 2026-06). Its controller is a different one (address `0x60`).
- **No mainline driver fits.** The Qualcomm reference controller's driver (`drivers/platform/arm64/qcom-hamoa-ec.c`, same address `0x76` and GPIO 66) reads events with command `0x05` after enabling them with `0x35`, and reports suspend with `0x23`. None of these match the 83GH's registers as the ACPI tables use them, so the 83GH runs the ODM's own protocol. **Read.** Whether the 83GH answers those commands was not tried.

## The boot path, on this machine

**Measured** on 2026-12-17, following the other owner's report.

1. Windows was started from the firmware's boot menu, not through systemd-boot. The keyboard light was off.
2. Fn+Space worked again: the light came on. The Fn layer had been inactive on Windows since 2026-11-18.
3. The machine was restarted. In the systemd-boot menu the light was still on.
4. As Linux started, the light went off. Under Linux, Fn+Space was dead again.
5. One minute after that boot, register `0x08` read `0x03` (off), register `0x01` read `0x00`, the event queue was empty and GPIO 66 was high.

So a direct start of Windows brings the Fn layer back, without a power-off and without a controller reset, and it is lost again by the time Linux runs.

What is not settled:

- **Where it is lost**: in the boot loader, at the hand-over to the kernel, or through something Linux does. Whether Fn+Space still worked in the systemd-boot menu was not tried.
- **What turns the light off.** `0x03` is what this flake's driver writes for brightness 0, and GNOME sets the keyboard brightness through UPower when the session starts, so the light going off is probably the desktop and not the controller. **Inferred**, with support: UPower reported brightness 0 at that point, and setting 2 through UPower lit the keyboard, the register reading `0x23`, while Fn+Space stayed dead. **Measured.** So the light and the Fn layer are separate: the light can be on and settable with the Fn layer inactive. When exactly the light went off, at kernel start or at the login screen, was not noted.
- **What the firmware does differently** for its own Windows entry. Nothing in the variables read (`BootCurrent`, `LastBootCurrent`, `ProtectedBootOptions`, which lists only the firmware's own entries) shows it.

## Next tests

In this order, because each one decides what the next should be. Each starts from a working Fn layer, which a direct start of Windows gives.

0. **Restart from Windows into the systemd-boot menu and press Fn+Space there**, before choosing an entry. Alive in the menu means the loader does not kill it and the loss comes later. Dead in the menu means the firmware decided when it started the entry.
0. **Start Linux with the embedded controller driver kept from loading** (`module_blacklist=ideapad_83gh_ec` added to the kernel command line in the menu) and watch the light and Fn+Space. That separates this flake's driver and the desktop's write from everything else.
0. **Start Windows from the systemd-boot menu.** The other owner's report says this kills the Fn layer; it has not been tried here on a controller known to be working.
0. **Start Linux with no boot loader**, from a firmware entry that starts a unified kernel image.

1. **Power off, then boot Windows.** A full shutdown, not a restart. If Fn+Space works again, a power-off clears the state and a restart does not.
2. **If it works again: boot Linux from power-off and press Fn+Space before anything else is done to the controller.** Then, as root, read the event register: `i2ctransfer -f -y 2 w1@0x76 0x00 r1` (and `0x04` if it returns 4). The read dequeues one event, which is what Windows does on every interrupt, and writes nothing else. A non-zero value means an event was waiting. Repeat until it returns 0, then try Fn+Space again.
3. **Also read the standby flags**, `i2ctransfer -f -y 2 w1@0x76 0x01 r1`, a plain read. The sleep test above makes them an unlikely cause, but their value under Linux has never been seen.
4. **If a power-off does not bring it back**, the state is persistent, and the controller needs a reset by Lenovo's procedure. Then the evening's register reads and writes have to be repeated one group at a time to find the one that did it.

If reading events is what keeps the Fn layer alive, the embedded controller driver has to do it: handle the interrupt, on GPIO 66, or poll. The level of that pin also shows, without touching the controller, whether an unread event is holding the line low; `docs/charging.md` has the command.
