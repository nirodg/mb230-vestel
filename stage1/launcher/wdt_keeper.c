/* stage1/launcher/wdt_keeper.c — T3: own the MCU/STBC watchdog (no stock aurora).
 *
 * The stock aurora keeps the TV alive by kicking the MCU/STBC hardware
 * watchdog through the Novatek NDAL stack. To run OpenTV WITHOUT aurora we
 * must kick that same watchdog ourselves. This keeper replicates the minimal
 * NDAL sequence aurora uses:
 *
 *   1. NDAL_Video_Init()             (libNDAL3.so  — base NDAL bring-up, opens
 *                                    /dev/ntkstbc, the STBC/MCU channel)
 *   2. NDAL_VideoExt_OpenDevice()    (libNDAL_EX.so — open the video-ext dev)
 *   3. NDAL_VideoExt_STBC_FreshWDT() (libNDAL_EX.so — kick the MCU WDT, loop)
 *
 * Evidence: libNDAL3.so exports NDAL_Video_Init; libNDAL_EX.so exports
 * NDAL_VideoExt_OpenDevice + NDAL_VideoExt_STBC_{FreshWDT,SetWDT,StopWDT};
 * /dev/ntkstbc is the STBC char device (246,0); aurora.elf strings reference
 * all three calls.
 *
 * SAFETY: calling NDAL from a foreign/uninitialised process has been observed
 * to reboot the TV (see usb-injection/tools/opentv-port/src/ndal_wdt_keep.c).
 * Default mode is therefore --dry-run (resolve + log only, NO NDAL calls).
 * The --kick mode runs the full sequence; only use it in a controlled test
 * with the recovery path ready.
 *
 * Build (dynamic — a static binary cannot dlopen; TV glibc 2.23):
 *   docker run --rm --network host -v "$PWD":/w -w /w ubuntu:16.04 sh -c \
 *     'apt-get update -qq && apt-get install -y -qq gcc-arm-linux-gnueabihf && \
 *      arm-linux-gnueabihf-gcc -O2 -marm -mfloat-abi=hard \
 *      wdt_keeper.c -o wdt_keeper -ldl && arm-linux-gnueabihf-strip wdt_keeper'
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static volatile sig_atomic_t g_run = 1;
static void on_sig(int s) { (void)s; g_run = 0; }

static void log_line(const char *msg)
{
    const char *paths[] = { "/tmp/wdt_keeper.log", "/conf/wdt_keeper.log", NULL };
    long ts = (long)time(NULL);
    for (int i = 0; paths[i]; i++) {
        FILE *f = fopen(paths[i], "a");
        if (f) { fprintf(f, "[%ld] %s\n", ts, msg); fclose(f); }
    }
    fprintf(stderr, "[wdt-keeper] %s\n", msg);
}

typedef int (*fn_void)(void);

static void *dl(const char *path, const char *tag)
{
    char buf[256];
    void *h = dlopen(path, RTLD_LAZY | RTLD_LOCAL);
    snprintf(buf, sizeof(buf), "dlopen %s -> %s", path, h ? "ok" : dlerror());
    log_line(buf);
    return h;
}

static fn_void sym(void *h, const char *name, const char *tag)
{
    char buf[256];
    fn_void f = (fn_void)dlsym(h, name);
    snprintf(buf, sizeof(buf), "dlsym %s -> %s", name, f ? "ok" : dlerror());
    log_line(buf);
    return f;
}

int main(int argc, char **argv)
{
    int interval_ms = 1000, max_kicks = -1, dry = 1, do_kick = 0;
    const char *lib3 = "/vendor/lib/libNDAL3.so";
    const char *libex = "/vendor/lib/libNDAL_EX.so";

    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--dry-run") || !strcmp(argv[i], "--dlsym-only")) { dry = 1; do_kick = 0; }
        else if (!strcmp(argv[i], "--kick")) { dry = 0; do_kick = 1; }
        else if (!strcmp(argv[i], "--once")) { dry = 0; do_kick = 1; max_kicks = 1; }
        else if (!strcmp(argv[i], "--max-kicks") && i + 1 < argc) { max_kicks = atoi(argv[++i]); dry = 0; do_kick = 1; }
        else if (!strcmp(argv[i], "--interval-ms") && i + 1 < argc) { interval_ms = atoi(argv[++i]); if (interval_ms < 50) interval_ms = 50; }
        else if (!strcmp(argv[i], "--lib3") && i + 1 < argc) { lib3 = argv[++i]; }
        else if (!strcmp(argv[i], "--libex") && i + 1 < argc) { libex = argv[++i]; }
        else if (!strcmp(argv[i], "-h") || !strcmp(argv[i], "--help")) {
            printf("usage: %s [--dry-run|--kick] [--once|--max-kicks N] [--interval-ms N] [--lib3 P] [--libex P]\n", argv[0]);
            printf("  default = dry-run (resolve+log only, NO NDAL calls). --kick = init + FreshWDT loop (RISKY).\n");
            return 0;
        }
    }
    signal(SIGINT, on_sig); signal(SIGTERM, on_sig);

    char b[320];
    snprintf(b, sizeof(b), "start dry=%d kick=%d max=%d interval=%d lib3=%s libex=%s",
             dry, do_kick, max_kicks, interval_ms, lib3, libex);
    log_line(b);

    /* libNDAL_EX.so DT_NEEDEDs libNDAL3.so, and libNDAL3 references
     * gs32Ndp_PQ_fd which libNDAL_EX DEFINES — a circular dep the linker
     * resolves when libNDAL_EX is loaded (it pulls libNDAL3 in). Loading
     * libNDAL3.so ALONE fails ("undefined symbol: gs32Ndp_PQ_fd"), so load
     * libNDAL_EX first with RTLD_GLOBAL and resolve symbols from the global
     * scope (RTLD_DEFAULT). */
    /* RTLD_LAZY: libNDAL3.so pulls in an unresolved ALSA symbol
     * (snd_ctl_elem_value_set_integer) that aurora satisfies by linking
     * libasound. We don't need audio to kick the WDT, so defer resolution:
     * FreshWDT is a plain /dev/ntkstbc ioctl and won't touch that path. */
    void *hex = dlopen(libex, RTLD_LAZY | RTLD_GLOBAL);
    {
        char b[320];
        snprintf(b, sizeof(b), "dlopen %s (RTLD_LAZY|GLOBAL) -> %s", libex, hex ? "ok" : dlerror());
        log_line(b);
    }
    if (!hex) {
        void *h3 = dlopen(lib3, RTLD_LAZY | RTLD_GLOBAL);
        if (!h3) { log_line("neither NDAL lib opened"); return 2; }
        hex = h3;
    }

    fn_void ndal_init = (fn_void)dlsym(RTLD_DEFAULT, "NDAL_Video_Init");
    fn_void open_dev  = (fn_void)dlsym(RTLD_DEFAULT, "NDAL_VideoExt_OpenDevice");
    fn_void fresh     = (fn_void)dlsym(RTLD_DEFAULT, "NDAL_VideoExt_STBC_FreshWDT");
    fn_void stop      = (fn_void)dlsym(RTLD_DEFAULT, "NDAL_VideoExt_STBC_StopWDT");
    {
        char b[320];
        snprintf(b, sizeof(b), "symbols: init=%s open=%s fresh=%s stop=%s",
                 ndal_init ? "ok" : dlerror(), open_dev ? "ok" : dlerror(),
                 fresh ? "ok" : dlerror(), stop ? "ok" : dlerror());
        log_line(b);
    }

    if (dry) {
        log_line("dry-run: no NDAL calls made. Use --kick for the real sequence.");
        return 0;
    }
    if (!fresh) { log_line("FreshWDT symbol missing; cannot kick"); return 3; }

    if (ndal_init) { int r = ndal_init(); snprintf(b, sizeof(b), "NDAL_Video_Init() -> %d", r); log_line(b); }
    else log_line("NDAL_Video_Init missing (skipping base init)");
    if (open_dev) { int r = open_dev(); snprintf(b, sizeof(b), "NDAL_VideoExt_OpenDevice() -> %d", r); log_line(b); }
    else log_line("NDAL_VideoExt_OpenDevice missing (skipping)");

    log_line("entering FreshWDT loop");
    long kicks = 0, errs = 0;
    while (g_run) {
        if (max_kicks >= 0 && kicks >= max_kicks) break;
        int r = fresh();
        if (r == 0) kicks++; else errs++;
        if (kicks <= 5 || kicks % 30 == 0 || r != 0)
            { snprintf(b, sizeof(b), "kick#%ld ret=%d errs=%ld", kicks, r, errs); log_line(b); }
        if (max_kicks >= 0 && kicks >= max_kicks) break;
        usleep(interval_ms * 1000);
    }
    snprintf(b, sizeof(b), "stopping kicks=%ld errs=%ld", kicks, errs); log_line(b);
    return 0;
}
