/*
 * EchoDrive - path handling, pure string logic.
 *
 * This file deliberately has no system dependency.  The whole point is that
 * path policy (normalisation, ".." handling, root confinement) can be unit
 * tested on any host, including the Windows development machine, while the
 * syscall layer (ed_fs.h) stays Darwin specific.
 */

#ifndef ED_PATH_H
#define ED_PATH_H

#include <stddef.h>
#include "echodrive.h"

/*
 * Normalise a POSIX path lexically.
 *
 *   - collapses duplicate '/' and removes "." segments
 *   - resolves ".." without ever climbing above the root of an absolute path
 *   - keeps leading ".." segments of a relative path ("../x" stays "../x")
 *   - strips trailing '/' except for the root itself
 *
 * "/" normalises to "/", "" is rejected, "." normalises to ".".
 * The result never has a trailing slash unless it is exactly "/".
 */
ed_status ed_path_normalize(const char *in, char *out, size_t outsz);

/*
 * Join base + relative and normalise the result.
 * An absolute or empty "rel" is rejected with ED_ERR_INVALID: callers must
 * never be able to hand us an absolute path.
 */
ed_status ed_path_join(const char *base, const char *rel, char *out, size_t outsz);

/*
 * 1 when path is root itself or sits below it. Comparison is done on
 * normalised paths and respects segment boundaries, so "/srv/backup2" is NOT
 * under "/srv/backup".  Returns 0 on any normalisation error.
 */
int ed_path_is_under(const char *path, const char *root);

/*
 * Last component of a normalised path.  Returns a pointer into "path"; the
 * empty string for "/" and for a NULL argument.
 */
const char *ed_path_basename(const char *path);

#endif /* ED_PATH_H */
