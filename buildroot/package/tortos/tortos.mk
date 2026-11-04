################################################################################
#
# tortos: the launcher and Muse, from the TortOS repository
#
################################################################################

TORTOS_VERSION = local
TORTOS_SITE = /tortos
TORTOS_SITE_METHOD = local
# diatom too: its binary goes on the card with TortOS's (see the install)
TORTOS_DEPENDENCIES = sdl2 sdl2_image sdl2_ttf ffmpeg sqlite alsa-lib zlib diatom
# libdbus for btplayer, built only for the Brick (below)
TORTOS_DEPENDENCIES += $(if $(BR2_PACKAGE_PVR_GE8300),dbus)
TORTOS_LICENSE = GPL-3.0+
TORTOS_LICENSE_FILES = LICENSE THIRD-PARTY-LICENSES.md
# Its source is public (github.com/ericreinsmidt/TortOS), so legal-info names
# it rather than packing up the copy below, which is a working tree's
TORTOS_REDISTRIBUTE = NO

# The source is copied from a working tree, so what git ignores stays behind:
# build products (a Brick build among them), vendor/, the ScreenScraper pair's
# file, notes. Then the worktrees, and AUDIOBOOKS/, staging material that is
# untracked but not ignored.
TORTOS_OVERRIDE_SRCDIR_RSYNC_EXCLUSIONS = \
	--filter=:-_.gitignore --exclude=/.claude --exclude=/AUDIOBOOKS

# TortOS's own cross build (mk/cross.mk), pointed at this system's compiler
# and libraries, with the device's own file (src/device/, picked below). The
# generated ScreenScraper header first, on its own: the elf needs it and has
# no rule to make it.
#
# Into build-<device>/, never build/: the source used to be copied in whole,
# ignored files and all, so a Brick build sitting in the worktree's build/
# came along and make took its muse as up to date. The Brick's binary shipped
# as the Pixel's, caught 2026-10-01 by its size. The copy leaves build/ behind
# now (above), and a directory of its own makes sure of it.
TORTOS_BUILD_DIR = build-$(TORTOS_DEVICE)
#
# The Brick's system is the one with the Brick's GPU libraries: TortOS's
# Brick device file (src/device/brick.c) then, into build-brick/.
TORTOS_DEVICE = $(if $(BR2_PACKAGE_PVR_GE8300),brick,pixel2)
#
# The ScreenScraper pair comes from the file the Makefile mounts, read here
# in the shell so neither value is written into a command line make prints.
TORTOS_SS_ENV = /tortos-ss.env
#
# The version is TortOS's own, from its Makefile's VERSION line: cross.mk
# alone says 0.0, and the Pixel's About page did until 2026-10-03.
TORTOS_VERSION_NUMBER = $$(sed -n 's/^VERSION ?= //p' $(@D)/Makefile)
define TORTOS_BUILD_CMDS
	SS_DEVID="$$(sed -n 's/^SS_DEVID=//p' $(TORTOS_SS_ENV) 2>/dev/null | head -1)" \
	SS_DEVPASS="$$(sed -n 's/^SS_DEVPASS=//p' $(TORTOS_SS_ENV) 2>/dev/null | head -1)" \
		$(TARGET_MAKE_ENV) $(MAKE) -C $(@D) -f mk/cross.mk BUILD=$(TORTOS_BUILD_DIR) creds
	$(TARGET_MAKE_ENV) $(MAKE) -C $(@D) -f mk/cross.mk \
		CC="$(TARGET_CC)" SYSROOT="$(STAGING_DIR)" DEVICE=$(TORTOS_DEVICE) \
		BUILD=$(TORTOS_BUILD_DIR) VERSION="$(TORTOS_VERSION_NUMBER)" \
		XZ_DIR=/tortos-vendor/xz-embedded \
		$(TORTOS_BUILD_DIR)/tortos.elf $(TORTOS_BUILD_DIR)/muse \
		$(TORTOS_BUILD_DIR)/tortos-update $(TORTOS_EXTRA)
endef
#
# And on the Brick, the one with Bluetooth, btplayer (tools/btplayer.c): a
# headset's play, pause, next and previous for Muse, and its own volume,
# run from the card by /etc/init.d/bluetooth
TORTOS_EXTRA = $(if $(filter brick,$(TORTOS_DEVICE)),$(TORTOS_BUILD_DIR)/btplayer)

# TortOS runs from the card's games partition, as on the Brick, so it can be
# updated by copying files onto the card. What goes there is TortOS's own
# payload (mk/payload.sh, DEVICE=pixel2): the launcher, Muse, diatom, the
# cores, cards and fonts, and the empty Roms, Bios and Saves folders. The
# image keeps a copy in /usr/share/tortos/card, laid out as on the card, and
# /etc/init.d/tortos copies it there when the card has no TortOS, or an older
# one: the version goes in as TortOS/VERSION, which the payload writes only
# when it is given one (it was never passed before 2026-10-06).
TORTOS_CARD = $(TARGET_DIR)/usr/share/tortos/card
ifeq ($(TORTOS_DEVICE),brick)
# The Brick's: TortOS's payload for it, which /etc/init.d/tortos copies onto
# the card
define TORTOS_INSTALL_TARGET_CMDS
	DEVICE=brick OUT=$(TORTOS_CARD) VERSION="$(TORTOS_VERSION_NUMBER)" \
		TORTOS_ELF=$(@D)/$(TORTOS_BUILD_DIR)/tortos.elf \
		MUSE_ELF=$(@D)/$(TORTOS_BUILD_DIR)/muse \
		BTPLAYER_ELF=$(@D)/$(TORTOS_BUILD_DIR)/btplayer \
		DIATOM_ELF=$(DIATOM_DIR)/build/brick/diatom \
		VENDOR_DIR=/tortos-vendor \
		sh $(@D)/mk/payload.sh
endef
else
define TORTOS_INSTALL_TARGET_CMDS
	DEVICE=pixel2 OUT=$(TORTOS_CARD) VERSION="$(TORTOS_VERSION_NUMBER)" \
		TORTOS_ELF=$(@D)/$(TORTOS_BUILD_DIR)/tortos.elf \
		MUSE_ELF=$(@D)/$(TORTOS_BUILD_DIR)/muse \
		DIATOM_ELF=$(DIATOM_DIR)/build/pixel2/diatom \
		VENDOR_DIR=/tortos-vendor \
		sh $(@D)/mk/payload.sh
endef
endif

# The updater (TortOS's tools/tortos-update/, TortOS#69), on the root rather
# than the card: it runs after the card is unmounted, as init's ::restart:
# action (each board's inittab), and writes the system it was installed with.
# Static, built from TortOS's mk/cross.mk with XZ Embedded from the vendor/
# the Makefile mounts.
define TORTOS_INSTALL_UPDATER
	$(INSTALL) -D -m 0755 $(@D)/$(TORTOS_BUILD_DIR)/tortos-update $(TARGET_DIR)/usr/sbin/tortos-update
endef
TORTOS_POST_INSTALL_TARGET_HOOKS += TORTOS_INSTALL_UPDATER

# Its start and stop, the same on both devices: copied onto the card from the
# image when the card has no TortOS or an older one, launch.sh run, and at
# shutdown TortOS stopped ahead of everything else (tortos.init)
define TORTOS_INSTALL_INIT_SYSV
	$(INSTALL) -D -m 0755 $(TORTOS_PKGDIR)/tortos.init $(TARGET_DIR)/etc/init.d/tortos
endef

$(eval $(generic-package))
