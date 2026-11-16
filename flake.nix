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
      # Empty for now: this flake is only a skeleton.
      nixosModules.default = { };

      # `nix fmt`
      formatter.${system} = pkgs.nixfmt-tree;
    };
}
