# The internal microphones: a two-microphone array in the lid.
#
# The 83GH device tree wires them like the ThinkPad T14s: on the SoC's first
# DMIC pair (LPASS GPIO 6 and 7), powered from the WCD938x's MIC BIAS1. On this
# board that records silence. The array is on the second pair, with its clock
# on LPASS GPIO 8 and its data on LPASS GPIO 9 (measured on the pads under
# Windows), and it is powered from the codec's MIC BIAS3 (measured under Linux:
# the data line answers when that bias is switched on and stops when it is
# switched off, whatever MIC BIAS1 does). docs/audio.md has the measurements.
#
# Two parts:
#
# - A device tree overlay. It gives the VA macro the second pair's pins in
#   place of the first's, at the 4 mA Windows uses and the test ran with, and
#   routes DMIC2 and DMIC3 to MIC BIAS3 so that the bias comes on with a
#   recording. An overlay replaces a property as a whole, so audio-routing
#   repeats the device tree's other routes; the routes of the unused first
#   pair are left out.
# - The sound profile. alsa-ucm-conf sends this machine to its ThinkPad T14s
#   profile (modules/audio.nix), whose internal microphone selects DMIC0 and
#   DMIC1. A small edit makes it select DMIC2 and DMIC3 on a card whose long
#   name has "-83GH-" in it, and leaves it as it is for every other machine.
#   The edit is a substitution that does nothing if the profile's text has
#   changed, so a newer alsa-ucm-conf still builds; the microphones are then
#   silent until this file follows. modules/audio.nix builds the edited
#   profile and points PipeWire at it.
#
# Upstream status: not sent. The device tree part belongs in the 83GH device
# tree (jglathe/linux_ms_dev_kit, and mainline once the 83GH is there), the
# profile part in alsa-ucm-conf, as a profile of the 83GH's own.
{ pkgs, ... }:

let
  # What replaces the T14s profile's two enable sequences for the internal
  # microphone: DMIC2 and DMIC3 on the 83GH, the original two for the rest.
  ucmMicrophone = pkgs.writeText "ideapad-83gh-ucm-microphone.conf" ''
    	If.ideapad83gh {
    		Condition {
    			Type String
    			Haystack "''${CardLongName}"
    			Needle "-83GH-"
    		}
    		True.EnableSequence [
    			cset "name='VA DEC0 MUX' VA_DMIC"
    			cset "name='VA DMIC MUX0' DMIC2"
    			cset "name='VA_AIF1_CAP Mixer DEC0' 1"
    			cset "name='VA_DEC0 Volume' 100"
    			cset "name='VA DEC1 MUX' VA_DMIC"
    			cset "name='VA DMIC MUX1' DMIC3"
    			cset "name='VA_AIF1_CAP Mixer DEC1' 1"
    			cset "name='VA_DEC1 Volume' 100"
    		]
    		False {
    			Include.vadm0e.File "/codecs/qcom-lpass/va-macro/DMIC0EnableSeq.conf"
    			Include.vadm1e.File "/codecs/qcom-lpass/va-macro/DMIC1EnableSeq.conf"
    		}
    	}
  '';
in
{
  hardware.ideapad-83gh.audio.ucmEdits = ''
    BLOCK=${ucmMicrophone} perl -0pi -e '
      BEGIN { local $/; open F, "<", $ENV{BLOCK} or die; $block = <F> }
      s{\tInclude\.vadm0e\.File "[^"\n]*DMIC0EnableSeq\.conf"\n(.*?)\tInclude\.vadm1e\.File "[^"\n]*DMIC1EnableSeq\.conf"\n}{$block$1}s
    ' ucm2/Qualcomm/x1e80100/T14s-HiFi.conf
  '';

  hardware.deviceTree.overlays = [
    {
      name = "ideapad-83gh-microphones";
      dtsText = ''
        /dts-v1/;
        /plugin/;

        / {
          compatible = "lenovo,ideapad-5-2in1";
        };

        &dmic23_default {
          clk-pins {
            drive-strength = <4>;
          };

          data-pins {
            drive-strength = <4>;
          };
        };

        &lpass_vamacro {
          pinctrl-0 = <&dmic23_default>;
        };

        &{/sound} {
          audio-routing = "SpkrLeft IN", "WSA WSA_SPK1 OUT",
                          "SpkrRight IN", "WSA WSA_SPK2 OUT",
                          "IN1_HPHL", "HPHL_OUT",
                          "IN2_HPHR", "HPHR_OUT",
                          "AMIC2", "MIC BIAS2",
                          "VA DMIC2", "MIC BIAS3",
                          "VA DMIC3", "MIC BIAS3",
                          "TX SWR_INPUT1", "ADC2_OUTPUT";
        };
      '';
    }
  ];
}
