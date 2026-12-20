/*
 * EchoDrive - Phase D: Samba service watchdog.
 */

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "echodrive.h"
#include "ed_log.h"
#include "ed_supervisor.h"

#define ED_KILLALL_PATH "/usr/bin/killall"

static volatile sig_atomic_t g_stop;
static volatile sig_atomic_t g_reload;
static volatile sig_atomic_t g_child;

/*
 * Signal handlers only set a flag and ask the child to stop. All the work
 * (logging, reaping, restarting) happens in the main loop.
 */
static void on_stop_signal(int sig)
{
    (void)sig;
    g_stop = 1;
    if (g_child > 0)
        (void)kill((pid_t)g_child, SIGTERM);
}

static void on_reload_signal(int sig)
{
    (void)sig;
    g_reload = 1;
    if (g_child > 0)
        (void)kill((pid_t)g_child, SIGTERM);
}

static void install_signal_handlers(void)
{
    struct sigaction sa;

    memset(&sa, 0, sizeof sa);
    sigemptyset(&sa.sa_mask);

    sa.sa_handler = on_stop_signal;
    (void)sigaction(SIGTERM, &sa, NULL);
    (void)sigaction(SIGINT, &sa, NULL);

    sa.sa_handler = on_reload_signal;
    (void)sigaction(SIGHUP, &sa, NULL);

    (void)signal(SIGPIPE, SIG_IGN);
}

/* Sleep that wakes up early when SIGTERM/SIGINT/SIGHUP arrives. */
static void sleep_seconds(unsigned seconds)
{
    struct timespec req;

    req.tv_sec = (time_t)seconds;
    req.tv_nsec = 0;

    while (nanosleep(&req, &req) == -1) {
        if (errno != EINTR)
            break;
        if (g_stop || g_reload)
            break;
    }
}

/*
 * Remove orphaned smbd processes left by an earlier daemon instance. This is
 * called only at daemon startup and shutdown, never while the daemon has a
 * live child, so it cannot race with a normal restart.
 */
static void kill_all_smbd(void)
{
    pid_t pid;
    int status;

    pid = fork();
    if (pid < 0) {
        ed_log_warn("daemon: fork for killall failed: %s", strerror(errno));
        return;
    }
    if (pid == 0) {
        int fd = open("/dev/null", O_RDWR);

        if (fd >= 0) {
            (void)dup2(fd, STDOUT_FILENO);
            (void)dup2(fd, STDERR_FILENO);
            if (fd > STDERR_FILENO)
                (void)close(fd);
        }
        {
            char *const args[] = {
                (char *)ED_KILLALL_PATH,
                (char *)"smbd",
                NULL
            };
            execv(ED_KILLALL_PATH, args);
        }
        _exit(127);
    }

    while (waitpid(pid, &status, 0) < 0 && errno == EINTR)
        ;
}

static pid_t spawn_smbd(const char *smbd_path, const char *smb_conf)
{
    pid_t pid;

    pid = fork();
    if (pid != 0)
        return pid;

    {
        int fd = open("/dev/null", O_RDONLY);

        if (fd >= 0) {
            (void)dup2(fd, STDIN_FILENO);
            if (fd > STDERR_FILENO)
                (void)close(fd);
        }
    }

    /*
     * Put smbd in its own process group. Samba's smbd parent calls
     * kill(0, SIGTERM) while shutting down (source3/smbd/server.c); if smbd
     * shared our process group, that would also kill this daemon. smbd is
     * started with --no-process-group so it will not call setsid() itself;
     * setpgid() gives it a private group without detaching it from us.
     */
    if (setpgid(0, 0) != 0) {
        fprintf(stderr, "echodrive-daemon: setpgid failed: %s\n",
                strerror(errno));
        _exit(127);
    }

    {
        char *const args[] = {
            (char *)smbd_path,
            (char *)"-F",
            (char *)"--no-process-group",
            (char *)"-s",
            (char *)smb_conf,
            NULL
        };
        execv(smbd_path, args);
    }

    fprintf(stderr, "echodrive-daemon: exec %s failed: %s\n",
            smbd_path, strerror(errno));
    _exit(127);
}

int ed_supervisor_run(const char *smbd_path, const char *smb_conf,
                      unsigned restart_delay_sec)
{
    unsigned delay = restart_delay_sec == 0 ? 5 : restart_delay_sec;
    time_t started;

    g_stop = 0;
    g_reload = 0;
    g_child = 0;

    install_signal_handlers();

    ed_log_info("daemon: EchoDrive %s starting (smbd=%s smb.conf=%s delay=%us)",
                ED_VERSION_STRING, smbd_path, smb_conf, delay);

    if (access(smbd_path, X_OK) != 0)
        ed_log_error("daemon: smbd is not executable: %s (%s)",
                     smbd_path, strerror(errno));
    if (access(smb_conf, R_OK) != 0)
        ed_log_error("daemon: smb.conf is not readable: %s (%s)",
                     smb_conf, strerror(errno));

    ed_log_info("daemon: cleaning up stale smbd processes");
    kill_all_smbd();

    while (!g_stop) {
        int status = 0;
        pid_t child;
        pid_t w = -1;

        if (g_reload) {
            /* No child is running; a pending HUP just means "start now". */
            g_reload = 0;
        }

        child = spawn_smbd(smbd_path, smb_conf);
        if (child < 0) {
            ed_log_error("daemon: fork failed: %s (retrying in %us)",
                         strerror(errno), delay);
            sleep_seconds(delay);
            continue;
        }

        g_child = (sig_atomic_t)child;
        started = time(NULL);
        ed_log_info("daemon: smbd started (pid %ld)", (long)child);

        /* Close the fork()->g_child race: if a signal arrived in that
         * window, forward it to the child now. */
        if (g_stop || g_reload)
            (void)kill(child, SIGTERM);

        for (;;) {
            w = waitpid(child, &status, 0);
            if (w == child)
                break;
            if (w < 0 && errno == EINTR)
                continue;
            break;
        }

        g_child = 0;

        if (w == child) {
            long ran = (long)(time(NULL) - started);

            if (WIFEXITED(status)) {
                ed_log_warn("daemon: smbd (pid %ld) exited with status %d after %lds",
                            (long)child, WEXITSTATUS(status), ran);
            } else if (WIFSIGNALED(status)) {
                ed_log_warn("daemon: smbd (pid %ld) killed by signal %d after %lds",
                            (long)child, WTERMSIG(status), ran);
            } else {
                ed_log_warn("daemon: smbd (pid %ld) exited (status 0x%x) after %lds",
                            (long)child, (unsigned)status, ran);
            }
        } else {
            ed_log_error("daemon: waitpid failed: %s", strerror(errno));
        }

        if (g_stop)
            break;

        if (g_reload) {
            g_reload = 0;
            ed_log_info("daemon: SIGHUP received; restarting smbd");
        } else {
            ed_log_info("daemon: restarting smbd in %u second(s)", delay);
            sleep_seconds(delay);
            if (g_reload)
                g_reload = 0;   /* nothing is running; start immediately */
        }
    }

    ed_log_info("daemon: stopping");
    kill_all_smbd();
    ed_log_info("daemon: stopped");
    return 0;
}
