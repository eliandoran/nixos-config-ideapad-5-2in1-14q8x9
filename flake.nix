{
  description = "NixOS on the Lenovo IdeaPad 5 2-in-1 14Q8X9 (83GH, Snapdragon X Plus X1P42100)";

  inputs = {
    # The one and only package set. The stock linux_latest in nixos-unstable is
    # new enough for this machine, so the kernel comes from the binary cache.
    nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";
  };

  outputs =
    { self, nixpkgs }:
    let
      # The laptop is aarch64 and builds natively; there is no cross build.
      system = "aarch64-linux";
      pkgs = nixpkgs.legacyPackages.${system};
    in
    {
      # Hardware support for the 83GH, to be imported by a system configuration.
      nixosModules.default = ./modules;

      # Tools, run with `nix run .#<name>`.
      packages.${system} = {
        # Investigation tool.
        backlight-step = pkgs.writers.writePython3Bin "backlight-step" {
          flakeIgnore = [ "E501" ];
        } (builtins.readFile ./tools/backlight-step.py);

        # Copies the Lenovo DSP and GPU firmware out of a Windows install, for
        # hardware.ideapad-83gh.firmware. See docs/firmware.md.
        extract-firmware = pkgs.writeShellApplication {
          name = "extract-firmware";
          runtimeInputs = [
            pkgs.coreutils
            pkgs.gnused
          ];
          text = builtins.readFile ./tools/extract-firmware.sh;
        };

        # Builds the directory the ADSP's sensor core reads, from a Windows
        # install, for hardware.ideapad-83gh.sensors. See docs/sensors.md.
        extract-sensors = pkgs.writeShellApplication {
          name = "extract-sensors";
          runtimeInputs = [
            pkgs.coreutils
            pkgs.findutils
            pkgs.gnused
          ];
          text = builtins.readFile ./tools/extract-sensors.sh;
        };

        # The DTBs the default configuration boots with: the stock kernel's,
        # plus the 83GH's from modules/device-tree.nix, without overlays. The
        # quickest check of a change to the device tree build.
        dtbs =
          (nixpkgs.lib.nixosSystem {
            modules = [
              self.nixosModules.default
              { nixpkgs.hostPlatform = system; }
            ];
          }).config.hardware.deviceTree.package;

        # The kernel that hardware.ideapad-83gh.kernel.trim builds, taken from
        # a system with the option on so that it is the same derivation. For
        # building or timing it on its own (docs/kernel-build.md).
        linux-trimmed =
          (nixpkgs.lib.nixosSystem {
            modules = [
              self.nixosModules.default
              {
                nixpkgs.hostPlatform = system;
                hardware.ideapad-83gh.kernel.trim = true;
              }
            ];
          }).config.boot.kernelPackages.kernel;

        # The documentation site, built from docs/ (`nix build .#docs`).
        docs = pkgs.stdenvNoCC.mkDerivation {
          name = "ideapad-83gh-docs";
          src = nixpkgs.lib.fileset.toSource {
            root = ./.;
            fileset = nixpkgs.lib.fileset.unions [
              ./zensical.toml
              ./docs
            ];
          };
          nativeBuildInputs = [ pkgs.zensical ];
          buildPhase = "zensical build --strict";
          installPhase = "cp -r site $out";
        };
      };

      # Zensical, for previewing the documentation while editing it:
      # `nix develop -c zensical serve`.
      devShells.${system}.default = pkgs.mkShellNoCC {
        packages = [ pkgs.zensical ];
      };

      # `nix fmt`
      formatter.${system} = pkgs.nixfmt-tree;
    };
}
