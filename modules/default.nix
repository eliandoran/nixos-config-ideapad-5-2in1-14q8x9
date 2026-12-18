# Hardware support for the Lenovo IdeaPad 5 2-in-1 14Q8X9 (83GH).
# Importing this module applies what every 83GH needs; optional parts have
# their own options, all off by default.
{
  imports = [
    ./platform.nix
    ./device-tree.nix
    ./kernel-fixes
    ./firmware.nix
    ./audio.nix
    ./microphones.nix
    ./sensors.nix
    ./tablet-mode.nix
    ./kernel-trim.nix
  ];
}
