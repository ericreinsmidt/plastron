# Packages in plastron's TrimUI Brick image

Made from Buildroot's manifest of a release build by
`scripts/third-party.py`. A release's sources tar carries each one's
license text and source; `THIRD-PARTY.md` says more about the kernel,
the boot loader and the closed parts.

| Package | Version | License | From |
|---|---|---|---|
| alsa-lib | 1.2.15.3 | LGPL-2.1+ (library), GPL-2.0+ (aserver) | https://www.alsa-project.org/files/pub/lib |
| bluez-alsa | 4.3.1 | MIT | https://github.com/Arkq/bluez-alsa/archive/v4.3.1 |
| bluez5_utils | 5.79 | GPL-2.0+, LGPL-2.1+ | https://cdn.kernel.org/pub/linux/bluetooth |
| brick-kmods | from its repository | GPL-2.0 (brick-pad, cfg80211, xr829, bluetooth, hci_uart, xradio_bt*, sunxi_hci, ehci-hcd, ohci-hcd, snd-*), Dual MIT/GPL-2.0 (pvrsrvkm, dc_sunxi) | plastron's build of the Brick's kernel (see THIRD-PARTY.md) |
| brick-rootswitch | from its repository | GPL-3.0+ | plastron, https://github.com/ericreinsmidt/plastron |
| brick-tools | 1.0 | GPL-3.0+ | plastron, https://github.com/ericreinsmidt/plastron |
| busybox | 1.37.0 | GPL-2.0, bzip2-1.0.4 | https://www.busybox.net/downloads |
| dbus | 1.14.10 | AFL-2.1 or GPL-2.0+ (library, tools), GPL-2.0+ (tools) | https://dbus.freedesktop.org/releases/dbus |
| diatom | from its repository | MPL-2.0 | Diatom, https://github.com/ericreinsmidt/diatom |
| dropbear | 2026.91 | MIT, BSD-2-Clause, Public domain, Unlicense, WTFPL | https://matt.ucc.asn.au/dropbear/releases |
| exfatprogs | 1.2.9 | GPL-2.0+ | https://github.com/exfatprogs/exfatprogs/releases/download/1.2.9 |
| expat | 2.8.1 | MIT | https://github.com/libexpat/libexpat/releases/download/R_2_8_1 |
| ffmpeg | 6.1.5 | LGPL-2.1+, libjpeg license | https://ffmpeg.org/releases |
| freetype | 2.14.3 | FTL or GPL-2.0+ | https://download.savannah.gnu.org/releases/freetype |
| gcc-final | 15.2.0 | GPL-3.0-with-GCC-exception | https://ftpmirror.gnu.org/gcc/gcc-15.2.0 |
| glibc | 2.42-67-g4ebd33dd77eabe8d4c45232bed4b42a31d2f9edc | GPL-2.0+ (programs), LGPL-2.1+, BSD-3-Clause, MIT (library) | https://sourceware.org/git/glibc.git |
| jpeg-turbo | 3.1.2 | IJG (libjpeg), BSD-3-Clause (TurboJPEG), Zlib (SIMD) | https://github.com/libjpeg-turbo/libjpeg-turbo/releases/download/3.1.2 |
| libcurl | 8.20.0 | curl | https://curl.se/download |
| libffi | 3.4.8 | MIT | https://github.com/libffi/libffi/releases/download/v3.4.8 |
| libglib2 | 2.86.5 | LGPL-2.1+ | https://download.gnome.org/sources/glib/2.86 |
| libnl | 3.11.0 | LGPL-2.1+ | https://github.com/thom311/libnl/releases/download/libnl3_11_0 |
| libopenssl | 3.6.2 | Apache-2.0 | https://github.com/openssl/openssl/releases/download/openssl-3.6.2 |
| libpng | 1.6.58 | Libpng-2.0 | https://downloads.sourceforge.net/project/libpng/libpng16/1.6.58 |
| libxcrypt | 4.5.2 | LGPL-2.1+ | https://github.com/besser82/libxcrypt/releases/download/v4.5.2 |
| libzlib | 1.3.2 | Zlib | https://www.zlib.net |
| linux-headers | 4.9.337 | GPL-2.0 | https://cdn.kernel.org/pub/linux/kernel/v4.x |
| ncurses | 6.6-20251231 | MIT with advertising clause | https://github.com/ThomasDickey/ncurses-snapshots/archive/v6_6_20251231 |
| pcre2 | 10.47 | BSD-3-Clause | https://github.com/PCRE2Project/pcre2/releases/download/pcre2-10.47 |
| pvr-ge8300 | 1.11.5516664 | PROPRIETARY | Imagination Technologies: closed, not distributed on its own (see THIRD-PARTY.md) |
| readline | 8.3 | GPL-3.0+ | https://ftpmirror.gnu.org/readline |
| sbc | 2.1 | LGPL-2.1+ (library) | https://cdn.kernel.org/pub/linux/bluetooth |
| sdl2 | 2.32.10 | Zlib | http://www.libsdl.org/release |
| sdl2_image | 2.8.12 | Zlib | http://www.libsdl.org/projects/SDL_image/release |
| sdl2_ttf | 2.24.0 | Zlib | http://www.libsdl.org/projects/SDL_ttf/release |
| splash | 1.0 | GPL-3.0+ | plastron, https://github.com/ericreinsmidt/plastron |
| sqlite | 3.51.3 | blessing | https://www.sqlite.org/2026 |
| tortos | from its repository | GPL-3.0+ | TortOS, https://github.com/ericreinsmidt/TortOS |
| tzdata | 2026b | Public domain | https://www.iana.org/time-zones/repository/releases |
| usbrole | 1.0 | GPL-3.0+ | plastron, https://github.com/ericreinsmidt/plastron |
| util-linux | 2.41.4 | GPL-2.0+, BSD-4-Clause, LGPL-2.1+ (libblkid, libfdisk, libmount), BSD-3-Clause (libuuid), BSD-2-Clause (xxhash), ISC (rfkill), MIT (hardlink, flock) | https://cdn.kernel.org/pub/linux/utils/util-linux/v2.41 |
| wpa_supplicant | 2.11 | BSD-3-Clause | http://w1.fi/releases |
| xr829-firmware | sonic-pad-7f37a7f | PROPRIETARY | XRadio: closed, not distributed on its own (see THIRD-PARTY.md) |
