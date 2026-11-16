# CLAUDE.md

Guidance for Claude Code when working in this repository.

## What this is

A NixOS flake for one machine: the Lenovo IdeaPad 5 2-in-1 14Q8X9 (machine type 83GH), a Snapdragon X Plus (X1P42100, aarch64) convertible. The goal is a configuration that anyone with this laptop can use, so the repository is written to be public.

It is at an early stage. `nixosModules.default` (`modules/`) holds the platform settings needed to boot; the device tree, firmware hookup and sensors are not here yet. Keep this file in step with the repository: describe what is there, not what is planned.

## Documentation

Read the relevant file before working in its area, and update it when a finding changes.

- `docs/platform-settings.md`: what `modules/platform.nix` took from x1e-nixos-config, what it left out, how each setting was checked, and how to test a change.
- `docs/sensors.md`: accelerometers, tablet mode and rotation. A working but unpackaged recipe, the embedded controller findings, and the ways the investigation froze the machine.

## Commands

```sh
nix flake check     # evaluate every output; run before each commit
nix fmt             # format all Nix files (nixfmt-tree)
```

There are no tests. Validation is: it evaluates, it builds, and it boots on the laptop.

## Rules that shape the design

These are decisions, not preferences. Raise it with the user before working around one.

- **One nixpkgs.** The only package set is `nixos-unstable`. Do not add a second nixpkgs input to get a newer or older version of something.
- **Stock kernel by default.** The default configuration uses `linux_latest` from the binary cache, with no patches and no local kernel build. A kernel patch is acceptable only as an optional module that is off by default, and it must record what it fixes and its upstream status.
- **No vendor material in the repository.** Nothing that Lenovo, Qualcomm or Microsoft ships goes into git: no firmware, no sensor configuration or calibration files, no ACPI dumps, no extracts of Windows drivers. Such files come from the owner's own machine at install time and live outside the repository. This holds for docs and commit messages too: describe a finding, do not paste the vendor's file.
- **Open-source code from other projects is fetched, not copied.** Pin it by commit and hash and credit the source. Keep only our own changes here.
- **Public-ready at every commit.** No personal data, hostnames, usernames, serial numbers, per-unit calibration, or secrets. No personal desktop preferences in the hardware support: what this flake exports must be useful to another owner of the same laptop.
- **It must still evaluate and boot without the private files.** Missing vendor files may cost features (battery status, audio, GPU acceleration, sensors), never the ability to build or boot.

## Hardware safety

Mistakes here freeze or reset the laptop, and the person at the keyboard loses their work.

- Never stop or restart the ADSP remote processor (`/sys/class/remoteproc/*/state`). On this machine that resets the SoC.
- Treat an ADSP firmware crash as fatal to the session. Anything that talks to the ADSP (FastRPC, the sensor file server, sensor clients) can cause one. Say so, and have the user save their work, before running it.
- Linux cannot write EFI variables on this machine. Never enable anything that tries.
- Before asking the user to run something as root, say what it reads and what it writes.

## Conventions

- One concern per module file. Each module opens with a comment that explains why its settings exist, especially hardware workarounds: what breaks without them and how that was established.
- State how a hardware fact is known (measured on the machine, read from the firmware's ACPI tables, taken from another project) and keep inference labelled as inference.
- Comments and docs describe the current state. History belongs in commit messages.
- Format with `nix fmt` and run `nix flake check` before committing.
