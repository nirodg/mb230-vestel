/* stage1/launcher/wdt_find.c — locate the real STBC WDT device.
 *
 * aurora keeps /dev/video10 (fd 47) and /dev/video24 (fd 7) open (not /dev/ntkstbc).
 * libNDAL_EX's FreshWDT sends ioctl(0xc0185647 = G_EXT_CTRLS, ctrl_class=0xf170000,
 * ctrl id=0xf170f0e, size=1) to the fd chosen by NDAL_VideoExt_OpenDevice.
 *
 * This probe opens every candidate and reports the FreshWDT ioctl return code
 * (and the QUERYCTRL result for the control) so we can tell which node is the
 * real STBC (accepts the control) vs a stub.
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

#define G_EXT_CTRLS     0xc0185647u   /* _IOWR('V',71,24) */
#define S_EXT_CTRLS     0xc0185648u   /* _IOWR('V',72,24) */
#define STBC_CLASS      0x0f170000u
#define STBC_FRESH_WDT  0x0f170f0eu

struct v4l2_queryctrl { u32 id; u32 type; unsigned char name[32];
    s32 minimum, maximum, step, default_value; u32 flags, reserved[2]; };
#define VIDIOC_QUERYCTRL _IOWR('V', 36, struct v4l2_queryctrl)

static void probe(const char *path)
{
    int fd = open(path, O_RDWR | O_NONBLOCK);
    if (fd < 0) { printf("%-18s open FAIL %s\n", path, strerror(errno)); return; }

    /* QUERYCTRL of the FreshWDT control */
    struct v4l2_queryctrl q; memset(&q, 0, sizeof(q)); q.id = STBC_FRESH_WDT;
    int qr = ioctl(fd, VIDIOC_QUERYCTRL, &q);

    /* FreshWDT kick via G_EXT_CTRLS */
    unsigned char val = 0;
    struct v4l2_ext_control c; memset(&c, 0, sizeof(c));
    c.id = STBC_FRESH_WDT; c.size = 1; c.ptr = &val;
    struct v4l2_ext_controls ec; memset(&ec, 0, sizeof(ec));
    ec.ctrl_class = STBC_CLASS; ec.count = 1; ec.controls = &c;
    int gr = ioctl(fd, G_EXT_CTRLS, &ec);

    /* FreshWDT via S_EXT_CTRLS too (SetWDT uses 0xc0185648) */
    int sr = ioctl(fd, S_EXT_CTRLS, &ec);

    printf("%-18s QUERYCTRL=%d(%s) G_EXT=%d(%s) S_EXT=%d(%s)\n", path,
           qr, qr == 0 ? "ok" : strerror(errno),
           gr, gr == 0 ? "ok" : strerror(errno),
           sr, sr == 0 ? "ok" : strerror(errno));
    close(fd);
}

int main(void)
{
    const char *devs[] = {
        "/dev/video10", "/dev/video11", "/dev/video20", "/dev/video21",
        "/dev/video24", "/dev/video28", "/dev/video30", "/dev/video40",
        "/dev/video60", "/dev/video61", "/dev/video66",
        "/dev/ndp_hwmem", "/dev/ndppq", "/dev/ntkstbc", "/dev/ntksys",
    };
    for (unsigned i = 0; i < sizeof(devs)/sizeof(devs[0]); i++)
        probe(devs[i]);
    return 0;
}
