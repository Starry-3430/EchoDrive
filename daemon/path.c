/*
 * EchoDrive - lexical path handling.
 *
 * Pure string code: no syscalls, no platform headers beyond <string.h> and
 * <stdlib.h>.  That is what allows tests/host_path_test.c to run on the
 * Windows development host, where the Darwin syscall layer cannot compile.
 */

#include <stdlib.h>
#include <string.h>

#include "ed_path.h"

ed_status ed_path_normalize(const char *in, char *out, size_t outsz)
{
    size_t inlen;
    size_t len = 0;                 /* bytes written to buf            */
    size_t nseg = 0;                /* segments currently in buf       */
    size_t nreal = 0;               /* of which are ordinary segments  */
    size_t seg_text[ED_PATH_MAX_SEGMENTS];
    char *buf;
    const char *p;
    int absolute;

    if (in == NULL || out == NULL || outsz == 0)
        return ED_ERR_INVALID;
    if (in[0] == '\0')
        return ED_ERR_INVALID;

    inlen = strlen(in);
    if (inlen >= ED_PATH_MAX)
        return ED_ERR_RANGE;

    /* Normalisation never makes a path longer than the input plus one '/' */
    buf = (char *)malloc(inlen + 2);
    if (buf == NULL)
        return ED_ERR_NOMEM;

    absolute = (in[0] == '/');

    for (p = in; *p != '\0'; ) {
        const char *s;
        size_t slen;

        while (*p == '/')
            p++;
        if (*p == '\0')
            break;

        s = p;
        while (*p != '\0' && *p != '/')
            p++;
        slen = (size_t)(p - s);

        if (slen == 1 && s[0] == '.')
            continue;

        if (slen == 2 && s[0] == '.' && s[1] == '.') {
            if (nreal > 0) {
                /* Drop the last ordinary segment.  Ordinary segments are
                 * always a suffix of the array, so "nseg - 1" is it. */
                nreal--;
                nseg--;
                len = (nseg == 0) ? 0 : seg_text[nseg] - 1;
            } else if (!absolute) {
                /* Leading ".." of a relative path cannot be resolved
                 * lexically; keep it. */
                if (nseg >= ED_PATH_MAX_SEGMENTS) {
                    free(buf);
                    return ED_ERR_RANGE;
                }
                if (len != 0)
                    buf[len++] = '/';
                seg_text[nseg++] = len;
                buf[len++] = '.';
                buf[len++] = '.';
            }
            /* absolute && nreal == 0: "/.." is "/", nothing to do */
            continue;
        }

        if (nseg >= ED_PATH_MAX_SEGMENTS) {
            free(buf);
            return ED_ERR_RANGE;
        }
        if (len != 0)
            buf[len++] = '/';
        seg_text[nseg++] = len;
        memcpy(buf + len, s, slen);
        len += slen;
        nreal++;
    }

    if (absolute) {
        if (len == 0) {
            if (outsz < 2) {
                free(buf);
                return ED_ERR_RANGE;
            }
            out[0] = '/';
            out[1] = '\0';
            free(buf);
            return ED_OK;
        }
        if (len + 2 > outsz) {
            free(buf);
            return ED_ERR_RANGE;
        }
        memmove(buf + 1, buf, len);
        buf[0] = '/';
        len++;
    } else if (len == 0) {
        if (outsz < 2) {
            free(buf);
            return ED_ERR_RANGE;
        }
        out[0] = '.';
        out[1] = '\0';
        free(buf);
        return ED_OK;
    }

    if (len + 1 > outsz) {
        free(buf);
        return ED_ERR_RANGE;
    }
    memcpy(out, buf, len);
    out[len] = '\0';
    free(buf);
    return ED_OK;
}

ed_status ed_path_join(const char *base, const char *rel, char *out, size_t outsz)
{
    char tmp[ED_PATH_MAX];
    size_t blen;
    size_t rlen;

    if (base == NULL || rel == NULL || out == NULL || outsz == 0)
        return ED_ERR_INVALID;
    if (rel[0] == '\0')
        return ED_ERR_INVALID;

    /* A client supplied absolute path must never be joined onto the root. */
    if (rel[0] == '/')
        return ED_ERR_INVALID;

    blen = strlen(base);
    rlen = strlen(rel);

    if (blen == 0)
        return ed_path_normalize(rel, out, outsz);

    /* base + '/' + rel + NUL */
    if (blen + 1 + rlen + 1 > sizeof tmp)
        return ED_ERR_RANGE;

    memcpy(tmp, base, blen);
    if (tmp[blen - 1] != '/')
        tmp[blen++] = '/';
    memcpy(tmp + blen, rel, rlen);
    tmp[blen + rlen] = '\0';

    return ed_path_normalize(tmp, out, outsz);
}

int ed_path_is_under(const char *path, const char *root)
{
    char p[ED_PATH_MAX];
    char r[ED_PATH_MAX];
    size_t rlen;

    if (ed_path_normalize(path, p, sizeof p) != ED_OK)
        return 0;
    if (ed_path_normalize(root, r, sizeof r) != ED_OK)
        return 0;

    /* Everything absolute lives under "/". */
    if (strcmp(r, "/") == 0)
        return p[0] == '/';

    rlen = strlen(r);
    if (strncmp(p, r, rlen) != 0)
        return 0;
    if (p[rlen] == '\0' || p[rlen] == '/')
        return 1;
    return 0;
}

const char *ed_path_basename(const char *path)
{
    const char *slash;

    if (path == NULL)
        return "";

    slash = strrchr(path, '/');
    if (slash == NULL)
        return path;

    return slash + 1;
}
