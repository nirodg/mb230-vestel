/* stage1/launcher/wdt_native.c — native PLAT_WDT / STBC watchdog keeper (no NDAL).
 *
 * RE finding (Ghidra decomp of libNDAL_EX.so NDAL_VideoExt_STBC_FreshWDT) +
 * on-device hold test: the stock aurora kicks the platform watchdog (kernel
 * thread [PLAT_WDT]) with a V4L2 extended-control ioctl on /dev/video28:
 *   ioctl(fd, 0xc0185647 /* G_EXT_CTRLS */, {ctrl_class=0x0f170000, count=1,
 *        controls=[{id=0x0f170f0e, size=1, ptr->0}]})
 *
 * VERIFIED: killing aurora + running this keeper on /dev/video28 keeps the TV
 * up past the ~120s watchdog window (uptime continued 138s -> 319s). The
 * control also "exists" on /dev/ntkstbc + /dev/ndp_hwmem, but kicking only
 * those does NOT hold the WDT — /dev/video28 is the real STBC node.
 *
 * This keeper does exactly that, directly — no libNDAL, no aurora.
 *
 * Build (static):
 *   docker run --rm --network host -v "$PWD":/w -w /w ubuntu:16.04 sh -c \
 *     'apt-get update -qq && apt-get install -y -qq gcc-arm-linux-gnueabihf && \
 *      arm-linux-gnueabihf-gcc -O2 -marm -mfloat-abi=hard -static wdt_native.c \
 *      -o wdt_native && arm-linux-gnueabihf-strip wdt_native'
 */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <sys/ioctl.h>

typedef unsigned int u32;
typedef int s32;

/* v4l2_ext_control (20 bytes, standard/__packed layout). */
struct v4l2_ext_control {
    u32 id; u32 size; u32 reserved2[1];
    union { s32 value; long long value64; void *ptr; };
};
/* v4l2_ext_controls (24 bytes, modern layout w/ request_fd). */
struct v4l2_ext_controls {
    u32 ctrl_class; u32 count; u32 error_idx; s32 request_fd;
    u32 reserved[1]; struct v4l2_ext_control *controls;
};

#define VIDIOC_G_EXT_CTRLS 0xc0185647u   /* FreshWDT/StopWDT use this (nr 71) */
#define STBC_FRESH_WDT     0x0f170f0eu
#define STBC_CLASS         0x0f170000u

static volatile sig_atomic_t g_run = 1;
static void on_sig(int s){ (void)s; g_run = 0; }

int main(int argc, char **argv)
{
    int do_kick = 0, interval = 1000, max = -1;
    const char *dev = "/dev/video28";
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--kick")) do_kick = 1;
        else if (!strcmp(argv[i], "--once")) { do_kick = 1; max = 1; }
        else if (!strcmp(argv[i], "--max") && i + 1 < argc) { do_kick = 1; max = atoi(argv[++i]); }
        else if (!strcmp(argv[i], "--interval-ms") && i + 1 < argc) interval = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--dev") && i + 1 < argc) dev = argv[++i];
    }
    signal(SIGINT, on_sig); signal(SIGTERM, on_sig);

    int fd = open(dev, O_RDWR | O_NONBLOCK);
    if (fd < 0) { printf("open %s failed: %s\n", dev, strerror(errno)); return 1; }
    printf("opened %s fd=%d\n", dev, fd);

    if (!do_kick) { printf("probe only (no WDT kick). use --kick to loop FreshWDT.\n"); return 0; }

    long k = 0, errs = 0;
    while (g_run && (max < 0 || k < max)) {
        /* FreshWDT is a size=1 pointer control (points to a zero byte), per
         * the libNDAL_EX decomp — not a scalar value control. */
        unsigned char val = 0;
        struct v4l2_ext_control c; memset(&c, 0, sizeof(c));
        c.id = STBC_FRESH_WDT; c.size = 1; c.ptr = &val;
        struct v4l2_ext_controls ec; memset(&ec, 0, sizeof(ec));
        ec.ctrl_class = STBC_CLASS; ec.count = 1; ec.controls = &c;
        int r = ioctl(fd, VIDIOC_G_EXT_CTRLS, &ec);
        if (r != 0) errs++;
        if (k < 5 || k % 30 == 0 || r != 0)
            printf("kick#%ld ioctl=%d errs=%ld\n", k, r, errs);
        k++;
        usleep(interval * 1000);
    }
    printf("stopped kicks=%ld errs=%ld\n", k, errs);
    close(fd);
    return 0;
}
