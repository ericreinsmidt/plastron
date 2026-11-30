#!/bin/sh
# The TrimUI Brick's kernel: Allwinner's Linux 4.9.191 for the A133, as
# Creality published it, plus board/brick/linux/patches (carapace's commits),
# and the modules the Brick loads: brick-pad, and Imagination's GPU driver
# (pvrsrvkm, dc_sunxi) from the DDK 1.11 kernel source in the tree. Runs in
# plastron-brick-kernel (docker/brick-kernel), for its GCC 10. Output in
# /work/brick-kernel/images: Image, the device tree (brick.dtb, from
# board/brick/dts) and the modules stripped of debug info.
set -eu

# The base: the kernel tree as Creality published it (CrealityTech/
# sonic_pad_os 7f37a7f, lichee/linux-4.9), less 11 closed binaries the Brick
# never builds (Allwinner's camera and HDMI libraries, prebuilt test tools)
LINUX_BASE=linux-4.9.191-a133
LINUX_SHA256=93710f3a1f1a54678641fe15b7898fd64bc151b63377ac698c5eced8806fa743
LINUX_URL=https://github.com/ericreinsmidt/plastron/releases/download/brick-linux-4.9.191-base/$LINUX_BASE.tar.xz

# Where it builds, and what it says about itself, fixed so the same sources
# always build the same bytes. All can be set, to compare with an older build.
SRC=${KERNEL_SRC:-/work/brick-kernel/linux}
OUT=${KERNEL_OUT:-/work/brick-kernel/out}
GPU=${KERNEL_GPU:-/work/brick-kernel/gpu}
export KBUILD_BUILD_VERSION=${KBUILD_BUILD_VERSION:-1}
export KBUILD_BUILD_TIMESTAMP=${KBUILD_BUILD_TIMESTAMP:-Wed Oct 14 00:00:00 UTC 2026}
export KBUILD_BUILD_USER=${KBUILD_BUILD_USER:-plastron}
export KBUILD_BUILD_HOST=${KBUILD_BUILD_HOST:-plastron}
# The same moment for __DATE__ and __TIME__, which XRadio's Wi-Fi driver
# stamps into xr829_core.ko
export SOURCE_DATE_EPOCH=${SOURCE_DATE_EPOCH:-1791936000}
# 4.9.191+, as carapace's git checkout made it: the modules carry it
LOCALVERSION=+

BOARD=/src/buildroot/board/brick/linux
IMAGES=/work/brick-kernel/images
mkdir -p /work/dl "$IMAGES"

f=/work/dl/$LINUX_BASE.tar.xz
[ -f "$f" ] || wget -q -O "$f" "$LINUX_URL"
echo "$LINUX_SHA256  $f" | sha256sum -c - >/dev/null

rm -rf "$SRC" "$OUT" "$GPU"
mkdir -p "$SRC" "$OUT" "$GPU/img-rgx"
tar -C "$SRC" --strip-components=1 -xJf "$f"
cd "$SRC"
for p in "$BOARD"/patches/*.patch; do patch -p1 -F0 -s --batch < "$p"; done

# The same compiler name on any computer, Arm or x86 (docker/brick-kernel)
CROSS_COMPILE=aarch64-linux-gnu-
# And the same bytes: the cross compiler keeps its own headers in
# /usr/lib/gcc-cross, the native one in /usr/lib/gcc, and the debug info names
# that folder, which the modules' build IDs and the kernel's are taken over.
# Recorded as the native one's, which on Arm changes nothing. The GPU driver's
# build goes through the kernel's, so it gets this too.
export KCFLAGS=-fdebug-prefix-map=/usr/lib/gcc-cross/=/usr/lib/gcc/
k() { make -s -C "$SRC" O="$OUT" ARCH=arm64 CROSS_COMPILE=$CROSS_COMPILE LOCALVERSION="$LOCALVERSION" -j"$(nproc)" "$@"; }
k brick_defconfig
# All the modules, not each by name: the Wi-Fi driver's three need cfg80211's
# symbols, and only a full modules pass resolves them between modules
k Image modules

# The GPU driver builds with Imagination's own build system, which writes
# into its source, so from a copy
cp -a "$SRC/modules/gpu/img-rgx/." "$GPU/img-rgx/"
make -s -C "$GPU/img-rgx/linux/rogue_km/build/linux/sunxi_linux" \
	BUILD=release KERNELDIR="$OUT" ARCH=arm64 CROSS_COMPILE=$CROSS_COMPILE > "$GPU/build.log" 2>&1 ||
	{ tail -20 "$GPU/build.log"; exit 1; }

G=$GPU/img-rgx/linux/rogue_km/binary_sunxi_linux_nullws_release/target_aarch64
cp "$OUT/arch/arm64/boot/Image" "$IMAGES/"
# The gamepad, the GPU's driver, the XR829's Wi-Fi driver (its own 802.11
# layer, xr829_mac, takes mac80211's place) and its Bluetooth: the core, the
# UART transport and XRadio's two helpers; and for a USB-C DAC the port's host
# side (Allwinner's glue, EHCI, OHCI) and USB sound with what it needs
W=$OUT/drivers/net/wireless/xr829
for m in "$OUT/drivers/input/joystick/brick-pad.ko" "$G/pvrsrvkm.ko" "$G/dc_sunxi.ko" \
	"$OUT/net/wireless/cfg80211.ko" "$W/umac/xr829_mac.ko" "$W/wlan/xr829_core.ko" \
	"$W/wlan/xr829_wlan.ko" "$OUT/net/bluetooth/bluetooth.ko" \
	"$OUT/drivers/bluetooth/hci_uart.ko" "$OUT/drivers/bluetooth/xradio_btlpm.ko" \
	"$OUT/drivers/bluetooth/xradio_btfdi.ko" \
	"$OUT/drivers/usb/host/sunxi_hci.ko" "$OUT/drivers/usb/host/ehci-hcd.ko" \
	"$OUT/drivers/usb/host/ohci-hcd.ko" "$OUT/sound/core/snd-hwdep.ko" \
	"$OUT/sound/core/snd-rawmidi.ko" "$OUT/sound/usb/snd-usbmidi-lib.ko" \
	"$OUT/sound/usb/snd-usb-audio.ko"; do
	${CROSS_COMPILE}strip --strip-debug -o "$IMAGES/$(basename "$m")" "$m"
done
dtc -q -I dts -O dtb -o "$IMAGES/brick.dtb" /src/buildroot/board/brick/dts/sun50iw10p1-trimui-brick.dts
strings "$IMAGES/Image" | grep -m1 "^Linux version"
