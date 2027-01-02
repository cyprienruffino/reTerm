# Configuring reTerm

`~/.config/reterm/config.toml`, created on the first start. For the syntax see
[config.cpp](../apps/yaft/config.cpp). The default:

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

# remarkable-wayland-appload's path, to run GUI (Wayland) apps from the shell: an
# app started here takes the window until it quits. Empty: no Wayland.
wayland = ""
```

