# Audio

The sound card is the ADSP's: the kernel driver `snd-x1e80100` builds it from the device tree's `sound` node, and the ADSP runs the audio graph. It therefore needs the Lenovo ADSP firmware (`docs/firmware.md`). Status:

| Output | Status |
|---|---|
| HDMI | Works (owner's report, 2026-11-16) |
| Internal speakers | Work from boot when alsa-ucm-conf matches the topology (owner's report, 2026-11-16) |
| Headphones, microphones, USB-C DisplayPort | Not tested |

## What the card needs

Three pieces have to agree: the device tree's DAI links, the topology the ADSP loads, and the UCM profile PipeWire reads.

### Device tree

The `sound` node in jglathe's 83GH device tree has the model `X1E80100-LENOVO-Ideapad-5` and seven links: WSA speakers (two, left and right), WCD headphones, WCD and VA capture, and DisplayPort 0, 1 and 2. **Read** from the live device tree.

HDMI is DisplayPort 2. The PS185HDM HDMI bridge hangs off the QMP PHY at `fdf000`, which feeds the DisplayPort controller at `ae9a000`, the codec of the `DisplayPort2 Playback` link (backend `DISPLAY_PORT_RX_2`). **Read** from the live device tree. Its jack is `DP2 Jack`, which reads on while an HDMI monitor is plugged in. **Measured.**

### Topology

At probe the kernel asks for `qcom/x1e80100/<model>-tplg.bin`, that is `qcom/x1e80100/X1E80100-LENOVO-Ideapad-5-tplg.bin`. The `x1e80100` is the card driver's name, the same on the X1P42100. linux-firmware has no file of that name. Without one the card fails with "tplg firmware loading ... failed -2" and there is no audio at all. **Measured** on 7.3.4.

The ThinkPad T14s topology fits. Its source, `X1E80100-LENOVO-Thinkpad-T14s.m4` in linux-msm/audioreach-topology, has exactly the seven backends above, with two playback streams (MultiMedia1 and 2, on PCMs 0 and 1) and two capture streams. linux-firmware ships it as `X1E80100-LENOVO-Thinkpad-T14s-tplg.bin`, a link to `X1E80100-Romulus-tplg.bin`. It is Linaro's open-source build (BSD-3-Clause), not vendor material. Tokor0/x1p42100-nixos installs the same file for the IdeaPad Slim 5x (83HL), whose device tree uses the same card name.

`modules/audio.nix` installs that file under the 83GH's name. It is always on.

### UCM

alsa-ucm-conf picks a profile by DMI string. `ucm2/conf.d/x1e80100/x1e80100.conf` sends `LENOVO.*Ideapad.*5.*` to its T14s profile (`LENOVO-T14s.conf`, `T14s-HiFi.conf`). The 83GH's string is `LENOVO-IdeaPad 5 2-in-1 14Q8X9-LNVNB161216`. alsa-lib compiles these regular expressions with `REG_ICASE`, so it matches. **Read** (alsa-lib `src/ucm/ucm_cond.c`). The profile has an `HDMI2` device on `DP2 Jack` that routes MultiMedia1 to `DISPLAY_PORT_RX_2`.

The version matters:

- alsa-ucm-conf **1.2.16** moved the T14s DisplayPort outputs to dedicated streams (MultiMedia5, 6 and 7, PCMs 4 to 6; commit `d4989eb508`), following an audioreach-topology change that never reached linux-firmware. With the linux-firmware topology, the HiFi verb fails on `DISPLAY_PORT_RX_0 Audio Mixer MultiMedia5`, and PipeWire shows the card with no sinks. **Measured.**
- **1.2.16.1** reverts this (commit `7e08d4e6b0`, Jens Glathe, 2026-06-12) and works with the linux-firmware topology. **Measured.** It is the version in this flake's nixos-unstable, so a system on this flake's nixpkgs needs nothing more. A system on an older nixpkgs that has 1.2.16 gets a card without sinks. That means no speakers or headphones either, since the whole verb fails. When the system's nixpkgs has 1.2.16, `modules/audio.nix` builds 1.2.16.1 from the upstream release with nixpkgs' own recipe and sets `ALSA_CONFIG_UCM2` to it for the PipeWire and WirePlumber user services. alsa-lib reads that variable before its built-in path, so alsa-lib is not rebuilt. Without PipeWire it prints a build warning instead. With any other version it does nothing, so a newer alsa-ucm-conf is never shadowed. The variable is what was set by hand in the test below. The module's build of 1.2.16.1 has the same store path as nixos-unstable's own package, checked on nixos-unstable with the version forced to 1.2.16.

The mismatch is between UCM and the topology, so neither version is wrong on its own. A topology built from newer audioreach-topology sources with the dedicated DisplayPort streams would need 1.2.16 and fail under 1.2.16.1. This module installs the linux-firmware topology, so it needs 1.2.16.1. Which release carries which commit was inferred from the files' contents, not from release tags.

## Speakers

Two WSA8845 amplifiers on the WSA SoundWire bus (bus 1, controller `6b10000`), at unique IDs 0 and 1. They share one shutdown line, LPASS GPIO 12, which the `wsa884x` driver takes as a shared reset through `reset-gpio` (`CONFIG_RESET_GPIO`, a module in the stock kernel). Since 7.x the line also goes through a gpiolib shared-GPIO proxy. **Read** from the live device tree and the 7.3.4 sources.

What was seen on 7.3.4, on three boots. **Measured.**

First boot, with the card bound by hand:

1. With the card up and PipeWire playing to the speaker sink, there was no sound. Both amplifiers were `UNATTACHED` in `/sys/bus/soundwire/devices/*/status`. The reset line read released (high), LDO12 and LDO15 were on, and the bus 1 controller saw a peripheral at device number 0 (status register `0x1090` = `0x01`). No enumeration slot was filled. "SWR bus clsh detected" was logged on bus 1 each time the speaker path was opened.
2. The SoundWire controllers' debugfs register dumps (`/sys/kernel/debug/soundwire/master-*/qualcomm-sdw/qualcomm-registers`) were read. They woke both buses and logged "read FIFO underflow".
3. A few minutes later both amplifiers logged "Parity error detected", then reported `Alert` (attached), and the speakers played.

Second boot, with the topology installed by this flake's module but alsa-ucm-conf 1.2.16, whose HiFi verb fails:

1. Right after boot, both amplifiers were `UNATTACHED`, and bus 1 logged one bus clash during boot.
2. PipeWire was restarted with the 1.2.16.1 UCM files, so the HiFi verb succeeded for the first time and set up the speaker path.
3. Within a minute both amplifiers logged "Parity error detected" and reported `Alert`. Nothing had read the debugfs files on this boot, so the reads in step 2 of the first boot were not what attached them.

Third boot, with alsa-ucm-conf 1.2.16.1 from the start:

1. Both amplifiers were `Attached`, with no bus clash and no parity error logged, and sound worked from the start.

The late attach therefore came with a UCM profile that did not match the topology. With a matching profile from the start, the amplifiers attached normally. Why the mismatch left them unenumerated (perhaps the failed HiFi verb left the WSA path half set up, which would explain the bus clashes) is not known. **Inferred** from three boots.

Speaker protection: Windows configures the amplifiers' safe operating limits, and Linux does not, so jglathe's wiki warns that these amplifiers can damage the speakers. Mainline's machine driver (`sound/soc/qcom/x1e80100.c`) caps the WSA digital volume at −3 dB and the amplifier gain at 0 dB (`SpkrLeft/SpkrRight PA Volume`, maximum 6), so full volume in the desktop is the capped level. **Read**, and the cap was confirmed with `amixer`. Do not raise these limits.

## How it was tested

On a system without the topology, and still on alsa-ucm-conf 1.2.16:

1. Set `/sys/module/firmware_class/parameters/path` to a directory holding the T14s topology under the 83GH's name. Write `sound` to `/sys/bus/platform/drivers/snd-x1e80100/bind`, then restore the path. The card probed with all four PCMs and the DP0, DP1, DP2 and headset jacks. The ADSP stayed up.
2. Set `ALSA_CONFIG_UCM2` to the 1.2.16.1 tree in the systemd user environment and restart PipeWire and WirePlumber. "HDMI playback" and "Speaker playback" sinks appeared.
3. Play a 440 Hz tone on the HDMI sink. PCM 0 ran at 48 kHz, 16 bits, stereo, with `DISPLAY_PORT_RX_2 Audio Mixer MultiMedia1` on, and the monitor played it.

Binding the card loads the audio graph into the ADSP. Under the rules in `CLAUDE.md`, that counts as able to crash the ADSP and reset the machine, although here it did not.

## Open points

1. If the speakers are ever silent after boot with a matching UCM profile, check the amplifiers' status. If they are `UNATTACHED`, turn on SoundWire debug messages (`file drivers/soundwire/* +p` in `/proc/dynamic_debug/control`, or `dyndbg` on the kernel command line to cover probe).
2. Test headphones, the microphones and DisplayPort over USB-C (DP0 and DP1).
