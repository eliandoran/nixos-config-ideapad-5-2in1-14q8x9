# Audio

The sound card is the ADSP's: the kernel driver `snd-x1e80100` builds it from the device tree's `sound` node, and the ADSP runs the audio graph. It therefore needs the Lenovo ADSP firmware (`docs/firmware.md`). Status:

| Output | Status |
|---|---|
| HDMI | Works (owner's report, 2026-11-16) |
| Internal speakers | Work from boot when alsa-ucm-conf matches the topology (owner's report, 2026-11-16) |
| Internal microphones | Do not work: the capture path runs but records silence (see Microphones) |
| Headphones, headset microphone, USB-C DisplayPort | Not tested |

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

Do not request TLMM GPIO 192 to 214 from userspace. They are the same pads as LPASS GPIO 0 to 22 (LPASS pin n is TLMM pin 192 + n), handed to the LPASS pin controller by the firmware; the kernel lists them as `egpio`. Requesting one takes the pad away from LPASS until the next boot. **Measured** with TLMM GPIO 204, which is LPASS GPIO 12, the amplifiers' shutdown line: once it had been requested, the amplifiers stayed `UNATTACHED` and playback failed (`swrm_wait_for_wr_fifo_avail err write overflow`, then `ASoC error (-61)` on `WSA Playback`) while the pin was low, and attached again while `gpioset` held it high, twice in each direction. The firmware's ACPI tables list this pin for the audio device as a TLMM output, on the 83HL as well: Windows drives the shutdown line from that side. **Read.** That one pad fits the mapping; the other pins are **inferred** from it.

Speaker protection: Windows configures the amplifiers' safe operating limits, and Linux does not, so jglathe's wiki warns that these amplifiers can damage the speakers. Mainline's machine driver (`sound/soc/qcom/x1e80100.c`) caps the WSA digital volume at −3 dB and the amplifier gain at 0 dB (`SpkrLeft/SpkrRight PA Volume`, maximum 6), so full volume in the desktop is the capped level. **Read**, and the cap was confirmed with `amixer`. Do not raise these limits.

## Loudness compared with Windows

With the volume at 100% on Linux, the sound is quieter than on Windows (owner's report, by ear). The Windows side was measured on 2026-12-17: the same signal played in shared mode, with Windows' processing, and in exclusive mode, without it, recorded with the internal microphones. The Linux side has not been measured.

| Output | What Windows' processing adds |
|---|---|
| Internal speakers | 6 to 8 dB between 300 Hz and 6 kHz on steady tones, little above 6 kHz; 2 to 6 dB on speech. **Measured** |
| HDMI | Nothing: 7 of 8 readings within 0.6 dB, the eighth too unsteady to use. **Measured** |

Speakers: Dolby's effects are attached to this endpoint. A loopback recording, taken digitally, shows the same gain of about 7 dB on tones from −45 to −15 dBFS, so it is a fixed gain and equalizer curve, not a compressor that lifts quiet passages. Normal speech, peaking at −2 dBFS, came out at full scale with 6 dB more loudness, so peaks are limited. Linux has no such stage, and its full volume is also the −3 dB cap above. **Inferred** to be why the speakers sound quieter on Linux; how the amplifier gain itself compares between the two systems is not known. To match it on Linux, add gain and a limiter in PipeWire, and leave the cap alone: the processing raises the average power into speakers that Linux does not protect.

HDMI: Windows plays at 0 dB with no Dolby effects, so its processing does not explain a difference here. On Linux the UCM profile gives the HDMI device no mixer control (**read**, alsa-ucm-conf 1.2.16.1), so PipeWire should set the volume in software and 100% should be 0 dB too (**inferred**). What is left is the audio graph in the ADSP, on either system: exclusive mode does not bypass it, so a gain there would not have shown.

Compare at 100%. Below that the sliders differ: 50% is −10.5 dB on Windows (**measured**, both outputs) and about −18 dB on PipeWire's cubic scale (calculated).

## Microphones

The internal microphones record silence on Linux. The DMIC clock reaches its pin, and no microphone answered on any DMIC data line that was tried. Windows records from a different DMIC pair than the device tree sets up: DMIC2 and DMIC3, powered from `MIC BIAS1`. That pair, with that bias on, is silent on Linux as well (see On Linux), so the routing is not what is missing. The bias did reach the codec: read back from the chip during the recording, `MIC BIAS1` was on at 1.8 V and the codec's master analogue bias was on.

### What Windows does

The endpoint. **Read**, from the Windows driver packages and registry on this machine:

- The internal microphone endpoint is a two-microphone array, stereo, 48 kHz, 16 bits, with the microphones about 14 cm apart on one line. It also has a 16 kHz mode for wake words, in a low-power and a high-power variant.
- It belongs to Qualcomm's ACX static endpoints driver (`qcasd`), not to the main audio miniport, whose own internal microphone endpoints are turned off. The endpoint is marked as using the internal codec, so its capture path is set up by Qualcomm's codec driver (`qcaucd`), the same driver that runs the speakers and the headset.
- Windows runs the signal through a third-party noise suppression effect. Linux has no counterpart.

The path. **Read**, from the audio calibration database that Lenovo's driver package installs for this model (one file per subsystem ID; this machine's is 3807). Its chunk layout is that of Qualcomm's open-source AudioReach graph services. Besides the DSP graphs it holds a table for the codec driver, one entry per capture device and channel count:

- The DSP reads the array from the VA macro: codec DMA interface TX0 of the VA type, channels 0 and 1, at 48 kHz. That is `VA_CODEC_DMA_TX_0`, the interface Linux uses. The wake-word devices use the same interface at 16 kHz.
- The codec driver feeds those two channels from **DMIC2 and DMIC3**, turns on the WCD938x's **`MIC BIAS1` at 1.8 V**, and sets a clock divider of 8. The driver's dividers count from 19.2 MHz, so that is 2.4 MHz, the rate the device tree has. The table's fields are not documented. This reading of them is **inferred**: it rests on the headset's entry (analogue input 2 with bias 2, as on every WCD938x design), on the values the driver accepts for its divider, and on the match with the reference board below.
- The two wake-word devices use DMIC1 and DMIC0, in that order, with `MIC BIAS3`. A four-channel device uses all four, with both biases. No 48 kHz capture device uses DMIC0 or DMIC1 alone.
- The numbers count as in Linux. In this table DMIC0 and DMIC1 go with `MIC BIAS3` and DMIC2 and DMIC3 with `MIC BIAS1`, which is exactly the routing of the X1E80100 reference board's device tree (`x1-crd.dtsi`). On that board DMIC2 and DMIC3 are the second pair, `dmic23_default`: clock on LPASS GPIO 8, data on LPASS GPIO 9.
- The table is the same in the files for the two other Lenovo subsystem IDs in the package (3806 and 3808) and in Qualcomm's reference file. Lenovo did not change the routing, so on this board the microphones have to be where the reference design has DMIC2 and DMIC3. **Inferred**: a file made for the reference design could also be wrong for this board in a way that happens to work, but then the array would have to sit on the pins of DMIC2 and DMIC3 all the same. The IdeaPad Slim 5x (83HL), whose microphones work on Linux with DMIC0 and DMIC1, is not one of the three: its ACPI tables give subsystem 3801 (**read** from the DSDT published in mich-de/ubuntu-ideapad-slim5x-83hl), so its calibration file comes from another package. Its table would test this reading: DMIC0 and DMIC1 there, against DMIC2 and DMIC3 here, would confirm the numbering.

The codec driver. **Read**, from a disassembly of `qcaucd`:

- It maps the LPASS macros itself and numbers their registers like Qualcomm's downstream Linux driver: TX at 0x0000, RX at 0x1000, WSA at 0x2000, VA at 0x3000, WSA2 at 0x4000.
- To start a digital microphone it clears the reset-all bit in the VA macro's DMIC configuration register, writes the clock divider into the pair's control register (one register for each pair of microphones) and sets its enable bit. Mainline's `lpass-va-macro` does the same. Divider values 4, 6, 8, 16 and 32 are accepted, and 4 (4.8 MHz) is used when the table gives none.
- It writes no pin controller registers. Who muxes the DMIC pins on Windows was not found; the ADSP's device tree, in the firmware package, lists the LPASS pin controller without any pin states.
- Its power description switches two regulators, LDO15_B and LDO1_B (1.8 V), and in one state makes TLMM GPIO 193 a pulled-down input owned by the application processor. That pad is LPASS GPIO 1, the TX SoundWire data line, and the same resource list has a wake interrupt, so this is probably the headset's wake line while the bus is stopped. **Inferred.** The package is shared with Qualcomm's reference design and two other Lenovo models.
- It gets four GPIOs from the ACPI tables, in this order, all with initial value 0: 191 (the WCD938x reset), 204, 205 and 68. The driver package's comments make the fourth the headset's US/Euro switch. On the reference board LPASS GPIO 12 and 13, the pads of 204 and 205, are the shutdown lines of its two pairs of speaker amplifiers. So 205 is probably that board's second shutdown line, left in the tables of a laptop with one pair, and not a microphone line. **Inferred.** The 83HL's tables have 204 and not 205.
- The ACPI tables give the codec no other pin, so nothing in them enables or selects the microphones.

Recorded on Windows. **Measured**, 2026-11-18, with music and then synthetic speech played from the laptop's own speakers, and with the owner speaking:

- In exclusive mode, which bypasses the Windows effects, the array gives two different channels with a steady noise floor. Music from the speakers arrives at about −48 dBFS, and its loudness follows the music (envelope correlation 0.65 with a loopback recording). A voice at the keyboard arrives at about −33 dBFS. The microphones work on this unit.
- In shared mode a voice comes through, at −25 to −35 dBFS, but processed: both channels are identical, and the stream is digital silence between phrases. The raw option gives the same, so it is not raw on this endpoint.
- In shared mode whatever the laptop plays itself is removed: music and synthetic speech both fade to digital silence within a second. That speech goes too points to echo cancellation, not only noise suppression; which component does it was not determined. So a shared-mode recording of the laptop's own sound says nothing about the microphones. Speak into them, or use exclusive mode.
- The microphone mute key is a software mute. In an exclusive-mode recording each press flipped the endpoint's mute flag, and within 50 ms the audio cut to digital silence or came back. Setting the flag from a script did the same to the audio. A script un-mute brought the signal back after a key mute, and a key press un-muted after a script mute, so the key holds no state of its own and nothing stays closed behind it. The signal returns at its noise floor (about −62 dBFS in a quiet room), without the settling that the start of a stream shows, so the microphones stay powered and clocked while muted.

### On Linux

What Linux has. The device tree gives the VA macro one DMIC pair (LPASS GPIO 6 clock and 7 data, DMIC0 and DMIC1), clocked at 2.4 MHz, with the microphones' supply routed from the WCD938x's `MIC BIAS1`. It has no pin state and no route for DMIC2 and DMIC3. Jens Glathe's device trees for the IdeaPad Slim 5x (83HL), the ThinkBook 16 and the ThinkPad T14s have the same pair and bias; owners of the 83HL report working microphones on his kernel. The T14s UCM profile routes DMIC0 and DMIC1 through decimators 0 and 1 to PCM 3, and PipeWire offers it as "Internal microphones".

How pads were read. LPASS pin n is the same pad as TLMM pin 192 + n (see Speakers), and the TLMM's input bit (bit 0 of the register at `0xf100000 + pin * 0x1000 + 4`) shows the pad's level whoever owns it. **Measured:** TLMM 200 followed LPASS GPIO 8 driven high and low. A pad was sampled 30 times, by reading the TLMM register from a throwaway kernel module; a toggling line reads as a mix of 0 and 1. The LPASS pin controller's own input bit is not reliable: for GPIO 6 it reads 0 while the pad toggles, although it reads the SoundWire pins correctly. Read through it (`gpioget --as-is` on the LPASS gpiochip), the clock looked absent, and a day went into explaining a fault that did not exist. A probe has to be checked on the very pin it is used on.

How the tests were run. Nothing in userspace can enable a regulator, vote a clock or force a codec bias, and the regmap debugfs files are read-only. Each was done from a throwaway kernel module, built out of tree against the running kernel the way `modules/kernel-fixes/embedded-controller` builds its driver, loaded for the test and unloaded after:

- a regulator: `regulator_get` on the VA macro's platform device (`6d44000.codec`, supply `vdd-micb`) and `regulator_enable`;
- an ADSP clock: `of_clk_get_from_provider` on the `q6prmcc` node with the clock's ID, then `clk_prepare_enable`;
- a codec bias: `snd_soc_lookup_component` on the `audio-codec` device, then `snd_soc_dapm_force_enable_pin` and `snd_soc_dapm_sync`;
- a register: `ioremap` and `readl`, only at addresses a mainline driver uses.

None of these modules is in the repository.

What happens. **Measured** on 7.3.4:

- PCM 3 opens and runs at 48 kHz stereo. The samples are exact zeros, apart from a few small values in the first 0.2 s.
- The clock is there. The clock pad (LPASS GPIO 6) is constant when idle and toggles during capture.
- The data pad (LPASS GPIO 7) stays at 0 during capture, on every read.
- No other pad carries data. Scanned during capture, only the TX, RX and WSA SoundWire pins and the DMIC clock toggle.
- The other DMIC pairs are silent too. With `dmic2` and `dmic4` switched onto their pins (pinctrl debugfs `pinmux-select`) and selected in the VA macro, each clock pad toggles and each data pad stays at 0. The `dmic3` pair cannot be tried: its clock pin is the amplifiers' shutdown line.
- Windows' configuration is silent too (2026-11-18). LPASS GPIO 8 and 9 switched to `dmic2_clk` and `dmic2_data` (`echo "gpio8 dmic2_clk" > /sys/kernel/debug/pinctrl/6e80000.pinctrl/pinmux-select`: group first, then function), `VA DMIC MUX0` set to `DMIC2` and `VA DMIC MUX1` to `DMIC3`, the rest of the T14s UCM sequence set by hand, and the WCD938x's `MIC BIAS1` forced on (DAPM shows `On (forced)`; the device tree sets every bias to 1.8 V). An 8 s recording from PCM 3, with the owner speaking, was exact zeros in both channels. During it the clock pad (TLMM 200) toggled, 94 of 200 samples high, and the data pad (TLMM 201) read 0 in all 200. The same with `VA MIC BIAS1`, the codec's pull-up mode for VA-macro microphones, in place of `MIC BIAS1`, and again with no bias: zeros, clock toggling, data at 0. The ADSP stayed up and the touchpad kept working.
- A restart from Windows changes nothing (2026-11-18). Windows was running with working microphones and was restarted into Linux without a power-off. Both pairs were then recorded with the owner speaking: DMIC0 and DMIC1 as the UCM profile sets them, and DMIC2 and DMIC3 with `MIC BIAS1` forced on. Both recordings were exact zeros; each pair's clock pad toggled and its data pad stayed at 0. So whatever lets the microphones work on Windows does not survive a restart, or is not held in the embedded controller. The firmware runs its start-up on a restart too, so this does not rule out a gate that the firmware resets.
- The bias reaches the codec (2026-11-18). The WCD938x's registers are written through its TX SoundWire device (`sdw:3:0:0217:010d:00:3` on this boot), and while that device is runtime-suspended its register map is cache-only (`wcd938x_sdw_runtime_suspend`), so a write would stay in the cache. Forcing `MIC BIAS1` keeps the device active, though: it stayed `Attached` and `active` for as long as the bias was forced, and returned to cache-only (reads failing with the cache bypassed) only after release. Read from the chip through regmap debugfs with `cache_bypass`, during a 6 s recording of DMIC2 and DMIC3 with the owner speaking: `ANA_MICB1` (`0x3022`) was `0x50`, enabled at 1.8 V, and `ANA_BIAS` (`0x3001`), the master analogue bias that `wcd938x_io_init` enables at probe, was `0x80`, on. The recording was exact zeros, the DMIC2/3 clock pad toggled, and the data pad stayed at 0. **Measured.** Mainline's bias enable sets only the enable bits and the TX clocks; it never touches `ANA_BIAS`, so a codec reset after probe would leave the bias dead. That is not the case here.
- No supply or pin changes it. Tried during capture, with the data pad read after each: each of the WCD938x's four microphone biases, forced on through DAPM; LDO1_B (the VA macro's `vdd-micb`, which nothing in Linux otherwise enables); LPASS GPIO 13, which is the pad of TLMM GPIO 205, high and low, with LDO1_B on and off.
- Pressing the microphone mute key changes nothing. The key has no LED. The embedded controller's registers (those the ACPI tables name) read the same before and after.
- LPASS GPIO 21 reads 1 although it is an unclaimed input with a pull-down, so something on the board drives it. LPASS GPIO 22 is TLMM GPIO 214, the Bluetooth enable.

Dead ends, so that they are not repeated:

- The VA macro's registers are right. Read from the hardware (regmap's `cache_bypass`), they match what the driver wrote, and they match the writes Windows makes on the Surface Pro 11 to start its microphone array (the register trace in geocausa/SP11X1e-audio).
- Clocking the VA macro from `LPASS_CLK_ID_VA_CORE_MCLK` in place of `LPASS_CLK_ID_TX_CORE_MCLK` (a device tree overlay, one boot) gave no microphones and stopped the speaker amplifiers attaching.
- Do not release LDO1_B. The firmware leaves it on and nothing in Linux holds it, so enabling it and releasing it again switches it off for the first time. The touchpad (I2C HID, interrupt on TLMM GPIO 3, level low) then stops working, with about 12,000 interrupts a second on that line in `/proc/interrupts`, until LDO1_B is enabled again or the machine reboots. A dead touchpad after a regulator test is this, not an input or tablet-mode fault. **Measured**, three times. It is not among the touchpad's supplies in the device tree, so it probably feeds a pull-up or level shifter on the touchpad's lines. **Inferred.**
- Raw register access needs care: a read one slot past the LPASS pin controller's last pin (`0x6e97000`; its pins 0 to 22 are at `0x6e80000 + n * 0x1000`) reset the machine within a second, with no oops. Check every address against the driver's register list and the block's size before touching it, and never probe past the end.
- Do not force the WCD938x's own DMIC widgets on with no capture stream running. On 2026-11-19 a throwaway module forced `MIC BIAS1` and the codec's `DMIC1` to `DMIC4` on through DAPM (`snd_soc_dapm_force_enable_pin`), with the `DMIC0 Switch` to `DMIC3 Switch` port controls set. Within 64 ms the codec's TX SoundWire device (`sdw:3:0:0217:010d:00:3`) began logging "Bus clash detected" and "Reached MAX_RETRY on alert read", about 700 times a second, and kept on until the module released the widgets 27 s later. No capture could start meanwhile: a recording from PCM 2 through the TX macro (`TX DEC0 MUX` = `SWR_MIC`) failed with an I/O error and the rest returned nothing. Afterwards the TX device stayed in `Alert` and the codec's RX device (`sdw:2:0:0217:010d:00:4`) was `UNATTACHED`. The ADSP stayed up and the speakers' bus was not affected. **Measured.** So the codec's DMIC inputs were not tested; why enabling them clashes is not known. A retry needs a fresh boot, and should start the TX capture stream first and enable the DMICs inside it, or route them properly with a device tree overlay.

What is left:

- The bias is on in the codec, so if the array is powered from `MIC BIAS1` as Windows' table says, that supply is not what is missing. Checked on 2026-11-18 (see the bias check under On Linux). What remains open on this side: whether `MIC BIAS1` is wired to the array on this board at all (the table could be the reference design's, see What Windows does), and whether the path works end to end. A headset microphone, which uses the WCD938x and `MIC BIAS2`, tests the codec and its bias without the internal array.
- The clock's rate is probably not the cause. A MEMS digital microphone sleeps when its clock is out of range and then leaves its data line undriven, which reads 0, as every test saw (**inferred**, from how such microphones generally behave; the parts on this board are not known). What Linux programs, **read** on 2026-11-19: the VA macro's master clock is `LPASS_CLK_ID_TX_CORE_MCLK`, which `clk_summary` reports at 19.2 MHz, but `lpass-va-macro` computes its divider from a fixed `VA_MACRO_MCLK_FREQ` of 9.6 MHz and never sets the rate. For the device tree's `qcom,dmic-sample-rate` of 2.4 MHz it picks ÷4, and the pair's control register reads `0x05` during capture (enable, selector 2). If the divider counts from 19.2 MHz, as Windows' table implies (÷8 for 2.4 MHz), the microphones get 4.8 MHz. **Inferred.** Tested on 2026-11-19 with the owner speaking: during one 12 s recording per pair (DMIC0/1, and DMIC2/3 with `MIC BIAS1` forced on), the divider was stepped live through the VA macro's component from ÷4 to ÷8 (`0x09`) after 4 s and to ÷16 (`0x0b`) after 8 s. Every segment was exact zeros. **Measured.** That covers 4.8, 2.4, 1.2 and 0.6 MHz, or half of each, so whichever clock the divider counts from, some step was in the usual MEMS range. The divider was changed under a running clock, not with the pair stopped and restarted. The pad cannot measure the rate: a tight loop of reads of the TLMM register samples at about 1.85 MHz, slower than the clock.
- Ask about the ThinkBook 16 Gen 7 QOY. Jens Glathe describes the 83GH as "a different design" from the 83HL, "closer to the ThinkBook 16 G7 QOY" (linux-arm-msm, 2026-09-06, cover letter of the 83HL series), and the 83GH's mainboard as "the same mainboard type (different subtype)" as the ThinkBook 16 (Ubuntu bug 2098124, comment 6). His ThinkBook 16 device tree wires the microphones exactly as the 83GH's does (DMIC0 and DMIC1, `MIC BIAS1`, 2.4 MHz). Whether ThinkBook 16 microphones work on Linux has not been found; if they do, the 83GH differs from it somewhere the device trees do not show. Neither source says anything else about the 83GH's microphones.
- Windows' power tables give the microphones nothing that Linux lacks. Besides the codec driver's file (LDO15_B, LDO1_B), the only Qualcomm power-resource files in the DriverStore that name an audio device are the calibration manager's, which switches nothing, the Slimbus device's, which switches nothing either, and the ADSP's, which votes only the processor's rails and buses. The DSDT's own power tables name no audio device. The codec driver writes one register outside the audio macros per SoundWire bus, during that bus's setup, and none for the microphones. **Read** (2026-11-18).
- They may be held off by something outside the audio path. Windows' own routing (DMIC2 and DMIC3, `MIC BIAS1`) is silent on Linux with the clock running, so the microphones are not answering at all rather than answering on an unexpected line. Jens Glathe lists the 83GH's internal microphones as not working and writes that "they seem to be EC gated" (linux_ms_dev_kit discussion 37, 2026-09-28), without detail. The controller's Fn layer being inactive under Linux (`docs/fn-keys.md`) is no evidence for it: on 2026-11-18 the Fn layer was inactive on Windows as well (no Fn lock, no backlight toggle, owner's report), in a boot where the microphones recorded speech normally in exclusive mode. **Measured.** The Fn layer depends on a mode that the BIOS switches on in the controller for some boot entries only (`docs/fn-keys.md`); that boot did not have it, so this mode does not gate the microphones. Against it: the ACPI tables write no embedded controller register for audio, and only report the mute key (key event `0x84`, Lenovo utility key `0x3E`, which mainline's `ideapad-laptop` maps to `KEY_MICMUTE`). Across the whole DSDT no name or string refers to microphones, audio, amplifiers or codecs, and the controller is reached through a single I2C connection (`HPS0`, address `0x76`). **Read** (2026-11-18, decompiled with `iasl`; Windows exposes no SSDTs in its registry copy). Nothing found in the Windows codec driver's configuration points to such a gate either, and on Windows the mute key is not one: it is a software mute that leaves the microphones powered (see Recorded on Windows). **Measured.** The BIOS's only write to the controller that depends on the boot entry is that mode. **Read.**
- The embedded controller's firmware shows no microphone gate that the host could open. **Read** on 2026-12-18, in the disassembly of the controller firmware (1.32; `docs/fn-keys.md` has how it was obtained), by listing every write to the controller's GPIO data registers, grouping them by function, and noting which functions also touch the memory behind a host register:
  - About 25 pins are driven. Most belong to the power-on and power-off sequences, which run from a table of pin setters and delays and look at no host register.
  - One pin is the interrupt to the host: it is pulsed low while events are queued, again every 20 passes of the main loop (the pulses measured on GPIO 66).
  - One pin follows the posture register `0x0A`: set from posture 3 up, cleared below. The posture itself comes from three input pins.
  - Two pins are switched by a function that reads the BIOS settings register `0x03` and the posture; they are also part of the power sequences. Two more follow the memory behind registers `0xE0` to `0xE3`, in a function that looks like indicator blinking. What these four pins drive is not known.
  - The microphone-mute key only queues its event, and only in host mode. It drives no pin.
  - The host flags register `0x01` is read in eleven places: bit 0 for the keys, bits 1 and 2 for standby behaviour and for pausing the posture reading. None of those sets a pin.
  - The packet interface (`0x10` to `0x13`) takes five commands, `0xCA` to `0xCE`, which call data routines and no pin setter.
  - So nothing Windows writes to the controller, and nothing a Windows driver could send through the ACPI methods, switches an output that could power or enable the microphones. With register `0x01` reading `0x00` under Linux, as on an awake Windows, the controller is in the same state for both. If the controller gates the microphones at all, it does so from something it senses itself (the posture, the lid, the power state), not from the host. **Inferred.**
  - Limits of this reading: it covers pins written through the GPIO data registers with directly computed addresses. A pin driven as a PWM or other peripheral output, or through a pointer, would not show, and what each pin is wired to cannot be read from the firmware.
- The microphones may hang on the WCD938x's own DMIC inputs, which reach the SoC over the TX SoundWire bus. Tested on 2026-12-18 for the codec's first two pairs, which are silent too (next point); when this was written it was the most likely place left. Every SoC DMIC pair has been silent with clock and bias on, and the only SoC pads that toggle during capture are the SoundWire lines. Windows' table is the codec driver's: it names the headset as analogue input 2 with bias 2, which are WCD938x terms, and "DMIC2 and DMIC3 with `MIC BIAS1`" fits the codec's own second DMIC pair just as well. On the codec that pair shares its pins with analogue input 3 (`wcd938x_codec_enable_dmic` switches `AMIC3` to DMIC), and its data travels in the codec's SoundWire port 3, channels 3 and 4 (`wcd938x_sdw_tx_ch_info`), which this board maps to the bus master's port 3 (`qcom,tx-port-mapping = <2 2 3 4>`). **Inferred.** That the DSP reads it through the VA interface would then mean the VA macro's `SWR_MIC` input, not its DMIC pins. The first attempt to test it broke the TX bus (see Dead ends); it has to be repeated from a fresh boot, with the codec's DMICs enabled inside a running capture or routed by an overlay.
- The codec's first two DMIC pairs are silent. **Measured** on 2026-12-18 under 7.3.4, with a test overlay (not in the repository) that gave the sound node a `Microphone` widget as the source the codec's DMIC widgets need, the routes from it to the codec's `DMIC1` to `DMIC4` widgets (its inputs DMIC0 to DMIC3) with `MIC BIAS3` on the first pair and `MIC BIAS1` on the second, as Windows' table has them, and the routes from the codec's outputs to the TX macro's `TX SWR_INPUT4` to `7`. Recorded from PCM 2 with `TX DEC0 MUX` and `TX DEC1 MUX` on `SWR_MIC`:
  - The second pair (`DMIC2 Switch` and `DMIC3 Switch` for the SoundWire port, `DMIC3_MIXER` and `DMIC4_MIXER`, `SWR_MIC6` and `SWR_MIC7`): exact zeros after a start-up transient of under a second. During the recording DAPM showed the whole path on: `Internal Mic`, `DMIC3`, `DMIC4`, `MIC BIAS1`, the codec's outputs and the TX macro's inputs and muxes. No bus clash.
  - The first pair alone (`SWR_MIC4` and `SWR_MIC5`, `MIC BIAS3`): the same, zeros and no clash.
  - With all four inputs enabled, each of the TX macro's twelve SoundWire inputs was recorded in turn. All were zeros except `SWR_MIC6`, which carried loud noise (peaks near −19 dBFS, far above a microphone's floor) while the bus logged clashes. The noise appeared only in runs with clashes, so it is taken to be an artefact of them. **Inferred.**
  - The clash needs three or more of the codec's DMIC channels on its SoundWire port at once: ports 0, 1 and 2 together clashed, any one pair did not. That is also what the earlier forced test did (see Dead ends). Port 3 alone failed with an I/O error.
  - Control: the codec's analogue input 2, with nothing in the jack, recorded through the same PCM gave a noise of one or two counts, not exact zeros. So this path does deliver the codec's samples.
  - Not covered: the codec's third and fourth pairs (DMIC4 to DMIC7), which the overlay did not route, and whether the codec really puts a clock on its DMIC pins, which cannot be probed from the SoC. Mainline's VA macro declares SoundWire microphone inputs and has no routes for them, which is why the TX macro was used.
- The routing for a fix, if one is found: Windows uses DMIC2 and DMIC3, so the device tree would need `pinctrl-0 = <&dmic01_default>, <&dmic23_default>` on the VA macro and the routes `"VA DMIC2", "MIC BIAS1"` and `"VA DMIC3", "MIC BIAS1"` in the sound node, and the UCM profile `VA DMIC MUX0` = `DMIC2` and `VA DMIC MUX1` = `DMIC3`. Untested, since no pair answers yet.

## How it was tested

On a system without the topology, and still on alsa-ucm-conf 1.2.16:

1. Set `/sys/module/firmware_class/parameters/path` to a directory holding the T14s topology under the 83GH's name. Write `sound` to `/sys/bus/platform/drivers/snd-x1e80100/bind`, then restore the path. The card probed with all four PCMs and the DP0, DP1, DP2 and headset jacks. The ADSP stayed up.
2. Set `ALSA_CONFIG_UCM2` to the 1.2.16.1 tree in the systemd user environment and restart PipeWire and WirePlumber. "HDMI playback" and "Speaker playback" sinks appeared.
3. Play a 440 Hz tone on the HDMI sink. PCM 0 ran at 48 kHz, 16 bits, stereo, with `DISPLAY_PORT_RX_2 Audio Mixer MultiMedia1` on, and the monitor played it.

Binding the card loads the audio graph into the ADSP. Under the rules in `CLAUDE.md`, that counts as able to crash the ADSP and reset the machine, although here it did not.

## Next test, on Windows: which pads the microphones use

Not done yet. Everything Linux can reach has been tried, so the missing fact is which pads carry a microphone clock and data while Windows records. That can be read on Windows with the local kernel debugger, which reads physical memory.

Setup:

- `bcdedit /debug on` from an elevated prompt, restart, then WinDbg as administrator in local kernel mode. Secure Boot is off on this machine and the Windows partition is not encrypted. Turn it off again afterwards (`bcdedit /debug off`).
- Start Windows from the BIOS boot menu and note it, so that the controller's host mode is known (`docs/fn-keys.md`).
- Record in exclusive mode, as in Recorded on Windows, and speak. Read everything once at idle and once during the recording.

What to read. Only these addresses; all were read under Linux without trouble:

- **The audio pads, TLMM pins 192 to 214.** For pin n, the configuration word at `0xf100000 + n * 0x1000` and the level at `+ 4`, bit 0. Read each level 30 or more times: a toggling pad gives a mix of 0 and 1. The pins: 198 and 199 are the first SoC DMIC pair's clock and data, 200 and 201 the second's, 209 and 210 the fourth's; 204 and 205 are the third pair's pads by the SoC's pin functions, but 204 is the amplifiers' shutdown line on this board and 205 the pad the Windows codec driver also gets; 213 the pad that reads high under Linux with nothing driving it from the SoC.
- **Nothing else at first.** In particular not the LPASS pin controller at `0x6e80000` and not the audio macros: their registers are only safe to read while their clocks run, and a read one slot past the LPASS pin controller reset the machine under Linux. If the pads leave a question that only a macro register answers, read that one register during a recording, at an address mainline's driver uses, and never at idle.

What the result means:

- A DMIC clock pad that toggles and a data pad next to it that toggles: that pair is the array. Compare with the pair Linux tried in the same way; if it is the same pair, the microphones are powered on Windows and not on Linux, and the difference is a supply.
- No DMIC pad toggles during the recording: the array is not on the SoC's DMIC pins, and the codec is the place left, on its third or fourth pair or with something the Linux test lacked.
- A pad that changes level between idle and recording and is not a clock or data line is a candidate enable.

Two checks without tools, while there: record with the screen folded back into tablet posture, since the embedded controller drives one pin from the posture; and note the camera's privacy shutter. Under Linux the shutter was open and the camera worked during the microphone tests, so the shutter is not what silences them there.

## Open points

1. If the speakers are ever silent after boot with a matching UCM profile, check the amplifiers' status. If they are `UNATTACHED`, turn on SoundWire debug messages (`file drivers/soundwire/* +p` in `/proc/dynamic_debug/control`, or `dyndbg` on the kernel command line to cover probe).
2. Test headphones, the headset microphone and DisplayPort over USB-C (DP0 and DP1).
3. Microphones (see What is left): the ACPI firmware writes nothing to the embedded controller at boot, and nothing audio-related at any time (`docs/fn-keys.md`, What the tables write to the controller), and the BIOS's one write for Windows is not a microphone gate, so there is no such write to repeat under Linux; ask in discussion 37 what "EC gated" rests on, and whether 83HL microphones work on mainline; the embedded controller's firmware has no host-controlled microphone enable (see What is left). The WCD938x's first two DMIC pairs were tested through such an overlay and are silent; its other two pairs are not tested.
4. Loudness (see Loudness compared with Windows): play the same test signal at 100% on both systems, over HDMI and on the speakers, and measure it with a phone sound meter in a fixed spot. The internal microphones cannot do it, since they do not work under Linux.
