/* stage1/launcher/aurora.c — drop-in `aurora.elf` supervisor (OpenTV replaces
 * the stock idtv app).
 *
 * End goal: our OpenTV launcher becomes the TV's idtv process, replacing the
 * stock `aurora.elf`. This file is built to a binary **named `aurora.elf`**
 * (same name as the stock app) so the stock launch path runs it unchanged and
 * rollback is just re-writing the stock ap0 volume.
 *
 * This is T2 of the replacement plan — "our UI is the app, stock aurora is a
 * liveness slave". The stock aurora is NOT killed yet: it is forked as a
 * background child so it keeps kicking the MCU/STBC watchdog and satisfying
 * the appmgr/privserver/semaphore contracts, while OUR launcher is the
 * foreground idtv process the user actually sees. (T3 replaces that child
 * with our own NDAL watchdog kicker — see docs/REBOOT_AND_LIVENESS.md and
 * mb230-gateway/../src/ndal_wdt_keep.c.)
 *
 * Anti-brick (T1): a persistent boot counter in /conf. If the TV fails to
 * boot N times in a row (our UI crashes -> MCU watchdog reset -> reboot), this
 * wrapper execs the stock aurora and leaves the counter armed, so the TV comes
 * back to a working stock state instead of looping. Delete the counter file to
 * retry OpenTV.
 *
 * libc only, builds -static: no glibc-version dependency on first shot.
 *
 * Configuration (env, all optional):
 *   OTV_UI          colon-separated UI launcher paths to try, first that
 *                   exists wins (default: the on-device run-otv.sh + binary)
 *   OTV_STOCK       colon-separated stock-aurora paths to try (default:
 *                   aurora_stock.elf alongside this binary)
 *   OTV_MAX_BOOTS   crash-loop threshold before falling back to stock (default 5)
 *   OTV_COUNT       boot-counter file (default /conf/opentv_boot.count)
 *   OTV_SETTLE_SEC  wait after forking stock aurora before exec'ing the UI
 *                   (default 45 — the EGL init must not race aurora's display)
 *   OTV_STABLE_SEC  UI uptime that resets the boot counter (default 90)
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/utsname.h>
#include <time.h>
#include <unistd.h>

/* ── logging ─────────────────────────────────────────────────────────── */
static FILE *lg_conf;   /* /conf/opentv_aurora.log — persists across boots */
static FILE *lg_tmp;    /* /tmp/opentv_aurora.log  — this boot only         */

static void logline(const char *fmt, ...)
{
    va_list ap;
    struct timespec ts;
    long long sec;
    long ms;
    char msg[768];

    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);

    clock_gettime(CLOCK_REALTIME, &ts);
    sec = (long long)ts.tv_sec;
    ms = ts.tv_nsec / 1000000;

    if (lg_conf) { fprintf(lg_conf, "[%lld.%03ld] %s\n", sec, ms, msg); fflush(lg_conf); }
    if (lg_tmp)  { fprintf(lg_tmp,  "[%lld.%03ld] %s\n", sec, ms, msg); fflush(lg_tmp); }
}

/* ── env / config helpers ────────────────────────────────────────────── */
static int env_i(const char *name, int dflt)
{
    const char *v = getenv(name);
    if (!v || !*v)
        return dflt;
    char *end;
    long n = strtol(v, &end, 10);
    if (end == v)
        return dflt;
    return (int)n;
}

static const char *env_s(const char *name, const char *dflt)
{
    const char *v = getenv(name);
    return (v && *v) ? v : dflt;
}

/* first path in a ':'-separated list that exists (access F_OK) */
static const char *first_existing(const char *list, char *buf, size_t buflen)
{
    const char *p = list;
    while (p && *p) {
        const char *colon = strchr(p, ':');
        size_t n = colon ? (size_t)(colon - p) : strlen(p);
        if (n >= buflen)
            n = buflen - 1;
        memcpy(buf, p, n);
        buf[n] = '\0';
        if (access(buf, F_OK) == 0)
            return buf;
        p = colon ? colon + 1 : NULL;
    }
    return NULL;
}

/* ── boot counter (crash-loop guard) ─────────────────────────────────── */
static long read_count(const char *path)
{
    char b[32];
    int fd = open(path, O_RDONLY);
    if (fd < 0)
        return 0;
    ssize_t n = read(fd, b, sizeof(b) - 1);
    close(fd);
    if (n <= 0)
        return 0;
    b[n] = '\0';
    return strtol(b, NULL, 10);
}

static void write_count(const char *path, long v)
{
    char b[32];
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0)
        return;
    int n = snprintf(b, sizeof(b), "%ld\n", v);
    if (n > 0)
        (void)write(fd, b, (size_t)n);
    close(fd);
}

/* ── exec the stock aurora (as a background liveness child, or as a
 *    fallback foreground). argv[0] is kept "aurora.elf" so existing tooling
 *    (mempatch, keeper `pidof aurora.elf`) keeps working unchanged. ───── */
static void exec_stock(const char *stock)
{
    char *argv[] = { (char *)"aurora.elf", NULL };
    execv(stock, argv);
    /* only reached if exec fails */
    logline("FATAL: cannot exec stock aurora %s: %s", stock, strerror(errno));
}

int main(void)
{
    struct utsname u;
    const char *count_path, *stock_list, *ui_list;
    char stock[256], ui[256];
    long count, max_boots;
    int settle, stable, have_liveness = 0;
    pid_t child;

    lg_conf = fopen("/conf/opentv_aurora.log", "a");
    lg_tmp = fopen("/tmp/opentv_aurora.log", "a");

    uname(&u);
    logline("=== aurora.elf supervisor (OpenTV T2) uid=%d pid=%d ppid=%d ===",
            getuid(), getpid(), getppid());
    logline("kernel %s %s %s", u.sysname, u.release, u.version);

    count_path = env_s("OTV_COUNT", "/conf/opentv_boot.count");
    stock_list = env_s("OTV_STOCK",
        "/mtd_apexe/board/com.nvt.idtv/aurora_stock.elf"
        ":/vendor/com.nvt.idtv/aurora_stock.elf");
    ui_list = env_s("OTV_UI",
        "/buffer/opentv-port/run-otv.sh"
        ":/conf/opentv-port/run-otv.sh"
        ":/buffer/opentv-port/otv-launcher");
    max_boots = env_i("OTV_MAX_BOOTS", 5);
    settle = env_i("OTV_SETTLE_SEC", 45);
    stable = env_i("OTV_STABLE_SEC", 90);

    /* ── T1: crash-loop guard ─────────────────────────────────────────── */
    count = read_count(count_path);
    logline("boot counter %s = %ld (limit %ld)", count_path, count, max_boots);
    if (count >= max_boots) {
        logline("*** too many failed boots — FALLING BACK TO STOCK ***");
        logline("    (delete %s to retry OpenTV)", count_path);
        /* leave the counter armed: stay on stock until the user clears it */
        if (first_existing(stock_list, stock, sizeof(stock))) {
            exec_stock(stock);
        }
        /* exec failed or no stock binary: loop forever so appmgr/WDT don't
         * spin us into a tight relaunch cycle */
        logline("FATAL: stock fallback unavailable — sleeping forever");
        for (;;)
            sleep(3600);
    }
    count++;
    write_count(count_path, count);
    logline("boot counter -> %ld", count);

    /* ── T2: fork stock aurora as the liveness slave (WDT + appmgr) ───── */
    if (!first_existing(stock_list, stock, sizeof(stock))) {
        logline("WARN: no stock aurora found (%s) — no liveness, expect reset", stock_list);
    } else {
        child = fork();
        if (child == 0) {
            exec_stock(stock);
            _exit(127);         /* exec failed */
        }
        have_liveness = 1;
        logline("forked stock aurora (pid %d) for liveness", (int)child);
    }

    /* ── stable-watch: reset the boot counter only if it is still OUR value
     *    after STABLE s — i.e. no crash re-ran this wrapper and bumped the
     *    counter in the meantime (a boot-loop must accumulate, not reset). */
    {
        const long ours = count;
        child = fork();
        if (child == 0) {
            sleep(stable);
            if (read_count(count_path) == ours) {
                write_count(count_path, 0);
                logline("stable-watch: uptime >= %ds — boot counter reset", stable);
            }
            _exit(0);
        }
    }

    /* ── let the stock display come up, then exec our UI ─────────────── */
    logline("settling %ds for stock display bring-up ...", settle);
    sleep(settle);

    if (first_existing(ui_list, ui, sizeof(ui))) {
        char *ui_argv[] = { ui, NULL };
        logline("exec'ing OpenTV UI: %s", ui);
        execv(ui, ui_argv);
        logline("WARN: exec UI failed: %s", strerror(errno));
    } else {
        logline("WARN: no OpenTV UI found (%s)", ui_list);
    }

    /* UI failed to start: if the liveness child isn't running, fall back to
     * stock in the foreground (never exit — appmgr would relaunch us in a
     * loop and the watchdog would bite). */
    if (!have_liveness) {
        logline("no liveness child; falling back to stock aurora (UI unavailable)");
        if (first_existing(stock_list, stock, sizeof(stock)))
            exec_stock(stock);
    } else {
        logline("UI unavailable, but liveness child is running — idling");
    }
    for (;;)
        sleep(3600);
}
