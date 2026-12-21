# libghostty-vt (ghostty's embeddable terminal-state library), built with
# `zig build` for stdenv.hostPlatform, as a static library: for callPackage.
# Zig cross-compiles itself, so cross-compiling it needs nothing more.
{
  lib,
  stdenv,
  zig_0_16,
  callPackage,
  fetchFromGitHub,
  # Override when stdenv.hostPlatform doesn't match the real target
  zigTarget ? null,
  # zig defaults -Dcpu to the *build machine's* native CPU, which can crash
  # elsewhere (e.g. AVX-512 on CI runners, nixpkgs#169461/#185644). On
  # aarch64, the tablets' Cortex-A53 (the Move's A55 runs its code too).
  zigCpu ? if stdenv.hostPlatform.isAarch64 then "cortex_a53" else "baseline",
}:
let
  hostPlatform = stdenv.hostPlatform;

  zigArch =
    {
      x86_64 = "x86_64";
      aarch64 = "aarch64";
      armv7l = "arm";
      armv6l = "arm";
      i686 = "x86";
    }
    .${hostPlatform.parsed.cpu.name}
      or (throw "ghostty-vt.nix: no zig arch mapping for cpu '${hostPlatform.parsed.cpu.name}'");

  zigOs =
    {
      linux = "linux";
      darwin = "macos";
    }
    .${hostPlatform.parsed.kernel.name}
      or (throw "ghostty-vt.nix: no zig os mapping for kernel '${hostPlatform.parsed.kernel.name}'");

  zigAbiSuffix =
    {
      gnu = "-gnu";
      gnueabihf = "-gnueabihf";
      musl = "-musl";
    }
    .${hostPlatform.parsed.abi.name} or "";

  resolvedTarget = if zigTarget != null then zigTarget else "${zigArch}-${zigOs}${zigAbiSuffix}";

  targetFlags = [
    "-Dtarget=${resolvedTarget}"
    "-Dcpu=${zigCpu}"
  ];

  ghosttySrc = fetchFromGitHub {
    owner = "ghostty-org";
    repo = "ghostty";
    rev = "f64f4aca2c29b554d111b36c3d946a9bddd159ff";
    hash = "sha256-tzt9C99wsV0lriI6LtLDYMhnNbWNwIzmcWfRJStGhMs=";
  };

  # zon2nix-generated lock file turning zig's package-manager deps into
  # individually content-addressed fetches, avoiding network access in-build.
  # Ghostty's build.zig.zon.nix at ghosttySrc's rev, copied here: importing
  # it from ghosttySrc would make evaluating this need ghosttySrc, fetched by
  # an aarch64 build that a PC deploying can't run. Copy it again when
  # bumping the rev.
  deps = callPackage ./ghostty-build.zig.zon.nix {
    zig_0_16 = zig_0_16;
    name = "ghostty-vt-deps";
  };
in
stdenv.mkDerivation {
  pname = "ghostty-vt";
  version = "0-unstable-2026-08-17";
  src = ghosttySrc;

  nativeBuildInputs = [ zig_0_16 ];
  dontConfigure = true;

  buildPhase = ''
    runHook preBuild
    export HOME=$TMPDIR
    export ZIG_GLOBAL_CACHE_DIR=$TMPDIR/zig-cache
    zig build -Demit-lib-vt -Doptimize=ReleaseFast --system ${deps} ${lib.escapeShellArgs targetFlags} --prefix $out
    runHook postBuild
  '';

  dontInstall = true;

  # stdenv strips only ELF files, not archives. The archive's debug info
  # names Zig's and the dependencies' sources: unstripped, they'd become
  # runtime dependencies of the library, and of what links it. (After
  # fixup: zig names the members by their cache paths, which strip can't
  # extract, and fixup renames them.)
  postFixup = ''
    $STRIP -S -p $out/lib/libghostty-vt.a
    if grep -q -F -e ${builtins.storeDir}/ $out/lib/libghostty-vt.a; then
      echo "libghostty-vt.a still names store paths" >&2
      exit 1
    fi
  '';
}
