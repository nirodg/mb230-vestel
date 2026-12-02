/* stage1/launcher/stbc_ctrls.c — dump the STBC control table (read-only).
 * Lists every V4L2 private control in class 0x0f170000 on /dev/ntkstbc and
 * /dev/ndp_hwmem, with its name and range, so we can identify the exact WDT
 * controls (Fresh/Set/Stop) and their encoding.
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
struct v4l2_queryctrl {
    u32 id; u32 type; unsigned char name[32];
    s32 minimum; s32 maximum; s32 step; s32 default_value;
    u32 flags; u32 reserved[2];
};
#define VIDIOC_QUERYCTRL _IOWR('V', 36, struct v4l2_queryctrl)

static void dump(const char *path)
{
    int fd = open(path, O_RDWR | O_NONBLOCK);
    if (fd < 0) { printf("%s: open fail %s\n", path, strerror(errno)); return; }
    printf("=== %s ===\n", path);
    for (u32 id = 0x0f170f00u; id < 0x0f170f40u; id++) {
        struct v4l2_queryctrl q; memset(&q, 0, sizeof(q));
        q.id = id;
        if (ioctl(fd, VIDIOC_QUERYCTRL, &q) == 0) {
            printf("  0x%08x name=\"%s\" type=0x%x min=%d max=%d def=%d\n",
                   id, q.name, q.type, q.minimum, q.maximum, q.default_value);
        }
    }
    close(fd);
}

int main(void)
{
    dump("/dev/ntkstbc");
    dump("/dev/ndp_hwmem");
    return 0;
}
