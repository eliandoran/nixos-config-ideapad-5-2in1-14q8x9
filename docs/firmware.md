# Firmware

How the Lenovo-signed DSP and GPU firmware reaches the system: what is needed, where it comes from, and how a configuration supplies it. Implemented by `modules/firmware.nix` and `tools/extract-firmware.sh`.

Claims are marked **measured** (observed on the machine), **read** (from source code or another project) or **inferred**.

## Why it is needed, and why it is not in this repository

The device tree asks for six files under `qcom/x1p42100/LENOVO/83GH/`: the ADSP and CDSP images with their device-tree blobs, the GPU zap shader and the video codec firmware. **Read**, from the `firmware-name` properties of the 83GH device tree in jglathe/linux_ms_dev_kit.

- Without the ADSP firmware there is no battery or charger status, no audio and no USB-C DisplayPort, since all of them are served by the ADSP. Without the zap shader the GPU has no acceleration. **Read**, from x1e-nixos-config and the Surface Pro 11 project; the 83GH has only been run with the firmware present.
- The images are signed for this model, so another model's will not do. **Read**, from the same projects.
- linux-firmware has no 83GH directory (checked in linux-firmware 20260622). It does have the Yoga Slim 7x (83ED) and ThinkPad T14s (21N1), which is why x1e-nixos-config needs nothing for them.
- Lenovo's licence does not allow us to redistribute them, and `CLAUDE.md` keeps all vendor files out of git. Each owner copies them from their own Windows install.

## How other projects do it

- x1e-nixos-config: firmware from linux-firmware; lists it in `boot.initrd.extraFirmwarePaths` for the T14s.
- Tokor0/x1p42100-nixos (83HL): fetches a public repository of re-hosted Lenovo blobs as a flake input. Not an option here.
- mich-de/ubuntu-ideapad-slim5x-83hl (83HL) and the Surface Pro 11 project: copy them out of the Windows DriverStore at build time, taking the newest version of each driver package. `tools/extract-firmware.sh` does the same.

## Extracting

Windows keeps every installed driver version under `C:\Windows\System32\DriverStore\FileRepository`, one folder per package and version. The firmware comes from three packages:

| Package | Files |
|---|---|
| `qcsubsys_ext_adsp8380` | `qcadsp8380.mbn`, `adsp_dtbs.elf` |
| `qcnspmcdm_ext_cdsp8380` | `qccdsp8380.mbn`, `cdsp_dtbs.elf` |
| `qcdx8380` | `qcdxkmsucpurwa.mbn` (GPU zap shader), `qcvss8380_pa.mbn` (video) |

The packages also hold `.jsn` files, maps for a userspace pd-mapper. They are not taken; see below.

The CDSP firmware used to be in `qcsubsys_ext_cdsp8380`; on the tested laptop the newest version of that package carries none. **Measured**, on 2026-11-13.

The script takes, for each package, the folder whose INF declares the highest `DriverVer`, copies the files into one directory under their Windows names, and writes a `SHA256SUMS`. It only reads from the Windows partition. It refuses a destination that already has files, so versions are never mixed.

From WSL on the laptop, with Nix:

```sh
nix run github:eliandoran/nixos-config-ideapad-5-2in1-14q8x9#extract-firmware -- /mnt/c ./firmware
```

The script is plain bash with coreutils and sed, so without Nix `bash tools/extract-firmware.sh /mnt/c ./firmware` works as well.

From Linux, the Windows partition has to be mounted first. It is usually BitLocker-encrypted; GNOME's file manager unlocks it with the recovery key and mounts it under `/run/media/$USER/`. Then:

```sh
nix run .#extract-firmware -- /run/media/$USER/Windows ./firmware
```

Run from WSL, the script is untested.

Tested on 2026-11-16 against the laptop's own Windows partition, unlocked and mounted from NixOS. The DriverStore held one version of the ADSP package, one of the CDSP package and three of `qcdx8380`, plus two of the older `qcsubsys_ext_cdsp8380`, one of them still with CDSP firmware. The script took the newest of each package it uses, and its files matched a copy taken by hand from the same install byte for byte. **Measured.** Also tested against a mock DriverStore with UTF-16 INFs and an older decoy version.

## Supplying it to the configuration

```nix
hardware.ideapad-83gh.firmware = ./firmware;
```

The module copies the six files the device tree names and fails the build if one is missing. When the option is unset, the system still builds and boots, without the features above, and evaluation prints a warning.

A path like `./firmware` must be inside the configuration's flake, which means committing the files to it. That is fine in a private repository. A configuration that is public adds the directory to the Nix store by hand and refers to it by hash:

```sh
nix-store --add-fixed --recursive sha256 ./ideapad-firmware
nix hash path ./ideapad-firmware
```

```nix
{ lib, pkgs, ... }:
{
  hardware.ideapad-83gh.firmware = pkgs.requireFile {
    name = "ideapad-firmware";
    hashMode = "recursive";
    hash = "sha256-..."; # from `nix hash path`
    message = "Run: nix-store --add-fixed --recursive sha256 ./ideapad-firmware";
  };
  # requireFile marks its result unfree.
  nixpkgs.config.allowUnfreePredicate = p: lib.getName p == "ideapad-firmware";
}
```

The directory's name must match `name`. Avoid a dash followed by a digit in it: `lib.getName` would read the rest as a version, and the predicate would not match. Both ways were tested by building `hardware.firmware`; the result was identical to the firmware of the running system.

Either way, the files end up in the system closure. Do not push it to a public binary cache.

## What was decided, and how it is known

- **Not in the initrd.** The DSPs and the GPU request their firmware after switch-root: switch-root at 3.5 s, CDSP at 5.56 s, ADSP at 5.72 s, GPU microcode at 5.78 s. **Measured**, on kernel 7.3.4. The 83HL and x1e projects put the firmware into the initrd anyway.
- **Which files are used.** Checked on 2026-11-16 against the running device tree, the boot log, and the source of the running kernel (7.3.4):

    | File | Read by | Needed |
    |---|---|---|
    | `qcadsp8380.mbn`, `qccdsp8380.mbn` | `qcom_q6v5_pas`, at DSP start | yes: the boot log names both, and both DSPs are `running` |
    | `adsp_dtbs.elf`, `cdsp_dtbs.elf` | `qcom_q6v5_pas`, before the image | yes: for X1E80100-family DSPs the driver always requests it and gives up on the DSP if it is missing |
    | `qcdxkmsucpurwa.mbn` | `msm`, at GPU start | yes: a missing zap shader logs "Unable to load" and fails GPU start; neither happened |
    | `qcvss8380_pa.mbn` | `qcom_iris`, at the first open of the video decoder or encoder | not while `qcom_iris` is blacklisted ([`docs/video.md`](video.md)); when it loaded, decodes through it worked. Without the file the devices appear but cannot be opened; boot is not affected |
    | `*.jsn` | a userspace pd-mapper | no |

    The `.jsn` files would only be read by a userspace pd-mapper, and none is installed or running (no `pd-mapper`, `tqftp` or `rmtfs`). The in-kernel `qcom_pd_mapper` is loaded and has a built-in table for `qcom,x1p42100` (**read**). Since the ADSP's charger and audio domains report in at every boot (**measured**), it is that table that answers. So neither the script nor the module takes them. Confirmed by a boot without them on 2026-11-16: both DSPs running, the charger and audio domains reported in, the battery reporting its energy, voltage and cycle count, the sound card and its speaker, microphone and HDMI devices present, and no kernel error that the previous boot (with the files) did not also log. **Measured.**

- **Compressed.** NixOS compresses firmware with zstd, and the stock kernel reads it (`CONFIG_FW_LOADER_COMPRESS_ZSTD=y`). **Measured.**

## Open points

1. Run the script from WSL.
2. Find a source for owners who have removed Windows, such as Lenovo's driver download for this model.
3. Ask Lenovo to submit the 83GH firmware to linux-firmware, as they did for 83ED and 21N1. That would make all of this unnecessary.
