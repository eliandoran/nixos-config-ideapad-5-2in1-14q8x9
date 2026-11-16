# Audio

The sound card is the ADSP's: the kernel driver `snd-x1e80100` builds it from the device tree's `sound` node, and the ADSP runs the audio graph. It therefore needs the Lenovo ADSP firmware (`docs/firmware.md`). Status:

| Output | Status |
|---|---|
| HDMI | Works (owner's report, 2026-11-16) |
| Internal speakers | Do not work. Not investigated yet |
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
- **1.2.16.1** reverts this (commit `7e08d4e6b0`, Jens Glathe, 2026-06-12) and works with the linux-firmware topology. **Measured.** It is the version in this flake's nixos-unstable, so a system on this flake's nixpkgs needs nothing more. A system on an older nixpkgs that has 1.2.16 gets a card without sinks.

## How it was tested

On a system without the topology, and still on alsa-ucm-conf 1.2.16:

1. Set `/sys/module/firmware_class/parameters/path` to a directory holding the T14s topology under the 83GH's name. Write `sound` to `/sys/bus/platform/drivers/snd-x1e80100/bind`, then restore the path. The card probed with all four PCMs and the DP0, DP1, DP2 and headset jacks. The ADSP stayed up.
2. Set `ALSA_CONFIG_UCM2` to the 1.2.16.1 tree in the systemd user environment and restart PipeWire and WirePlumber. "HDMI playback" and "Speaker playback" sinks appeared.
3. Play a 440 Hz tone on the HDMI sink. PCM 0 ran at 48 kHz, 16 bits, stereo, with `DISPLAY_PORT_RX_2 Audio Mixer MultiMedia1` on, and the monitor played it.

Binding the card loads the audio graph into the ADSP. Under the rules in `CLAUDE.md`, that counts as able to crash the ADSP and reset the machine, although here it did not.

## Open points

1. Internal speakers do not work (owner's report), although PipeWire offers a "Speaker playback" sink. How they fail has not been looked at.
2. Test headphones, the microphones and DisplayPort over USB-C (DP0 and DP1).
3. Boot a system built from this flake and confirm audio with no manual steps.
