Yaft
====

Fast framebuffer terminal emulator, using [libghostty](https://ghostty.org/docs/about#libghostty) for VT parsing.

Usage
-----

To use simply execute `yaft` or `yaft <command..>`.

There's an on-screen keyboard that can be partially hidden by long pressing the escape key.
When the type folio is attached the screen will go into landscape mode and the keyboard will be hidden.
Mouse events are supported using the touchscreen.

Paper Pro family (AppLoad)
--------------------------

On the reMarkable Paper Pro and Paper Pro Move, Yaft runs as an
[AppLoad](https://github.com/asivery/rm-appload) app, drawing through qtfb at
the tablet's own resolution. It turns with the screen: xochitl's orientation
(turning the tablet, attaching the Type Folio) is passed on by AppLoad, and
the on-screen keyboard hides in landscape while the Type Folio is attached.

The Type Folio types in the standard layout of the language it reports
(`fr` for a French folio, `de` for a German one...), from xkeyboard-config's
data shipped with the app, dead keys included. Keys follow that standard PC
layout rather than the folio's own legends where they differ (a French
folio's £ key types `*`).

Build it in the [nix-remarkable-sdk](https://github.com/cyprienruffino/nix-remarkable-sdk)
dev shell, with a Paper Pro reachable over ssh (its libudev is linked against):

```sh
tools/rmpp/build.sh root@10.11.99.1
scp -r build/rmpp/appload/yaft root@10.11.99.1:/home/root/xovi/exthome/appload/
```

then tap Reload in AppLoad's menu.

Config
------

A config file is created in `.config/yaft/config.toml` on startup.
For syntax see [config.cpp](./config.cpp). The default config is:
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

Credits
-------

Yaft was originally forked from https://uobikiemukot.github.io/yaft/.
Original author: Copyright (c) 2012 haru <uobikiemukot at gmail dot com>
