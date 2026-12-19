# CLAUDE.md

Guidance for Claude Code when working in this repository.

## What this is

A NixOS flake for one machine: the Lenovo IdeaPad 5 2-in-1 14Q8X9 (machine type 83GH), a Snapdragon X Plus (X1P42100, aarch64) convertible. The goal is a configuration that anyone with this laptop can use, so the repository is written to be public.

It is at an early stage. `nixosModules.default` (`modules/`) holds the platform settings needed to boot, the 83GH device tree (`modules/device-tree.nix`: Jens Glathe's, fetched unmodified from jglathe/linux_ms_dev_kit and compiled against the booted kernel's dtsi files), the audio topology the sound card needs, the internal microphones (`modules/microphones.nix`: a device tree overlay that moves them to the DMIC pair and the codec bias this board uses, and an edit to the sound profile), and an optional hookup for the Lenovo firmware the owner extracts from Windows (`nix run .#extract-firmware`), an option, off by default, that trims the kernel configuration for faster local builds, and another, also off by default, for the accelerometers (`modules/sensors.nix`: a file server for the ADSP's sensor core, started from udev, serving files the owner extracts from Windows with `nix run .#extract-sensors`, and screen rotation through iio-sensor-proxy), with tablet mode on top of it when the kernel fixes are on too (`modules/tablet-mode.nix`: a `SW_TABLET_MODE` switch in the device tree on GPIO 95, the firmware's slate indicator, which the embedded controller drives from the DSP's posture pins while in its host mode). Kernel fixes live in `modules/kernel-fixes/`, all behind one switch that is also off by default (`hardware.ideapad-83gh.kernel.fixes`); there is no option per fix. One limits the panel brightness range to the levels the panel responds to; one applies the unmerged DisplayPort HDR series, for 10 bits per colour on the panel from the first boot (both in `docs/display.md`); one adds the embedded controller through a device tree overlay and an out-of-tree driver for its fan speed and temperatures, through hwmon (`docs/thermals.md`), for the keyboard backlight, as an LED class device (`docs/keyboard-backlight.md`), for the controller's host mode, which the keyboard's Fn layer needs, and for the three keys the controller sends only as events, through its interrupt (`docs/fn-keys.md`). One makes interrupts on both edges work on the SoC's wakeup pins, which the lid switch and the tablet-mode switch need (`docs/lid-switch.md`; tested on both). The other kernel fixes are not here yet. Keep this file in step with the repository: describe what is there, not what is planned.

## Documentation

Read the relevant file before working in its area, and update it when a finding changes.

- `docs/platform-settings.md`: what `modules/platform.nix` took from x1e-nixos-config, what it left out, how each setting was checked, and how to test a change.
- `docs/boot-loader.md`: what the machine imposes on a boot loader: EFI variables, which Linux can write (measured with a test variable; boot entries from Linux are untested), how the boot entry's name decides whether the Fn layer works, and the ESP shared with Windows, whose boot manager at the fallback path makes systemd-boot updates fail unless `graceful` is set.
- `docs/firmware.md`: the Lenovo DSP and GPU firmware: why it cannot be shipped, how `tools/extract-firmware.sh` takes it from the Windows DriverStore, how a configuration supplies it to `modules/firmware.nix`, and why none of it goes into the initrd.
- `docs/sensors.md`: accelerometers, tablet mode and rotation. How to set up the accelerometers (`modules/sensors.nix`, `tools/extract-sensors.sh`) and what each step of it is for, the tested rotation, the hinge sensor (its request, found in the Windows driver, and what it reports), the posture pins, register and slate pin that follow it once the embedded controller is in its host mode, the tablet-mode switch on that pin and what is still untested about it, the embedded controller findings, the ways the investigation froze the machine, and the Surface Pro 11 project's packaging lessons.
- `docs/lid-switch.md`: why closing the lid is not detected (a both-edges interrupt on a wakeup pin loses its falling edge, measured on two pins), and the one-line kernel fix for it, which is among the kernel fixes; with it closing the lid suspends the laptop and opening it wakes it.
- `docs/display.md`: the internal panel, the kernel fixes made for brightness and colour depth, and the upstream HDR work that overlaps them.
- `docs/audio.md`: the sound card: the device tree links, why it borrows the ThinkPad T14s topology (`modules/audio.nix`), the alsa-ucm-conf version it needs, how HDMI audio was tested, the speaker amplifiers that attached late, with the kernel's volume cap that protects the speakers, how much louder Windows' processing makes the speakers and HDMI (measured; Linux not yet), and the internal microphones: where they are (the SoC's second DMIC pair, powered from the codec's `MIC BIAS3`, not the pair and bias the device tree has), how that was found, what `modules/microphones.nix` does about it, how Windows drives them, the pads as read on a running Windows through the kernel debugger (the pair answers there, and no pin outside the audio pads switches for a recording; `docs/audio/tlmm-windows.txt` holds every TLMM pin's state there, for comparison under Linux), the power-management chips' regulators and GPIOs as read there over SPMI (none switches for a recording either; some rails are on that Linux never asks for; `docs/audio/pmic-windows.txt` holds the table), what was measured under Linux, how the pins have to be read, and the tests that reset the machine or killed the touchpad.
- `docs/thermals.md`: the temperature sensors and their trip points, why Linux throttles only the GPU and never the CPU, the embedded controller's fan speed, temperatures and fan modes (read from the ACPI tables and the controller's firmware, and measured; the modes are ignored under Linux), what Lenovo's software does on Windows, and the NVMe sensor that reads above its limit.
- `docs/charging.md`: what happens during fast charging, established on Windows: the CPU clock drop to 710 MHz, which the embedded controller requests and Windows carries out through an ACPI thermal zone (so probably not under Linux); the battery readings the ADSP delivers with wrong bits, which Linux shows too (678 %, measured); the condition the controller's firmware tests; how the embedded controller's interrupt was traced to GPIO 66; why a Windows started through systemd-boot is not throttled; and the tests to run under Linux.
- `docs/keyboard-backlight.md`: the keyboard backlight, which the embedded controller runs by itself on Windows: the four states Fn+Space cycles, the register that holds them, the event chain behind the Windows on-screen display (read from the ACPI tables, measured on Windows), what turned out not to control it; under Linux, where Fn+Space does nothing, the register tests and the LED device the embedded controller driver provides.
- `docs/fn-keys.md`: the Fn and top-row keys, measured on Windows and under Linux: which are ordinary HID keys, which three (microphone mute, airplane mode, the star key) exist only as embedded-controller events, how Fn lock is reported, the controller's event codes against mainline's `ideapad-laptop` key table, the firmware's microphone-mute LED call, which does nothing, why the controller's Fn layer is inactive under Linux and on a Windows started through systemd-boot (no Fn lock, no Fn+Space, no shortcut keys): the BIOS sets the controller's host mode, register `0x01` bit 0, only for boot entries with a matching name; what else that mode changes; every write the ACPI tables make to the controller; the test that set it from Linux, the driver that now does, and the controller's events as read under Linux, which the driver turns into keys.
- `docs/cpu.md`: the single-core boost to 3.4 GHz on CPUs 4 to 7: off by default, how to turn it on and trigger it, what it gains (measured), why turning it off needs a second write, and why only the cycle counter gives the real clock.
- `docs/camera.md`: the webcam, a USB (UVC) camera that works with the stock kernel, not a MIPI sensor; its formats and controls; why no configuration has an IR camera; and the privacy shutter, which software cannot detect.
- `docs/video.md`: the hardware video decoder (Iris): what it decodes, how it was tested on the 83GH (bit-exact against software, under load, across suspend), why `qcom_iris` is blacklisted all the same (with it loaded the display controller hangs on the panel, a blue screen; probably the boot-time interconnect and power votes it releases), and what could use it: FFmpeg and mpv for 8-bit only, GStreamer for 10-bit.
- `docs/fingerprint.md`: the ELAN match-on-chip USB reader, which works with stock fprintd and needs nothing from this flake; the GNOME Settings row that older nixpkgs hid; prints stored on the sensor.
- `docs/kernel-build.md`: making a local kernel build cheaper. How other NixOS projects handle kernel build time, the trimmed configuration (`modules/kernel-trim.nix`) and how it was checked against this machine, and the measured build time.

## Reference repositories

Other projects this one draws on. Check them before reinventing something, and prefer their findings over guesses, but verify on this machine before relying on them: most target related hardware, not the 83GH.

| Repository | What it is | Use it for |
|---|---|---|
| [kuruczgy/x1e-nixos-config](https://github.com/kuruczgy/x1e-nixos-config) | NixOS for X1E80100 laptops (Yoga Slim 7x, ThinkPad T14s) | origin of `modules/platform.nix` (`docs/platform-settings.md`); its ISO builder, when this repo needs an installer; a possible eventual home for an 83GH device entry |
| [jglathe/linux_ms_dev_kit](https://github.com/jglathe/linux_ms_dev_kit) | Jens Glathe's kernel tree for Snapdragon X laptops | the 83GH device tree (`x1p42100-lenovo-ideapad-5-2in1.dts`, not in mainline yet), which `modules/device-tree.nix` fetches by commit; discussion 37 for the 83GH's status, from its maintainer, who owns one |
| [FadyAckad/fedora-linux-surface-pro-11](https://github.com/FadyAckad/fedora-linux-surface-pro-11) | Fedora on the Surface Pro 11 (X1E80100), thoroughly documented | the sensor stack, working, with packaging and failure modes (`docs/sensors.md`, `docs/tablet-mode.md`); display, 10-bit colour and HDR (`docs/display.md`); its kernel patch list. The most useful reference for anything on the ADSP |
| [FadyAckad/hexagonrpc](https://github.com/FadyAckad/hexagonrpc), branch `sp11-sensors` | fork of the DSP file server with registry write support | the only file server that works with this firmware; pin by commit (`40e5041` was tested) |
| [mich-de/ubuntu-ideapad-slim5x-83hl](https://github.com/mich-de/ubuntu-ideapad-slim5x-83hl) | Ubuntu on the IdeaPad Slim 5x (83HL), the clamshell sibling | ACPI analysis, embedded controller and sensor findings for the closest related model; note its embedded controller differs from the 83GH's |
| [Tokor0/x1p42100-nixos](https://github.com/Tokor0/x1p42100-nixos) | NixOS for the 83HL | a NixOS reference on the same chip, including an audio topology workaround; its trimmed kernel configuration is the model for `modules/kernel-trim.nix` (`docs/kernel-build.md`). It has no licence file: take ideas, not code |
| [linux-msm/hexagonrpc](https://github.com/linux-msm/hexagonrpc) | upstream DSP file server | issues 19 and 29 (read-only registry crashes the ADSP), pull request 21; where registry write support should eventually land |
| [DylanVanAssche/libssc](https://codeberg.org/DylanVanAssche/libssc) (Codeberg) | client library for Qualcomm's sensor core | reading sensors; `docs/sensors/libssc-probe.patch` applies to it |
| [hadess/iio-sensor-proxy](https://gitlab.freedesktop.org/hadess/iio-sensor-proxy) | the sensor service GNOME and KDE read | its SSC drivers (`-Dssc-support`) for rotation and light |

## Commands

```sh
nix flake check     # evaluate every output; run before each commit
nix fmt             # format all Nix files (nixfmt-tree)
nix build .#dtbs    # just the device tree; the quickest check of a change to it
nix build .#docs    # the documentation site (Zensical, --strict), in result/
nix run .#docs-serve # preview the documentation while editing it
```

The documentation in `docs/` is also a Zensical site, configured in `zensical.toml`. Its home page is `README.md`: `tools/docs-index.sh` writes it to `docs/index.md` (generated, not in git) at build time, pointing its links into `docs/` at the site pages and its other links at GitHub. A new page goes into the `nav` and into the README's Documentation list. Keep to plain Markdown: the configuration leaves out extensions that would rewrite the notes' text (smart symbols, `^`, `~`, `==`). Zensical's Markdown is stricter than GitHub's: indent anything nested in a list item (sub-lists, tables, code blocks, paragraphs) by 4 spaces per level, and put a blank line before a list that follows a paragraph. Refer to another page with a relative link, ``[`docs/thermals.md`](thermals.md)``, and to another project's file with a link to it on its forge.

There are no unit tests. Everything is validated by evaluating, building, and booting on the laptop.

## Rules that shape the design

These are decisions, not preferences. Raise it with the user before working around one.

- **One nixpkgs.** The only package set is `nixos-unstable`. Do not add a second nixpkgs input to get a newer or older version of something.
- **One switch for every kernel change.** Kernel patches and out-of-tree drivers all go behind `hardware.ideapad-83gh.kernel.fixes`, with no option per fix: once one fix is on the kernel is built locally anyway, so the others cost little more. The switch is off by default so that a fresh install takes `linux_latest` from the binary cache and boots without a long build; that is a convenience, not a constraint on what a fix may be. Each fix records what it fixes, how that was established, and its upstream status.
- **No vendor material in the repository.** Nothing that Lenovo, Qualcomm or Microsoft ships goes into git: no firmware, no sensor configuration or calibration files, no ACPI dumps, no extracts of Windows drivers. Such files come from the owner's own machine at install time and live outside the repository. This holds for docs and commit messages too: describe a finding, do not paste the vendor's file.
- **Open-source code from other projects is fetched, not copied.** Pin it by commit and hash and credit the source. Keep only our own changes here.
- **Public-ready at every commit.** No personal data, hostnames, usernames, serial numbers, per-unit calibration, or secrets. No personal desktop preferences in the hardware support: what this flake exports must be useful to another owner of the same laptop.
- **It must still evaluate and boot without the private files.** Missing vendor files may cost features (battery status, audio, GPU acceleration, sensors), never the ability to build or boot.

## Hardware safety

Mistakes here freeze or reset the laptop, and the person at the keyboard loses their work.

- Never stop or restart the ADSP remote processor (`/sys/class/remoteproc/*/state`). On this machine that resets the SoC.
- Treat an ADSP firmware crash as fatal to the session. Anything that talks to the ADSP (FastRPC, the sensor file server, sensor clients) can cause one. Say so, and have the user save their work, before running it.
- Linux can write EFI variables on this machine, and the writes persist. Ask the user before writing or deleting any variable the firmware or a boot loader uses (boot entries, boot order, `BootNext`): a wrong one can leave the machine unable to start either system.
- Before asking the user to run something as root, say what it reads and what it writes.

## Conventions

- One concern per module file. Each module opens with a comment that explains why its settings exist, especially hardware workarounds: what breaks without them and how that was established.
- State how a hardware fact is known (measured on the machine, read from the firmware's ACPI tables, taken from another project) and keep inference labelled as inference.
- Comments and docs describe the current state. History belongs in commit messages.
- Format with `nix fmt` and run `nix flake check` before committing.
