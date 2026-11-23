#!/bin/sh
# Assemble out/sdcard.img from the kernel, device tree, boot script, root
# filesystem and the bootloader (Rockchip's pieces with our U-Boot; make
# bootloader).
set -eu
BOARD_DIR=$(dirname "$0")

cp "$BOARD_DIR/bootloader/u-boot-px2.bin" "$BINARIES_DIR/"

# The kernel LZ4-compressed too, which boot.scr boots: U-Boot reads the card at
# about 23 MB/s, so half the bytes to read costs less than unpacking them with
# U-Boot patch 0004. Buildroot's host-lz4, there for the squashfs root, so no
# tool from outside the build goes on the card. Image stays beside it, the
# fallback.
"$HOST_DIR/bin/lz4" -9 -f -q --no-frame-crc "$BINARIES_DIR/Image" "$BINARIES_DIR/Image.lz4"
support/scripts/genimage.sh -c "$BOARD_DIR/genimage.cfg"
