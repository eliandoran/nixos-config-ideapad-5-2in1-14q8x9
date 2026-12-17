# Boot loader

State on 2026-11-16. Machine: 83GH, Windows 11 as shipped, NixOS installed beside it with systemd-boot.

This flake does not choose or configure a boot loader; that is the system configuration's job. Two properties of the machine constrain that choice, and one of them breaks a systemd-boot update out of the box.

## The machine

- Linux cannot write EFI variables on this machine. **Measured.** So `boot.loader.efi.canTouchEfiVariables` must stay `false`, and a firmware boot entry for Linux has to be created from Windows, not with `efibootmgr` or `bootctl install`. What worked: `bcdedit /copy {bootmgr} /d NixOS`, then `bcdedit /set <new id> path \EFI\systemd\systemd-bootaa64.efi`, then `bcdedit /set {fwbootmgr} displayorder <new id> /addlast`.
- **That first point is in doubt.** How the failed write was observed was not recorded, and on 2026-12-17, under 7.3.4, a write worked:
  - The kernel reaches the firmware's variable service through QSEECOM (`qcom_qseecom_uefisecapp`), allowed by the device tree's `lenovo,thinkpad-t14s` fallback compatible. It logs `efivars: Registered efivars operations`, and efivarfs is mounted read-write. **Measured.**
  - A new one-byte non-volatile variable, `Ideapad83ghWriteTest-5c1f0c4e-7a3b-4d92-9e61-83a40b2d6f17`, was created as root and read back with the value written. **Measured.**
  - **Whether it survives a restart has not been checked.** If the variable is still there after one, writes persist, and this section and the rule in `CLAUDE.md` need rewriting. Remove it afterwards: `chattr -i` on the file, then `rm`.
  - The owner of another 83GH creates his boot entry with `grub-install` under Linux (jglathe/linux_ms_dev_kit, discussion 37, 2025-07-31). Taken from that project.
  - No boot entry or existing variable has been written from Linux here.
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

Graceful mode makes `bootctl` skip a file owned by another boot loader instead of failing. It also ignores failed EFI variable writes, which never succeed on this machine anyway. With it, `nixos-rebuild boot` completed and made the new generation the default. **Measured.**

The underlying gap is in nixpkgs' systemd-boot installer, which could accept `ESRCH` the way `bootctl --graceful` does. Not reported upstream yet.
