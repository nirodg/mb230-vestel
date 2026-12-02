/* stage1/launcher/wdt_multi.c — kick the STBC FreshWDT on several candidate
 * devices at once, to definitively locate the real STBC node (T3).
 *
 * FreshWDT (libNDAL_EX): ioctl(fd, 0xc0185647 (G_EXT_CTRLS), {ctrl_class=
 * 0xf170000, count=1, controls=[{id=0xf170f0e, size=1, ptr->0}]}).
 *
 * Build: static, same toolchain as wdt_native.c.
 */
#define _GNU_SOURCE
#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <sys/ioctl.h>

typedef unsigned int u32;
typedef int s32;

struct v4l2_ext_control {
    u32 id; u32 size; u32 reserved2[1];
    union { s32 value; long long value64; void *ptr; };
};
struct v4l2_ext_controls {
    u32 ctrl_class; u32 count; u32 error_idx; s32 request_fd;
    u32 reserved[1]; struct v4l2_ext_control *controls;
};

#define G_EXT_CTRLS    0xc0185647u
#define STBC_FRESH_WDT 0x0f170f0eu
#define STBC_CLASS     0x0f170000u

static const char *DEVS[] = {
    "/dev/video28", "/dev/video30", "/dev/ndp_hwmem", "/dev/ntkstbc",
};

static int kick(int fd, unsigned char *val)
{
    struct v4l2_ext_control c; memset(&c, 0, sizeof(c));
    c.id = STBC_FRESH_WDT; c.size = 1; c.ptr = val;
    struct v4l2_ext_controls ec; memset(&ec, 0, sizeof(ec));
    ec.ctrl_class = STBC_CLASS; ec.count = 1; ec.controls = &c;
    return ioctl(fd, G_EXT_CTRLS, &ec);
}

int main(void)
{
    int fds[4]; unsigned char val = 0;
    int n = 0;
    for (int i = 0; i < 4; i++) {
        fds[i] = open(DEVS[i], O_RDWR | O_NONBLOCK);
        if (fds[i] >= 0) { printf("open %s fd=%d\n", DEVS[i], fds[i]); n++; }
        else printf("open %s FAIL %s\n", DEVS[i], strerror(errno));
    }
    if (n == 0) return 1;
    long k = 0;
    while (1) {
        for (int i = 0; i < 4; i++)
            if (fds[i] >= 0) kick(fds[i], &val);
        if (k % 5 == 0) printf("kicked #%ld on %d devices\n", k, n);
        k++;
        usleep(1000 * 1000);
    }
    return 0;
}
