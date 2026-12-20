/*
 * Host side syntax gate for the public headers.
 *
 * Compiling this file proves that every header is self contained and that the
 * declarations agree with each other. It is a real compile, not a lint pass,
 * and it runs on Windows where the Darwin syscall layer cannot be built.
 *
 * MinGW has no uid_t / gid_t (Darwin gets both from <sys/types.h>), so they
 * are shimmed here for the host check only. Nothing in the device build sees
 * this file.
 */

#include <sys/types.h>

#if defined(_WIN32)
typedef unsigned int uid_t;
typedef unsigned int gid_t;
#endif

#include "echodrive.h"
#include "ed_path.h"
#include "ed_log.h"
#include "ed_fs.h"
#include "ed_net.h"
#include "ed_sys.h"
#include "ed_supervisor.h"

/* The typedef and the function may not share a name. */
static ed_fs_space sample_space;
static ed_status (*const space_fn)(const char *, ed_fs_space *) = ed_fs_disk_space;

int main(void)
{
    sample_space.total_bytes = 0;
    return (space_fn == 0) ? 1 : 0;
}
