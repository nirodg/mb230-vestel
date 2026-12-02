/* stage1/launcher/dump_mem.c — read a target process's memory via ptrace.
 * Dumps N bytes at a VA. Used to grab aurora's runtime-built mapVestelKey table
 * (at 0x18768ec). Build static.
 */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/ptrace.h>
#include <sys/wait.h>
#include <errno.h>

int main(int argc, char **argv)
{
    if (argc < 3) { fprintf(stderr, "usage: %s <pid> <hex-addr> [bytes]\n", argv[0]); return 2; }
    pid_t pid = atoi(argv[1]);
    unsigned long addr = strtoul(argv[2], NULL, 16);
    unsigned long len = argc > 3 ? strtoul(argv[3], NULL, 0) : 1308;

    if (ptrace(PTRACE_ATTACH, pid, 0, 0) != 0) {
        fprintf(stderr, "attach: %s\n", strerror(errno)); return 1;
    }
    waitpid(pid, NULL, 0);

    unsigned char *buf = malloc(len);
    unsigned long i;
    for (i = 0; i < len; i += 4) {
        long w = ptrace(PTRACE_PEEKDATA, pid, addr + i, 0);
        if (w == -1 && errno) { fprintf(stderr, "peek@0x%lx: %s\n", addr + i, strerror(errno)); break; }
        unsigned long left = len - i;
        unsigned long n = left < 4 ? left : 4;
        memcpy(buf + i, &w, n);
    }
    ptrace(PTRACE_DETACH, pid, 0, 0);

    printf("// dumped %lu bytes @ 0x%lx\n", i, addr);
    printf("static const unsigned char table[%lu] = {\n  ", len);
    for (unsigned long j = 0; j < len; j++) {
        printf("0x%02x%s", buf[j], j + 1 < len ? "," : "");
        if ((j + 1) % 16 == 0) printf("\n  ");
    }
    printf("\n};\n");
    free(buf);
    return 0;
}
