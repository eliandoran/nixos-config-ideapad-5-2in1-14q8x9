# Building the kernel

State on 2026-11-16: how to make a local kernel build cheaper. The stock kernel comes from the binary cache and needs none of this. It matters once a kernel fix is on (`hardware.ideapad-83gh.kernel.fixes`): the kernel is then compiled on the laptop, through Nix, in full, whenever a patch changes.

Claims are marked **measured** (on the 83GH), **read** (from source code or another project) or **inferred**.

## The problem

- nixpkgs' generic aarch64 configuration builds drivers for every arm64 SoC and every PCI card: 7735 modules and 4151 built-in options for `linux_latest` 7.3.4. The running kernel's configuration is the same file, byte for byte. **Measured.**
- A Nix build always starts from scratch, so every change to a patch costs a full build.
- ccache inside the Nix sandbox was tried by the owner and did not work out; it is not used here.

## How other NixOS projects do it

None of them builds incrementally. They make the full build cheaper, or let CI pay for it. **Read**, 2026-11-16.

| Project | Approach |
|---|---|
| kuruczgy/x1e-nixos-config (`packages/x1e80100-linux.nix`) | Turns off what its laptops cannot have, under "Stuff to reduce compile times": other SoC families, other GPUs, most Wi-Fi vendors, PCI sound, PCI hotplug and ACPI. Its README gives about 25 minutes for an on-device build. CI on GitHub's `ubuntu-24.04-arm` runners fills a Cachix cache, so users download the kernel. |
| Tokor0/x1p42100-nixos (`modules/x1p42100.nix`, 83HL, same SoC) | The same idea, written per subsystem, keeping every device class that can be attached over USB. Turns off ATA, Ethernet, InfiniBand, TV, MTD, staging and other GPUs, and unsets the options nixpkgs sets that this makes unreachable. No cache. No licence file, so nothing is copied from it. |
| nix-community/nixos-apple-silicon | The opposite: since 2025-11 a full nixpkgs configuration with every module, "for a more standard experience", and a public Cachix cache from CI to make up for the build time. |
| BrainWart/x13s-nixos (ThinkPad X13s) | Builds with the kernel maintainer's own small defconfig (`johan_defconfig`) instead of nixpkgs' configuration. |

What this repository takes from them: the trimmed configuration, as an option that is off by default. A binary cache only becomes worthwhile once a patched kernel is something other owners would install.

## The trimmed configuration

`hardware.ideapad-83gh.kernel.trim` (`modules/kernel-trim.nix`) adds a configuration-only entry to `boot.kernelPatches`. Turning it on makes the kernel a local build, so on its own it costs time for no gain; it is meant to sit beside the kernel fixes. The flake exposes the result as `.#linux-trimmed`, taken from a system with the option on, so that building the package and building such a system give the same derivation.

### What is off

- Other SoC families: every entry of `arch/arm64/Kconfig.platforms` that nixpkgs enables, except `ARCH_QCOM`. `ARCH_ARTPEC` and `ARCH_TESLA_FSD` depend on `ARCH_EXYNOS` and go with it.
- Hardware that is not in the laptop and cannot be attached to it: PCI graphics cards (`DRM_AMDGPU`, `DRM_NOUVEAU`, `DRM_RADEON`, `DRM_XE`), SATA and PATA (`ATA`), wired network cards (`ETHERNET`), `INFINIBAND`, raw flash (`MTD`), PCI capture and sound cards, Intel Wi-Fi, SCSI host adapters (`SCSI_LOWLEVEL`) and `STAGING`.
- Attachable over USB, but given up for build time: TV tuners, software defined radio and infrared receivers (`RC_CORE`). An owner who uses one leaves the option off.
- 38 options that nixpkgs' common configuration sets and that the above makes unreachable. nixpkgs refuses a configuration that names an option the kernel does not offer, so they are unset. The list is what that check reported for 7.3.4; a newer kernel may report more, and the build then fails at the configuration step with `error: unused option: ...`, naming them.

Result: 5760 modules instead of 7735, 2872 built-in options instead of 4151. **Measured** (the generated configuration). Three helpers move from built in to module, because nothing built in selects them any more: `GPIO_REGMAP`, `I2C_SMBUS`, `MFD_SIMPLE_MFD_I2C`.

### How it was checked

On the running 83GH with the stock kernel, 2026-11-16. **Measured.**

- The 185 loaded modules, grouped by where they live in the kernel tree: Qualcomm SoC, clock, PHY, pin and remote processor drivers, ASoC and the Qualcomm DSP audio, `msm` and the DRM bridges, HID over I2C, NVMe, ath12k, Bluetooth, USB-C (UCSI, mux), USB video (`uvc`), CEC, Thunderbolt, CoreSight tracing, netfilter. None comes from `drivers/ata`, `drivers/net/ethernet`, `drivers/mtd`, `drivers/staging`, `drivers/scsi` host adapters, or another SoC family.
- The built-in drivers bound to a device include `pciehp`, PCIe hotplug. So `HOTPLUG_PCI` stays on here, unlike in x1e-nixos-config.
- Thunderbolt (USB4), CEC and USB video are in use and stay.
- ACPI stays on. The platform boots from the device tree ("ACPI: Interpreter disabled"), but x1e-nixos-config's `ACPI = no` was never tried on this machine, and the firmware's ACPI tables are what the lid switch and embedded controller findings rest on.
- After a build of the trimmed kernel, every module then loaded on the running machine (206) was looked up in its module tree. All are there except NXP's CAAM crypto driver (`caam`, `caam_jr`, `error`, `caamhash_desc`, `caamalg_desc`), which goes with `ARCH_NXP`. The stock kernel loads it on this Qualcomm machine, but its two platform drivers have no device bound, so it drives nothing here. Why it gets loaded is not known; the crypto API loading drivers by algorithm name is a guess.

Not yet checked: a boot with the trimmed kernel.

### Build time

A full build of the trimmed 7.3.4 took about 34 minutes on the 83GH (8 cores, 15 GB): the derivation's own build phase, run outside the sandbox. Its first 10 minutes shared the CPU with another kernel build, so a clean run is somewhat faster. A Nix build of the same derivation, stopped after 19 minutes, was about halfway. **Measured.**

The untrimmed build was not timed, so the trim's saving is not measured; from the share of the configuration it removes, about a quarter is the expectation. **Inferred.**

What is left, by size, is mostly drivers for chips that sit on other boards (ASoC codecs, IIO sensors, hwmon, camera sensors, SPI and LED drivers), each behind its own option. Cutting those is possible but fine-grained, and risks removing one the 83GH device tree uses. **Inferred** from the stock module tree.

## Open points

1. Boot the trimmed kernel, and watch for anything that worked with the stock kernel and does not.
2. The untrimmed full build time on this machine, for the trim's real saving.
3. A cache: once a patched kernel is meant for other owners, CI on GitHub's ARM runners and a Cachix cache, as x1e-nixos-config does.
