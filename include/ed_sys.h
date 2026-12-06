/*
 * EchoDrive - system information (Darwin / iOS).
 *
 * Only long-stable interfaces are used: uname(2), sysctlbyname(3),
 * getrusage(2), getpwuid_r(3), gettimeofday(2).  Nothing newer than iOS 12
 * and no kinfo_proc / libproc internals, whose layout is ABI sensitive.
 */

#ifndef ED_SYS_H
#define ED_SYS_H

#include <stddef.h>
#include <sys/types.h>
#include <time.h>
#include "echodrive.h"

typedef struct {
    char sysname[64];
    char nodename[256];
    char release[64];
    char version[256];
    char machine[64];
} ed_uname;

typedef struct {
    char os_version[64];   /* kern.osversion  -> build, e.g. 16H88       */
    char os_release[64];   /* kern.osrelease  -> Darwin, e.g. 18.7.0     */
    char hw_machine[64];   /* hw.machine      -> iPad4,1                */
    char hw_model[64];     /* hw.model        -> iPad4,1                */
    unsigned long long memsize;
    int ncpu;
    time_t boot_time;      /* 0 when kern.boottime is unavailable        */
} ed_device;

typedef struct {
    pid_t pid;
    pid_t ppid;
    uid_t uid;
    uid_t euid;
    gid_t gid;
    gid_t egid;
    char user[64];
    char home[256];
    double cpu_user_s;
    double cpu_sys_s;
    time_t now;
} ed_process;

ed_status ed_sys_uname(ed_uname *out);

/* Fields that cannot be read are left empty / zero; ED_OK means "attempted". */
ed_status ed_sys_device(ed_device *out);

ed_status ed_sys_process(ed_process *out);

/* ISO 8601 local time, e.g. "2026-12-06T12:56:52+0800". */
ed_status ed_sys_time(char *out, size_t outsz);

#endif /* ED_SYS_H */
