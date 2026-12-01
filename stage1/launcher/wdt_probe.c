/* stage1/launcher/wdt_probe.c — identify the STBC/MCU V4L2 device.
 *
 * RE finding: the Novatek STBC watchdog is kicked via
 *   ioctl(fd, VIDIOC_S_EXT_CTRLS, {ctrl_class=0x0f170000, count=1,
 *        controls=[{id=0x0f170f0e, value=0}]})
 * on a /dev/video* node (see NDAL_VideoExt_OpenDevice / _send_v4l2_command in
 * libNDAL_EX.so). This probe does a READ-ONLY VIDIOC_QUERYCTRL for control
 * 0x0f170f0e on every /dev/videoN (and /dev/ntkstbc) to find which node owns
 * the STBC control class — no state is changed, no WDT is kicked.
 *
 * Build (static, glibc-independent):
 *   docker run --rm --network host -v "$PWD":/w -w /w ubuntu:16.04 sh -c \
 *     'apt-get update -qq && apt-get install -y -qq gcc-arm-linux-gnueabihf && \
 *      arm-linux-gnueabihf-gcc -O2 -marm -mfloat-abi=hard -static wdt_probe.c \
 *      -o wdt_probe && arm-linux-gnueabihf-strip wdt_probe'
 */
#define _GNU_SOURCE
#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <sys/ioctl.h>
#include <dirent.h>

/* minimal v4l2 definitions (avoid the cross sysroot header) */
typedef unsigned int __u32;
typedef int __s32;

struct v4l2_queryctrl {
    __u32 id; __u32 type; unsigned char name[32];
    __s32 minimum; __s32 maximum; __s32 step; __s32 default_value;
    __u32 flags; __u32 reserved[2];
};

#define VIDIOC_QUERYCTRL _IOWR('V', 36, struct v4l2_queryctrl)
#define STBC_FRESH_WDT    0x0f170f0e

static int query_ctrl(const char *path)
{
    int fd = open(path, O_RDWR | O_NONBLOCK);
    if (fd < 0) return -1;
    struct v4l2_queryctrl q;
    memset(&q, 0, sizeof(q));
    q.id = STBC_FRESH_WDT;
    int r = ioctl(fd, VIDIOC_QUERYCTRL, &q);
    close(fd);
    return r;   /* 0 = control exists on this node */
}

int main(void)
{
    /* the exact nodes present on this board */
    static const char *nodes[] = {
        "/dev/video10", "/dev/video11", "/dev/video20", "/dev/video21",
        "/dev/video24", "/dev/video28", "/dev/video30", "/dev/video40",
        "/dev/video60", "/dev/video61", "/dev/video66",
        "/dev/ntkstbc", "/dev/ndp_hwmem",
        NULL
    };
    int found = 0;
    for (int i = 0; nodes[i]; i++) {
        int r = query_ctrl(nodes[i]);
        printf("%s : QUERYCTRL(0x0f170f0e) -> %s%s\n",
               nodes[i], r == 0 ? "OK (STBC control present)" :
               (r < 0 ? "EINVAL/absent" : "other"), r < 0 ? "" : "");
        if (r == 0) found++;
    }
    printf("STBC device%s found: %d\n", found ? "" : " NOT", found);
    return found ? 0 : 1;
}
