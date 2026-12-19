# Boot loader

State on 2026-12-17. Machine: 83GH, Windows 11 as shipped, NixOS installed beside it with systemd-boot.

This flake does not choose or configure a boot loader; that is the system configuration's job. Three properties of the machine matter for that choice. One breaks a systemd-boot update out of the box, and one disables the Fn layer.

## The machine

- **Linux can write EFI variables**, with the device tree this flake builds. **Measured** on 2026-12-17 under 7.3.4:
    - The kernel reaches the firmware's variable service through QSEECOM (`qcom_qseecom_uefisecapp`), which it allows by machine: the device tree's `lenovo,thinkpad-t14s` fallback compatible is on its list. It logs `efivars: Registered efivars operations`, and efivarfs is mounted read-write.
    - A new one-byte non-volatile variable under a name and GUID of its own was created as root and read back. It was still there, with the same value, after a restart into Windows and another into Linux, and was then deleted.
    - **No boot entry, boot order or other existing variable has been written from Linux here.** So `efibootmgr`, `bootctl install` and `boot.loader.efi.canTouchEfiVariables` are untested, though the owner of another 83GH creates his boot entry with `grub-install` (jglathe/linux_ms_dev_kit, discussion 37, 2025-07-31; taken from that project).
    - An earlier version of this file said that Linux could not write them. What failed then was not recorded.
- **The firmware boot entry for Linux was made from Windows**: `bcdedit /copy {bootmgr} /d NixOS`, then `bcdedit /set <new id> path \EFI\systemd\systemd-bootaa64.efi`, then `bcdedit /set {fwbootmgr} displayorder <new id> /addlast`. **Measured.**
- **The name of the boot entry decides whether the Fn layer works.** The BIOS switches the embedded controller into its host mode only for an entry whose description contains `Windows Boot Manager` or `NVMe` ([`docs/fn-keys.md`](fn-keys.md)). **Read.** An entry named `NixOS` does not qualify, and neither does anything started from its menu, Windows included. **Measured.**
    - A name such as `NixOS NVMe` should qualify. **Inferred**, not tried. Do not use exactly `Windows Boot Manager`: the BIOS treats that entry specially and can rewrite its path. **Read.**
    - The same switch turns on the charging events that make Windows drop the CPU clock ([`docs/charging.md`](charging.md)).
- The EFI system partition (ESP) is Windows' own, and small (256 MB on the unit measured). Sharing it means systemd-boot lives beside Windows' files. One of those is the Windows Boot Manager at the removable-media fallback path, `EFI/BOOT/bootaa64.efi`. It is byte-identical to `EFI/Microsoft/Boot/bootmgfw.efi`. **Measured.**
- Kernels and initrds do not fit on that ESP for long, so the configuration this was found on keeps them on a separate XBOOTLDR partition mounted at `/boot`, with the ESP at `/efi`. That layout is a choice, not a requirement of the machine.

## systemd-boot updates fail on the shared ESP

With systemd 262 (nixos-unstable after 2026-11-11), `nixos-rebuild boot` and `switch` stop with:

```
RuntimeError: bootctl update failed: io.systemd.System {"origin": "linux", "errno": 3, "errnoName": "ESRCH"}
Failed to install bootloader
```

**Cause.** Read from the systemd 262 sources (`src/bootctl/bootctl-install.c`) and the NixOS installer script, and confirmed against the files on the ESP:

- A `bootctl` update copies systemd-boot to `EFI/systemd/systemd-boot<arch>.efi` and also to the fallback path `EFI/BOOT/boot<arch>.efi`.
- Before overwriting a file, it checks that the file is systemd-boot. On this ESP the fallback path holds the Windows Boot Manager. `bootctl` correctly leaves it alone and reports `ESRCH` ("owned by another boot loader").
- NixOS's installer calls `bootctl` over Varlink and tolerates only `ESTALE` ("same or newer version already in place"). It treats `ESRCH` as a failure.

**Effect.** The new systemd-boot binary is installed, and the previous one is kept as `EFI/systemd/systemd-boot-fallback<arch>.efi`. Windows' file is untouched. But the installer stops before it writes boot entries, so the new generation is not added to the menu and the previous default stays. **Measured.** Rebooting is safe. It boots the previous generation.

**Fix.** In the system configuration:

```nix
boot.loader.systemd-boot.graceful = true;
```

Graceful mode makes `bootctl` skip a file owned by another boot loader instead of failing. It also ignores failed EFI variable writes. With it, `nixos-rebuild boot` completed and made the new generation the default. **Measured.**

The underlying gap is in nixpkgs' systemd-boot installer, which could accept `ESRCH` the way `bootctl --graceful` does. Not reported upstream yet.
