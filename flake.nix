{
  description = "reTerm: a terminal for the reMarkable Paper Pro family, as an AppLoad app";

  inputs = {
    nixpkgs.url = "github:nixos/nixpkgs/nixos-26.05";
    rmlib-paper-pro = {
      url = "github:cyprienruffino/rMlib-Paper-Pro";
      inputs.nixpkgs.follows = "nixpkgs";
    };
  };

  outputs =
    {
      self,
      nixpkgs,
      rmlib-paper-pro,
    }:
    let
      inherit (nixpkgs) lib;
      forAllSystems = lib.genAttrs [
        "x86_64-linux"
        "aarch64-linux"
      ];
      pkgsFor =
        system:
        nixpkgs.legacyPackages.${system}.extend (
          lib.composeExtensions rmlib-paper-pro.overlays.default self.overlays.default
        );
    in
    {
      # reterm (the tablet's), reterm-emulator, and ghostty-vt
      overlays.default = final: prev: {
        ghostty-vt = final.callPackage ./nix/ghostty-vt.nix { };
        reterm = final.callPackage ./package.nix { };
        reterm-emulator = final.callPackage ./package.nix {
          emulate = true;
          rmlib-paper-pro = final.rmlib-paper-pro-emulator;
        };
      };

      # What reNix builds for reTerm (remarkable.packages entries): reTerm and
      # the libraries it links against. reNix's CI caches them.
      renixPackages = {
        reterm.recipe = ./package.nix;
        ghostty-vt = { recipe = ./nix/ghostty-vt.nix; library = true; };
        rmlib-paper-pro = { recipe = "${rmlib-paper-pro}/package.nix"; library = true; };
      };

      # programs.reterm, for reNix's home-manager configurations: import it
      # alongside reNix's modules
      homeModules.default = import ./nix/home-manager.nix { packages = self.renixPackages; };

      packages = forAllSystems (
        system:
        let
          pkgs = pkgsFor system;
        in
        {
          # reTerm on this PC, in an SDL window, with the unit tests run as
          # part of the build: nix run .#emulator
          emulator = pkgs.reterm-emulator;
          default = pkgs.reterm-emulator;
        }
        # The app, for the tablets. reNix cross-compiles it on a PC
        # (reNix.lib.cross), byte-identical to this native build.
        // lib.optionalAttrs (system == "aarch64-linux") {
          inherit (pkgs) reterm ghostty-vt;
          default = pkgs.reterm;
        }
      );

      devShells = forAllSystems (
        system:
        let
          pkgs = pkgsFor system;
        in
        {
          # For the emulator build and tests on the PC:
          #   cmake -B build -G Ninja -DBUILD_TESTS=ON
          default = pkgs.mkShell {
            inputsFrom = [ pkgs.reterm-emulator ];
            packages = [ pkgs.clang-tools ];
            GHOSTTY_VT_PREFIX = "${pkgs.ghostty-vt}";
          };
        }
      );
    };
}
