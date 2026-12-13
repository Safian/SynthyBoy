// Copyright (C) 2026 Safian Szabolcs
// SPDX-License-Identifier: AGPL-3.0-or-later
/* xtouch: single-finger touch for the MPC XL (event2). usage: xtouch tap X Y [holdms] | drag X1 Y1 X2 Y2 [ms]   (X,Y = upright 1280x800 UI pixels)
 * The XL panel's touch coordinates are rotated 180 degrees against the Key 61: UI (X, Y) -> touch (sx, sy) = (799 - Y, X). */
#include <fcntl.h>
#include <linux/input.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>
static int fd; static struct input_absinfo ax, ay; static int tid = 500;
static void ev(int t, int c, int v) { struct input_event e; memset(&e, 0, sizeof e); e.type = t; e.code = c; e.value = v; if (write(fd, &e, sizeof e) != sizeof e) perror("write"); }
static void pos(double X, double Y) {
    double sx = 799.0 - Y, sy = X;
    int px = ax.minimum + (int)(sx * (ax.maximum - ax.minimum) / 799.0 + 0.5), py = ay.minimum + (int)(sy * (ay.maximum - ay.minimum) / 1279.0 + 0.5);
    ev(EV_ABS, ABS_MT_POSITION_X, px); ev(EV_ABS, ABS_MT_POSITION_Y, py); ev(EV_ABS, ABS_X, px); ev(EV_ABS, ABS_Y, py);
}
static void down(double X, double Y) { ev(EV_ABS, ABS_MT_SLOT, 0); ev(EV_ABS, ABS_MT_TRACKING_ID, tid++); pos(X, Y); ev(EV_KEY, BTN_TOUCH, 1); ev(EV_SYN, SYN_REPORT, 0); }
static void move(double X, double Y) { ev(EV_ABS, ABS_MT_SLOT, 0); pos(X, Y); ev(EV_SYN, SYN_REPORT, 0); }
static void up(void) { ev(EV_ABS, ABS_MT_SLOT, 0); ev(EV_ABS, ABS_MT_TRACKING_ID, -1); ev(EV_KEY, BTN_TOUCH, 0); ev(EV_SYN, SYN_REPORT, 0); }
int main(int argc, char **argv) {
    fd = open("/dev/input/event2", O_RDWR); if (fd < 0) { perror("event2"); return 1; }
    ioctl(fd, EVIOCGABS(ABS_MT_POSITION_X), &ax); ioctl(fd, EVIOCGABS(ABS_MT_POSITION_Y), &ay);
    if (argc >= 4 && !strcmp(argv[1], "tap")) { down(atof(argv[2]), atof(argv[3])); usleep((argc > 4 ? atoi(argv[4]) : 90) * 1000); up(); return 0; }
    if (argc >= 6 && !strcmp(argv[1], "drag")) {
        double x1 = atof(argv[2]), y1 = atof(argv[3]), x2 = atof(argv[4]), y2 = atof(argv[5]); int ms = argc > 6 ? atoi(argv[6]) : 400, n = 20;
        down(x1, y1); for (int i = 1; i <= n; i++) { usleep(ms * 1000 / n); move(x1 + (x2 - x1) * i / n, y1 + (y2 - y1) * i / n); } usleep(60000); up(); return 0; }
    fprintf(stderr, "usage\n"); return 2;
}
