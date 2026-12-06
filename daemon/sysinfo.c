/*
 * EchoDrive - system information implementation (Darwin / iOS).
 */

#include <pwd.h>
#include <stdio.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/sysctl.h>
#include <sys/time.h>
#include <sys/utsname.h>
#include <time.h>
#include <unistd.h>

#include "ed_sys.h"

static ed_status sysctl_str(const char *name, char *out, size_t outsz)
{
    size_t len;

    if (name == NULL || out == NULL || outsz == 0)
        return ED_ERR_INVALID;

    out[0] = '\0';
    len = outsz;
    if (sysctlbyname(name, out, &len, NULL, 0) != 0)
        return ED_ERR_SYS;
    if (len == 0)
        return ED_ERR_SYS;

    /* sysctl strings are NUL terminated unless they were truncated. */
    out[outsz - 1] = '\0';
    return ED_OK;
}

static ed_status sysctl_u64(const char *name, unsigned long long *out)
{
    unsigned long long value = 0;
    size_t len = sizeof value;

    if (name == NULL || out == NULL)
        return ED_ERR_INVALID;
    if (sysctlbyname(name, &value, &len, NULL, 0) != 0)
        return ED_ERR_SYS;

    *out = value;
    return ED_OK;
}

ed_status ed_sys_uname(ed_uname *out)
{
    struct utsname u;

    if (out == NULL)
        return ED_ERR_INVALID;
    if (uname(&u) != 0)
        return ED_ERR_SYS;

    memset(out, 0, sizeof *out);
    snprintf(out->sysname, sizeof out->sysname, "%s", u.sysname);
    snprintf(out->nodename, sizeof out->nodename, "%s", u.nodename);
    snprintf(out->release, sizeof out->release, "%s", u.release);
    snprintf(out->version, sizeof out->version, "%s", u.version);
    snprintf(out->machine, sizeof out->machine, "%s", u.machine);
    return ED_OK;
}

ed_status ed_sys_device(ed_device *out)
{
    struct timeval boot;
    size_t len;

    if (out == NULL)
        return ED_ERR_INVALID;

    memset(out, 0, sizeof *out);

    /* Each field is best effort: a missing key leaves it empty. */
    (void)sysctl_str("kern.osversion", out->os_version, sizeof out->os_version);
    (void)sysctl_str("kern.osrelease", out->os_release, sizeof out->os_release);
    (void)sysctl_str("hw.machine", out->hw_machine, sizeof out->hw_machine);
    (void)sysctl_str("hw.model", out->hw_model, sizeof out->hw_model);
    (void)sysctl_u64("hw.memsize", &out->memsize);

    {
        unsigned long long ncpu = 0;

        if (sysctl_u64("hw.ncpu", &ncpu) == ED_OK)
            out->ncpu = (int)ncpu;
    }

    len = sizeof boot;
    if (sysctlbyname("kern.boottime", &boot, &len, NULL, 0) == 0)
        out->boot_time = boot.tv_sec;

    if (out->os_version[0] == '\0' && out->hw_machine[0] == '\0')
        return ED_ERR_SYS;
    return ED_OK;
}

ed_status ed_sys_process(ed_process *out)
{
    struct passwd pw;
    struct passwd *found = NULL;
    char pbuf[1024];
    struct rusage ru;

    if (out == NULL)
        return ED_ERR_INVALID;

    memset(out, 0, sizeof *out);

    out->pid = getpid();
    out->ppid = getppid();
    out->uid = getuid();
    out->euid = geteuid();
    out->gid = getgid();
    out->egid = getegid();
    out->now = time(NULL);

    memset(&pw, 0, sizeof pw);
    if (getpwuid_r(out->uid, &pw, pbuf, sizeof pbuf, &found) == 0 &&
        found != NULL) {
        snprintf(out->user, sizeof out->user, "%s",
                 (found->pw_name != NULL) ? found->pw_name : "");
        snprintf(out->home, sizeof out->home, "%s",
                 (found->pw_dir != NULL) ? found->pw_dir : "");
    } else {
        snprintf(out->user, sizeof out->user, "uid:%d", (int)out->uid);
    }

    if (getrusage(RUSAGE_SELF, &ru) == 0) {
        out->cpu_user_s = (double)ru.ru_utime.tv_sec +
                          (double)ru.ru_utime.tv_usec / 1000000.0;
        out->cpu_sys_s = (double)ru.ru_stime.tv_sec +
                         (double)ru.ru_stime.tv_usec / 1000000.0;
    }

    return ED_OK;
}

ed_status ed_sys_time(char *out, size_t outsz)
{
    struct tm tmv;
    time_t now;

    if (out == NULL || outsz < 25)
        return ED_ERR_INVALID;

    now = time(NULL);
    if (localtime_r(&now, &tmv) == NULL)
        return ED_ERR_SYS;

    if (strftime(out, outsz, "%Y-%m-%dT%H:%M:%S%z", &tmv) == 0)
        return ED_ERR_RANGE;
    return ED_OK;
}
