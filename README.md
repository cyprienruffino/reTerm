# reTerm

A terminal for the reMarkable Paper Pro and Paper Pro Move, as an
[AppLoad](https://github.com/asivery/rm-appload) app.

reTerm is **Yaft from [timower/rM2-stuff](https://github.com/timower/rM2-stuff)**,
by Timothy Werquin ([timower](https://github.com/timower)) and its
contributors, extracted into its own project and ported to the Paper Pro
family. Yaft itself started as [yaft](https://github.com/uobikiemukot/yaft)
by haru ([uobikiemukot](https://github.com/uobikiemukot)). Almost all of the
code is theirs: see [Credits and licences](#credits-and-licences).

## What it does

- A fast terminal on the e-ink screen, with
  [libghostty](https://ghostty.org/docs/about#libghostty) for the terminal
  emulation, AppLoad's on-screen keyboard (or its own), and touch for the
  mouse.
- It turns with the screen: AppLoad passes on xochitl's orientation (turning
  the tablet, attaching the Type Folio), and the on-screen keyboard hides in
  landscape while the folio is attached.
- The Type Folio types in the standard layout of the language it reports
  (`fr` for a French folio, `de` for a German one...), with
  [xkbcommon](https://xkbcommon.org) and xkeyboard-config's layouts shipped
  with the app, dead keys and AltGr included. Keys follow that standard PC
  layout where it differs from the folio's legends (a French folio's £ key
  types `*`, and `£` is Shift+`$`).
- GUI apps started in the shell open in reTerm's window, with
  [remarkable-wayland](https://github.com/cyprienruffino/remarkable-wayland)
  (the `wayland` setting, which remarkable-wayland's module sets): reTerm
  hands the window over until the last app quits.

It needs [xovi](https://github.com/asivery/xovi) and AppLoad on the tablet.

## Building and installing

It's a Nix package: its libraries and keyboard layouts are in the Nix
store, so the tablet needs Nix. [reNix](https://github.com/cyprienruffino/reNix)
installs Nix on the tablet and reTerm with it, through reTerm's
home-manager module ([nix/home-manager.nix](nix/home-manager.nix)). In your
config's flake inputs:

```nix
reterm = {
  url = "github:cyprienruffino/reTerm";
  inputs.nixpkgs.follows = "nixpkgs";
};
```

with `reterm.homeModules.default` next to reNix's in its modules, and in its
home-manager configuration:

```nix
programs.reterm = {
  enable = true;
  settings = { keymap = "auto"; auto-refresh = 1024; };  # its config.toml
};
```

`settings` become `~/.config/reterm/config.toml` ([Config](#config)).
Without them, reTerm writes its own default config on its first start.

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

## Config

`~/.config/reterm/config.toml`, created on the first start. For the syntax see
[config.cpp](apps/yaft/config.cpp). The default:

```toml
# reTerm's on-screen keyboard:
#  * none: AppLoad's instead (the keyboard button in the title bar, shown
#    with a swipe down from the top), which GUI apps started here use too
#  * qwerty
layout = "none"

# Keymap for any physical keyboards:
#  * auto: the standard layout for the language the keyboard reports
#    (fr, de...), where the app ships its xkb data; else rm-qwerty
#  * rm-qwerty (the US rM pogo keyboard), qwerty, timower
keymap = "auto"

# Auto rotate if keyboard is connected.
auto-rotate = true

# Orientation if no keyboard is connected:
#  * none, clockwise, inverted, counterclockwise
rotation = "none"

# Do a full refresh after 1024 updates.
# Set to 0 to disable auto refresh.
auto-refresh = 1024

# Repeat delay for keyboards.
repeat-delay = 600
# Repeat rate in chars per second.
repeat-rate = 25

# remarkable-wayland's path, to run GUI (Wayland) apps from the shell: an
# app started here takes the window until it quits. Empty: no Wayland.
wayland = ""
```

## Layout of the code

The code keeps rM2-stuff's layout, so fixes from upstream still apply:

- [apps/yaft](apps/yaft): the terminal.
- [cmake/ghostty-vt](cmake/ghostty-vt): libghostty-vt, prebuilt by Nix
  ([nix/ghostty-vt.nix](nix/ghostty-vt.nix)) or built with zig.
- [test/unit](test/unit): Yaft's unit tests.
- [package.nix](package.nix) and [nix/](nix): the Nix package, and
  `programs.reterm`, the home-manager module.

rMlib and unistdpp, rM2-stuff's UI library and Unix wrappers, are
rMlib-Paper-Pro's now.

## Credits and licences

reTerm is free software under the **GNU General Public License, version 3**
([LICENSE](LICENSE)), the licence of rM2-stuff it's derived from.

- **[rM2-stuff](https://github.com/timower/rM2-stuff)**, © Timothy Werquin
  and contributors, GPL-3.0: Yaft and the build glue are theirs, and rMlib
  (rMlib-Paper-Pro's), which reTerm links against. The git history from rM2-stuff is kept: `git log` shows who wrote
  what.
- **[yaft](https://github.com/uobikiemukot/yaft)**, © 2012 haru, MIT: the
  terminal Yaft started from ([LICENSES/MIT-yaft.txt](LICENSES/MIT-yaft.txt)).

**Changes.** reTerm is a modified version of rM2-stuff's Yaft, from December
2026 on: AppLoad's qtfb support in rMlib, following the screen's rotation,
the xkb keyboard layouts and the Type Folio's key codes, the removal of
everything but Yaft and its libraries (rM1/rM2 framebuffers, rm2fb, swtcon,
rocket, tilem...), the Nix build for the Paper Pro, and the reTerm name. The
git history has every change.

Built into the binary or shipped with the app, each under its own licence,
whose text is in [LICENSES](LICENSES) and in the app's directory:

| Component | Licence |
| --- | --- |
| [libghostty-vt](https://github.com/ghostty-org/ghostty) | MIT |
| [toml++](https://github.com/marzer/tomlplusplus) | MIT |
| [utfcpp](https://github.com/nemtrif/utfcpp) | BSL-1.0 |
| [tl::expected](https://github.com/TartanLlama/expected) | CC0-1.0 |
| [xkeyboard-config](https://gitlab.freedesktop.org/xkeyboard-config/xkeyboard-config) (layouts) | MIT/X11 and similar |
| [libX11](https://gitlab.freedesktop.org/xorg/lib/libx11)'s Compose table (dead keys) | MIT/X11 and similar |

reTerm isn't affiliated with reMarkable AS.
