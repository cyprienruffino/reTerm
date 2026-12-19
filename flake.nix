{
  description = "reTerm: a terminal for the reMarkable Paper Pro family, as an AppLoad app";

  # The tablet runs the binaries against its own glibc, which must not be
  # older than this nixpkgs': 25.11 has glibc 2.40, reMarkable OS 3.29 has 2.43.
  inputs.nixpkgs.url = "github:NixOS/nixpkgs/nixos-25.11";

  outputs =
    { self, nixpkgs }:
    let
      systems = [
        "x86_64-linux"
        "aarch64-linux"
      ];
      forAllSystems = f: nixpkgs.lib.genAttrs systems (system: f system);

      ghosttyVtOverlay = import ./nix/overlays/ghostty-vt.nix;
      pkgsFor = system: nixpkgs.legacyPackages.${system}.extend ghosttyVtOverlay;

      # Sources CMake would otherwise fetch
      fetchedSources = pkgs: {
        expected = pkgs.fetchzip {
          url = "https://github.com/TartanLlama/expected/archive/refs/tags/v1.1.0.tar.gz";
          hash = "sha256-AuRU8VI5l7Th9fJ5jIc/6mPm0Vqbbt6rY8QCCNDOU50=";
        };
        utfcpp = pkgs.fetchzip {
          url = "https://github.com/nemtrif/utfcpp/archive/refs/tags/v4.0.0.tar.gz";
          hash = "sha256-IuFbWS5rV3Bdmi+CqUrmgd7zTmWkpQksRpCrhT499fM=";
        };
      };

      src = nixpkgs.lib.cleanSourceWith {
        src = ./.;
        filter =
          path: type:
          !(builtins.elem (baseNameOf path) [
            "build"
            "result"
            "flake.nix"
            "flake.lock"
          ]);
      };
    in
    {
      packages = forAllSystems (
        system:
        let
          pkgs = pkgsFor system;
          cross = pkgs.pkgsCross.aarch64-multiplatform;
          sources = fetchedSources pkgs;
        in
        rec {
          # The AppLoad app, for the Paper Pro family: result/reterm is the
          # directory to copy to ~/xovi/exthome/appload/ on the tablet.
          default = reterm;

          reterm = cross.stdenv.mkDerivation {
            pname = "reterm";
            version = "0.1.0";
            inherit src;

            nativeBuildInputs = [
              pkgs.cmake
              pkgs.ninja
              pkgs.pkg-config
              pkgs.xxd
            ];
            buildInputs = [
              libevdev-rmpp
              libxkbcommon-rmpp
              # Only to link against: the tablet's own libudev is used at
              # runtime (same soname and API).
              cross.libudev-zero
            ];

            cmakeFlags = [
              "-DCMAKE_BUILD_TYPE=MinSizeRel"
              "-DFETCHCONTENT_SOURCE_DIR_EXPECTED=${sources.expected}"
              "-DFETCHCONTENT_SOURCE_DIR_UTFCPP=${sources.utfcpp}"
              "-DGHOSTTY_VT_PREFIX=${ghostty-vt-rmpp}"
            ];
            # The tablet's dynamic linker, not the Nix store's; libstdc++ and
            # libgcc linked in, so only the tablet's glibc is needed.
            preConfigure = ''
              cmakeFlagsArray+=("-DCMAKE_EXE_LINKER_FLAGS=-Wl,--dynamic-linker=/lib/ld-linux-aarch64.so.1 -static-libstdc++ -static-libgcc")
            '';
            # No Nix store paths in the binary
            NIX_DONT_SET_RPATH_FOR_BUILD = 1;
            NIX_DONT_SET_RPATH = 1;
            NIX_NO_SELF_RPATH = 1;
            dontPatchELF = true;

            ninjaFlags = [ "yaft" ];
            installPhase = ''
              runHook preInstall
              app=$out/reterm
              mkdir -p $app
              install -m755 apps/yaft/reterm $app/reterm
              $STRIP $app/reterm
              cp $src/apps/yaft/appload/external.manifest.json $src/apps/yaft/appload/icon.png $app/
              cp -r ${xkb-data-rmpp} $app/xkb
              cp -r $src/LICENSE $src/LICENSES $app/
              chmod -R u+w $app
              runHook postInstall
            '';
            # The tablet's interpreter isn't in the build sandbox
            dontFixup = true;
          };

          # reTerm on a PC, in an SDL window (rMlib's emulator), with the
          # unit tests run as part of the build: nix run .#emulator
          emulator = pkgs.stdenv.mkDerivation {
            pname = "reterm-emulator";
            version = "0.1.0";
            inherit src;

            nativeBuildInputs = [
              pkgs.cmake
              pkgs.ninja
              pkgs.pkg-config
              pkgs.xxd
              pkgs.ctestCheckHook
            ];
            buildInputs = [
              pkgs.sdl2-compat.dev
              pkgs.catch2_3
              pkgs.libxkbcommon
              pkgs.libevdev
            ];
            cmakeFlags = [
              "-DEMULATE=ON"
              "-DBUILD_TESTS=ON"
              "-DFETCHCONTENT_SOURCE_DIR_EXPECTED=${sources.expected}"
              "-DFETCHCONTENT_SOURCE_DIR_UTFCPP=${sources.utfcpp}"
              "-DGHOSTTY_VT_PREFIX=${pkgs.ghostty-vt}"
            ];
            doCheck = true;
            meta.mainProgram = "reterm";
          };

          # libghostty-vt for the Cortex-A53, linked statically
          ghostty-vt-rmpp = pkgs.ghostty-vt.override {
            zigTarget = "aarch64-linux-gnu";
            zigCpu = "cortex_a53";
          };
          # Not on the tablet: linked statically
          libevdev-rmpp = cross.libevdev.overrideAttrs (o: {
            dontDisableStatic = true;
          });
          libxkbcommon-rmpp =
            (cross.libxkbcommon.override {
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
          # The keyboard layouts (xkeyboard-config) and the compose sequences
          # (dead keys, from libX11) the app loads, shipped in its xkb/
          xkb-data-rmpp = pkgs.runCommand "xkb-data-rmpp" { } ''
            xkb=${pkgs.xkeyboard_config}/share/X11/xkb
            mkdir -p $out/rules
            cp -rL $xkb/compat $xkb/keycodes $xkb/symbols $xkb/types $out/
            cp -L $xkb/rules/evdev $out/rules/
            cp -L ${pkgs.xorg.libX11.out}/share/X11/locale/en_US.UTF-8/Compose $out/
          '';
        }
      );

      devShells = forAllSystems (
        system:
        let
          pkgs = pkgsFor system;
        in
        {
          # For the emulator build and tests on the PC:
          #   cmake -B build -G Ninja -DEMULATE=ON -DBUILD_TESTS=ON
          default = pkgs.mkShell {
            inputsFrom = [ self.packages.${system}.emulator ];
            packages = [ pkgs.clang-tools ];
            GHOSTTY_VT_PREFIX = "${pkgs.ghostty-vt}";
          };
        }
      );
    };
}
