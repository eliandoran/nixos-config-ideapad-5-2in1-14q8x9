# The embedded controller driver, built out of tree against the system's kernel.
# Called through the kernel package set's callPackage, so it always matches
# config.boot.kernelPackages, patched or not.
{
  lib,
  stdenv,
  kernel,
  kernelModuleMakeFlags,
}:

stdenv.mkDerivation {
  pname = "ideapad-83gh-ec";
  version = "0.1";

  src = ./driver;

  nativeBuildInputs = kernel.moduleBuildDependencies;

  makeFlags = kernelModuleMakeFlags ++ [
    "-C"
    "${kernel.dev}/lib/modules/${kernel.modDirVersion}/build"
    "M=$(PWD)"
  ];
  buildFlags = [ "modules" ];
  installFlags = [ "INSTALL_MOD_PATH=${placeholder "out"}" ];
  installTargets = [ "modules_install" ];

  meta = {
    description = "Fan speed, temperatures, keyboard backlight, host mode and event keys of the IdeaPad 5 2-in-1 (83GH) embedded controller";
    license = lib.licenses.gpl2Only;
    platforms = [ "aarch64-linux" ];
  };
}
