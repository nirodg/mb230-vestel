/* stage1/launcher/ir_probe.c — native IR decoder (Vestel MB230), T4/T6.
 *
 * RE-derived protocol (Ghidra 12.1.4, aurora.elf), fully mapped:
 *   - open("/dev/ttyS2", O_RDWR), serial c_cflag = 0x18b2 = 115200 8N1 CLOCAL CREAD
 *   - frame:  FF FF <cmd> <v0 v1 v2 v3>   (7 bytes; 4-byte big-endian RC value)
 *     cmd = 'P'(0x50) = press, '^'(0x5e) = release
 *   - raw = v0<<24 | v1<<16 | v2<<8 | v3
 *     command byte = raw & 0xff = v3      (mapVestelKey input)
 *     address      = (raw>>8) & 0xff = v2
 *   - key id = lookup(command) via vestel_keys.h (live dump of the 0x18768ec table)
 *
 * For T6 (no stock aurora): it must own /dev/ttyS2, so it cannot run alongside
 * aurora's UART reader. Under Phase A it is a probe only (build + run manually).
 *
 * Build (static):
 *   docker run --rm --network host -v "$PWD":/w -w /w ubuntu:16.04 sh -c \
 *     'apt-get update -qq && apt-get install -y -qq gcc-arm-linux-gnueabihf && \
 *      arm-linux-gnueabihf-gcc -O2 -marm -mfloat-abi=hard -static ir_probe.c \
 *      -o ir_probe && arm-linux-gnueabihf-strip ir_probe'
 */
#define _GNU_SOURCE
#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <termios.h>
#include <errno.h>
#include "vestel_keys.h"

static int open_uart(const char *dev)
{
    int fd = open(dev, O_RDWR | O_NOCTTY);
    if (fd < 0) { printf("open %s: %s\n", dev, strerror(errno)); return -1; }
    struct termios t;
    memset(&t, 0, sizeof(t));
    t.c_cflag = 0x18b2;   /* 115200 8N1 CLOCAL CREAD — matches DEV_Uart_init */
    t.c_iflag = 0;
    t.c_oflag = 0;
    t.c_lflag = 0;
    t.c_cc[5] = 0;        /* VMIN */
    t.c_cc[6] = 1;        /* VTIME */
    tcflush(fd, TCIOFLUSH);
    if (tcsetattr(fd, TCSANOW, &t) != 0) { printf("tcsetattr: %s\n", strerror(errno)); }
    return fd;
}

int main(int argc, char **argv)
{
    const char *dev = argc > 1 ? argv[1] : "/dev/ttyS2";
    int fd = open_uart(dev);
    if (fd < 0) return 1;

    unsigned char frame[8];
    int pos = 0;
    printf("reading %s ... (press remote keys)\n", dev);
    while (1) {
        unsigned char c;
        ssize_t n = read(fd, &c, 1);
        if (n <= 0) continue;

        /* wait for the FF FF start delimiter */
        if (pos < 2) {
            if (c == 0xff) { frame[pos++] = c; }
            else pos = 0;
            continue;
        }
        frame[pos++] = c;
        if (pos >= 7) {  /* FF FF <cmd> <v0 v1 v2 v3> */
            unsigned char kind = frame[2];
            unsigned int raw = ((unsigned int)frame[3] << 24) |
                               ((unsigned int)frame[4] << 16) |
                               ((unsigned int)frame[5] << 8) |
                               ((unsigned int)frame[6]);
            unsigned char kcmd = raw & 0xff;         /* command byte */
            unsigned char kaddr = (raw >> 8) & 0xff; /* address */
            int keyid = vestel_cmd_to_keyid(kcmd);
            printf("%s  raw=0x%08x  cmd=0x%02x  addr=0x%02x  -> %s (keyid %d)\n",
                   kind == 'P' ? "PRESS " : (kind == '^' ? "RELEASE" : "other "),
                   raw, kcmd, kaddr,
                   keyid >= 0 ? vestel_keyid_to_name(keyid) : "UNKNOWN",
                   keyid);
            fflush(stdout);
            pos = 0;
        }
    }
    return 0;
}
