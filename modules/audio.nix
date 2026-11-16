# The audio topology: the graph of DSP modules that the ADSP runs between the
# sound card's PCM devices and its outputs (speakers, headphones, DisplayPort
# and HDMI).
#
# Without it the sound card does not probe and there is no audio at all, HDMI
# included. The kernel asks for qcom/x1e80100/X1E80100-LENOVO-Ideapad-5-tplg.bin
# ("x1e80100" is the card driver's name, the rest is the `model` of the device
# tree's sound node), logs "tplg firmware loading ... failed -2", and gives up
# on the card (measured on 7.3.4). linux-firmware ships no topology under that
# name.
#
# The ThinkPad T14s topology fits. It drives exactly the backends that the 83GH
# device tree links: two-channel WSA speakers, WCD headphones, VA and WCD
# capture, and DisplayPort 0, 1 and 2 (read: audioreach-topology's
# X1E80100-LENOVO-Thinkpad-T14s.m4 against the live device tree). HDMI is
# DisplayPort 2, through the PS185HDM bridge. alsa-ucm-conf already sends this
# machine to its T14s profile: its DMI regex matches "Ideapad.*5", ignoring case
# (read, alsa-ucm-conf 1.2.16.1). Tokor0/x1p42100-nixos does the same for the
# IdeaPad Slim 5x (83HL), whose device tree uses the same card name.
#
# The topology is Linaro's open-source build (BSD-3-Clause), taken from the
# linux-firmware package, so this module is always on. It is not needed in the
# initrd: the card probes after switch-root.
{ pkgs, ... }:

let
  dir = "lib/firmware/qcom/x1e80100";

  topology = pkgs.runCommand "ideapad-83gh-audio-topology" { } ''
    install -Dm444 \
      ${pkgs.linux-firmware}/${dir}/X1E80100-LENOVO-Thinkpad-T14s-tplg.bin \
      $out/${dir}/X1E80100-LENOVO-Ideapad-5-tplg.bin
  '';
in
{
  hardware.firmware = [ topology ];
}
