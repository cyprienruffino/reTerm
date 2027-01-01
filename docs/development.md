# Developing reTerm

## Building

reTerm is built on [rMlib-Paper-Pro](https://github.com/cyprienruffino/rMlib-Paper-Pro),
rM2-stuff's rMlib ported to the Paper Pro family. `package.nix` is for
`callPackage`, and reNix cross-compiles it on a PC; on an aarch64 machine,
`nix build .#reterm` builds the app natively: result is the app's folder.

On a PC, `nix run .#emulator` runs reTerm in an SDL window (rMlib's
emulator), and building it runs the unit tests. For development,
`nix develop` gives the emulator's dependencies:

```sh
nix develop
cmake -B build -G Ninja -DBUILD_TESTS=ON
cmake --build build && ctest --test-dir build
```

## Layout of the code

The code keeps rM2-stuff's layout, so fixes from upstream still apply:

- [apps/yaft](../apps/yaft): the terminal.
- [cmake/ghostty-vt](../cmake/ghostty-vt): libghostty-vt, prebuilt by Nix
  ([nix/ghostty-vt.nix](../nix/ghostty-vt.nix)) or built with zig.
- [test/unit](../test/unit): Yaft's unit tests.
- [package.nix](../package.nix) and [nix/](../nix): the Nix package, and
  `programs.reterm`, the home-manager module.

rMlib and unistdpp, rM2-stuff's UI library and Unix wrappers, are
rMlib-Paper-Pro's now.

