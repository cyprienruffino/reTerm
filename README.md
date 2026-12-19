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
  emulation, an on-screen keyboard, and touch for the mouse.
- It turns with the screen: AppLoad passes on xochitl's orientation (turning
  the tablet, attaching the Type Folio), and the on-screen keyboard hides in
  landscape while the folio is attached.
- The Type Folio types in the standard layout of the language it reports
  (`fr` for a French folio, `de` for a German one...), with
  [xkbcommon](https://xkbcommon.org) and xkeyboard-config's layouts shipped
  with the app, dead keys and AltGr included. Keys follow that standard PC
  layout where it differs from the folio's legends (a French folio's £ key
  types `*`, and `£` is Shift+`$`).

It needs [xovi](https://github.com/asivery/xovi) and AppLoad on the tablet.

## Building and installing

With [Nix](https://nixos.org):

```sh
nix build                      # the app, in result/reterm
scp -r result/reterm root@10.11.99.1:/home/root/xovi/exthome/appload/
```

then tap Reload in AppLoad's menu. The build needs no tablet: the binary
links against the Paper Pro's dynamic linker and glibc (nixpkgs 25.11's glibc
2.40 is older than reMarkable OS 3.29's 2.43), libstdc++ and the other
libraries are linked in, and libudev is the tablet's own.

On a PC, `nix run .#emulator` runs reTerm in an SDL window, and building it
runs the unit tests. For development, `nix develop` gives the emulator's
dependencies:

```sh
nix develop
cmake -B build -G Ninja -DEMULATE=ON -DBUILD_TESTS=ON
cmake --build build && ctest --test-dir build
```

## Config

`~/.config/reterm/config.toml`, created on the first start. For the syntax see
[config.cpp](apps/yaft/config.cpp). The default:

```toml
# Layout of the virtual keyboard.
layout = "qwerty"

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
```

## Layout of the code

The code keeps rM2-stuff's layout, so fixes from upstream still apply:

- [apps/yaft](apps/yaft): the terminal.
- [libs/rMlib](libs/rMlib): rM2-stuff's UI library, here with AppLoad's qtfb
  (drawing, touch, pen, rotation) and rMlib's SDL emulator; its rM1/rM2
  framebuffer paths are gone.
- [libs/unistdpp](libs/unistdpp): Unix wrappers.
- [vendor](vendor): build glue and small bundled libraries.
- [test/unit](test/unit): rMlib's, unistdpp's and Yaft's unit tests.

## Credits and licences

reTerm is free software under the **GNU General Public License, version 3**
([LICENSE](LICENSE)), the licence of rM2-stuff it's derived from.

- **[rM2-stuff](https://github.com/timower/rM2-stuff)**, © Timothy Werquin
  and contributors, GPL-3.0: Yaft, rMlib, unistdpp and the build glue are
  theirs. The git history from rM2-stuff is kept: `git log` shows who wrote
  what.
- **[yaft](https://github.com/uobikiemukot/yaft)**, © 2012 haru, MIT: the
  terminal Yaft started from ([LICENSES/MIT-yaft.txt](LICENSES/MIT-yaft.txt)).
- **[AppLoad](https://github.com/asivery/rm-appload)**, © asivery, GPL-3.0:
  [Qtfb.h](libs/rMlib/include/Qtfb.h) mirrors its qtfb protocol.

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
| [stb](https://github.com/nothings/stb) | MIT or public domain |
| [Noto Sans Mono](https://notofonts.github.io) | SIL OFL 1.1 |
| [libevdev](https://www.freedesktop.org/wiki/Software/libevdev/) | MIT |
| [libxkbcommon](https://xkbcommon.org) | MIT and similar |
| [xkeyboard-config](https://gitlab.freedesktop.org/xkeyboard-config/xkeyboard-config) (layouts) | MIT/X11 and similar |
| [libX11](https://gitlab.freedesktop.org/xorg/lib/libx11)'s Compose table (dead keys) | MIT/X11 and similar |

reTerm isn't affiliated with reMarkable AS.
