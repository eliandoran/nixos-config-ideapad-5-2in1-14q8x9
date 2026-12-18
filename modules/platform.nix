# What any NixOS system needs to boot on this laptop's Snapdragon X platform:
# the kernel, the kernel parameters, and the drivers that must already be in
# the initrd to reach the disk, the keyboard and the screen.
#
# Adapted from the generic part of kuruczgy/x1e-nixos-config
# (modules/x1e80100.nix at 0b46072, MIT, Copyright (c) 2024 György Kurucz),
# which supports the related X1E laptops. Settings there that only concern
# other models were left out. Where a setting was carried over without being
# re-tested on the 83GH, its comment says so.
{ lib, pkgs, ... }:

{
  # The stock mainline kernel. The device tree for this model needs a recent
  # one. Unpatched, it comes from the binary cache; the kernel fixes
  # (kernel-fixes/) patch it when they are on.
  boot.kernelPackages = lib.mkDefault pkgs.linuxPackages_latest;

  # ARM laptops of this generation boot Linux from a device tree, not ACPI
  # (the kernel logs "ACPI: Interpreter disabled"). Without this the boot
  # entry carries no DTB and the kernel cannot start. The DTB itself comes
  # from device-tree.nix.
  hardware.deviceTree.enable = true;

  boot.kernelParams = [
    # Keep the clocks and power domains the firmware left running. Not every
    # consumer is described to the kernel yet, and switching off the "unused"
    # ones takes the display down with them. Carried over from
    # x1e-nixos-config; booting without them has not been tried on the 83GH.
    "pd_ignore_unused"
    "clk_ignore_unused"
  ];

  # Only the modules listed below go into the initrd. NixOS's default list is
  # written for PCs. Carried over from x1e-nixos-config, which needed it for
  # its own kernel build; whether the stock kernel still does is untested.
  boot.initrd.includeDefaultModules = false;

  # Every entry was checked against the running 83GH: each one is either
  # loaded (lsmod) or built into the stock kernel.
  boot.initrd.availableKernelModules = [
    # Internal NVMe: the PCIe PHY, its reference clocks, and the disk itself.
    # Without these the root filesystem never appears.
    "phy_qcom_qmp_pcie"
    "tcsrcc_x1e80100"
    "nvme"

    # Internal keyboard and touchpad, which are HID over I2C. Needed to type
    # in stage 1, for example a disk passphrase or in the emergency shell.
    "i2c_qcom_geni"
    "i2c_hid_of"

    # Internal eDP panel in stage 1: display clocks, the eDP PHY, the display
    # driver and the panel driver.
    "dispcc-x1e80100"
    "phy_qcom_edp"
    "msm"
    "panel_edp"

    # USB, so the system can boot from and see a USB stick in stage 1.
    "phy_qcom_qmp_combo"
    "phy_snps_eusb2"
    "phy_qcom_eusb2_repeater"
    "usb_storage"

    # USB-C DisplayPort alternate mode, negotiated through the ADSP.
    "pmic_glink_altmode"
    "qrtr"

    # The PMIC's real-time clock, so the system clock is right from stage 1.
    "rtc_pm8xxx"
  ];

  # Mainline has no driver for this machine's firmware TPM. With TPM support
  # enabled, systemd waits about a minute and a half for a device that never
  # appears. Reason as given by x1e-nixos-config; the hang was not reproduced
  # on the 83GH, but the kernel does log "No TPM chip found".
  systemd.tpm2.enable = false;
  boot.initrd.systemd.tpm2.enable = false;

  # The Iris video decoder driver. Decoding with it works (docs/video.md), but
  # with it loaded the display controller hangs on the internal panel at a
  # random time, usually within a few minutes of boot, even with no decoding:
  # "hw recovery is not complete for ctl:1", then vblank and frame done
  # timeouts on intf5, and the panel shows the underrun colour (blue) until a
  # suspend and resume. Measured on 2026-11-16 and 17: 12 of 15 boots with it
  # loaded hung, stock kernel included; none of 8 boots with it blacklisted
  # did. Unloading it after boot does not help. Probably not a fault of the
  # decoder: its binding lets the interconnect, clock and power-domain
  # providers drop their boot-time maximum votes, which may leave the display
  # controller short (inferred; docs/video.md). x1e-nixos-config blacklists it
  # too, for crashes on the X1E laptops.
  boot.blacklistedKernelModules = [ "qcom_iris" ];
}
