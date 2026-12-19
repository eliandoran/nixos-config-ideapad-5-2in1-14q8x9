# Platform settings taken from x1e-nixos-config

This records what `modules/platform.nix` took from
[kuruczgy/x1e-nixos-config](https://github.com/kuruczgy/x1e-nixos-config), what it left behind, and how each choice was checked. Read it before changing that module or before removing x1e-nixos-config from a system that still imports it.

Source: `modules/x1e80100.nix` at commit `0b46072` (MIT, Copyright (c) 2024 György Kurucz). That project supports the Yoga Slim 7x and ThinkPad T14s, which use the X1E80100. The 83GH uses the X1P42100, a sibling chip, so its generic settings mostly apply and its per-model ones do not.

All checks below were made on 2026-11-16 on an 83GH running the stock kernel 7.3.4 with BIOS Q1CN30WW.

## Status of the module

It boots on its own. The owner's system configuration imports this flake and not x1e-nixos-config, and is the one the laptop runs day to day. **Measured** on 2026-12-19: the running generation's nixpkgs revision is the one locked in that configuration, which has no x1e-nixos-config input. The comparison below was made earlier, while both modules were still imported side by side.

## What was taken

| Setting | Purpose | How it is known |
|---|---|---|
| `boot.kernelPackages = mkDefault linuxPackages_latest` | stock mainline kernel from the binary cache | the machine runs it |
| `hardware.deviceTree.enable = true` | the boot entry must carry a DTB; the platform does not boot Linux from ACPI | kernel logs "ACPI: Interpreter disabled"; upstream's module was the only place this was set |
| `pd_ignore_unused`, `clk_ignore_unused` | keep firmware-enabled power domains and clocks on | carried over; booting without them was not tried |
| `boot.initrd.includeDefaultModules = false` | only the listed modules go into the initrd | carried over; upstream needed it for its own kernel build, the stock kernel may not |
| 15 initrd modules (below) | disk, keyboard, panel and USB in stage 1 | each is loaded on the running machine (`lsmod`) or built into the stock kernel |
| `qcom_iris` blacklisted | upstream for kernel crashes on the X1E80100; here because with it loaded the display controller hangs on the internal panel | measured: 12 of 15 boots with it loaded hung, none of 8 without it ([`docs/video.md`](video.md)) |
| `systemd.tpm2.enable = false`, also in the initrd | upstream saw a 90 s boot stall waiting for a TPM that has no driver | carried over; the stall was not reproduced here, but the kernel logs "No TPM chip found" |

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

Not part of x1e-nixos-config:

- The device tree itself, which is not in mainline, and five more initrd modules that this model needs and upstream's list lacks. Both are in `modules/device-tree.nix`.
- `rtc_pm8xxx` in the initrd, in `modules/platform.nix`. It drives the PMIC's real-time clock, the only one on the machine, and the kernel sets the system clock from it when it registers. As a module loaded after the initrd it registered about 6 s into boot, so the kernel lines before that went into the journal with a wrong date (measured, kernel 7.3.4). With it in the initrd the clock is set in stage 1 instead (expected, not yet booted).
- A boot loader. This flake does not set one. With systemd-boot on the ESP that Windows uses, updates need `boot.loader.systemd-boot.graceful = true` ([`docs/boot-loader.md`](boot-loader.md)).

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

1. Check whether kernel 7.3.4 already contains the fixes behind the `module_blacklist` mitigation. It is left to the system configuration, not this module.
2. Test each "carried over" setting on the 83GH: boot without `pd_ignore_unused`/`clk_ignore_unused`, with NixOS's default initrd modules, and with TPM support left on.
