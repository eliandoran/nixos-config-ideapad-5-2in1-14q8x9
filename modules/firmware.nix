# Lenovo-signed firmware for the ADSP, CDSP and GPU.
#
# The DSPs only run images signed for this model (the SoC checks them against
# keys fused in at the factory), and Lenovo has not submitted the 83GH's to
# linux-firmware, so they cannot be shipped or fetched here. Each owner takes
# them from their own Windows install, with `nix run .#extract-firmware` (see
# docs/firmware.md), and points this option at the result.
#
# Without them the ADSP stays off, and with it everything it serves: battery
# and charger status, audio, and USB-C DisplayPort. The GPU stays without
# acceleration because its zap shader is missing. The system still boots.
#
# Nothing goes into the initrd: on the 83GH the DSPs and the GPU request their
# firmware after switch-root (measured: switch-root at 3.5 s, first request at
# 5.6 s).
{
  config,
  lib,
  pkgs,
  ...
}:

let
  cfg = config.hardware.ideapad-83gh;

  # Where the 83GH device tree (jglathe/linux_ms_dev_kit) asks for its files.
  # The names are Windows' own, which the device tree keeps.
  firmwareDir = "qcom/x1p42100/LENOVO/83GH";

  # Named by the device tree. The video firmware is unused while qcom_iris is
  # blacklisted (platform.nix), but the device tree names it, so it is kept.
  required = [
    "qcadsp8380.mbn" # ADSP image
    "adsp_dtbs.elf" # ADSP device tree
    "qccdsp8380.mbn" # CDSP image
    "cdsp_dtbs.elf" # CDSP device tree
    "qcdxkmsucpurwa.mbn" # GPU zap shader
    "qcvss8380_pa.mbn" # video codec
  ];

  # Protection-domain maps for a userspace pd-mapper. The stock kernel runs
  # the in-kernel one, which does not read them, so they are installed when
  # present and not required. Not needing them is inferred (from the Surface
  # Pro 11 project, which dropped them); booting without them is untested.
  optional = [
    "adspr.jsn"
    "adsps.jsn"
    "adspua.jsn"
    "battmgr.jsn"
    "cdspr.jsn"
  ];

  package = pkgs.runCommand "ideapad-83gh-firmware" { } ''
    src=${cfg.firmware}
    dst=$out/lib/firmware/${firmwareDir}
    mkdir -p $dst

    missing=
    for f in ${lib.escapeShellArgs required}; do
      if [ -f "$src/$f" ]; then cp "$src/$f" $dst/; else missing="$missing $f"; fi
    done
    if [ -n "$missing" ]; then
      echo "hardware.ideapad-83gh.firmware ($src) lacks:$missing" >&2
      echo "Extract the files again with 'nix run .#extract-firmware'; see docs/firmware.md." >&2
      exit 1
    fi

    for f in ${lib.escapeShellArgs optional}; do
      if [ -f "$src/$f" ]; then cp "$src/$f" $dst/; fi
    done
  '';
in
{
  options.hardware.ideapad-83gh.firmware = lib.mkOption {
    type = lib.types.nullOr lib.types.path;
    default = null;
    example = lib.literalExpression "./firmware";
    description = ''
      Directory holding the Lenovo DSP and GPU firmware taken from this
      laptop's Windows install by `nix run .#extract-firmware`: the files
      side by side, under the names Windows gives them.

      The files end up in the Nix store and the system closure. Do not commit
      them to a public repository, and do not push the closure to a public
      binary cache.
    '';
  };

  config = lib.mkMerge [
    (lib.mkIf (cfg.firmware != null) {
      hardware.firmware = [ package ];
    })
    (lib.mkIf (cfg.firmware == null) {
      warnings = [
        ''
          hardware.ideapad-83gh.firmware is not set, so the ADSP, CDSP and GPU
          firmware is missing: no battery or charger status, no audio, no
          USB-C DisplayPort and no GPU acceleration. See docs/firmware.md.
        ''
      ];
    })
  ];
}
