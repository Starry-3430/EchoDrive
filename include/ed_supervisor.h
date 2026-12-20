/*
 * EchoDrive - Phase D: Samba service watchdog.
 *
 * The daemon runs in the foreground and is owned by launchd. It starts
 * smbd as a child, restarts it when it exits, and stops it on SIGTERM or
 * SIGINT. SIGHUP restarts smbd to pick up a new smb.conf.
 *
 * smbd is started as:
 *   smbd -F --no-process-group -s <smb.conf>
 * -F keeps it in the foreground; --no-process-group skips setsid() (Samba
 * 4.10 passes this flag as no_session to become_daemon()).
 */

#ifndef ED_SUPERVISOR_H
#define ED_SUPERVISOR_H

#include "echodrive.h"

int ed_supervisor_run(const char *smbd_path,
                      const char *smb_conf,
                      unsigned restart_delay_sec);

#endif /* ED_SUPERVISOR_H */
