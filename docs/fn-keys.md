# Fn and top-row keys

State on 2026-12-17. Machine: 83GH, BIOS Q1CN32WW, embedded controller firmware 1.32. The keys were measured on Windows 11 and under Linux 7.3.4 (see [Under Linux](#under-linux)) with BIOS Q1CN30WW.

Claims are marked **measured** (observed on the machine), **read** (from the firmware's ACPI tables, the BIOS and controller firmware, Lenovo's Windows software or the Linux source) or **inferred**.

## Summary

The keyboard reports its special keys in two ways, and under Linux only part of one of them works.

- **Most are ordinary HID keys**: mute, volume, screen brightness, calculator, Print Screen, the navigation keys on Fn and the arrows, and several keys that send a Windows shortcut. **Measured.** Under Linux the media keys and the calculator arrive with no help from this flake. **Measured.**
- **Three keys send nothing over HID**: microphone mute, airplane mode and the star key. They exist only as events from the embedded controller, the path the keyboard backlight uses ([`docs/keyboard-backlight.md`](keyboard-backlight.md)). **Measured.** Under Linux they do nothing without the embedded controller driver, which reports them when the kernel fixes are on (see [The events](#the-events)). **Measured.**
- **Fn lock is kept by the controller.** On Windows, Fn+Esc switches the top row between the two sets by itself and reports the change as an event. **Measured.**
- **Under Linux the controller's Fn layer is inactive.** The top row sends F1 to F12 and needs Fn for the media keys, Fn+Esc does nothing and its LED stays off, Fn+Space types a space, and Fn+F7, Fn+F9, Fn+F10, Fn+F11 and the Print Screen key send no HID report at all. **Measured.**
- **The cause is a mode the BIOS switches on by the name of the boot entry.** The controller runs its Fn layer only while bit 0 of its register `0x01` is set. The BIOS sets that bit when it starts a boot entry whose description contains `Windows Boot Manager` or `NVMe`, and for no other. **Read.** An entry called `NixOS` does not match, so everything started through it lacks the Fn layer, Windows included. **Measured.** See [The host mode](#the-host-mode).
- **Setting that bit from Linux brings the Fn layer up.** **Measured**: Fn+Space and Fn lock work. With the kernel fixes on, the embedded controller driver sets it. Without them, under Linux the Fn layer stays inactive. See [Tests for Linux](#tests-for-linux) and [The fix](#the-fix).
- **The event codes are the ones mainline already knows.** On x86 IdeaPads the `ideapad-laptop` driver receives the same WMI event and maps the same codes to keys. **Read.** That driver is bound to ACPI and cannot run here, but its table says what each code should become.

## How it was measured

A logger ran on Windows while the keys were pressed left to right. It recorded:

- the firmware's key event, `LENOVO_UTILITY_EVENT` ([`docs/keyboard-backlight.md`](keyboard-backlight.md)), and the two fan-mode events;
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

- The microphone-mute key only reports. Windows does the muting in software, and the key holds no state of its own ([`docs/audio.md`](audio.md)).
- The keyboard has a radio-button collection and a system-control collection ([`docs/keyboard-backlight.md`](keyboard-backlight.md)). Neither sent a report during the test: the airplane-mode key uses the controller event instead. **Measured.**
- The consumed keys can be read under Linux with `evtest` or `libinput debug-events`, where nothing hides them.

## Fn combinations

**Measured.**

- **Fn+Esc** toggles Fn lock. The controller reports code `0x02` when the top row becomes F1 to F12 (Fn lock on) and `0x03` when it becomes the special functions again.
- **Fn+Space** cycles the keyboard backlight ([`docs/keyboard-backlight.md`](keyboard-backlight.md)).
- **Fn + the arrow keys** send Page Up, Page Down, Home and End as ordinary keys.
- **Fn+B** sent the Break scan code. Ctrl may have been held at that moment, which turns Pause into Break, so whether the combination alone is Pause or Break is open.
- **Fn + A, C, D, E, F and G** sent the plain letter.
- **Fn + H to Z was not tried.** That leaves three of the firmware's codes without a key (next section).

## The controller's key events

The firmware turns sub-events of the controller's event `0x04` into codes ([`docs/keyboard-backlight.md`](keyboard-backlight.md)). The sub-event numbers are **read** from the ACPI tables. The meaning is **measured** where it says so, and otherwise taken from mainline's `ideapad_keymap` (`drivers/platform/x86/lenovo/ideapad-laptop.c`), which handles the same WMI event (GUID `8FC0DE0C-B4E4-43FD-B0F3-8871711C1294`) on x86. **Read.**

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
- **Fn+Space sends Space.** The keyboard backlight does not change, nor does its register ([`docs/keyboard-backlight.md`](keyboard-backlight.md)).
- **Fn+F7, Fn+F9, Fn+F10 and Fn+F11 send nothing.** Over the five seconds in which they were pressed, the hidraw node received no report at all. On Windows these keys send Windows shortcuts over HID, so the keyboard itself drops them under Linux.
- **The key after F12 that sends Right Win + Shift works**, and Linux shows the key Windows consumed: it is `S`, so the key is Win+Shift+S, the Windows screenshot shortcut. A Print Screen key event was not seen.
- **Fn+F4 (microphone mute), Fn+F8 (airplane mode) and the star key send nothing**, as on Windows, where they are controller events only.
- The arrow keys pressed with Fn gave plain arrows in the log; whether Fn was held at that moment was not checked.

All of this is what the controller's firmware does while its host mode is off (next section).

Nothing is packaged for these keys.

- **The controller's keys** need its events. The interrupt is not in the device tree (its pin is TLMM GPIO 66, see [`docs/charging.md`](charging.md)), and reading the event register dequeues events, which the embedded controller driver (`modules/kernel-fixes/embedded-controller/`) deliberately never does ([`docs/keyboard-backlight.md`](keyboard-backlight.md)). A driver that handled the interrupt could report these codes with mainline's key codes, but only with the host mode on.
- **The keyboard backlight** can be set without the keys, through the driver's LED ([`docs/keyboard-backlight.md`](keyboard-backlight.md)).

## The host mode

**Read**, unless marked, from the BIOS (both Q1CN30WW and Q1CN32WW) and the controller firmware inside it (1.32). [How the firmware was read](#how-the-firmware-was-read) has the method.

### Who sets it

1. The BIOS boot manager compares the description of the entry it is about to start with two strings, `Windows Boot Manager` and `NVMe`. A description that contains either one, anywhere and in that spelling, matches. The path of the entry and the file it starts are not looked at.
2. On a match it signals an event. The BIOS's ACPI driver listens for it and writes `0x01` to register `0x01` of the controller at `0x76`. Its log message calls this "AcpiEnableMode".
3. Nothing else in the BIOS writes that register. It happens before the entry is started, which is why Fn+Space already works during the Windows logo, before Windows itself runs. **Measured.**

The firmware's own entry for the internal disk has a description that starts with `NVMe:`, so it matches too.

On Windows the bit stays set. The standby code changes only bits 1 and 2 of the register, and the one ACPI write that clears it is the bus region's disconnect handler ([next section](#what-the-tables-write-to-the-controller)).

### What the controller does with it

The controller checks the bit in a periodic loop. Once it has been set for 400 passes in a row, the controller turns its host mode on and queues event `0x0A`. When the bit is clear, the mode goes off at once. How long 400 passes take was not established.

With the mode off:

| Firmware | Seen under Linux |
|---|---|
| The top row sends F1 to F12 alone and its special functions with Fn, whatever the Fn lock state. | The same. |
| Any other key pressed with Fn sends its plain code. | Fn+Space is a space. |
| The handler for Fn+Esc returns at once. | No Fn lock. |
| The handlers for F7, F9, F10 and F11 return at once. | These four send nothing. |
| The microphone-mute and airplane-mode keys still queue their events, with Fn. | They do: read by hand with the host mode on. |
| The fan follows the performance curve, whatever the mode in register `0x07`. | The fan modes make no difference ([`docs/thermals.md`](thermals.md)). |
| No charging events `0x9E` and `0x9F`. | Not tested. On Windows they were absent in such boots ([`docs/charging.md`](charging.md)). |

What the right-hand column reports as seen was **measured** before the cause was known.

The Fn lock state itself is bit 3 of register `0x03`: set when the top row has its special functions. The BIOS writes the Hotkey Mode setting there, and Fn+Esc toggles it. The same register holds four other BIOS settings: bit 0 always-on USB, bit 1 USB charging on battery, bit 2 flip to boot, bit 4 the Fool Proof Fn Ctrl setting.

### The boot path decides it

**Measured.** Windows keeps the BIOS's measured-boot log of each start, which names every EFI program the BIOS ran, so past boots can be sorted by path:

| Windows started | Path | Fn layer |
|---|---|---|
| 2026-11-18 16:29 | BIOS to Windows | worked |
| 2026-11-18 22:36 to 2026-12-07, every boot | through systemd-boot | dead when tried, on 2026-11-18 |
| 2026-12-17 22:48 | BIOS to Windows | worked |
| 2026-12-17 22:58 | through systemd-boot | dead |
| 2026-12-17 22:59 | BIOS to Windows | worked |

- The last two are a minute apart, with a restart and no power-off between them. Up to the first boot program their logs are the same.
- In the systemd-boot menu itself Fn+Space does nothing.
- The controller holds no lasting state, so a power-off or a controller reset is not needed. A start of Windows from the BIOS boot menu is enough.

### The keyboard light is separate

The light can be on, and can be set through its register, with the Fn layer inactive. **Measured** under Linux: setting it through UPower lit the keyboard while Fn+Space stayed dead. The light going off as Linux starts is the desktop restoring brightness 0. **Inferred**: UPower reported 0 at that point.

## What the tables write to the controller

Every write the ACPI firmware can make to the controller at `0x76`. **Read**, from the live DSDT. It is the only ACPI table with code; the firmware has no SSDT.

| Register | What is written | By | When |
|---|---|---|---|
| `0x01` | bit 1 set | Windows' Modern Standby notification, screen off | when the display turns off |
| `0x01` | bit 2 set | the same, standby entry | on entering standby |
| `0x01` | bit 1 cleared | the same, standby exit | on leaving standby |
| `0x01` | bits 1 and 2 cleared | the same, screen on | when the display turns on |
| `0x01` | `0x00`, which also ends the host mode | the region handler's `_REG`, on disconnect | when the operating system detaches from the bus region |
| `0x05` | the event code | every key-event handler | on each key event ([`docs/keyboard-backlight.md`](keyboard-backlight.md)) |
| `0x07` | the fan mode | `SetSmartFanMode` | only when a driver calls it ([`docs/thermals.md`](thermals.md)) |
| `0x10`, `0x12` | a command and its argument | `GetDataByPackage` | only when a driver calls it |
| `0xB2` to `0xFD` | the caller's argument | the ODM's manufacturing interface | only when a program calls it |

- **Nothing here sets the host mode.** The BIOS does that before the operating system starts. There is no `_INI` and no `_OSI` anywhere in the table. `_REG`, on connect, sets a flag the other methods test and asks Windows to re-check the touchpad; it writes nothing to the controller.
- **The standby notification** is Microsoft's (`_DSM` UUID `11e00d56-ce64-47ce-837b-1f898f9aa461` on the power-management device), functions 3, 4, 7 and 8. Register `0x01` is read before each of these writes and only the two flags are changed, so the host mode in bit 0 is kept.
- **On each interrupt** the firmware reads `0x00`, then `0x04` when the event is a key event. Nothing in the tables enables, masks or acknowledges events in any other way.
- **Write accessors exist for `0x08`, `0x0A`, `0xB8` and `0xD8`** and are never called.
- **No GPIO carries the host's state.** Two output-only pins are declared (`0x22` and `0x5A`) and no method drives them.
- **The keyboard has no vendor driver.** It runs on Windows' own HID-over-I2C driver with no filter, and no driver package names it. The keyboard's own ACPI device has only the standard HID descriptor method.

## What other owners report

Taken from other projects, not checked on this machine.

- **The boot path decides it, on another 83GH.** Jens Glathe, who owns one, reports that starting Windows directly from the firmware gives a working Fn lock and Fn layer, and that starting it through GRUB kills them, as does booting Linux (jglathe/linux_ms_dev_kit, discussion 37, 2026-09-28). The host mode explains this.
- **A hard reset of the controller was reported to repair the same unit earlier**: battery disabled and unplugged, power button held for 60 s (same discussion, 2026-07-16). Nothing in the host mode needs one.
- **The same report names the internal microphones as gated by the controller.** The host mode is not that gate: on Windows they recorded in a boot without it ([`docs/audio.md`](audio.md)).
- **On the 83HL**, one owner reports Fn lock stuck on under Linux while Fn with the navigation keys works, and working on Windows; another reports it dead on both (discussion 36, 2026-06). Its controller is a different one (address `0x60`).
- **No mainline driver fits.** The Qualcomm reference controller's driver (`drivers/platform/arm64/qcom-hamoa-ec.c`, same address `0x76` and GPIO 66) reads events with command `0x05` after enabling them with `0x35`, and reports suspend with `0x23`. None of these match the 83GH's registers as the ACPI tables use them, so the 83GH runs the ODM's own protocol. **Read.** Whether the 83GH answers those commands was not tried.

## Tests for Linux

The first has been done, and it works. **Measured** on 2026-12-17 under 7.3.4, started through systemd-boot, with the embedded controller driver loaded:

- Register `0x01` read `0x00`. `0x01` was written to it and read back.
- **Fn+Space cycled the keyboard light, and Fn+Esc toggled Fn lock**, switching the top row between the two sets. F7 sent its display-switching shortcut. The other keys were not tried.
- Register `0x07`, the fan mode, went from `0x00` to `0x14` within half a minute, without being written.
- No event was read from register `0x00` in the 25 s after the write, and GPIO 66 stayed high. The expected `0x0A` was not seen.
- **The bit does not survive a forced power-off**: after one, the register read `0x00` again and the write had to be repeated.

The display froze on a blue screen during that session, while F7 was used to switch between an external monitor only and the extended desktop. F7 only sends the shortcut, so this is taken to be a fault in the display path, which has frozen on a blue screen before for another reason ([`docs/video.md`](video.md)), and not the embedded controller. **Inferred**; not reproduced, and the kernel log of that boot shows no display error.

The others have not been tried.

1. **Set the bit by hand.** As root, with the bus number checked first ([`docs/keyboard-backlight.md`](keyboard-backlight.md)):

    ```sh
    i2ctransfer -f -y 2 w1@0x76 0x01 r1        # expect 0x00
    i2ctransfer -f -y 2 w2@0x76 0x01 0x01      # what the BIOS writes for Windows
    ```

    The first command only reads. The second writes one byte, the same one to the same register as the BIOS. Wait up to half a minute for the 400 passes, then try Fn+Space, Fn+Esc and F7 to F11. Writing `0x00` goes back. Do that before restarting: whether the bit survives a restart from Linux is not known.

2. **What to watch while it is on.**
    - The fan changes from the performance curve to the one `0x07` selects, which is balanced if nothing set it. Windows throttles the CPUs by case temperature and Linux does not ([`docs/thermals.md`](thermals.md)), so watch the temperatures under load. Writing `0x15` to `0x07` selects the performance curve again.
    - The controller queues events that nothing reads. Its queue holds 16 and is emptied when it overflows. It does not hold the interrupt line low for an unread event: it repeats a short pulse every 20 passes of its loop until register `0x00` is read. So unread events should not stop the keys. **Read.**
3. **Start through an entry with a matching name.** Rename the BIOS entry for Linux so that it contains `NVMe`, for example `NixOS NVMe`. This needs no kernel change and would also bring the Fn layer back to a Windows started from the systemd-boot menu. It writes a boot entry, so [`docs/boot-loader.md`](boot-loader.md) and the safety rules in `CLAUDE.md` apply. Avoid the exact name `Windows Boot Manager`: the BIOS treats an entry with that name specially and can rewrite its path.

## The fix

With `hardware.ideapad-83gh.kernel.fixes` on, the embedded controller driver (`modules/kernel-fixes/embedded-controller/`) keeps the controller in its host mode, whatever the boot entry is called:

- It sets bit 0 of `0x01` when it binds and after a resume, and clears it when it unbinds and at shutdown. The other bits are left as they are.
- It writes `0x15`, the performance mode, to register `0x07` at the same points, so that the fan keeps the curve it has without the host mode ([`docs/thermals.md`](thermals.md)). Left alone, the controller would switch to balanced.

**Measured** on 2026-12-17 under 7.3.4, by replacing the loaded module: loading set `0x01` to `0x01` and `0x07` to `0x15`, the controller kept `0x15` for the 45 s watched, and unloading cleared bit 0. A boot with the driver has since been tested (see [The events](#the-events)). Not tested yet: a suspend and resume, and a shutdown.

### The events

In host mode the controller queues events. **Measured** on 2026-12-17 under 7.3.4, by reading register `0x00` by hand while keys were pressed:

- **The three event keys arrive**: microphone mute as key event `0x04` with sub-event `0x84`, airplane mode with `0x85`, the star key with `0x70`, each within the 50 ms between reads.
- **Fn lock arrives too** (`0x72` was read after Fn+Esc).
- **The sub-event register holds only the latest sub-event.** Six key events that had queued up, from Fn+Space and Fn+Esc presses, were read one after the other and all six gave sub-event `0x72`, the last. So events queue and their sub-events do not.
- **The interrupt line is GPIO 66**, as derived in [`docs/charging.md`](charging.md). With the pin claimed as an input and its edges logged, one press of the microphone-mute key gave eight edges 209 ms apart and then no more. The level, sampled about every 9 ms, never read low even with events waiting, so the pulse is short.
- **An unread event does not stay.** After those eight pulses the queue was empty when read, 15 s or so later. In the earlier run the six events had waited for less long. How long an event is kept was not measured.

The driver handles them when the device tree gives the interrupt, which this flake's overlay does (GPIO 66, falling edge, pulled up):

- On each interrupt it reads `0x00` until it is empty, and `0x04` for each key event. A sub-event is acted on once per pass, because of the point above.
- It reports microphone mute, airplane mode and the star key through an input device, `IdeaPad 5 2-in-1 extra keys`, as `KEY_MICMUTE`, `KEY_RFKILL` and `KEY_FAVORITES`, the codes mainline uses for the same events.
- For Fn+Space (`0x86`) it tells the LED class that the brightness changed. That reaches UPower only on a kernel with `CONFIG_LEDS_BRIGHTNESS_HW_CHANGED`, which the kernel fixes turn on. With it the LED has its `brightness_hw_changed` file, and GNOME's keyboard brightness control follows Fn+Space. **Measured** on 2026-12-18. Reading the LED's brightness gives the new value either way.
- Fn lock events and all others (`0x0A`, the charging events `0x9E` and `0x9F`) are taken off the queue and ignored.
- Events queued before it binds or during a suspend are dropped, not reported.

**Measured** on 2026-12-18 under 7.3.4, after a rebuild and a boot with the overlay and the driver:

- The driver bound with its interrupt on GPIO 66, and the input device appeared with the three keys.
- Fn lock and Fn+Space worked from boot, with nothing set by hand.
- In a guided test, one tap each of the star key, microphone mute and airplane mode gave exactly one key event each (`KEY_FAVORITES`, `KEY_MICMUTE`, `KEY_RFKILL`). The desktop acted on microphone mute and airplane mode.
- **A held key does not repeat**: the star key and microphone mute, each held for about three seconds, gave one event.
- The five events took nine interrupts. The extra ones find the queue empty; why the line pulses again was not looked into.

After one suspend of 14 s (2026-12-18) register `0x01` read `0x01` and `0x07` read `0x15`. **Measured.** The keys were not tried after it. Not tested yet: the shutdown path.

## How the firmware was read

- **The BIOS** is in the Windows driver store: the firmware update package (`q1cn32ww.inf`) holds the whole capsule. Its modules were unpacked with a script and disassembled with Capstone. The boot manager is `SystemBootManagerDxe`, the writer `AcpiPlatform`.
- **The controller's firmware** is a file in the same capsule, for an ITE IT5508 with an Andes NDS32 core. It was disassembled with the NDS32 code of GNU binutils. A table in it maps each host register to a memory address, which is how the mode bit, the Fn lock and the fan mode were followed.
- **The boot history** is in `C:\Windows\Logs\MeasuredBoot`, readable without elevation. The log of the running boot is also in the registry (`IntegrityServices`, value `WBCL`).
- None of these files is in the repository.
