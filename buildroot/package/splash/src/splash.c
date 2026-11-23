/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * splash: TortOS's boot animation on the Pixel 2, from the moment the panel
 * lights until TortOS is ready.
 *
 * The frames are TortOS's own boot video (res/boot/tortos-fly.mp4: the
 * wordmark from the first frame, and the turtle shooting across above it with
 * his speed bars), turned onto the portrait panel and run-length encoded
 * ahead of time by scripts/make-splash-frames.py, so nothing is decoded here
 * but the runs.
 *
 * It plays at the video's own rate and never holds anything up: TortOS starts
 * alongside it, and when TortOS has its first frame ready it sends SIGUSR1.
 * The splash stops on the frame it is showing, lets go of the display, and
 * keeps that frame up until TortOS's replaces it. If the animation finishes
 * first, the logo simply stays.
 *
 * The frames are read and the first one unpacked before the display is
 * opened: opening it waits until the kernel has finished powering the panel
 * up, and reading them after that wait put 50 to 150 ms between the panel
 * being ready and the picture.
 *
 * Logs "splash: panel lit at ... s", which is how the boot's first picture is
 * timed, the times of its own steps, and where it stopped.
 */
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <xf86drm.h>
#include <xf86drmMode.h>

#define FRAMES     "/usr/share/splash/frames.bin"
#define BACKGROUND 0xff111310   /* the Brick's boot screen, if there are no frames */

static volatile sig_atomic_t stop;

static void on_stop(int sig) { (void)sig; stop = 1; }

/* Seconds since the kernel started, as the kernel log counts them */
static double since_boot(void)
{
	struct timespec now;

	clock_gettime(CLOCK_BOOTTIME, &now);
	return now.tv_sec + now.tv_nsec / 1e9;
}

/* A line in the kernel log, where boot timing is read from */
static void log_to_kernel(const char *text)
{
	int fd = open("/dev/kmsg", O_WRONLY | O_CLOEXEC);

	if (fd >= 0) {
		if (write(fd, text, strlen(text)) < 0) { /* a missing line is not fatal */ }
		close(fd);
	}
}

/* The frames file, mapped: header, offset table, then the runs */
static const uint8_t *frames;
static size_t frames_size;
static unsigned frame_count, fps, frame_w, frame_h;

static int frames_open(void)
{
	struct stat st;
	int fd = open(FRAMES, O_RDONLY | O_CLOEXEC);

	if (fd < 0 || fstat(fd, &st) < 0 || st.st_size < 12) return -1;
	frames = mmap(NULL, st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
	close(fd);
	if (frames == MAP_FAILED) return -1;
	/* All of it off the card now, in the background, not a frame at a time
	 * as the animation reaches each */
	madvise((void *)frames, st.st_size, MADV_WILLNEED);
	if (memcmp(frames, "TSPL", 4)) return -1;
	frames_size = st.st_size;
	frame_w = frames[4] | frames[5] << 8;
	frame_h = frames[6] | frames[7] << 8;
	frame_count = frames[8] | frames[9] << 8;
	fps = frames[10] | frames[11] << 8;
	return frame_count && fps ? 0 : -1;
}

static uint32_t get32(const uint8_t *p)
{
	return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24;
}

/* One frame's runs into ordinary memory, row by row against the dumb
 * buffer's pitch. Ordinary memory and one copy after, because the buffer the
 * display reads is uncached and writing it piecemeal is slow. */
static void frame_decode(unsigned n, uint32_t *out, uint32_t pitch_px)
{
	uint32_t start = get32(frames + 12 + 4 * n);
	uint32_t end = n + 1 < frame_count ? get32(frames + 12 + 4 * (n + 1)) : frames_size;
	uint32_t x = 0, y = 0;

	for (const uint8_t *p = frames + start; p + 8 <= frames + end && y < frame_h; p += 8) {
		uint32_t count = get32(p), color = get32(p + 4);

		while (count--) {
			out[y * pitch_px + x] = color;
			if (++x == frame_w) { x = 0; y++; }
		}
	}
}

struct buffer {
	uint32_t handle;
	uint32_t fb;
	uint32_t *map;
};

static int buffer_create(int fd, uint32_t width, uint32_t height, struct buffer *b,
			 uint32_t *pitch, uint64_t *size)
{
	struct drm_mode_create_dumb create = {
		.width = width, .height = height, .bpp = 32
	};

	if (drmIoctl(fd, DRM_IOCTL_MODE_CREATE_DUMB, &create)) return -1;
	b->handle = create.handle;
	if (drmModeAddFB(fd, width, height, 24, 32, create.pitch,
			 create.handle, &b->fb)) return -1;
	struct drm_mode_map_dumb map = { .handle = create.handle };
	if (drmIoctl(fd, DRM_IOCTL_MODE_MAP_DUMB, &map)) return -1;
	b->map = mmap(NULL, create.size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, map.offset);
	if (b->map == MAP_FAILED) return -1;
	*pitch = create.pitch;
	*size = create.size;
	return 0;
}

static void buffer_destroy(int fd, struct buffer *b, uint64_t size)
{
	struct drm_mode_destroy_dumb destroy = { .handle = b->handle };

	munmap(b->map, size);
	drmModeRmFB(fd, b->fb);
	drmIoctl(fd, DRM_IOCTL_MODE_DESTROY_DUMB, &destroy);
}

/* Two buffers of this size and ordinary memory to unpack into; 0 when ready */
static int picture_create(int fd, uint32_t width, uint32_t height, struct buffer buf[2],
			  uint32_t *pitch, uint64_t *size, uint32_t **pixels)
{
	if (buffer_create(fd, width, height, &buf[0], pitch, size) ||
	    buffer_create(fd, width, height, &buf[1], pitch, size))
		return -1;
	*pixels = malloc(*size);
	return *pixels ? 0 : -1;
}

/*
 * The panel's color correction, in the display controller's gamma table.
 *
 * The Pixel 2's panel shows red and green too strong in the low and middle
 * range: beside the Brick, red came out orange, grass yellow and blue water
 * cyan. The panel's own init sequence is GKD's, byte for byte, so this is the
 * panel itself, and others had noticed it on the stock system too. Set by eye
 * against the Brick on 2026-10-02, curves A/B'd on the device: out = in ^ e
 * per channel, with red and green at 1.5 and blue left alone. Harder cuts
 * dulled the greens; more saturation (the controller's BCSH block) made it
 * worse.
 *
 * Loaded just after the first frame is lit. Loading the table means turning it
 * off and waiting for the hardware to say so at the next refresh, a frame's
 * wait: before the first mode-set it lit the panel 17 ms later on every boot
 * measured. After it, the wait falls inside the gap before the animation's
 * second frame, and only the first frame, mostly background, goes uncorrected.
 * Later mode-sets keep the table, so TortOS and Diatom never touch it. A
 * kernel without the table (no gamma size) leaves the colors as the panel has
 * them.
 */
#define GAMMA_RED   1.5
#define GAMMA_GREEN 1.5
#define GAMMA_BLUE  1.0

static void gamma_set(int fd, uint32_t crtc)
{
	drmModeCrtc *c = drmModeGetCrtc(fd, crtc);
	int size = c ? c->gamma_size : 0;

	drmModeFreeCrtc(c);
	if (size < 2 || size > 4096) return;

	uint16_t red[size], green[size], blue[size];
	for (int i = 0; i < size; i++) {
		double x = (double)i / (size - 1);

		red[i]   = 65535 * pow(x, GAMMA_RED) + 0.5;
		green[i] = 65535 * pow(x, GAMMA_GREEN) + 0.5;
		blue[i]  = 65535 * pow(x, GAMMA_BLUE) + 0.5;
	}
	if (drmModeCrtcSetGamma(fd, crtc, size, red, green, blue))
		perror("splash: gamma");
}

static void flip_done(int fd, unsigned seq, unsigned sec, unsigned usec, void *data)
{
	(void)fd; (void)seq; (void)sec; (void)usec;
	*(int *)data = 1;
}

int main(void)
{
	struct sigaction sa = { .sa_handler = on_stop };
	double t_main = since_boot();

	/* No SA_RESTART: a wait in progress returns, and the loop sees the flag */
	sigaction(SIGUSR1, &sa, NULL);

	/*
	 * The frames first, and the first of them unpacked into ordinary
	 * memory, before the display is opened: opening it waits until the
	 * kernel has finished powering the panel up, about 0.6 s after it
	 * starts, and the frames take about 50 ms to come off the card. Tightly
	 * packed, as the buffer's pitch isn't known until there is a buffer.
	 */
	int animated = frames_open() == 0;
	uint32_t *first = NULL;
	if (animated) {
		first = malloc((size_t)frame_w * frame_h * 4);
		if (first)
			frame_decode(0, first, frame_w);
		else
			animated = 0;
	}
	double t_frames = since_boot();

	/* Waits here until the kernel has the panel powered up */
	int fd = open("/dev/dri/card0", O_RDWR | O_CLOEXEC);
	if (fd < 0) {
		perror("splash: /dev/dri/card0");
		return 1;
	}
	double t_open = since_boot();

	/*
	 * Two buffers of the frames' own size, and the first frame into the
	 * first. The panel's size isn't asked for yet, so if it turns out not
	 * to be the frames', this is let go below.
	 */
	struct buffer buf[2];
	uint32_t pitch = 0;
	uint64_t size = 0;
	uint32_t *pixels = NULL;
	animated = animated &&
		   picture_create(fd, frame_w, frame_h, buf, &pitch, &size, &pixels) == 0;
	if (animated) {
		for (uint32_t y = 0; y < frame_h; y++)
			memcpy(buf[0].map + (size_t)y * (pitch / 4), first + (size_t)y * frame_w,
			       (size_t)frame_w * 4);
	}
	free(first);

	drmModeRes *res = drmModeGetResources(fd);
	drmModeConnector *conn = NULL;
	for (int i = 0; res && i < res->count_connectors; i++) {
		conn = drmModeGetConnector(fd, res->connectors[i]);
		if (conn && conn->connection == DRM_MODE_CONNECTED && conn->count_modes)
			break;
		drmModeFreeConnector(conn);
		conn = NULL;
	}
	if (!conn || !res->count_crtcs) {
		fprintf(stderr, "splash: no connected display\n");
		return 1;
	}
	drmModeModeInfo mode = conn->modes[0];
	uint32_t crtc = res->crtcs[0];

	/* The frames, or the plain boot color if they are missing or do not fit
	 * the panel: a picture either way. */
	if (animated && (frame_w != mode.hdisplay || frame_h != mode.vdisplay)) {
		buffer_destroy(fd, &buf[0], size);
		buffer_destroy(fd, &buf[1], size);
		free(pixels);
		animated = 0;
	}
	if (!animated) {
		if (picture_create(fd, mode.hdisplay, mode.vdisplay, buf, &pitch, &size,
				   &pixels)) {
			perror("splash: buffers");
			return 1;
		}
		for (uint64_t i = 0; i < size / 4; i++) pixels[i] = BACKGROUND;
		frame_count = 1;
		memcpy(buf[0].map, pixels, size);
	}

	double started = since_boot();
	if (drmModeSetCrtc(fd, crtc, buf[0].fb, 0, 0, &conn->connector_id, 1, &mode)) {
		perror("splash: set mode");
		return 1;
	}
	double lit = since_boot();
	char line[160];
	snprintf(line, sizeof(line), "splash: panel lit at %.3f s, the mode-set took %.0f ms\n",
		 lit, (lit - started) * 1000);
	log_to_kernel(line);
	snprintf(line, sizeof(line), "splash: started at %.3f s, frames ready %.3f, "
		 "display opened %.3f\n", t_main, t_frames, t_open);
	log_to_kernel(line);

	/* After the first frame, not before: see gamma_set */
	gamma_set(fd, crtc);

	/* The rest of the frames at the video's rate, each on its own deadline
	 * from the first, so a late frame does not push every later one back. */
	unsigned shown = 0;
	drmEventContext ev = { .version = 2, .page_flip_handler = flip_done };
	for (unsigned n = 1; n < frame_count && !stop; n++) {
		struct buffer *next = &buf[n & 1];
		double due = lit + (double)n / fps;

		frame_decode(n, pixels, pitch / 4);
		memcpy(next->map, pixels, size);
		while (!stop) {
			double wait = due - since_boot();
			if (wait <= 0) break;
			struct timespec t = { (time_t)wait, (long)((wait - (time_t)wait) * 1e9) };
			nanosleep(&t, NULL);
		}
		if (stop) break;
		int flipped = 0;
		if (drmModePageFlip(fd, crtc, next->fb, DRM_MODE_PAGE_FLIP_EVENT, &flipped))
			break;
		/* Until it is on glass: a flip still queued when TortOS takes the
		 * display would come back busy on its side. */
		while (!flipped) {
			if (drmHandleEvent(fd, &ev) && errno != EINTR) break;
		}
		shown = n;
	}

	/*
	 * Let go of the display but keep the picture: dropping DRM master leaves
	 * the mode and the frame on screen, so TortOS can take the display and
	 * replace the picture directly, with nothing in between. Exiting would
	 * free the framebuffers and blank the panel.
	 */
	drmDropMaster(fd);
	snprintf(line, sizeof(line), "splash: %s at frame %u of %u, %.3f s\n",
		 stop ? "stopped for TortOS" : "finished", shown, frame_count, since_boot());
	log_to_kernel(line);

	/* The picture lasts as long as the buffer, so stay */
	for (;;)
		pause();
}
