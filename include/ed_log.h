/*
 * EchoDrive - logging.
 *
 * One line per event: "YYYY-MM-DD HH:MM:SS.mmm [LEVEL] message".
 * Lines are flushed immediately: a NAS that loses its last log lines on a
 * crash is useless for diagnosing that crash.
 *
 * Never pass passwords, hashes or full credential material to this API.
 */

#ifndef ED_LOG_H
#define ED_LOG_H

#include <stddef.h>
#include "echodrive.h"

/* Lower value = more severe. Filtering keeps messages <= configured level. */
typedef enum {
    ED_LOG_ERROR = 0,
    ED_LOG_WARN  = 1,
    ED_LOG_INFO  = 2,
    ED_LOG_DEBUG = 3
} ed_log_level;

/*
 * path == NULL : log to stderr only.
 * path != NULL : append to that file and stop echoing to stderr.
 * The file is opened with O_NOFOLLOW, so a symlink at "path" is refused
 * instead of being followed.
 */
ed_status ed_log_init(const char *path, ed_log_level level);
void ed_log_close(void);
void ed_log_set_level(ed_log_level level);

const char *ed_log_level_str(ed_log_level level);
ed_status ed_log_level_parse(const char *s, ed_log_level *out);

void ed_log(ed_log_level level, const char *fmt, ...)
    __attribute__((format(printf, 2, 3)));

#define ed_log_error(...) ed_log(ED_LOG_ERROR, __VA_ARGS__)
#define ed_log_warn(...)  ed_log(ED_LOG_WARN,  __VA_ARGS__)
#define ed_log_info(...)  ed_log(ED_LOG_INFO,  __VA_ARGS__)
#define ed_log_debug(...) ed_log(ED_LOG_DEBUG, __VA_ARGS__)

#endif /* ED_LOG_H */
