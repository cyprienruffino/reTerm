# reTerm, for callPackage. Cross-compiles like any nixpkgs package: build
# tools in nativeBuildInputs, the tablet's libraries in buildInputs.
#
# The AppLoad app is $out, the app's folder (as reNix links it), with the
# keyboard layouts (xkeyboard-config) and compose sequences (dead keys, from libX11)
# it loads in xkb/. Its libraries are in the Nix store: the tablet needs Nix,
# which reNix installs.
#
# emulate: reTerm on a PC instead, in an SDL window (rMlib's emulator), with
# the unit tests run as part of the build. rmlib-paper-pro must then be its
# emulator build.
{
  lib,
  stdenv,
  cmake,
  ninja,
  pkg-config,
  rmlib-paper-pro,
  ghostty-vt,
  utf8cpp,
  tomlplusplus,
  libxkbcommon,
  xkeyboard_config,
  libx11,
  catch2_3,
  emulate ? false,
}:

stdenv.mkDerivation {
  pname = "reterm" + lib.optionalString emulate "-emulator";
  version = "0.1.0";

  src = lib.fileset.toSource {
    root = ./.;
    fileset = lib.fileset.unions [
      ./CMakeLists.txt
      ./cmake
      ./apps
      ./test
    ];
  };

  strictDeps = true;
  nativeBuildInputs = [
    cmake
    ninja
    pkg-config
  ];
  buildInputs = [
    rmlib-paper-pro
    utf8cpp
    tomlplusplus
    libxkbcommon
  ];

  cmakeFlags = [
    "-DCMAKE_BUILD_TYPE=MinSizeRel"
    "-DGHOSTTY_VT_PREFIX=${ghostty-vt}"
    (lib.cmakeBool "BUILD_TESTS" emulate)
  ];

  # The app's folder isn't one of the folders stdenv strips by default.
  # Unstripped, its debug info would name Zig's and ghostty's sources (from
  # libghostty-vt.a), which would become runtime dependencies.
  stripDebugList = lib.optional (!emulate) ".";

  doCheck = emulate;
  checkInputs = [ catch2_3 ];

  ninjaFlags = [ "reterm" ] ++ lib.optional emulate "unit-tests";
  installPhase =
    if emulate then
      ''
        runHook preInstall
        install -Dm755 apps/yaft/reterm $out/bin/reterm
        runHook postInstall
      ''
    else
      ''
        runHook preInstall
        app=$out
        install -Dm755 apps/yaft/reterm $app/reterm
        cp ${./apps/yaft/appload/external.manifest.json} $app/external.manifest.json
        cp ${./apps/yaft/appload/icon.png} $app/icon.png
        cp -r ${./LICENSE} $app/LICENSE
        cp -r ${./LICENSES} $app/LICENSES

        xkb=${xkeyboard_config}/share/X11/xkb
        mkdir -p $app/xkb/rules
        cp -rL $xkb/compat $xkb/keycodes $xkb/symbols $xkb/types $app/xkb/
        cp -L $xkb/rules/evdev $app/xkb/rules/
        cp -L ${libx11.out}/share/X11/locale/en_US.UTF-8/Compose $app/xkb/
        chmod -R u+w $app
        runHook postInstall
      '';

  meta = {
    description = "A terminal for the reMarkable Paper Pro family";
    license = lib.licenses.gpl3Only;
    platforms = lib.platforms.linux;
    mainProgram = "reterm";
  };
}
