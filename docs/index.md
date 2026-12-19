# NixOS on the IdeaPad 5 2-in-1 (83GH)

Notes for a NixOS flake for one laptop: the Lenovo IdeaPad 5 2-in-1 14Q8X9, machine type 83GH, a Snapdragon X Plus (X1P42100) convertible. Each page records what was found about one part of the machine, how it was established, and what the flake does about it. The source is on [GitHub](https://github.com/eliandoran/nixos-config-ideapad-5-2in1-14q8x9).

## Installing

- [Platform settings](platform-settings.md): the settings needed to boot, where they come from and how each was checked.
- [Boot loader](boot-loader.md): EFI variables, the ESP shared with Windows, and how the boot entry's name decides whether the Fn layer works.
- [Firmware](firmware.md): the Lenovo DSP and GPU firmware, and how to take it from a Windows install.
- [Building the kernel](kernel-build.md): making the local kernel build that the kernel fixes need cheaper.

## Hardware

- [Display](display.md): brightness range, 10 bits per colour, HDR.
- [Audio](audio.md): speakers, HDMI audio and the internal microphones.
- [Sensors, tablet mode and screen rotation](sensors.md)
- [Lid switch](lid-switch.md)
- [Fn and top-row keys](fn-keys.md)
- [Keyboard backlight](keyboard-backlight.md)
- [Thermals](thermals.md): temperature sensors, throttling and the fan.
- [Charging](charging.md): the CPU clock drop while fast charging, and corrupted battery readings.
- [CPU boost](cpu.md)
- [Camera](camera.md)
- [Video decoding](video.md)
- [Fingerprint reader](fingerprint.md)
