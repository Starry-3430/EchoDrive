/*
 * EchoDrive - common definitions shared by every module.
 *
 * Target: iPad4,1 / iOS 12.5.8 / Darwin 18.7.0 / arm64 (never arm64e).
 * Everything here must stay dependency free: no Darwin-only headers, so the
 * portable half of the tree can also be compiled on a development host.
 */

#ifndef ECHODRIVE_H
#define ECHODRIVE_H

#include <stddef.h>

#define ED_VERSION_MAJOR 0
#define ED_VERSION_MINOR 1
#define ED_VERSION_PATCH 0
#define ED_VERSION_STRING "0.1.0-phaseA"

/*
 * Limits.  Darwin/iOS define PATH_MAX as 1024; we do not include <limits.h>
 * here so the value is pinned instead of platform derived.
 */
#define ED_PATH_MAX 1024
#define ED_NAME_MAX 256
#define ED_PATH_MAX_SEGMENTS 128

/* Every public function returns one of these. 0 is always success. */
typedef enum {
    ED_OK             =   0,
    ED_ERR_INVALID    =  -1,  /* bad argument / malformed input           */
    ED_ERR_NOMEM      =  -2,  /* allocation failed                        */
    ED_ERR_IO         =  -3,  /* generic read/write/stat failure          */
    ED_ERR_EXIST      =  -4,  /* already exists                           */
    ED_ERR_NOENT      =  -5,  /* does not exist                           */
    ED_ERR_PERM       =  -6,  /* permission denied                        */
    ED_ERR_RANGE      =  -7,  /* escapes root, or buffer too small        */
    ED_ERR_NET        =  -8,  /* socket failure / peer closed             */
    ED_ERR_TIMEOUT    =  -9,  /* operation timed out                      */
    ED_ERR_SYS        = -10,  /* sysctl / uname / rusage failure          */
    ED_ERR_UNSUPPORTED= -11   /* not available on this platform           */
} ed_status;

static inline const char *ed_status_str(ed_status st)
{
    switch (st) {
    case ED_OK:              return "OK";
    case ED_ERR_INVALID:     return "EINVAL";
    case ED_ERR_NOMEM:       return "ENOMEM";
    case ED_ERR_IO:          return "EIO";
    case ED_ERR_EXIST:       return "EEXIST";
    case ED_ERR_NOENT:       return "ENOENT";
    case ED_ERR_PERM:        return "EPERM";
    case ED_ERR_RANGE:       return "ERANGE";
    case ED_ERR_NET:         return "ENET";
    case ED_ERR_TIMEOUT:     return "ETIMEDOUT";
    case ED_ERR_SYS:         return "ESYS";
    case ED_ERR_UNSUPPORTED: return "EUNSUPPORTED";
    default:                 return "EUNKNOWN";
    }
}

#define ED_ARRAY_LEN(a) (sizeof (a) / sizeof ((a)[0]))

#endif /* ECHODRIVE_H */
