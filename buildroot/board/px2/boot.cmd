# U-Boot boot script. Our U-Boot (ROCKNIX's config) only looks for boot.scr
# ("bootmeth order script"), so this is the whole boot menu.
#
# The kernel goes at 0x02200000, not U-Boot's default kernel_addr_r of
# 0x02080000: the kernel runs from any 2 MiB-aligned address, and given an
# unaligned one U-Boot first moves all of it up to the next one, which
# measured 245 ms. The device tree stays at U-Boot's fdt_addr_r, below it.
setenv kernel_addr_r 0x02200000
#
# The kernel LZ4-compressed (Image.lz4, about half the size), unpacked
# straight to where it runs: U-Boot reads the card at about 23 MB/s, and its
# LZ4 decoder runs at speed with U-Boot patch 0004. The plain Image if either
# step fails.
if load ${devtype} ${devnum}:${distro_bootpart} ${kernel_comp_addr_r} /Image.lz4 && unlz4 ${kernel_comp_addr_r} ${kernel_addr_r} 0x2000000; then
	setenv px2_kernel lz4
else
	load ${devtype} ${devnum}:${distro_bootpart} ${kernel_addr_r} /Image
	setenv px2_kernel plain
fi
load ${devtype} ${devnum}:${distro_bootpart} ${fdt_addr_r} /rk3326s-gkd-pixel2.dtb
#
# No console=ttyS2: the serial port has no one on the other end, and every
# kernel message was being written to it. The kernel has no framebuffer
# console either (linux-px2.config): the panel powers up in the background
# from early in boot (kernel patch 6), and nothing draws on it until
# userspace does. For kernel messages on screen while debugging, turn
# CONFIG_FRAMEBUFFER_CONSOLE back on; panic=30 then keeps a panic visible
# instead of rebooting after 1 s.
# The root is squashfs (board/px2/genimage.cfg), mounted read-only
# px2.kernel: which kernel U-Boot booted (lz4, or plain after a failure), for
# /proc/cmdline; Linux ignores it.
setenv bootargs "root=/dev/mmcblk0p2 rootfstype=squashfs ro rootwait console=tty1 panic=30 px2.kernel=${px2_kernel}"
booti ${kernel_addr_r} - ${fdt_addr_r}
