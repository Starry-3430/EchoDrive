/*
 * EchoDrive - filesystem layer (Darwin / iOS).
 *
 * Design rules:
 *   - every path that comes from a client goes through ed_fs_resolve_under(),
 *     never straight into open()/stat()
 *   - symlinks are never followed for writes (O_NOFOLLOW) and are reported,
 *     not traversed, by ed_fs_list()
 *   - there is deliberately no recursive delete in this layer
 */

#ifndef ED_FS_H
#define ED_FS_H

#include <stddef.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <time.h>
#include "echodrive.h"

typedef struct {
    unsigned long long size;
    time_t   mtime;
    time_t   atime;
    time_t   ctime;
    dev_t    dev;
    ino_t    ino;
    mode_t   mode;
    int      is_dir;
    int      is_file;
    int      is_symlink;
} ed_stat;

typedef struct {
    unsigned long long total_bytes;
    unsigned long long free_bytes;   /* free for privileged users  */
    unsigned long long avail_bytes;  /* free for this user         */
    unsigned long      block_size;
} ed_fs_space;

typedef struct {
    char name[ED_NAME_MAX];
    unsigned long long size;
    int is_dir;
    int is_file;
    int is_symlink;
} ed_dirent;

/* Return 0 to continue, non-zero to stop early (list still returns ED_OK). */
typedef int (*ed_dir_cb)(const ed_dirent *entry, void *ctx);

/* lstat semantics: symlinks are described, not followed. */
ed_status ed_fs_stat(const char *path, ed_stat *out);

/* ED_OK and exists=0 when the path (or a parent) is missing. */
ed_status ed_fs_exists(const char *path, int *exists);

/*
 * Read at most outsz-1 bytes, NUL terminate, report how many were read and
 * whether the file was longer than the buffer.
 */
ed_status ed_fs_read_file(const char *path, char *out, size_t outsz,
                          size_t *nread, int *truncated);

/* append == 0 truncates, append != 0 appends. sync != 0 calls fsync(2). */
ed_status ed_fs_write_file(const char *path, const void *data, size_t len,
                           int append, int sync);

ed_status ed_fs_mkdir(const char *path, mode_t mode);
ed_status ed_fs_mkdir_p(const char *path, mode_t mode);

/* Deletes a file or an empty directory. Never recursive. */
ed_status ed_fs_remove(const char *path);

ed_status ed_fs_rename(const char *from, const char *to);

ed_status ed_fs_list(const char *path, ed_dir_cb cb, void *ctx);

/*
 * statfs(2) based; reports the volume that holds "path".
 * Note the name: a function cannot share the name of the ed_fs_space
 * typedef, they live in the same C namespace.
 */
ed_status ed_fs_disk_space(const char *path, ed_fs_space *out);

ed_status ed_fs_realpath(const char *path, char *out, size_t outsz);

/*
 * Resolve a client supplied relative path against an absolute share root and
 * prove the result stays inside that root, symlinks included.
 *
 * must_exist == 0 allows the final component to be missing (create case).
 * Returns ED_ERR_RANGE when the path escapes the root, in any form:
 * "../x", "a/../../x", absolute input, or a symlink pointing outside.
 */
ed_status ed_fs_resolve_under(const char *root, const char *rel,
                              int must_exist, char *out, size_t outsz);

#endif /* ED_FS_H */
