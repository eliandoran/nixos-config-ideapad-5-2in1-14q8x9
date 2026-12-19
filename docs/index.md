<!-- Generated from README.md by tools/docs-index.sh; edit the README. -->

# NixOS on the Lenovo IdeaPad 5 2-in-1 14Q8X9 (83GH)

A NixOS module for one laptop: the Lenovo IdeaPad 5 2-in-1 14Q8X9, machine type 83GH, a Snapdragon X Plus (X1P42100) convertible. Import it into your system configuration and the machine boots, with as much of its hardware working as is known how to make work.

Nearly all of the hardware works, much of it with the stock kernel from the binary cache. The rest needs kernel patches that are not in mainline yet, which means building the kernel on the laptop. All of it was tested on a single unit, and there is no installer image yet. Read [Safety](#safety) before turning on the optional parts.

## What works

| Hardware | Status | Needs |
|---|---|---|
| Panel, keyboard, touchpad, NVMe, USB | Works | nothing |
| Webcam | Works ([docs/camera.md](camera.md)) | nothing |
| Fingerprint reader | Works with stock fprintd ([docs/fingerprint.md](fingerprint.md)) | `services.fprintd.enable` |
| Wi-Fi, Bluetooth | Work | nothing |
| Battery and charger status | Works | [firmware](#firmware) |
| GPU acceleration | Works | [firmware](#firmware) |
| Speakers, HDMI audio | Work ([docs/audio.md](audio.md)) | [firmware](#firmware) |
| Internal microphones | Work ([docs/audio.md](audio.md)) | [firmware](#firmware) |
| Headphone jack, USB-C DisplayPort | Not tested | [firmware](#firmware) |
| Full brightness range, 10 bits per colour on the panel | Works ([docs/display.md](display.md)) | `kernel.fixes` |
| Suspend on closing the lid | Works ([docs/lid-switch.md](lid-switch.md)) | `kernel.fixes` |
| Fn layer, Fn lock, keyboard backlight | Works ([docs/fn-keys.md](fn-keys.md), [docs/keyboard-backlight.md](keyboard-backlight.md)) | `kernel.fixes` |
| Microphone mute, airplane mode and star keys | Work ([docs/fn-keys.md](fn-keys.md)) | `kernel.fixes` |
| Fan speed and embedded controller temperatures | Readable through hwmon ([docs/thermals.md](thermals.md)) | `kernel.fixes` |
| Screen rotation | Works ([docs/sensors.md](sensors.md)) | `sensors.enable` and the [sensor files](#sensors) |
| Tablet mode (GNOME's on-screen keyboard and auto-rotation) | Works ([docs/sensors.md](sensors.md)) | `sensors.enable` and `kernel.fixes` |

Known problems:

- **Hardware video decoding is off.** The decoder works, but with its driver loaded the display controller hangs at boot in most boots, so `qcom_iris` is blacklisted ([docs/video.md](video.md)).
- **Linux never slows the CPU for heat.** It throttles only the GPU and leaves the rest to the firmware ([docs/thermals.md](thermals.md)).
- **The fan modes Lenovo's Windows software offers** have no Linux equivalent yet.

## Using it

Add the flake to your system flake and import the module:

```nix
{
  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";
    ideapad-83gh = {
      url = "github:eliandoran/nixos-config-ideapad-5-2in1-14q8x9";
      inputs.nixpkgs.follows = "nixpkgs";
    };
  };

  outputs =
    { nixpkgs, ideapad-83gh, ... }:
    {
      nixosConfigurations.laptop = nixpkgs.lib.nixosSystem {
        modules = [
          ideapad-83gh.nixosModules.default
          { nixpkgs.hostPlatform = "aarch64-linux"; }
          ./configuration.nix
        ];
      };
    };
}
```

Importing it sets what every 83GH needs: the platform settings, the 83GH device tree and the audio setup. The kernel is nixpkgs' `linux_latest`, from the binary cache. Everything else is an option, off by default:

| Option | What it does |
|---|---|
| `hardware.ideapad-83gh.firmware` | Path to the Lenovo firmware taken from your Windows install. See [Firmware](#firmware). |
| `hardware.ideapad-83gh.kernel.fixes` | Kernel patches and an embedded controller driver that mainline lacks. The kernel is then built on your machine. |
| `hardware.ideapad-83gh.kernel.trim` | Leaves drivers for hardware this laptop cannot have out of that build, to make it faster ([docs/kernel-build.md](kernel-build.md)). Only worth it with `kernel.fixes`. |
| `hardware.ideapad-83gh.sensors.enable` | The accelerometers and screen rotation. See [Sensors](#sensors). |
| `hardware.ideapad-83gh.tabletMode.enable` | The tablet-mode switch. On by default when both `sensors.enable` and `kernel.fixes` are on. |

The system builds and boots without the firmware and sensor files. It only loses the features that need them.

### Firmware

The DSP and GPU firmware is signed by Lenovo for this model, and its licence does not allow redistributing it. You copy it from the laptop's own Windows install. With the Windows partition mounted (GNOME Files unlocks BitLocker with the recovery key):

```sh
nix run github:eliandoran/nixos-config-ideapad-5-2in1-14q8x9#extract-firmware -- /run/media/$USER/Windows ./firmware
```

The script reads only the Windows partition. Then, in your configuration:

```nix
hardware.ideapad-83gh.firmware = ./firmware;
```

That commits the firmware to your configuration's repository. If that repository is public, see [docs/firmware.md](firmware.md) for a way to keep the files out of it.

### Sensors

The accelerometers sit behind the audio DSP's sensor core, which needs its configuration files from Windows and a file server for the DSP. Save your work first (see [Safety](#safety)), then:

```sh
sudo nix run github:eliandoran/nixos-config-ideapad-5-2in1-14q8x9#extract-sensors -- /run/media/$USER/Windows /var/lib/ideapad-83gh/sensors
```

```nix
hardware.ideapad-83gh.sensors.enable = true;
```

Reboot. `monitor-sensor --accel` should print an orientation. [docs/sensors.md](sensors.md) explains each step.

## Installing

This repository has no installer image yet. Getting a first NixOS onto the laptop is up to you. These are the things the machine imposes on the boot setup, all in [docs/boot-loader.md](boot-loader.md):

- **The boot entry was made from Windows** with `bcdedit`. Linux can write EFI variables on this machine, but creating a boot entry from Linux has not been tested here.
- **The entry's name matters.** The BIOS turns on the keyboard's Fn layer only for an entry whose name contains `Windows Boot Manager` or `NVMe`. With `kernel.fixes` on, the embedded controller driver turns it on anyway.
- **The EFI system partition is shared with Windows**, and systemd-boot updates fail there unless you set `boot.loader.systemd-boot.graceful = true`.

## Safety

Mistakes on this machine freeze or reset it.

- **Anything that talks to the audio DSP can crash it, and a crash freezes the laptop.** That includes the sensor file server that `sensors.enable` starts. It will not start again after a crash in the same boot, but save your work before turning it on for the first time.
- **Never stop or restart the ADSP** through `/sys/class/remoteproc`. That resets the SoC.
- **Be careful with EFI variables.** Linux's writes persist, and a wrong boot entry or boot order can leave the machine unable to start either system.

## Documentation

Each file in [docs/](#documentation) covers one part of the hardware: what is known, how it is known (measured on the machine, read from firmware or source, or inferred), and what is left to do.

[Platform settings](platform-settings.md) ·
[Boot loader](boot-loader.md) ·
[Firmware](firmware.md) ·
[Display](display.md) ·
[Audio](audio.md) ·
[Sensors and tablet mode](sensors.md) ·
[Lid switch](lid-switch.md) ·
[Fn keys](fn-keys.md) ·
[Keyboard backlight](keyboard-backlight.md) ·
[Thermals](thermals.md) ·
[Charging](charging.md) ·
[CPU boost](cpu.md) ·
[Camera](camera.md) ·
[Video decoding](video.md) ·
[Fingerprint reader](fingerprint.md) ·
[Kernel build](kernel-build.md)

## Credits

This builds on other people's work.

Code this flake fetches or builds:

- [Jens Glathe](https://github.com/jglathe/linux_ms_dev_kit) wrote the 83GH device tree, which is fetched unmodified.
- Xilin Wu wrote the DisplayPort static HDR series behind 10-bit colour on the panel, fetched from the [linux-arm-msm archive](https://lore.kernel.org/linux-arm-msm/).
- [Fady Ackad's hexagonrpc fork](https://github.com/FadyAckad/hexagonrpc) is the DSP file server the sensors run on, built on [linux-msm/hexagonrpc](https://github.com/linux-msm/hexagonrpc).
- [György Kurucz's x1e-nixos-config](https://github.com/kuruczgy/x1e-nixos-config) is where the platform settings come from.
- [Linaro's audio topology](https://github.com/linux-msm/audioreach-topology) for the ThinkPad T14s, shipped in linux-firmware, runs the sound card. [alsa-ucm-conf](https://github.com/alsa-project/alsa-ucm-conf) provides the sound profile.

Findings and ideas this work relied on:

- [Fady Ackad's Surface Pro 11 project](https://github.com/FadyAckad/fedora-linux-surface-pro-11) for the sensor stack, its packaging and its failure modes, and for 10-bit colour.
- [Tokor0/x1p42100-nixos](https://github.com/Tokor0/x1p42100-nixos) for the trimmed kernel configuration and the audio setup on the same chip.
- [mich-de/ubuntu-ideapad-slim5x-83hl](https://github.com/mich-de/ubuntu-ideapad-slim5x-83hl) for ACPI and embedded controller findings on the IdeaPad Slim 5x, the closest related model.
- [Dylan Van Assche's libssc](https://codeberg.org/DylanVanAssche/libssc), used to probe the sensors, and [iio-sensor-proxy](https://gitlab.freedesktop.org/hadess/iio-sensor-proxy), which turns them into screen rotation.
- [bmfdec](https://github.com/pali/bmfdec), which decoded the WMI interface that led to the embedded controller's fan registers.

## Licence

[MIT](https://github.com/eliandoran/nixos-config-ideapad-5-2in1-14q8x9/blob/main/LICENSE), except for:

- the embedded controller driver in [modules/kernel-fixes/embedded-controller/driver/](https://github.com/eliandoran/nixos-config-ideapad-5-2in1-14q8x9/tree/main/modules/kernel-fixes/embedded-controller/driver/), which is GPL-2.0-only, as a kernel module;
- the kernel patches in [modules/kernel-fixes/patches/](https://github.com/eliandoran/nixos-config-ideapad-5-2in1-14q8x9/tree/main/modules/kernel-fixes/patches/), which are GPL-2.0, like the kernel files they change;
- [docs/sensors/libssc-probe.patch](sensors/libssc-probe.patch), which is under the licence of the libssc files it changes.

Code fetched from other projects keeps its own licence.
