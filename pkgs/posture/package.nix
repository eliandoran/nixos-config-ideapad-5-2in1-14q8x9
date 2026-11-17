# The tablet-mode daemon: reads the hinge sensor on the ADSP's sensor core and
# publishes SW_TABLET_MODE through uinput (docs/sensors.md). Its unit tests run
# in the check phase, so `nix flake check` runs them too.
{
  lib,
  stdenv,
  meson,
  ninja,
  pkg-config,
  glib,
  libqmi,
  libqrtr-glib,
}:

stdenv.mkDerivation {
  pname = "ideapad-83gh-posture";
  version = "0.1";

  src = ./.;

  nativeBuildInputs = [
    meson
    ninja
    pkg-config
  ];
  buildInputs = [
    glib
    libqmi
    libqrtr-glib
  ];

  doCheck = true;

  meta = {
    description = "Tablet mode from the hinge sensor of the IdeaPad 5 2-in-1 (83GH)";
    license = lib.licenses.gpl3Plus;
    platforms = [ "aarch64-linux" ];
    mainProgram = "ideapad-83gh-posture";
  };
}
