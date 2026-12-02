/* stage1/launcher/ir_probe.c — native IR decoder (Vestel MB230), T4.
 *
 * RE-derived protocol (Ghidra 12.1.4, aurora.elf):
 *   - open("/dev/ttyS2", O_RDWR), serial c_cflag = 0x18b2 = 115200 8N1 CLOCAL CREAD
 *   - frames:  FF FF <cmd> <b3 b4 b5 b6>   (4-byte big-endian RC value)
 *     cmd = 'P'(0x50) = press, '^'(0x5e) = release
 *   - FUN_00761880(protocol=1, raw): command = raw & 0xff, address = (raw>>8) & 0xff
 *   - mapVestelKey(command) -> key id  (table built at runtime from the Vestel
 *     RC key layout — TODO: dump the 654-entry table and add the lookup)
 *
 * This probe parses frames and prints the raw command + address so the protocol
 * can be validated on-device. It is for T6 (no stock aurora): it must own
 * /dev/ttyS2, so it cannot run alongside aurora's UART reader.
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

/* decode the 4-byte big-endian value -> command + address (protocol 1) */
static void decode_raw(unsigned int raw, unsigned int *cmd, unsigned int *addr)
{
    *cmd = raw & 0xff;
    *addr = (raw >> 8) & 0xff;
}

int main(int argc, char **argv)
{
    const char *dev = argc > 1 ? argv[1] : "/dev/ttyS2";
    int fd = open_uart(dev);
    if (fd < 0) return 1;

    unsigned char buf[16];
    int pos = 0;
    unsigned char frame[8];
    printf("reading %s ... (press remote keys)\n", dev);
    while (1) {
        unsigned char c;
        ssize_t n = read(fd, &c, 1);
        if (n <= 0) continue;
        /* wait for the FF FF start */
        if (pos < 2) {
            if (c == 0xff) { frame[pos++] = c; }
            else pos = 0;
            continue;
        }
        frame[pos++] = c;
        if (pos >= 6) {  /* FF FF <cmd> <b3 b4 b5 b6> */
            unsigned char cmd = frame[2];
            unsigned int raw = ((unsigned int)frame[3] << 24) |
                               ((unsigned int)frame[4] << 16) |
                               ((unsigned int)frame[5] << 8) |
                               ((unsigned int)frame[6]);
            unsigned int kcmd, kaddr;
            decode_raw(raw, &kcmd, &kaddr);
            printf("%s  raw=0x%08x  cmd=0x%02x  addr=0x%02x  (key id: TODO mapVestelKey)\n",
                   cmd == 'P' ? "PRESS " : (cmd == '^' ? "RELEASE" : "other "),
                   raw, kcmd, kaddr);
            fflush(stdout);
            pos = 0;
        }
    }
    return 0;
}
