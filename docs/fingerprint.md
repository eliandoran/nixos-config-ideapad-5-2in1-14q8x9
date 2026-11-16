# Fingerprint reader

State on 2026-11-16. Machine: 83GH, BIOS Q1CN30WW, stock kernel 7.3.4, nixos-unstable from 2026-11-11 (fprintd 1.94.5).

Claims are marked **measured** (observed on the machine), **read** (from source code, documentation or another project) or **inferred**.

## Summary

The fingerprint reader works with stock software and needs nothing from this flake. It is a USB device, so it depends neither on the device tree nor on the ADSP. Turning it on is left to each owner's configuration, because using a fingerprint for login and sudo is a security choice, not something the hardware requires:

```nix
services.fprintd.enable = true;
```

## The hardware

- The reader is an ELAN sensor, USB ID `04f3:0c98`, product string "ELAN:ARM-M4", on a full-speed (12 Mbit/s) USB port. **Measured**, from sysfs.
- Lenovo's PSREF spec sheet places it on the palm rest as a touch reader. **Read.**
- It is a match-on-chip sensor. Enrolled prints are stored on the sensor and compared there. The host never receives the image. **Read**, from libfprint's `elanmoc` driver, which fprintd reports it as ("Elan MOC Sensors", **measured**).

## Software

No kernel driver is involved. libfprint's `elanmoc` driver talks to the sensor from user space over USB. **Read.** On NixOS, `services.fprintd.enable` also adds `pam_fprintd` to the default PAM services, so GDM, the GNOME lock screen and sudo accept a fingerprint. **Read**, from the NixOS module.

Enroll with `fprintd-enroll` and check with `fprintd-verify`, or use GNOME Settings (System → Users → Fingerprint Login). The GNOME Settings row is present with the nixpkgs above. **Measured.** Before 2026-10-09 GNOME Settings hid that row, because GDM's `org.gnome.login-screen` schema was missing from the session (nixpkgs#561267). The fix is nixpkgs#571973 in nixos-unstable, backported to 26.05 as #572210. **Read.**

## Prints from Windows

Because the prints live on the sensor, prints enrolled under Windows Hello stay there after Linux is installed, and reinstalling Linux does not erase prints enrolled from Linux. **Inferred** from the match-on-chip design. If enrolment fails because the sensor's storage is full, `fprintd-delete $USER` clears the prints, or remove them in Windows Hello first.
