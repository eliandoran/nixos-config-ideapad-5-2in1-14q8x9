# Platform settings taken from x1e-nixos-config

This records what `modules/platform.nix` took from
[kuruczgy/x1e-nixos-config](https://github.com/kuruczgy/x1e-nixos-config), what it left behind, and how each choice was checked. Read it before changing that module or before removing x1e-nixos-config from a system that still imports it.

Source: `modules/x1e80100.nix` at commit `0b46072` (MIT, Copyright (c) 2024 György Kurucz). That project supports the Yoga Slim 7x and ThinkPad T14s, which use the X1E80100. The 83GH uses the X1P42100, a sibling chip, so its generic settings mostly apply and its per-model ones do not.

All checks below were made on 2026-11-16 on an 83GH running the stock kernel 7.3.4 with BIOS Q1CN30WW.

## Status of the module

It has been evaluated, not booted on its own. It is imported by a private system configuration next to x1e-nixos-config's module, where the two overlap and agree. No system has yet booted with x1e-nixos-config removed.

## What was taken

| Setting | Purpose | How it is known |
|---|---|---|
| `boot.kernelPackages = mkDefault linuxPackages_latest` | stock mainline kernel from the binary cache | the machine runs it |
| `hardware.deviceTree.enable = true` | the boot entry must carry a DTB; the platform does not boot Linux from ACPI | kernel logs "ACPI: Interpreter disabled"; upstream's module was the only place this was set |
| `pd_ignore_unused`, `clk_ignore_unused` | keep firmware-enabled power domains and clocks on | carried over; booting without them was not tried |
| `boot.initrd.includeDefaultModules = false` | only the listed modules go into the initrd | carried over; upstream needed it for its own kernel build, the stock kernel may not |
| 15 initrd modules (below) | disk, keyboard, panel and USB in stage 1 | each is loaded on the running machine (`lsmod`) or built into the stock kernel |
| `systemd.tpm2.enable = false`, also in the initrd | upstream saw a 90 s boot stall waiting for a TPM that has no driver | carried over; the stall was not reproduced here, but the kernel logs "No TPM chip found" |
| `qcom_iris` blacklisted | upstream saw kernel crashes from the video decoder driver | carried over, untested here; other projects enable Iris on this SoC, so this may be stricter than needed |

Initrd modules, by purpose:

- Internal NVMe: `phy_qcom_qmp_pcie`, `tcsrcc_x1e80100` (built in), `nvme`
- Internal keyboard and touchpad (HID over I2C): `i2c_qcom_geni`, `i2c_hid_of`
- Internal eDP panel: `dispcc-x1e80100`, `phy_qcom_edp`, `msm`, `panel_edp`
- USB: `phy_qcom_qmp_combo`, `phy_snps_eusb2`, `phy_qcom_eusb2_repeater`, `usb_storage` (built in)
- USB-C DisplayPort alternate mode: `pmic_glink_altmode`, `qrtr`

## What was left out, and why

| Upstream setting | Reason it was dropped |
|---|---|
| `gpucc-x1e80100` in the initrd | wrong chip: this SoC loads `gpucc_x1p42100`, and it loads after the initrd without trouble |
| `ps883x` in the initrd | a USB-C retimer; the 83GH device tree has none and the module is not loaded |
| `panel_samsung_atna33xc20` in the initrd | the Slim 7x panel driver; the 83GH panel is driven by `panel_edp` |
| `console=tty1` | upstream needs it because the Slim 7x device tree names a debug UART as console; the 83GH device tree has no `stdout-path` |
| libcamera tuning file for `ov02c10` | that camera sensor is not in the 83GH device tree |
| `module_blacklist=algif_aead,esp4,esp6,rxrpc` | a security mitigation for two local privilege escalations, not hardware support; see "Open points" |
| EL2/KVM module, custom kernel package, package overlay | optional features and upstream's own kernel build; not needed with the stock kernel |
| TPM, initrd and firmware settings for the T14s | other model |

`console=tty1` is the least certain omission. If boot messages stop appearing on the screen once upstream's module is gone, restore it first.

## What a system still needs beyond this module

Not part of x1e-nixos-config, and not yet in this repository:

- The device tree itself. It is not in mainline. The private configuration compiles the 83GH DTS from jglathe/linux_ms_dev_kit out-of-tree against the running kernel's sources and sets `hardware.deviceTree.name` and `dtbSource`.
- Five more initrd modules that this model needs and upstream's list lacks: `phy_nxp_ptn3222`, `phy_qcom_qmp_usb` and `gpio_sbu_mux` for the USB-A and multiport controller, and `simple_bridge` and `display_connector` because the display driver only binds once every DisplayPort output's bridge chain is present, including the HDMI bridge.
- Lenovo-signed DSP and GPU firmware, which may not be committed here.
- Boot layout: Linux cannot write EFI variables on this machine.

## How to check a change to the module

Evaluate an existing system configuration twice, once as it is and once with upstream's module disabled and this one in its place, then compare the options that matter. The comparison that was used:

```nix
new = cur.extendModules {
  modules = [
    /path/to/this/repo/modules
    ({ lib, ... }: {
      disabledModules = [ "${x1e-nixos-config}/modules/x1e80100.nix" ];
      # the configuration still sets this upstream option
      options.hardware.lenovo-yoga-slim7x.enable = lib.mkEnableOption "placeholder";
    })
  ];
};
```

Compared: `boot.initrd.availableKernelModules`, `boot.kernelParams`, `hardware.deviceTree.{enable,name}`, `boot.initrd.includeDefaultModules`, `boot.blacklistedKernelModules`, both `tpm2.enable` options and the kernel derivation. On 2026-11-16 the only differences were the omissions in the table above.

## Open points

1. Boot a system with x1e-nixos-config removed. Install it with `nixos-rebuild boot`, so the previous generation stays in the boot menu.
2. Decide where the `module_blacklist` mitigation goes. It belongs in a system configuration, not here. Whether kernel 7.3.4 already contains the fixes was not checked.
3. Test each "carried over" setting on the 83GH: boot without `pd_ignore_unused`/`clk_ignore_unused`, with NixOS's default initrd modules, with TPM support left on, and with `qcom_iris` allowed.
