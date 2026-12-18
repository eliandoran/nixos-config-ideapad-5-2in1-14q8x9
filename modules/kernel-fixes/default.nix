# Kernel fixes for the 83GH that mainline does not have yet.
#
# Everything here moves the system off the stock kernel: patches to the kernel
# itself, and out-of-tree drivers built against it. With the patches the kernel
# is built locally instead of coming from the binary cache. That cost is the
# same for one fix or for all of them, so they share one switch and there is no
# option per fix. Off by default, so that a fresh install takes the kernel from
# the binary cache and boots without a long build.
#
# Each fix's file says what it fixes, how that was established, and its
# upstream status.
{ lib, ... }:

{
  imports = [
    ./backlight-cap.nix
    ./dp-hdr.nix
    ./embedded-controller
    ./wakeup-gpio-both-edges.nix
  ];

  options.hardware.ideapad-83gh.kernel.fixes = lib.mkEnableOption ''
    the kernel fixes and drivers for this laptop that mainline lacks. The
    kernel is then built locally instead of coming from the binary cache
  '';
}
