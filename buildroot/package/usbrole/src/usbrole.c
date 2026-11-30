/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * usbrole: the USB port is a host while something that wants power is
 * plugged into it, and a device otherwise.
 *
 * The Pixel 2's one USB-C port is both: a device to a computer (charging, and
 * the networking development runs over) and a host to a USB-C DAC. The USB
 * PHY tells them apart by the ID pin and reports it as its extcon's USB-HOST
 * cable, but nothing in the kernel acts on it: the dwc2 controller takes its
 * role from the role switch. This sets the role from the pin, once at startup
 * and then on every change, as ROCKNIX does on this device. It sleeps on the
 * kernel's uevents in between.
 *
 * It asks for host only while USB-HOST reads 1, so the port never supplies
 * power while a computer or a charger is powering it, which ROCKNIX warns can
 * damage the board.
 *
 * The TrimUI Brick's port is the same two things, told apart by its power
 * chip, whose driver keeps the same USB-HOST cable (kernel patch 0052). Its
 * kernel has no role switch: the port's two host controllers each have a
 * switch of their own, and their drivers and USB sound's are modules that a
 * boot without a DAC never loads, so here they are loaded by name, in order,
 * the first time a DAC goes in. The kernel itself keeps the port's 5 V from
 * anything that isn't asking for it, and turns it off when the plug comes
 * out, whatever this does.
 *
 * And when a DAC's sound card appears, it turns the DAC's own playback volume
 * to full: the volume the player moves is a software one in front of it
 * (asound.conf's pcm.usb), the same for every DAC.
 *
 * And it loads the driver for anything plugged in that has one as a module,
 * by the alias the kernel gives the device, as udev would: a USB Wi-Fi
 * adapter's, whose driver and wireless stack are modules so a boot without
 * one starts none of it. Everything else here is built in, and modprobe
 * finds nothing to load for it.
 */
#include <dirent.h>
#include <fcntl.h>
#include <linux/netlink.h>
#include <signal.h>
#include <sound/asound.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <unistd.h>

/* Room for a directory name of the most a name can be, 255 */
static char host_state[320];   /* the USB-HOST cable's state file */
static char role_file[320];    /* the role switch */

/* The Brick: its host controllers' switches, and the modules behind them */
#define BRICK_EHCI "/sys/devices/platform/soc/5101000.ehci0-controller"
#define BRICK_OHCI "/sys/devices/platform/soc/5101000.ohci0-controller"
#define BRICK_MODULES "/usr/lib/brick"
static int brick;

static void log_to_kernel(const char *text)
{
	int fd = open("/dev/kmsg", O_WRONLY | O_CLOEXEC);

	if (fd >= 0) {
		if (write(fd, text, strlen(text)) < 0) { /* nowhere to say so */ }
		close(fd);
	}
}

static int read_line(const char *path, char *out, size_t n)
{
	int fd = open(path, O_RDONLY | O_CLOEXEC);
	ssize_t got;

	if (fd < 0)
		return -1;
	got = read(fd, out, n - 1);
	close(fd);
	if (got < 0)
		return -1;
	out[got] = '\0';
	out[strcspn(out, "\n")] = '\0';
	return 0;
}

/* The USB-HOST cable, among every extcon's cables, and the role switch */
static int find_files(void)
{
	DIR *d;
	struct dirent *e;

	if ((d = opendir("/sys/class/extcon"))) {
		while ((e = readdir(d)) && !host_state[0]) {
			for (int i = 0; i < 16; i++) {
				char path[320], name[32];

				snprintf(path, sizeof path, "/sys/class/extcon/%s/cable.%d/name",
				         e->d_name, i);
				if (read_line(path, name, sizeof name) < 0)
					break;
				/* "USB_HOST" to the Brick's Linux 4.9 */
				if (strcmp(name, "USB-HOST") && strcmp(name, "USB_HOST"))
					continue;
				snprintf(host_state, sizeof host_state,
				         "/sys/class/extcon/%s/cable.%d/state", e->d_name, i);
				break;
			}
		}
		closedir(d);
	}
	if ((d = opendir("/sys/class/usb_role"))) {
		while ((e = readdir(d)) && !role_file[0]) {
			if (e->d_name[0] == '.')
				continue;
			snprintf(role_file, sizeof role_file, "/sys/class/usb_role/%s/role",
			         e->d_name);
		}
		closedir(d);
	}
	brick = !role_file[0] && access(BRICK_EHCI, F_OK) == 0;
	return host_state[0] && (role_file[0] || brick) ? 0 : -1;
}

/* One of the Brick's modules, by its file. Already loaded is fine. */
static void brick_load(const char *name)
{
	char path[128];
	int fd;

	snprintf(path, sizeof path, BRICK_MODULES "/%s.ko", name);
	fd = open(path, O_RDONLY | O_CLOEXEC);
	if (fd < 0)
		return;
	syscall(SYS_finit_module, fd, "", 0);
	close(fd);
}

static void brick_switch(const char *file, const char *value)
{
	int fd = open(file, O_WRONLY | O_CLOEXEC);

	if (fd < 0)
		return;
	if (write(fd, value, 1) < 0) { /* the kernel's log says why */ }
	close(fd);
}

/* The Brick's host side on or off. Its switch reads "ehci:0, probe:1" while
 * the controller runs, and isn't there before its module is loaded. */
static void brick_follow(int want_host)
{
	char now[64] = "";
	int is_host;

	read_line(BRICK_EHCI "/ehci_enable", now, sizeof now);
	is_host = strstr(now, "probe:1") != NULL;
	if (want_host == is_host)
		return;
	if (want_host) {
		static const char *const modules[] = {
			"sunxi_hci", "ehci-hcd", "ohci-hcd", "snd-hwdep",
			"snd-rawmidi", "snd-usbmidi-lib", "snd-usb-audio",
		};

		for (unsigned int i = 0; i < sizeof modules / sizeof *modules; i++)
			brick_load(modules[i]);
		brick_switch(BRICK_EHCI "/ehci_enable", "1");
		brick_switch(BRICK_OHCI "/ohci_enable", "1");
		log_to_kernel("usbrole: host, something plugged in wants power\n");
	} else {
		brick_switch(BRICK_OHCI "/ohci_enable", "0");
		brick_switch(BRICK_EHCI "/ehci_enable", "0");
		log_to_kernel("usbrole: device, nothing plugged in wants power\n");
	}
}

static void follow_pin(void)
{
	char state[8], role[16];
	const char *want;
	int fd;

	if (brick) {
		if (read_line(host_state, state, sizeof state) == 0)
			brick_follow(!strcmp(state, "1"));
		return;
	}
	if (read_line(host_state, state, sizeof state) < 0 ||
	    read_line(role_file, role, sizeof role) < 0)
		return;
	want = strcmp(state, "1") ? "device" : "host";
	if (!strcmp(role, want))
		return;
	fd = open(role_file, O_WRONLY | O_CLOEXEC);
	if (fd < 0)
		return;
	if (write(fd, want, strlen(want)) > 0)
		log_to_kernel(strcmp(want, "host") ?
		              "usbrole: device, nothing plugged in wants power\n" :
		              "usbrole: host, something plugged in wants power\n");
	close(fd);
}

/* The output's controls, "... Playback Volume" and "... Playback Switch", at
 * full and on. Not a headset's microphone monitor or sidetone, which are
 * playback controls too: full there is the room in your ears, or feedback. */
static void dac_full(int card)
{
	struct snd_ctl_elem_id ids[64];
	struct snd_ctl_elem_list list = { .space = 64, .pids = ids };
	char path[32];
	int fd, set = 0;

	snprintf(path, sizeof path, "/dev/snd/controlC%d", card);
	if ((fd = open(path, O_RDWR | O_CLOEXEC)) < 0)
		return;
	if (ioctl(fd, SNDRV_CTL_IOCTL_ELEM_LIST, &list) < 0)
		list.used = 0;
	for (unsigned int i = 0; i < list.used; i++) {
		struct snd_ctl_elem_info info = { .id = ids[i] };
		struct snd_ctl_elem_value v = { .id = ids[i] };
		const char *name = (const char *)ids[i].name;
		int volume = strstr(name, "Playback Volume") != NULL;
		int on = strstr(name, "Playback Switch") != NULL;

		if ((!volume && !on) || strstr(name, "Mic") || strstr(name, "Sidetone") ||
		    strstr(name, "Monitor"))
			continue;
		if (ioctl(fd, SNDRV_CTL_IOCTL_ELEM_INFO, &info) < 0 ||
		    !(info.access & SNDRV_CTL_ELEM_ACCESS_WRITE) ||
		    info.type != (volume ? SNDRV_CTL_ELEM_TYPE_INTEGER
		                         : SNDRV_CTL_ELEM_TYPE_BOOLEAN))
			continue;
		for (unsigned int c = 0; c < info.count && c < 128; c++)
			v.value.integer.value[c] = volume ? info.value.integer.max : 1;
		if (ioctl(fd, SNDRV_CTL_IOCTL_ELEM_WRITE, &v) >= 0)
			set++;
	}
	close(fd);
	if (set) {
		char text[64];

		snprintf(text, sizeof text, "usbrole: card %d's playback at full\n", card);
		log_to_kernel(text);
	}
}

/* The driver for a device, by its alias ("usb:v0BDAp8179..."). Not waited
 * for: SIGCHLD is ignored, so nothing has to reap it. */
static void load_driver(const char *alias)
{
	if (strncmp(alias, "usb:", 4) || fork() != 0)
		return;
	execl("/sbin/modprobe", "modprobe", "-q", alias, (char *)NULL);
	_exit(127);
}

/* Devices plugged in before this started: the boot's own events came before
 * there was anyone to hear them */
static void load_present(void)
{
	DIR *d = opendir("/sys/bus/usb/devices");
	struct dirent *e;

	if (!d)
		return;
	while ((e = readdir(d))) {
		char path[320], alias[256];

		if (e->d_name[0] == '.')
			continue;
		snprintf(path, sizeof path, "/sys/bus/usb/devices/%s/modalias", e->d_name);
		if (read_line(path, alias, sizeof alias) == 0)
			load_driver(alias);
	}
	closedir(d);
}

int main(void)
{
	struct sockaddr_nl addr = { .nl_family = AF_NETLINK, .nl_groups = 1 };
	char msg[4096];
	int sock;

	if (find_files() < 0) {
		log_to_kernel("usbrole: no USB-HOST cable or no role switch\n");
		/* init respawns us; don't spin */
		sleep(10);
		return 1;
	}
	sock = socket(AF_NETLINK, SOCK_DGRAM | SOCK_CLOEXEC, NETLINK_KOBJECT_UEVENT);
	if (sock < 0 || bind(sock, (struct sockaddr *)&addr, sizeof addr) < 0) {
		log_to_kernel("usbrole: can't listen for the kernel's events\n");
		sleep(10);
		return 1;
	}

	signal(SIGCHLD, SIG_IGN);
	follow_pin();
	/* A DAC already in, if init restarted us. Card 0 is the device's own. */
	for (int card = 1; card < 8; card++)
		dac_full(card);
	load_present();
	/* The PHY's extcon announces each change of its cables as a uevent:
	 * "change@/devices/.../extcon/extcon0". A sound card's controls arrive
	 * as "add@/devices/.../sound/card1/controlC1", the node already made. */
	for (;;) {
		ssize_t got = recv(sock, msg, sizeof msg - 1, 0);
		const char *last;

		if (got <= 0)
			continue;
		msg[got] = '\0';
		last = strrchr(msg, '/');
		if (strstr(msg, "/extcon/"))
			follow_pin();
		else if (!strncmp(msg, "add@", 4) && last && !strncmp(last, "/controlC", 9) &&
		         atoi(last + 9) > 0)
			dac_full(atoi(last + 9));
		/* The message's fields follow its header, each ended by a 0 */
		if (!strncmp(msg, "add@", 4))
			for (const char *f = msg + strlen(msg) + 1; f < msg + got; f += strlen(f) + 1)
				if (!strncmp(f, "MODALIAS=", 9))
					load_driver(f + 9);
	}
}
