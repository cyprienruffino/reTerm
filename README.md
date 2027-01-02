# reTerm

A fast terminal for the reMarkable Paper Pro and Paper Pro Move, in an
[AppLoad](https://github.com/asivery/rm-appload) window.

reTerm is **Yaft from [timower/rM2-stuff](https://github.com/timower/rM2-stuff)**,
by Timothy Werquin and its contributors, ported to the Paper Pro family:
see [Credits and licences](#credits-and-licences).

## Features

- **Fast on e-ink**, with [libghostty](https://ghostty.org/docs/about#libghostty)
  for the terminal emulation.
- **AppLoad's on-screen keyboard**, or reTerm's own, and touch as the
  mouse.
- **The Type Folio** types in the standard layout of its language (French,
  German...), dead keys and AltGr included.
- **Rotation**: it turns with the screen.
- **GUI apps** started in the shell open in reTerm's window, with
  [remarkable-wayland-appload](https://github.com/cyprienruffino/remarkable-wayland-appload),
  until they quit.

## Install

You need a tablet in developer mode, with
[xovi](https://github.com/asivery/xovi) and AppLoad. The easiest way to get
them is [Vellum](https://github.com/vellum-dev/vellum-cli):
`vellum add appload`.

Then, from a PC, with the tablet connected over USB (or use its Wi-Fi
address instead of `10.11.99.1`):

```sh
curl -L https://github.com/cyprienruffino/reTerm/releases/latest/download/reterm-aarch64.tar.gz | ssh root@10.11.99.1 'tar -xzf - -C /home/root/xovi/exthome/appload/'
```

and tap **Reload** in AppLoad's menu. SSH asks for the tablet's password,
shown in Settings, on the *Copyrights and licenses* page.

- **Update**: run the same command, with reTerm closed.
- **Uninstall**: `ssh root@10.11.99.1 rm -r /home/root/xovi/exthome/appload/reterm`.

### With reNix

If you use [reNix](https://github.com/cyprienruffino/reNix), add the flake
to your configuration's inputs:

```nix
reterm = {
  url = "github:cyprienruffino/reTerm";
  inputs.nixpkgs.follows = "nixpkgs";
};
```

`reterm.homeModules.default` to its modules, and:

```nix
programs.reterm = {
  enable = true;
  settings = { keymap = "auto"; auto-refresh = 1024; };   # its config.toml
};
```

## Use

Open **reTerm** in AppLoad. For the keyboard, swipe down from the top of
the screen and tap the keyboard button in AppLoad's title bar. Type `exit`
to close it.

Settings are in `~/.config/reterm/config.toml`, created on the first
start: the keyboard, rotation, refresh, key repeat. See
[docs/config.md](docs/config.md).

**GUI apps**: with
[remarkable-wayland-appload](https://github.com/cyprienruffino/remarkable-wayland-appload)
installed, set its path in the config:

```toml
wayland = "/home/root/.local/share/remarkable-wayland-appload/bin/remarkable-wayland-appload"
```

An app started in the shell then takes reTerm's window until it quits.
(remarkable-wayland-appload's reNix module sets this for you.)

## Building

See [docs/development.md](docs/development.md).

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
