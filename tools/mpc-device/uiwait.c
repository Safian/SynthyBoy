// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
/* uiwait: sleep until the screen is where a scripted touch needs it. No fixed delays.
 *   uiwait view NAME MS         until the plugin reports the page NAME (`none`: no page of the plugin on screen); woken by inotify when the
 *                               plugin replaces its status file. Exit 0 on the page, 1 after MS.
 *   uiwait still MS CMD ARGS..  runs CMD (a touch), then follows the framebuffer the host shows, one look per vblank, until the host has
 *                               flipped and rested STILL_MS. A touch without a flip ends after NO_FLIP_MS, a moving screen after MS. Exit code of CMD.
 * Read-only on the display: GETRESOURCES / GETCRTC / WAIT_VBLANK. */
#include <drm/drm.h>
#include <drm/drm_mode.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/inotify.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define STATUS_DIR "/tmp"
#define STATUS_NAME "synthyboy-overlay-status.txt"
enum { STATUS_MAX_AGE_S = 10, STILL_MS = 100, NO_FLIP_MS = 300 };

static long long now_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000LL + t.tv_nsec / 1000000; }

static int shows(const char *name) {
    struct stat st;
    char text[512], state[128] = "", view[128] = "";
    FILE *f = fopen(STATUS_DIR "/" STATUS_NAME, "r");
    if (!f) return 0;
    const int fresh = fstat(fileno(f), &st) == 0 && time(NULL) - st.st_mtime <= STATUS_MAX_AGE_S;
    while ((!state[0] || !view[0]) && fgets(text, sizeof text, f)) {
        (void)sscanf(text, "state: %127[^\n]", state);
        (void)sscanf(text, "view: %127[^\n]", view);
    }
    fclose(f);
    if (!fresh || !state[0]) return 0;
    const int visible = strncmp(state, "visible", 7) == 0 && strcmp(view, "none") != 0;
    return strcmp(name, "none") == 0 ? !visible : visible && strcmp(view, name) == 0;
}

static int wait_view(const char *name, int limit) {
    char events[4096] __attribute__((aligned(__alignof__(struct inotify_event))));
    const long long end = now_ms() + limit;
    struct pollfd p = {.fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC), .events = POLLIN};
    if (p.fd < 0 || inotify_add_watch(p.fd, STATUS_DIR, IN_MOVED_TO | IN_CLOSE_WRITE) < 0) { perror("inotify"); return 2; }
    for (;;) {   /* the watch is set before the first look, so no change is missed */
        if (shows(name)) return 0;
        const long long left = end - now_ms();
        if (left <= 0) return 1;
        if (poll(&p, 1, (int)left) > 0) while (read(p.fd, events, sizeof events) > 0) {}
    }
}

static int card = -1;
static uint32_t pipe_flags;

/* The framebuffer the first active CRTC shows; 0 when none does. */
static uint32_t shown(void) {
    uint32_t ids[16];
    struct drm_mode_card_res r = {.count_crtcs = 16, .crtc_id_ptr = (uintptr_t)ids};
    if (ioctl(card, DRM_IOCTL_MODE_GETRESOURCES, &r)) return 0;
    for (unsigned i = 0; i < r.count_crtcs && i < 16; i++) {
        struct drm_mode_crtc c = {.crtc_id = ids[i]};
        if (ioctl(card, DRM_IOCTL_MODE_GETCRTC, &c) || !c.fb_id) continue;
        pipe_flags = (i << _DRM_VBLANK_HIGH_CRTC_SHIFT) & _DRM_VBLANK_HIGH_CRTC_MASK;
        return c.fb_id;
    }
    return 0;
}

static int run(char **argv) {
    int status = 0;
    const pid_t child = fork();
    if (child == 0) { execv(argv[0], argv); perror(argv[0]); _exit(127); }
    if (child < 0 || waitpid(child, &status, 0) < 0) { perror("run"); return 127; }
    return WIFEXITED(status) ? WEXITSTATUS(status) : 128;
}

static int still(int limit, char **argv) {
    static const char *const nodes[] = {"/dev/dri/card0", "/dev/dri/card1"};
    uint32_t last = 0;
    for (unsigned i = 0; i < 2 && !last; i++) {
        if (card >= 0) close(card);
        card = open(nodes[i], O_RDWR | O_CLOEXEC);
        last = card >= 0 ? shown() : 0;
    }
    const int done = run(argv);
    if (done) return done;
    if (!last) { fprintf(stderr, "uiwait: no active crtc\n"); return 1; }
    const long long start = now_ms();
    long long changed = 0;
    for (long long now = start; now - start < limit; now = now_ms()) {
        const uint32_t fb = shown();
        if (fb && fb != last) { last = fb; changed = now; }
        if (changed ? now - changed >= STILL_MS : now - start >= NO_FLIP_MS) return 0;
        union drm_wait_vblank v = {.request = {.type = _DRM_VBLANK_RELATIVE | pipe_flags, .sequence = 1}};
        if (ioctl(card, DRM_IOCTL_WAIT_VBLANK, &v)) usleep(16000);   /* a display without vblank events */
    }
    fprintf(stderr, "uiwait: the screen still moves\n");
    return 0;
}

int main(int argc, char **argv) {
    if (argc == 4 && !strcmp(argv[1], "view")) return wait_view(argv[2], atoi(argv[3]));
    if (argc >= 4 && !strcmp(argv[1], "still")) return still(atoi(argv[2]), argv + 3);
    fprintf(stderr, "usage: uiwait view NAME MS | still MS CMD ARGS...\n");
    return 2;
}
