{
  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs/nixpkgs-unstable";
    flake-parts.url = "github:hercules-ci/flake-parts";
    scenefx = {
      url = "github:wlrfx/scenefx";
      inputs.nixpkgs.follows = "nixpkgs";
    };
  };

  outputs =
    {
      self,
      flake-parts,
      ...
    }@inputs:
    flake-parts.lib.mkFlake { inherit inputs; } {
      imports = [
        inputs.flake-parts.flakeModules.easyOverlay
      ];

      flake = {
        hmModules.s9wm = import ./nix/hm-modules.nix self;
        nixosModules.s9wm = import ./nix/nixos-modules.nix self;
      };

      perSystem =
        {
          config,
          pkgs,
          ...
        }:
        let
          inherit (pkgs) callPackage;
          s9wm = callPackage ./nix {
            scenefx = inputs.scenefx.packages.${pkgs.stdenv.hostPlatform.system}.default;
          };
          shellOverride = old: {
            nativeBuildInputs = old.nativeBuildInputs ++ [ pkgs.clang-tools ];
            buildInputs = old.buildInputs ++ [ ];
          };
        in
        {
          packages.default = s9wm;
          overlayAttrs = {
            inherit (config.packages) s9wm;
          };
          packages = {
            inherit s9wm;
            hm-options-json = pkgs.callPackage (import ./nix/generate-options.nix self) {
              module = ./nix/hm-modules.nix;
              optionPrefix = "wayland.windowManager.s9wm.";
            };
            nixos-options-json = pkgs.callPackage (import ./nix/generate-options.nix self) {
              module = ./nix/nixos-modules.nix;
              optionPrefix = "programs.s9wm.";
            };
          };
          devShells.default = s9wm.overrideAttrs shellOverride;
          formatter = pkgs.nixfmt;
        };
      systems = [
        "x86_64-linux"
        "aarch64-linux"
      ];
    };
}
