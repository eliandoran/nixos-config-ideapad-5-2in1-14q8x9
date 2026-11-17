# The accelerometers, through the ADSP's sensor core (docs/sensors.md).
#
# The two IMUs (one in the display, one in the keyboard half) are wired to the
# ADSP, not to a bus Linux sees. The sensor core on the DSP reads its
# configuration and its registry, which holds this unit's factory calibration,
# through a file server on the Linux side, and only then publishes sensors.
# Clients (iio-sensor-proxy, ssccli) talk to it over QRTR and need nothing from
# here.
#
# Three things decide whether it works, all measured on the 83GH:
#
# - The file server must accept writes to the registry. The DSP writes to it at
#   every attach, and nixpkgs' hexagonrpcd (0.5.0, read-only) makes the sensor
#   process assert, which takes the whole ADSP down and, on this kernel, freezes
#   the machine. FadyAckad's fork adds writes confined to the registry.
# - The files come from the owner's Windows install (`nix run .#extract-sensors`)
#   and live in /var/lib, not the Nix store: the registry is written to, and the
#   DSP compares the configuration files' modification times with stamps in the
#   registry, discarding the registry when they differ. The store sets every
#   time to 1.
# - The DSP reads all this once per ADSP boot, and /dev/fastrpc-adsp only
#   appears once the ADSP is up, so the server is started from udev.
#
# Off by default: it needs the files above, and anything that talks to the ADSP
# can crash it.
{
  config,
  lib,
  pkgs,
  ...
}:

let
  cfg = config.hardware.ideapad-83gh.sensors;

  # Served to the DSP; written by tools/extract-sensors.sh. Layout in
  # docs/sensors.md.
  stateDir = "/var/lib/ideapad-83gh/sensors";

  # FadyAckad/hexagonrpc, branch sp11-sensors: upstream 598b591 plus registry
  # writes, the registry's parent directory served, and unsupported requests
  # answered instead of exiting. Not merged upstream (linux-msm/hexagonrpc
  # pull request 21, issue 29). Tested at this commit.
  hexagonrpc = pkgs.hexagonrpc.overrideAttrs (old: {
    version = "0.5.0-unstable-sp11-sensors-40e5041";
    src = pkgs.fetchFromGitHub {
      owner = "FadyAckad";
      repo = "hexagonrpc";
      rev = "40e50412812adce9dddc2be9a4510ebce05eef89";
      hash = "sha256-+VbVvPfKLgNrg3tliUFWG32Y/HPdNpD6XkaCHsU+DiY=";
    };
  });

  # Decides, as root, whether the file server may attach. An ADSP crash costs
  # the session on this kernel (the restart oopses), and udev would start the
  # server again after every ADSP restart, so once one crash is in this boot's
  # log nothing attaches until a reboot. Runs as ExecCondition: a non-zero exit
  # skips the unit without failing it, so Restart= does not loop on it.
  guard = pkgs.writeShellApplication {
    name = "ideapad-83gh-sensors-guard";
    runtimeInputs = [
      pkgs.coreutils
      pkgs.gnugrep
      config.systemd.package
    ];
    text = ''
      if journalctl -k -b -q --no-pager | grep -q 'crash detected in adsp'; then
        echo "not attaching: the ADSP crashed in this boot; reboot to try again" >&2
        exit 3
      fi

      mkdir -p /run/ideapad-83gh-sensors
      count=/run/ideapad-83gh-sensors/attaches
      n=$(($(cat "$count" 2>/dev/null || echo 0) + 1))
      echo "$n" >"$count"
      if [ "$n" -gt 12 ]; then
        echo "not attaching: $n attaches in this boot; reboot to try again" >&2
        exit 3
      fi

      # If the DSP crashes anyway, keep the kernel from restarting it: the
      # restart is what oopsed. The ADSP then stays down (no battery status or
      # audio) until a reboot. Untested: no crash has happened with it set.
      for rp in /sys/class/remoteproc/remoteproc*; do
        [ "$(cat "$rp/name")" = adsp ] || continue
        echo disabled >"$rp/recovery"
        if [ "$(cat "$rp/recovery")" != disabled ]; then
          echo "not attaching: could not disable ADSP recovery" >&2
          exit 3
        fi
        exit 0
      done
      echo "not attaching: no ADSP remoteproc" >&2
      exit 3
    '';
  };
in
{
  options.hardware.ideapad-83gh.sensors.enable = lib.mkEnableOption ''
    the accelerometers, through the ADSP's sensor core, and screen rotation
    from the display's accelerometer in iio-sensor-proxy.

    Needs the sensor configuration and registry from this laptop's Windows
    install in ${stateDir}, written by `nix run .#extract-sensors`; without
    them the file server does not start. Anything that talks to the ADSP can
    crash it, which on this kernel freezes the machine; see docs/sensors.md
  '';

  config = lib.mkIf cfg.enable {
    users.groups.fastrpc = { };
    users.users.hexagonrpcd = {
      isSystemUser = true;
      group = "fastrpc";
    };

    services.udev.extraRules = ''
      # The ADSP's FastRPC node appears once the ADSP has booted: start the
      # file server then. ssc-accel: iio-sensor-proxy's own rule enables only
      # light and compass on this node. The mount matrix maps the sensor core's
      # frame (x right, y up, z out of the screen) to what iio-sensor-proxy
      # expects (y negative when upright).
      ACTION=="remove", GOTO="ideapad_83gh_sensors_end"
      SUBSYSTEM=="misc", KERNEL=="fastrpc-adsp", GROUP="fastrpc", MODE="0660", TAG+="systemd", ENV{SYSTEMD_WANTS}+="ideapad-83gh-sensors.service", ENV{IIO_SENSOR_PROXY_TYPE}+="ssc-accel", ENV{ACCEL_MOUNT_MATRIX}="-1,0,0;0,-1,0;0,0,1"
      LABEL="ideapad_83gh_sensors_end"
    '';

    systemd.services.ideapad-83gh-sensors = {
      description = "File server for the ADSP sensor core (hexagonrpcd)";
      unitConfig = {
        ConditionPathIsDirectory = "${stateDir}/sensors/persist/registry";
        StartLimitIntervalSec = 300;
        StartLimitBurst = 4;
      };
      serviceConfig = {
        ExecCondition = "+${lib.getExe guard}";
        ExecStart = "${hexagonrpc}/bin/hexagonrpcd -f /dev/fastrpc-adsp -d adsp -s -R ${stateDir}";
        Restart = "on-failure";
        RestartSec = 5;
        User = "hexagonrpcd";
        Group = "fastrpc";
        # Owns the tree, so that the DSP can write its registry.
        StateDirectory = "ideapad-83gh/sensors";
        ProtectSystem = "strict";
        ProtectHome = true;
        PrivateTmp = true;
        NoNewPrivileges = true;
      };
    };

    hardware.sensor.iio.enable = lib.mkDefault true;
  };
}
