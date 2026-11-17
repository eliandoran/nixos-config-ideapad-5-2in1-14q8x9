# Tablet mode from the hinge sensor on the ADSP's sensor core (docs/sensors.md).
#
# Without a tablet-mode switch GNOME never rotates the screen and never offers
# the on-screen keyboard on this machine: mutter only does so in "touch mode",
# which needs either a tablet-mode switch that is on or no pointer at all, and
# the touchpad is always there (read from mutter's source). The 83GH has no
# switch Linux sees: the ACPI slate indicator (GPIO 95) does not move under
# Linux, and the embedded controller's posture register stays at "laptop".
#
# The DSP's hinge sensor does report the posture, once it gets its own request
# (message 512, with the display and keyboard as rigid bodies). The daemon
# makes that request, filters the readings and presents SW_TABLET_MODE on a
# uinput switch: on in tablet, stand and tent, off in laptop and flat. Measured
# on the 83GH; the readings' quirks are handled and tested in pkgs/posture.
#
# libinput ignores the keyboard while the switch is on, but only for a keyboard
# it knows to be built in, and only a quirk tells it so. Its ITE quirk covers
# ITE keyboards on USB; this one (048D:8987) is on I2C, so without the quirk
# below the keyboard kept typing in tablet mode (measured). The quirk was
# checked with `libinput quirks list`: it matches the keyboard and nothing
# else. The touchpad needs none: libinput pairs any touchpad not tagged
# external (read from libinput 1.31's source).
#
# It needs the sensor core configured, so it runs with the sensor file server
# (modules/sensors.nix) and refuses to start after an ADSP crash in the same
# boot, like the file server: talking to the ADSP can crash it.
{
  config,
  lib,
  pkgs,
  ...
}:

let
  cfg = config.hardware.ideapad-83gh;

  posture = pkgs.callPackage ../pkgs/posture/package.nix { };

  guard = pkgs.writeShellApplication {
    name = "ideapad-83gh-posture-guard";
    runtimeInputs = [
      pkgs.gnugrep
      config.systemd.package
    ];
    text = ''
      if journalctl -k -b -q --no-pager | grep -q 'crash detected in adsp'; then
        echo "not starting: the ADSP crashed in this boot; reboot to try again" >&2
        exit 3
      fi
    '';
  };
in
{
  options.hardware.ideapad-83gh.tabletMode.enable = lib.mkOption {
    type = lib.types.bool;
    default = cfg.sensors.enable;
    defaultText = lib.literalExpression "config.hardware.ideapad-83gh.sensors.enable";
    description = ''
      A tablet-mode switch (SW_TABLET_MODE) driven by the hinge sensor: on in
      tablet, stand and tent, off in laptop and flat. GNOME needs it for
      automatic rotation and the on-screen keyboard. Needs
      hardware.ideapad-83gh.sensors.
    '';
  };

  config = lib.mkIf cfg.tabletMode.enable {
    assertions = [
      {
        assertion = cfg.sensors.enable;
        message = "hardware.ideapad-83gh.tabletMode needs hardware.ideapad-83gh.sensors.enable.";
      }
    ];

    hardware.uinput.enable = true;

    environment.etc."libinput/local-overrides.quirks".text = ''
      [Lenovo IdeaPad 5 2-in-1 14Q8X9 (83GH) keyboard]
      MatchUdevType=keyboard
      MatchBus=i2c
      MatchVendor=0x048D
      MatchProduct=0x8987
      MatchDMIModalias=dmi:*svnLENOVO:*pn83GH:*
      AttrKeyboardIntegration=internal
    '';

    systemd.services.ideapad-83gh-posture = {
      description = "Tablet mode from the hinge sensor";
      # Started and stopped with the file server; the sensor core only offers
      # the hinge sensor once that has served its configuration.
      wantedBy = [ "ideapad-83gh-sensors.service" ];
      bindsTo = [ "ideapad-83gh-sensors.service" ];
      after = [ "ideapad-83gh-sensors.service" ];
      unitConfig = {
        StartLimitIntervalSec = 600;
        StartLimitBurst = 5;
      };
      serviceConfig = {
        ExecCondition = "+${lib.getExe guard}";
        ExecStart = lib.getExe posture;
        Restart = "on-failure";
        RestartSec = 10;
        DynamicUser = true;
        SupplementaryGroups = [ "uinput" ];
        DevicePolicy = "closed";
        DeviceAllow = [ "/dev/uinput rw" ];
        RestrictAddressFamilies = [
          "AF_QIPCRTR"
          "AF_UNIX"
        ];
        ProtectSystem = "strict";
        ProtectHome = true;
        PrivateTmp = true;
        NoNewPrivileges = true;
        ProtectKernelTunables = true;
        ProtectControlGroups = true;
        RestrictNamespaces = true;
        LockPersonality = true;
        MemoryDenyWriteExecute = true;
        SystemCallArchitectures = "native";
      };
    };
  };
}
