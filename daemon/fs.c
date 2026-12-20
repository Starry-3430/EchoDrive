/*
 * EchoDrive - filesystem layer implementation (Darwin / iOS).
 */

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include "ed_fs.h"
#include "ed_path.h"

static ed_status errno_to_status(int e)
{
    switch (e) {
    case 0:             return ED_OK;
    case ENOENT:        return ED_ERR_NOENT;
    case EACCES:
    case EPERM:         return ED_ERR_PERM;
    case EEXIST:        return ED_ERR_EXIST;
    case ELOOP:         return ED_ERR_PERM;   /* O_NOFOLLOW hit a symlink */
    case ENAMETOOLONG:  return ED_ERR_RANGE;
    case ENOMEM:        return ED_ERR_NOMEM;
    case ENOTDIR:       return ED_ERR_INVALID;
    default:            return ED_ERR_IO;
    }
}

ed_status ed_fs_stat(const char *path, ed_stat *out)
{
    struct stat st;

    if (path == NULL || out == NULL)
        return ED_ERR_INVALID;
    if (lstat(path, &st) != 0)
        return errno_to_status(errno);

    memset(out, 0, sizeof *out);
    out->size = (unsigned long long)st.st_size;
    out->mtime = st.st_mtime;
    out->atime = st.st_atime;
    out->ctime = st.st_ctime;
    out->dev = st.st_dev;
    out->ino = st.st_ino;
    out->mode = st.st_mode;
    out->is_dir = S_ISDIR(st.st_mode) ? 1 : 0;
    out->is_file = S_ISREG(st.st_mode) ? 1 : 0;
    out->is_symlink = S_ISLNK(st.st_mode) ? 1 : 0;
    return ED_OK;
}

ed_status ed_fs_exists(const char *path, int *exists)
{
    struct stat st;

    if (path == NULL || exists == NULL)
        return ED_ERR_INVALID;

    if (lstat(path, &st) == 0) {
        *exists = 1;
        return ED_OK;
    }
    if (errno == ENOENT || errno == ENOTDIR) {
        *exists = 0;
        return ED_OK;
    }
    return errno_to_status(errno);
}

ed_status ed_fs_read_file(const char *path, char *out, size_t outsz,
                          size_t *nread, int *truncated)
{
    int fd;
    size_t total = 0;

    if (path == NULL || out == NULL || outsz == 0)
        return ED_ERR_INVALID;
    if (nread != NULL)
        *nread = 0;
    if (truncated != NULL)
        *truncated = 0;

    fd = open(path, O_RDONLY | O_NOFOLLOW);
    if (fd < 0)
        return errno_to_status(errno);

    for (;;) {
        ssize_t n;

        if (total + 1 >= outsz) {
            /* Buffer full. One probe byte tells us whether data was cut. */
            char probe;

            n = read(fd, &probe, 1);
            if (n > 0 && truncated != NULL)
                *truncated = 1;
            break;
        }

        n = read(fd, out + total, outsz - 1 - total);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            close(fd);
            return errno_to_status(errno);
        }
        if (n == 0)
            break;
        total += (size_t)n;
    }

    close(fd);
    out[total] = '\0';
    if (nread != NULL)
        *nread = total;
    return ED_OK;
}

ed_status ed_fs_write_file(const char *path, const void *data, size_t len,
                           int append, int sync)
{
    const char *p = (const char *)data;
    size_t done = 0;
    int flags;
    int fd;

    if (path == NULL || (data == NULL && len != 0))
        return ED_ERR_INVALID;

    flags = O_WRONLY | O_CREAT | O_NOFOLLOW;
    flags |= (append != 0) ? O_APPEND : O_TRUNC;

    fd = open(path, flags, 0640);
    if (fd < 0)
        return errno_to_status(errno);

    while (done < len) {
        ssize_t n = write(fd, p + done, len - done);

        if (n < 0) {
            if (errno == EINTR)
                continue;
            close(fd);
            return errno_to_status(errno);
        }
        done += (size_t)n;
    }

    if (sync != 0 && fsync(fd) != 0) {
        close(fd);
        return ED_ERR_IO;
    }
    if (close(fd) != 0)
        return ED_ERR_IO;
    return ED_OK;
}

ed_status ed_fs_mkdir(const char *path, mode_t mode)
{
    if (path == NULL)
        return ED_ERR_INVALID;
    if (mkdir(path, mode) != 0)
        return errno_to_status(errno);
    return ED_OK;
}

ed_status ed_fs_mkdir_p(const char *path, mode_t mode)
{
    char work[ED_PATH_MAX];
    size_t i;
    size_t len;
    ed_status st;

    if (path == NULL)
        return ED_ERR_INVALID;

    st = ed_path_normalize(path, work, sizeof work);
    if (st != ED_OK)
        return st;

    len = strlen(work);
    for (i = 1; i < len; i++) {
        if (work[i] != '/')
            continue;
        work[i] = '\0';
        if (mkdir(work, mode) != 0 && errno != EEXIST) {
            st = errno_to_status(errno);
            return st;
        }
        work[i] = '/';
    }

    if (mkdir(work, mode) != 0 && errno != EEXIST)
        return errno_to_status(errno);
    return ED_OK;
}

ed_status ed_fs_remove(const char *path)
{
    if (path == NULL)
        return ED_ERR_INVALID;

    if (unlink(path) == 0)
        return ED_OK;

    /* Darwin reports EPERM (not EISDIR) when unlinking a directory. */
    if (errno == EPERM || errno == EISDIR) {
        if (rmdir(path) == 0)
            return ED_OK;
    }
    return errno_to_status(errno);
}

ed_status ed_fs_rename(const char *from, const char *to)
{
    if (from == NULL || to == NULL)
        return ED_ERR_INVALID;
    if (rename(from, to) != 0)
        return errno_to_status(errno);
    return ED_OK;
}

ed_status ed_fs_list(const char *path, ed_dir_cb cb, void *ctx)
{
    DIR *dir;
    struct dirent *de;

    if (path == NULL || cb == NULL)
        return ED_ERR_INVALID;

    dir = opendir(path);
    if (dir == NULL)
        return errno_to_status(errno);

    while ((de = readdir(dir)) != NULL) {
        ed_dirent entry;
        char full[ED_PATH_MAX];

        if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0)
            continue;
        if (strlen(de->d_name) >= ED_NAME_MAX)
            continue;

        memset(&entry, 0, sizeof entry);
        strncpy(entry.name, de->d_name, ED_NAME_MAX - 1);

        if (ed_path_join(path, entry.name, full, sizeof full) == ED_OK) {
            struct stat st;

            if (lstat(full, &st) == 0) {
                entry.size = (unsigned long long)st.st_size;
                entry.is_dir = S_ISDIR(st.st_mode) ? 1 : 0;
                entry.is_file = S_ISREG(st.st_mode) ? 1 : 0;
                entry.is_symlink = S_ISLNK(st.st_mode) ? 1 : 0;
            }
        }

        if (cb(&entry, ctx) != 0)
            break;
    }

    closedir(dir);
    return ED_OK;
}

ed_status ed_fs_disk_space(const char *path, ed_fs_space *out)
{
    struct statfs fs;

    if (path == NULL || out == NULL)
        return ED_ERR_INVALID;
    if (statfs(path, &fs) != 0)
        return errno_to_status(errno);

    memset(out, 0, sizeof *out);
    out->block_size = (unsigned long)fs.f_bsize;
    out->total_bytes = (unsigned long long)fs.f_blocks * (unsigned long long)fs.f_bsize;
    out->free_bytes = (unsigned long long)fs.f_bfree * (unsigned long long)fs.f_bsize;
    out->avail_bytes = (unsigned long long)fs.f_bavail * (unsigned long long)fs.f_bsize;
    return ED_OK;
}

ed_status ed_fs_realpath(const char *path, char *out, size_t outsz)
{
    char buf[ED_PATH_MAX];
    char *resolved;
    size_t len;

    if (path == NULL || out == NULL || outsz == 0)
        return ED_ERR_INVALID;

    /*
     * realpath(3) insists on a PATH_MAX sized buffer when given one, so the
     * caller's buffer size is decoupled from it here.
     */
    resolved = realpath(path, buf);
    if (resolved == NULL)
        return errno_to_status(errno);

    len = strlen(resolved);
    if (len + 1 > outsz)
        return ED_ERR_RANGE;
    memcpy(out, resolved, len + 1);
    return ED_OK;
}

ed_status ed_fs_resolve_under(const char *root, const char *rel,
                              int must_exist, char *out, size_t outsz)
{
    char root_norm[ED_PATH_MAX];
    char cand[ED_PATH_MAX];
    char real_root[ED_PATH_MAX];
    char real_full[ED_PATH_MAX];
    ed_status st;

    if (root == NULL || rel == NULL || out == NULL || outsz == 0)
        return ED_ERR_INVALID;
    if (rel[0] == '\0')
        return ED_ERR_INVALID;
    if (rel[0] == '/')
        return ED_ERR_RANGE;

    st = ed_path_normalize(root, root_norm, sizeof root_norm);
    if (st != ED_OK)
        return st;

    st = ed_path_join(root_norm, rel, cand, sizeof cand);
    if (st != ED_OK)
        return st;

    /* Cheap lexical rejection before any syscall. */
    if (!ed_path_is_under(cand, root_norm))
        return ED_ERR_RANGE;

    if (ed_fs_realpath(root_norm, real_root, sizeof real_root) != ED_OK)
        return ED_ERR_NOENT;

    if (must_exist != 0) {
        if (ed_fs_realpath(cand, real_full, sizeof real_full) != ED_OK)
            return ED_ERR_NOENT;
    } else {
        const char *base = ed_path_basename(cand);
        char parent[ED_PATH_MAX];
        size_t blen = strlen(base);
        size_t plen;

        if (blen == 0)
            return ED_ERR_INVALID;

        /* cand is absolute, so plen >= 1 and cand[plen - 1] is '/'. */
        plen = (size_t)(base - cand);
        if (plen == 0)
            return ED_ERR_INVALID;
        if (plen > sizeof parent)
            return ED_ERR_RANGE;

        if (plen == 1) {
            parent[0] = '/';
            parent[1] = '\0';
        } else {
            memcpy(parent, cand, plen - 1);
            parent[plen - 1] = '\0';
        }

        if (ed_fs_realpath(parent, real_full, sizeof real_full) != ED_OK)
            return ED_ERR_NOENT;

        st = ed_path_join(real_full, base, real_full, sizeof real_full);
        if (st != ED_OK)
            return st;
    }

    /* Authoritative check: the resolved, symlink-free path must stay inside. */
    if (!ed_path_is_under(real_full, real_root))
        return ED_ERR_RANGE;

    if (strlen(real_full) + 1 > outsz)
        return ED_ERR_RANGE;
    memcpy(out, real_full, strlen(real_full) + 1);
    return ED_OK;
}
