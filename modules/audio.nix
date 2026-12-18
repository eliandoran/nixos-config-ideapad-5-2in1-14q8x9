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
#
# The UCM profile must use the streams this topology has. alsa-ucm-conf 1.2.16
# moved the T14s DisplayPort outputs to MultiMedia5 to 7, which this topology
# lacks. Its HiFi verb then fails, and the card has no outputs at all
# (measured; 1.2.16.1 reverts the change, alsa-ucm-conf commit 7e08d4e6b0).
# alsa-lib finds its UCM files through a path fixed when it is built, so
# replacing the package would rebuild alsa-lib and all that uses it. Instead,
# only when the system's nixpkgs has 1.2.16, this module builds 1.2.16.1 with
# the same recipe and points PipeWire and WirePlumber at it through
# ALSA_CONFIG_UCM2, which alsa-lib reads first. Any other version is left alone,
# so a newer alsa-ucm-conf is never shadowed. Measured: with the variable set,
# the speaker and HDMI sinks appear and HDMI plays.
#
# The same mechanism carries this flake's own edits to the profile
# (hardware.ideapad-83gh.audio.ucmEdits, set by modules/microphones.nix): when
# there are any, the profile is built with them, whatever its version, and
# PipeWire and WirePlumber are pointed at it.
{
  config,
  lib,
  pkgs,
  ...
}:

let
  dir = "lib/firmware/qcom/x1e80100";

  topology = pkgs.runCommand "ideapad-83gh-audio-topology" { } ''
    install -Dm444 \
      ${pkgs.linux-firmware}/${dir}/X1E80100-LENOVO-Thinkpad-T14s-tplg.bin \
      $out/${dir}/X1E80100-LENOVO-Ideapad-5-tplg.bin
  '';

  cfg = config.hardware.ideapad-83gh.audio;

  oldUcm = pkgs.alsa-ucm-conf.version == "1.2.16";
  replaceUcm = oldUcm || cfg.ucmEdits != "";

  # nixpkgs' own recipe, with the upstream 1.2.16.1 release in place of
  # 1.2.16 and with this flake's edits to the profile.
  ucm = pkgs.alsa-ucm-conf.overrideAttrs (
    old:
    lib.optionalAttrs oldUcm {
      version = "1.2.16.1";
      src = pkgs.fetchurl {
        url = "mirror://alsa/lib/alsa-ucm-conf-1.2.16.1.tar.bz2";
        hash = "sha256-zz0cB+CJqDxOziwg8F3WqKq3/NEIdow4gROGiAV1SSs=";
      };
    }
    // {
      nativeBuildInputs = (old.nativeBuildInputs or [ ]) ++ [ pkgs.perl ];
      postPatch = (old.postPatch or "") + cfg.ucmEdits;
    }
  );
  ucmEnvironment.ALSA_CONFIG_UCM2 = "${ucm}/share/alsa/ucm2";
in
{
  options.hardware.ideapad-83gh.audio.ucmEdits = lib.mkOption {
    type = lib.types.lines;
    default = "";
    internal = true;
    description = ''
      Shell commands that edit the alsa-ucm-conf sources, run in their top
      directory before they are installed. For this flake's own modules:
      a machine-specific change to the sound profile goes here, and this
      module builds the edited profile and points PipeWire at it.
    '';
  };

  config = {
    hardware.firmware = [ topology ];

    systemd.user.services = lib.mkIf (replaceUcm && config.services.pipewire.enable) {
      pipewire.environment = ucmEnvironment;
      wireplumber.environment = lib.mkIf config.services.pipewire.wireplumber.enable ucmEnvironment;
    };

    warnings =
      lib.optional (oldUcm && !config.services.pipewire.enable) ''
        alsa-ucm-conf 1.2.16 does not match the audio topology that
        hardware.ideapad-83gh installs: its ThinkPad T14s profile expects
        DisplayPort streams (MultiMedia5 to 7) that the topology lacks, so the
        HiFi use case fails and the sound card has no outputs, speakers
        included. With PipeWire this module substitutes 1.2.16.1; without it,
        use a nixpkgs with alsa-ucm-conf 1.2.16.1 or newer. See docs/audio.md.
      ''
      ++ lib.optional (cfg.ucmEdits != "" && !config.services.pipewire.enable) ''
        hardware.ideapad-83gh edits the sound profile (alsa-ucm-conf) for this
        machine, for the internal microphones, and hands the edited profile
        to PipeWire. Without PipeWire the stock profile is used and the
        internal microphones record silence. See docs/audio.md.
      '';
  };
}
