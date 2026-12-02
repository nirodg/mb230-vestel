/* stage1/launcher/wdt_native.c — native MCU/STBC watchdog keeper (no NDAL).
 *
 * RE finding (Ghidra decomp of libNDAL_EX.so): the stock aurora kicks the MCU
 * watchdog with a V4L2-style extended-control ioctl on /dev/ntkstbc:
 *   ioctl(fd, VIDIOC_S_EXT_CTRLS, {ctrl_class=0x0f170000, count=1,
 *        controls=[{id=0x0f170f0e, value=0}]})
 * wdt_probe confirmed /dev/ntkstbc (and /dev/ndp_hwmem) own control 0x0f170f0e.
 *
 * This keeper does exactly that, directly — no libNDAL, no aurora. Default is
 * probe-only (read-only QUERYCTRL). --kick loops the FreshWDT ioctl.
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

struct v4l2_ext_control { u32 id; u32 size; u32 reserved2; union { u32 value; void *ptr; }; };
struct v4l2_ext_controls { u32 ctrl_class; u32 count; u32 error_idx;
                           u32 reserved[2]; struct v4l2_ext_control *controls; };

#define VIDIOC_S_EXT_CTRLS 0xc0185647u
#define STBC_FRESH_WDT     0x0f170f0eu
#define STBC_CLASS         0x0f170000u

static volatile sig_atomic_t g_run = 1;
static void on_sig(int s){ (void)s; g_run = 0; }

int main(int argc, char **argv)
{
    int do_kick = 0, interval = 1000, max = -1;
    const char *dev = "/dev/ntkstbc";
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
        int r = ioctl(fd, VIDIOC_S_EXT_CTRLS, &ec);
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
