#!/usr/bin/env bash
# Builds Yaft for the reMarkable Paper Pro family (aarch64), as an AppLoad
# (qtfb) app, into build/rmpp/appload/yaft:
#   tools/rmpp/build.sh [ssh host of a Paper Pro, default root@10.11.99.1]
# Run inside the nix-remarkable-sdk dev shell (github:cyprienruffino/nix-remarkable-sdk),
# which provides the aarch64 cross compiler and $RM_TOOLCHAIN_FILE.
#
# libudev and libsystemd are linked against the tablet's own copies, fetched
# once over ssh; libevdev (absent on the tablet), libxkbcommon and
# libghostty-vt are built by this repo's flake and linked statically. The
# keyboard layouts' data (xkeyboard-config) ships in the app, in xkb/.
set -euo pipefail

root="$(cd "$(dirname "$0")/../.." && pwd)"
host="${1:-${RM_HOST:-root@10.11.99.1}}"
build="$root/build/rmpp"
sysroot="$build/sysroot"

if [ -z "${RM_TOOLCHAIN_FILE:-}" ]; then
    echo "Run in the nix-remarkable-sdk dev shell (no \$RM_TOOLCHAIN_FILE)" >&2
    exit 1
fi

mkdir -p "$sysroot/lib/pkgconfig"
if [ ! -e "$sysroot/lib/libudev.so" ]; then
    echo "Fetching libudev and libsystemd from $host"
    scp -q "$host:/usr/lib/libudev.so.1" "$sysroot/lib/libudev.so"
    scp -q "$host:/usr/lib/libsystemd.so.0" "$sysroot/lib/libsystemd.so"
fi

ghostty="${GHOSTTY_VT_PREFIX:-$(nix build --no-link --print-out-paths "$root#ghostty-vt-rmpp")}"
evdev="$(nix build --no-link --print-out-paths "$root#libevdev-rmpp")"
systemd="$(nix build --no-link --print-out-paths "$root#systemd-headers")"
xkbcommon="$(nix build --no-link --print-out-paths "$root#libxkbcommon-rmpp")"
xkbcommon_dev="$(nix build --no-link --print-out-paths "$root#libxkbcommon-rmpp.dev")"
xkb_data="$(nix build --no-link --print-out-paths "$root#xkb-data-rmpp")"
# xxd embeds the font
PATH="$(nix build --no-link --print-out-paths nixpkgs#xxd)/bin:$PATH"

pc() { # name, cflags, libs
    cat > "$sysroot/lib/pkgconfig/$1.pc" <<PC
Name: $1
Description: $1 for the Paper Pro
Version: 999
Cflags: $2
Libs: $3
PC
}
pc libudev "-I$systemd/include" "-L$sysroot/lib -ludev"
pc libsystemd "-I$systemd/include" "-L$sysroot/lib -lsystemd"
pc libevdev "-I$evdev/include/libevdev-1.0" "-L$evdev/lib -levdev"
pc xkbcommon "-I$xkbcommon_dev/include" "-L$xkbcommon/lib -lxkbcommon"

PKG_CONFIG_LIBDIR="$sysroot/lib/pkgconfig" PKG_CONFIG_PATH="" \
cmake -B "$build/cmake" -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE="$RM_TOOLCHAIN_FILE" \
    -DCMAKE_BUILD_TYPE=MinSizeRel \
    -DCMAKE_C_FLAGS="-I$systemd/include" \
    -DCMAKE_CXX_FLAGS="-I$systemd/include" \
    -DCMAKE_EXE_LINKER_FLAGS="-Wl,--dynamic-linker=/lib/ld-linux-aarch64.so.1 -static-libstdc++ -static-libgcc -L$sysroot/lib -L$evdev/lib -Wl,--allow-shlib-undefined" \
    -DGHOSTTY_VT_PREFIX="$ghostty"
cmake --build "$build/cmake" --target yaft

app="$build/appload/yaft"
rm -rf "$app"
mkdir -p "$app"
cp "$build/cmake/apps/yaft/yaft" "$app/yaft"
aarch64-unknown-linux-gnu-strip "$app/yaft"
cp "$root/apps/yaft/appload/external.manifest.json" "$app/"
cp "$root/apps/yaft/draft/yaft.png" "$app/icon.png"
cp -r "$xkb_data" "$app/xkb"
chmod -R u+w "$app/xkb"
echo "Built $app"
