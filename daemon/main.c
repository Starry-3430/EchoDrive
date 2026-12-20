/*
 * EchoDrive - System Test, echo server and Phase D service daemon.
 *
 * Modes:
 *
 *   echodrive                         run the Phase A filesystem/TCP/sys tests
 *   echodrive --serve                 run the Phase B echo server
 *   echodrive --daemon                run the Samba watchdog (Phase D)
 *
 * Options:
 *   --root DIR          use DIR as the test sandbox instead of a temp dir
 *   --serve             echo server mode (Phase B)
 *   --bind ADDR         bind address for --serve (default 0.0.0.0)
 *   --port N            port for --serve (default 48080)
 *   --daemon            Samba supervisor mode (Phase D)
 *   --smbd PATH         smbd binary for --daemon (default /usr/local/samba/bin/smbd)
 *   --smb-conf PATH     smb.conf for --daemon
 *   --restart-delay N   seconds before restarting a dead smbd (default 5)
 *   --verbose           extra detail
 *   --help
 *
 * Exit code for the System Test is the number of failed checks.
 */

#include <errno.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/types.h>

#include "echodrive.h"
#include "ed_fs.h"
#include "ed_log.h"
#include "ed_net.h"
#include "ed_path.h"
#include "ed_sys.h"
#include "ed_supervisor.h"

#define DEFAULT_BIND "0.0.0.0"
#define DEFAULT_PORT 48080
#define LINE_BUF 8192   /* max line accepted by --serve, excluding the newline */

#define DEFAULT_SMBD          "/usr/local/samba/bin/smbd"
#define DEFAULT_SMB_CONF      "/var/mobile/Media/EchoDrive/.system/samba/smb.conf"
#define DEFAULT_RESTART_DELAY 5

static const char PAYLOAD1[] = "EchoDrive phase A: hello\n";
static const char PAYLOAD2[] = "second line appended\n";
static const char PAYLOAD3[] = "rewritten content\n";

static int g_checks;
static int g_failures;
static int g_verbose;
static char g_base[ED_PATH_MAX];

static volatile sig_atomic_t g_stop;

static void on_signal(int sig)
{
    (void)sig;
    g_stop = 1;
}

/* ------------------------------------------------------------------ */
/* reporting helpers                                                   */
/* ------------------------------------------------------------------ */

static void section(const char *name)
{
    printf("\n[%s]\n", name);
    fflush(stdout);
}

static int check(int ok, const char *what, const char *fmt, ...)
{
    g_checks++;

    if (ok) {
        printf("  PASS  %s\n", what);
        fflush(stdout);
        return 1;
    }

    g_failures++;
    printf("  FAIL  %s", what);
    if (fmt != NULL) {
        va_list ap;

        printf("   [");
        va_start(ap, fmt);
        vprintf(fmt, ap);
        va_end(ap);
        printf("]");
    }
    printf("\n");
    fflush(stdout);
    return 0;
}

#define CHECK_OK(call, what)                                                  \
    do {                                                                      \
        ed_status _st = (call);                                               \
        (void)check(_st == ED_OK, (what), "status=%s", ed_status_str(_st));   \
    } while (0)

static void note(const char *fmt, ...)
{
    va_list ap;

    if (!g_verbose)
        return;

    va_start(ap, fmt);
    printf("        ");
    vprintf(fmt, ap);
    printf("\n");
    va_end(ap);
}

/* ------------------------------------------------------------------ */
/* system                                                              */
/* ------------------------------------------------------------------ */

static void test_system(void)
{
    ed_uname u;
    ed_device d;
    ed_process p;
    char now[64] = {0};
    ed_status st;

    section("system");

    memset(&u, 0, sizeof u);
    st = ed_sys_uname(&u);
    CHECK_OK(st, "uname(2)");
    if (st == ED_OK) {
        check(u.sysname[0] != '\0', "sysname is set", "empty");
        check(u.release[0] != '\0', "release is set", "empty");
        check(u.machine[0] != '\0', "machine is set", "empty");
        printf("        %s %s, %s %s\n",
               u.sysname, u.release, u.machine, u.version);
    }

    memset(&d, 0, sizeof d);
    st = ed_sys_device(&d);
    CHECK_OK(st, "device info via sysctl");
    check(d.os_version[0] != '\0', "kern.osversion readable", "empty");
    check(d.hw_machine[0] != '\0', "hw.machine readable", "empty");
    check(d.memsize > 0, "hw.memsize > 0", "%llu", d.memsize);
    check(d.ncpu >= 1, "hw.ncpu >= 1", "%d", d.ncpu);
    printf("        iOS build %s, Darwin %s, %s, %d CPU, %.2f GiB RAM\n",
           d.os_version, d.os_release, d.hw_machine, d.ncpu,
           (double)d.memsize / 1073741824.0);

    memset(&p, 0, sizeof p);
    st = ed_sys_process(&p);
    CHECK_OK(st, "process info");
    check(p.pid > 0, "pid > 0", "%d", (int)p.pid);
    check(p.uid == getuid(), "reported uid == getuid()", "%d vs %d",
          (int)p.uid, (int)getuid());
    check(p.user[0] != '\0', "user name resolved", "empty");
    printf("        pid=%d ppid=%d user=%s uid=%d euid=%d home=%s\n",
           (int)p.pid, (int)p.ppid, p.user,
           (int)p.uid, (int)p.euid, p.home[0] ? p.home : "(none)");
    note("cpu user=%.3fs sys=%.3fs", p.cpu_user_s, p.cpu_sys_s);

    st = ed_sys_time(now, sizeof now);
    CHECK_OK(st, "wall clock formatting");
    check(strlen(now) >= 19, "timestamp looks like ISO 8601", "%s", now);
    printf("        now = %s\n", now);

    if (geteuid() == 0)
        printf("        NOTE: running as root (uid 0)\n");
}

/* ------------------------------------------------------------------ */
/* filesystem                                                          */
/* ------------------------------------------------------------------ */

struct list_ctx {
    int count;
    int found;
    int found_is_dir;
    const char *name;
};

static int list_cb(const ed_dirent *entry, void *ctx)
{
    struct list_ctx *lc = (struct list_ctx *)ctx;

    lc->count++;
    if (lc->name != NULL && strcmp(entry->name, lc->name) == 0) {
        lc->found = 1;
        lc->found_is_dir = entry->is_dir;
    }
    return 0;
}

static void test_filesystem(void)
{
    char dir[ED_PATH_MAX];
    char file[ED_PATH_MAX];
    char renamed[ED_PATH_MAX];
    char scratch[ED_PATH_MAX];
    char buf[512];
    char out[ED_PATH_MAX] = {0};
    size_t nread = 0;
    int truncated = 0;
    int exists = 0;
    ed_stat st;
    ed_fs_space sp;
    ed_status rc;
    struct list_ctx lc;

    section("filesystem");

    snprintf(dir, sizeof dir, "%s/fs/a/b", g_base);
    CHECK_OK(ed_fs_mkdir_p(dir, 0750), "mkdir -p (nested)");

    snprintf(file, sizeof file, "%s/hello.txt", dir);

    /* create + write */
    CHECK_OK(ed_fs_write_file(file, PAYLOAD1, strlen(PAYLOAD1), 0, 1),
             "create + write + fsync");

    /* read back */
    memset(buf, 0, sizeof buf);
    rc = ed_fs_read_file(file, buf, sizeof buf, &nread, &truncated);
    check(rc == ED_OK && nread == strlen(PAYLOAD1) && truncated == 0 &&
          memcmp(buf, PAYLOAD1, nread) == 0,
          "read back matches what was written",
          "status=%s nread=%lu truncated=%d",
          ed_status_str(rc), (unsigned long)nread, truncated);

    /* size */
    CHECK_OK(ed_fs_stat(file, &st), "stat(2)");
    check(st.size == (unsigned long long)strlen(PAYLOAD1),
          "file size matches payload", "got %llu want %lu",
          st.size, (unsigned long)strlen(PAYLOAD1));
    check(st.is_file && !st.is_dir && !st.is_symlink,
          "S_ISREG classification", "mode=0%o", (unsigned)st.mode);

    /* modify: append */
    CHECK_OK(ed_fs_write_file(file, PAYLOAD2, strlen(PAYLOAD2), 1, 1),
             "append to existing file");
    memset(buf, 0, sizeof buf);
    rc = ed_fs_read_file(file, buf, sizeof buf, &nread, &truncated);
    check(rc == ED_OK &&
          nread == strlen(PAYLOAD1) + strlen(PAYLOAD2) &&
          memcmp(buf + strlen(PAYLOAD1), PAYLOAD2, strlen(PAYLOAD2)) == 0,
          "appended data present at the end",
          "status=%s nread=%lu", ed_status_str(rc), (unsigned long)nread);

    /* modify: overwrite */
    CHECK_OK(ed_fs_write_file(file, PAYLOAD3, strlen(PAYLOAD3), 0, 0),
             "overwrite (truncate)");
    memset(buf, 0, sizeof buf);
    rc = ed_fs_read_file(file, buf, sizeof buf, &nread, &truncated);
    check(rc == ED_OK && nread == strlen(PAYLOAD3) &&
          memcmp(buf, PAYLOAD3, nread) == 0,
          "overwrite replaced the old content",
          "status=%s nread=%lu", ed_status_str(rc), (unsigned long)nread);

    /* directory traversal */
    snprintf(scratch, sizeof scratch, "%s/fs/a", g_base);
    memset(&lc, 0, sizeof lc);
    lc.name = "b";
    CHECK_OK(ed_fs_list(scratch, list_cb, &lc), "readdir(2) on parent");
    check(lc.found, "parent lists the subdirectory 'b'", "count=%d", lc.count);
    check(lc.found_is_dir, "'b' is reported as a directory", "is_dir=%d",
          lc.found_is_dir);

    memset(&lc, 0, sizeof lc);
    lc.name = "hello.txt";
    CHECK_OK(ed_fs_list(dir, list_cb, &lc), "readdir(2) on leaf");
    check(lc.found && !lc.found_is_dir, "leaf lists 'hello.txt' as a file",
          "count=%d found=%d", lc.count, lc.found);

    /* rename */
    snprintf(renamed, sizeof renamed, "%s/world.txt", dir);
    CHECK_OK(ed_fs_rename(file, renamed), "rename(2)");
    CHECK_OK(ed_fs_exists(file, &exists), "lstat after rename");
    check(exists == 0, "old name is gone", "exists=%d", exists);
    CHECK_OK(ed_fs_exists(renamed, &exists), "lstat new name");
    check(exists == 1, "new name is present", "exists=%d", exists);

    /* free space */
    CHECK_OK(ed_fs_disk_space(g_base, &sp), "statfs(2)");
    check(sp.total_bytes > 0, "volume reports a positive size",
          "total=%llu", sp.total_bytes);
    check(sp.avail_bytes <= sp.total_bytes,
          "available space <= total space", "avail=%llu total=%llu",
          sp.avail_bytes, sp.total_bytes);
    printf("        total=%.2f GiB  free=%.2f GiB  avail=%.2f GiB  bsize=%lu\n",
           (double)sp.total_bytes / 1073741824.0,
           (double)sp.free_bytes / 1073741824.0,
           (double)sp.avail_bytes / 1073741824.0, sp.block_size);

    /* path confinement */
    {
        char canonical[ED_PATH_MAX] = {0};

        /*
         * resolve_under() returns the canonical (symlink-free) path on
         * purpose. On iOS the sandbox lives behind /tmp -> /private/var/tmp,
         * so the canonical name is not the string we typed in.
         */
        CHECK_OK(ed_fs_realpath(renamed, canonical, sizeof canonical),
                 "realpath(3) of the test file");
        CHECK_OK(ed_fs_resolve_under(g_base, "fs/a/b/world.txt", 1, out, sizeof out),
                 "resolve_under accepts a real path");
        check(strcmp(out, canonical) == 0,
              "resolved path matches the canonical path", "%s", out);
    }

    rc = ed_fs_resolve_under(g_base, "../../../etc/passwd", 1, out, sizeof out);
    check(rc == ED_ERR_RANGE, "resolve_under rejects ../ escape",
          "status=%s", ed_status_str(rc));

    rc = ed_fs_resolve_under(g_base, "/etc/passwd", 1, out, sizeof out);
    check(rc == ED_ERR_RANGE, "resolve_under rejects an absolute path",
          "status=%s", ed_status_str(rc));

    /* symlink escape: root/evil -> /etc/passwd must not resolve */
    snprintf(scratch, sizeof scratch, "%s/evil", g_base);
    (void)unlink(scratch);
    if (symlink("/etc/passwd", scratch) == 0) {
        rc = ed_fs_resolve_under(g_base, "evil", 1, out, sizeof out);
        check(rc == ED_ERR_RANGE, "resolve_under rejects a symlink escape",
              "status=%s", ed_status_str(rc));
        (void)unlink(scratch);
    } else {
        printf("  SKIP  symlink escape test (symlink failed: %s)\n",
               strerror(errno));
    }

    /* cleanup: only paths this test created, never recursive */
    CHECK_OK(ed_fs_remove(renamed), "delete the file");
    CHECK_OK(ed_fs_remove(dir), "rmdir leaf directory");

    snprintf(scratch, sizeof scratch, "%s/fs/a", g_base);
    CHECK_OK(ed_fs_remove(scratch), "rmdir a");
    snprintf(scratch, sizeof scratch, "%s/fs", g_base);
    CHECK_OK(ed_fs_remove(scratch), "rmdir fs");

    CHECK_OK(ed_fs_exists(renamed, &exists), "lstat the deleted path");
    check(exists == 0, "deleted file really is gone", "exists=%d", exists);
}

/* ------------------------------------------------------------------ */
/* tcp                                                                 */
/* ------------------------------------------------------------------ */

static void fill_pattern(char *buf, size_t len, unsigned seed)
{
    size_t i;

    for (i = 0; i < len; i++)
        buf[i] = (char)((i * 31u + seed) & 0x7f);
}

static void test_network(void)
{
    int lfd = -1;
    int cfd = -1;
    int sfd = -1;
    int port = 0;
    char ip[64];
    char tx[4096];
    char rx[4096];
    size_t got = 0;
    ed_status st;

    section("tcp");

    memset(ip, 0, sizeof ip);

    CHECK_OK(ed_net_listen("127.0.0.1", 0, 8, &lfd), "socket + bind + listen");
    CHECK_OK(ed_net_local_addr(lfd, ip, sizeof ip, &port), "getsockname(2)");
    check(port > 0, "kernel assigned an ephemeral port", "port=%d", port);
    check(strcmp(ip, "127.0.0.1") == 0, "bound to the loopback address",
          "ip=%s", ip);

    CHECK_OK(ed_net_connect("127.0.0.1", port, 2000, &cfd), "connect(2)");

    memset(ip, 0, sizeof ip);
    CHECK_OK(ed_net_accept(lfd, 2000, &sfd, ip, sizeof ip, NULL), "accept(2)");
    check(strcmp(ip, "127.0.0.1") == 0, "accepted peer address", "ip=%s", ip);

    /* client -> server */
    fill_pattern(tx, sizeof tx, 7);
    CHECK_OK(ed_net_send_all(cfd, tx, sizeof tx), "client sends 4 KiB");
    st = ed_net_recv_exact(sfd, rx, sizeof rx, 2000, &got);
    check(st == ED_OK && got == sizeof rx && memcmp(tx, rx, sizeof tx) == 0,
          "server received 4 KiB intact",
          "status=%s got=%lu", ed_status_str(st), (unsigned long)got);

    /* server -> client */
    CHECK_OK(ed_net_send_all(sfd, rx, sizeof rx), "server sends 4 KiB back");
    st = ed_net_recv_exact(cfd, tx, sizeof tx, 2000, &got);
    check(st == ED_OK && got == sizeof tx, "client received 4 KiB",
          "status=%s got=%lu", ed_status_str(st), (unsigned long)got);

    /* peer close is detected as such, not as a hang */
    CHECK_OK(ed_net_close(cfd), "client close");
    cfd = -1;
    st = ed_net_recv_exact(sfd, rx, 16, 2000, &got);
    check(st == ED_ERR_NET && got == 0, "server notices the client close",
          "status=%s got=%lu", ed_status_str(st), (unsigned long)got);
    CHECK_OK(ed_net_close(sfd), "server close");
    sfd = -1;

    /* the listener must survive and accept again */
    CHECK_OK(ed_net_connect("127.0.0.1", port, 2000, &cfd), "second connect");
    CHECK_OK(ed_net_accept(lfd, 2000, &sfd, NULL, 0, NULL), "second accept");
    CHECK_OK(ed_net_send_all(cfd, "ping", 4), "second client sends ping");
    st = ed_net_recv_exact(sfd, rx, 4, 2000, &got);
    check(st == ED_OK && got == 4 && memcmp(rx, "ping", 4) == 0,
          "second message received", "status=%s got=%lu",
          ed_status_str(st), (unsigned long)got);
    CHECK_OK(ed_net_send_all(sfd, "pong", 4), "second server reply");
    st = ed_net_recv_exact(cfd, rx, 4, 2000, &got);
    check(st == ED_OK && got == 4 && memcmp(rx, "pong", 4) == 0,
          "second reply received", "status=%s got=%lu",
          ed_status_str(st), (unsigned long)got);

    CHECK_OK(ed_net_close(cfd), "second client close");
    CHECK_OK(ed_net_close(sfd), "second server close");
    CHECK_OK(ed_net_close(lfd), "listener close");
}

/* ------------------------------------------------------------------ */
/* phase B: minimal echo server                                        */
/* ------------------------------------------------------------------ */

static void reply_line(int fd, const char *data, size_t len)
{
    char out[LINE_BUF + 32];
    int n;

    n = snprintf(out, sizeof out, "ED-ECHO %lu %.*s\n",
                 (unsigned long)len, (int)len, data);
    if (n > 0)
        (void)ed_net_send_all(fd, out, (size_t)n);
}

static void serve_client(int fd, const char *peer)
{
    char buf[LINE_BUF];
    size_t len = 0;

    printf("  client %s connected\n", peer);
    fflush(stdout);

    for (;;) {
        size_t got = 0;
        size_t i;
        size_t start = 0;
        ed_status st;

        if (g_stop)
            break;

        if (len >= sizeof buf - 1) {
            /* Longer than the buffer without a newline: protocol error.
             * Do not answer half a line, the peer could not tell where it ends. */
            (void)ed_net_send_all(fd, "ED-ERR line too long\n", 21);
            break;
        }

        st = ed_net_recv_some(fd, buf + len, sizeof buf - 1 - len, 1000, &got);
        if (st == ED_ERR_TIMEOUT)
            continue;
        if (st != ED_OK)
            break;
        if (got == 0)
            break;                    /* peer closed */

        len += got;

        for (i = 0; i < len; i++) {
            size_t l;

            if (buf[i] != '\n')
                continue;
            l = i - start;
            if (l > 0 && buf[start + l - 1] == '\r')
                l--;
            reply_line(fd, buf + start, l);
            start = i + 1;
        }

        if (start > 0) {
            memmove(buf, buf + start, len - start);
            len -= start;
        }
    }

    printf("  client %s disconnected\n", peer);
    fflush(stdout);
}

static int run_server(const char *bind_addr, int port)
{
    int lfd = -1;
    int bound_port = 0;
    char bound_ip[64];
    long long conns = 0;
    ed_status st;

    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);

    st = ed_net_listen(bind_addr, port, 8, &lfd);
    if (st != ED_OK) {
        fprintf(stderr, "listen(%s:%d) failed: %s\n",
                bind_addr, port, ed_status_str(st));
        return 1;
    }

    if (ed_net_local_addr(lfd, bound_ip, sizeof bound_ip, &bound_port) != ED_OK)
        snprintf(bound_ip, sizeof bound_ip, "%s", bind_addr);

    printf("EchoDrive echo server %s\n", ED_VERSION_STRING);
    printf("listening on %s:%d  (Ctrl-C to stop)\n", bound_ip, bound_port);
    printf("LAN test only: never forward this port from the internet.\n");
    fflush(stdout);

    while (!g_stop) {
        int cfd = -1;
        char peer[64];

        peer[0] = '\0';
        st = ed_net_accept(lfd, 500, &cfd, peer, sizeof peer, NULL);
        if (st == ED_ERR_TIMEOUT)
            continue;
        if (st != ED_OK) {
            if (g_stop)
                break;
            fprintf(stderr, "accept failed: %s\n", ed_status_str(st));
            continue;
        }

        conns++;
        serve_client(cfd, peer[0] != '\0' ? peer : "?");
        (void)ed_net_close(cfd);
    }

    (void)ed_net_close(lfd);
    printf("\nstopped after %lld connection(s)\n", conns);
    return 0;
}

/* ------------------------------------------------------------------ */
/* entry point                                                         */
/* ------------------------------------------------------------------ */

static void usage(const char *prog)
{
    printf("usage: %s [--root DIR] [--verbose]\n"
           "       %s --serve [--bind ADDR] [--port N]\n"
           "       %s --daemon [--smbd PATH] [--smb-conf PATH] [--restart-delay N]\n",
           prog, prog, prog);
}

int main(int argc, char **argv)
{
    const char *root = NULL;
    const char *bind_addr = DEFAULT_BIND;
    int serve = 0;
    int daemon_mode = 0;
    const char *smbd_path = DEFAULT_SMBD;
    const char *smb_conf = DEFAULT_SMB_CONF;
    unsigned restart_delay = DEFAULT_RESTART_DELAY;
    int port = DEFAULT_PORT;
    int i;
    int created_base = 0;

    signal(SIGPIPE, SIG_IGN);
    (void)ed_log_init(NULL, ED_LOG_INFO);

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--root") == 0 && i + 1 < argc) {
            root = argv[++i];
        } else if (strcmp(argv[i], "--serve") == 0) {
            serve = 1;
        } else if (strcmp(argv[i], "--daemon") == 0) {
            daemon_mode = 1;
        } else if (strcmp(argv[i], "--smbd") == 0 && i + 1 < argc) {
            smbd_path = argv[++i];
        } else if (strcmp(argv[i], "--smb-conf") == 0 && i + 1 < argc) {
            smb_conf = argv[++i];
        } else if (strcmp(argv[i], "--restart-delay") == 0 && i + 1 < argc) {
            const char *arg = argv[++i];
            char *end = NULL;
            unsigned long v;
            errno = 0;
            v = strtoul(arg, &end, 10);
            if (errno != 0 || end == arg || *end != '\0' || v == 0 || v > 3600) {
                fprintf(stderr, "invalid --restart-delay: %s\n", arg);
                return 2;
            }
            restart_delay = (unsigned)v;
        } else if (strcmp(argv[i], "--bind") == 0 && i + 1 < argc) {
            bind_addr = argv[++i];
        } else if (strcmp(argv[i], "--port") == 0 && i + 1 < argc) {
            port = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--verbose") == 0) {
            g_verbose = 1;
        } else if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            usage(argv[0]);
            return 0;
        } else {
            fprintf(stderr, "unknown option: %s\n", argv[i]);
            usage(argv[0]);
            return 2;
        }
    }

    if (serve && daemon_mode) {
        fprintf(stderr, "--serve and --daemon are mutually exclusive\n");
        return 2;
    }

    if (daemon_mode) {
        if (g_verbose)
            ed_log_set_level(ED_LOG_DEBUG);
        return ed_supervisor_run(smbd_path, smb_conf, restart_delay);
    }

    if (serve)
        return run_server(bind_addr, port);

    if (root != NULL) {
        ed_status mst = ed_fs_mkdir_p(root, 0750);

        if (mst != ED_OK) {
            fprintf(stderr, "cannot use --root %s: %s\n",
                    root, ed_status_str(mst));
            return 2;
        }
        snprintf(g_base, sizeof g_base, "%s", root);
    } else {
        const char *tmp = getenv("TMPDIR");
        size_t tlen;

        if (tmp == NULL || tmp[0] == '\0')
            tmp = "/tmp";

        tlen = strlen(tmp);
        while (tlen > 1 && tmp[tlen - 1] == '/')
            tlen--;

        snprintf(g_base, sizeof g_base, "%.*s/echodrive-systest.XXXXXX",
                 (int)tlen, tmp);
        if (mkdtemp(g_base) == NULL) {
            fprintf(stderr, "mkdtemp failed: %s\n", strerror(errno));
            return 2;
        }
        created_base = 1;
    }

    printf("EchoDrive System Test %s\n", ED_VERSION_STRING);
    printf("====================================\n");
    printf("sandbox: %s\n", g_base);

    test_system();
    test_filesystem();
    test_network();

    if (created_base)
        (void)ed_fs_remove(g_base);

    printf("\n====================================\n");
    printf("RESULT: %d checks, %d failed\n", g_checks, g_failures);
    if (g_failures == 0)
        printf("Phase A capabilities verified on this device.\n");
    else
        printf("Phase A has failing checks, do not build on this yet.\n");

    return g_failures;
}
