{
  inputs.nixpkgs.url = "github:NixOS/nixpkgs/nixos-25.11";

  nixConfig = {
    extra-substituters = [ "https://rm2-stuff.cachix.org" ];
    extra-trusted-public-keys = [
      "rm2-stuff.cachix.org-1:fl0LpfR74xZyeR4s94jljviKfoljLlxC4tdadeNRHcg="
    ];
  };

  outputs =
    { self, nixpkgs }:
    let
      # System types to support.
      supportedSystems = [
        "x86_64-linux"
        "x86_64-darwin"
        "aarch64-linux"
        "aarch64-darwin"
      ];

      forAllSystems = nixpkgs.lib.genAttrs supportedSystems;
      mkLinux = system: builtins.replaceStrings [ "darwin" ] [ "linux" ] system;
    in
    {
      packages = forAllSystems (
        system:
        let
          linuxSystem = mkLinux system;
          lib = nixpkgs.lib;

          ghosttyVtOverlay = import ./nix/overlays/ghostty-vt.nix;

          pkgs = nixpkgs.legacyPackages."${system}".extend ghosttyVtOverlay;
          pkgsLinux = nixpkgs.legacyPackages."${linuxSystem}".extend ghosttyVtOverlay;
          # .extend's overlay propagates into pkgsCross (verified), so
          # pkgsArmv7.ghostty-vt below auto-targets arm already.
          pkgsArmv7 = pkgs.pkgsCross.armv7l-hf-multiplatform;

          isDarwin = pkgs.stdenv.isDarwin;

          nix-installer = pkgsArmv7.callPackage ./nix/pkgs/nix-installer.nix { };
          rm-emu-packages = import ./nix/pkgs/rm-emu/default.nix {
            inherit (nixpkgs) lib;
            inherit pkgs pkgsLinux;
          };
        in
        {
          default = pkgs.callPackage ./nix/pkgs/rm2-stuff.nix { };
          dev-cross = pkgsArmv7.callPackage ./nix/pkgs/rm2-stuff.nix { };

          inherit (pkgs) ghostty-vt zig_0_16;
          ghostty-vt-cross = pkgsArmv7.ghostty-vt;
          # Paper Pro family (i.MX8M Mini, Cortex-A53), for the qtfb build
          ghostty-vt-rmpp = pkgsLinux.ghostty-vt.override {
            zigTarget = "aarch64-linux-gnu";
            zigCpu = "cortex_a53";
          };
          # Linked statically: the Paper Pro has no libevdev
          libevdev-rmpp = pkgsLinux.pkgsCross.aarch64-multiplatform.libevdev.overrideAttrs (o: {
            dontDisableStatic = true;
          });
          # Keyboard layouts for Yaft, linked statically; the layouts' data
          # (xkb-data-rmpp) ships with the app.
          libxkbcommon-rmpp =
            (pkgsLinux.pkgsCross.aarch64-multiplatform.libxkbcommon.override {
              withWaylandTools = false;
            }).overrideAttrs
              (o: {
                outputs = [
                  "out"
                  "dev"
                ];
                mesonFlags = [
                  "-Ddefault_library=static"
                  "-Denable-x11=false"
                  "-Denable-wayland=false"
                  "-Denable-xkbregistry=false"
                  "-Denable-docs=false"
                  "-Denable-tools=false"
                  "-Denable-bash-completion=false"
                ];
                doCheck = false;
              });
          # The xkb layouts and the compose sequences (dead keys) Yaft loads
          xkb-data-rmpp = pkgsLinux.runCommand "xkb-data-rmpp" { } ''
            xkb=${pkgsLinux.xkeyboard_config}/share/X11/xkb
            mkdir -p $out/rules
            cp -rL $xkb/compat $xkb/keycodes $xkb/symbols $xkb/types $out/
            cp -L $xkb/rules/evdev $out/rules/
            cp -L ${pkgsLinux.xorg.libX11.out}/share/X11/locale/en_US.UTF-8/Compose $out/
          '';
          # libudev and libsystemd come from the tablet, their headers from here
          systemd-headers = pkgsLinux.systemd.dev;
          inherit nix-installer;
        }
        // lib.optionalAttrs pkgs.stdenv.hostPlatform.isx86_64 {
          # LuaJIT's build needs a real 32-bit x86 host compiler
          # (`pkgsi686Linux`), only available when building from an x86_64
          # host.
          koreader = pkgsArmv7.callPackage ./nix/pkgs/koreader.nix {
            inherit (pkgs) pkgsi686Linux;
          };
        }
        // lib.optionalAttrs (!isDarwin) rec {
          rm2-toolchain = pkgsLinux.callPackage ./nix/pkgs/rm2-toolchain.nix { };
          dev-rm2-toolchain = pkgsLinux.callPackage ./nix/pkgs/rm2-stuff.nix {
            toolchain_root = "${rm2-toolchain}";
            # Legacy Yocto SDK toolchain, not pkgsCross -- pkgsLinux.stdenv
            # is still native x86_64, so override the target explicitly.
            ghostty-vt = pkgsLinux.ghostty-vt.override {
              zigTarget = "arm-linux-gnueabihf";
              zigCpu = "cortex_a7";
            };
          };
        }
        // rm-emu-packages
      );

      devShells = forAllSystems (
        system:
        let
          pkgs = nixpkgs.legacyPackages."${system}";
          packages = self.packages."${system}";
          isDarwin = pkgs.stdenv.isDarwin;
        in
        {
          default = pkgs.mkShell {
            hardeningDisable = [ "all" ];
            inputsFrom = [ packages.default ];
            packages = with pkgs; [
              clang-tools
              libllvm
              lldb
            ];
          };
        }
        // nixpkgs.lib.optionalAttrs (!isDarwin) {
          rm2-kernel = pkgs.mkShell {
            inputsFrom = [ pkgs.linux ];
            packages = [
              packages.rm2-toolchain
              pkgs.libyaml
            ];
            shellHook = ''
              source "${packages.rm2-toolchain}/environment-setup-cortexa7hf-neon-remarkable-linux-gnueabi"
            '';
          };
        }
      );

      nixosModules.default = ./nix/modules/remarkable.nix;

      nixosConfigurations = rec {
        example = nixpkgs.lib.nixosSystem {
          modules = [
            self.nixosModules.default
            ./nix/template/config.nix
          ];
        };
        inherit (example.config.system.build) vm-config;

        darwin = nixpkgs.lib.nixosSystem {
          modules = [
            self.nixosModules.default
            ./nix/template/config.nix
            {
              virtualisation.host.pkgs = nixpkgs.legacyPackages."aarch64-darwin";
              nixpkgs.buildPlatform = "aarch64-linux";
            }
          ];

        };
      };

      templates.default = {
        path = ./nix/template;
        description = "reMarkable 2 NixOS config flake";
      };

      checks = forAllSystems (
        system:
        import ./nix/tests {
          inherit (nixpkgs) lib;
          pkgs = nixpkgs.legacyPackages."${system}";
          rm2-stuff = self.packages."${system}".default;
          buildPlatform = mkLinux system;
        }
      );
    };

}
