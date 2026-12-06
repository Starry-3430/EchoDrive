/*
 * EchoDrive - TCP helpers (Darwin / iOS).
 *
 * Only the pieces Phase A/B need: listen, accept, connect, send, receive.
 * Every socket disables SIGPIPE via SO_NOSIGPIPE so a vanished client can
 * never kill the daemon with a signal.
 *
 * Timeouts are milliseconds; 0 or negative means "block indefinitely".
 */

#ifndef ED_NET_H
#define ED_NET_H

#include <stddef.h>
#include "echodrive.h"

/*
 * Bind and listen. host == NULL means "any", "0.0.0.0" is IPv4 any.
 * port == 0 lets the kernel pick an ephemeral port (see ed_net_local_addr).
 */
ed_status ed_net_listen(const char *host, int port, int backlog, int *fd_out);

/* getsockname(2): actual address and port the socket is bound to. */
ed_status ed_net_local_addr(int fd, char *ip_out, size_t ip_sz, int *port_out);

/*
 * poll() first so a silent network cannot block the caller forever.
 * peer_ip / peer_port may be NULL.
 */
ed_status ed_net_accept(int listen_fd, int timeout_ms, int *client_fd,
                        char *peer_ip, size_t peer_sz, int *peer_port);

ed_status ed_net_connect(const char *host, int port, int timeout_ms, int *fd_out);

/* Writes all len bytes; ED_ERR_NET if the peer goes away. */
ed_status ed_net_send_all(int fd, const void *buf, size_t len);

/*
 * One recv(2). ED_OK with *got == 0 means the peer closed cleanly;
 * ED_ERR_TIMEOUT when nothing arrived in time.
 */
ed_status ed_net_recv_some(int fd, void *buf, size_t cap, int timeout_ms,
                           size_t *got);

/*
 * Read exactly len bytes. On failure *got still reports the partial count:
 * ED_ERR_TIMEOUT (too slow) or ED_ERR_NET (peer closed early).
 */
ed_status ed_net_recv_exact(int fd, void *buf, size_t len, int timeout_ms,
                            size_t *got);

/* SO_RCVTIMEO; ms <= 0 disables the timeout. */
ed_status ed_net_set_recv_timeout(int fd, int timeout_ms);

/* Closes and returns ED_OK, also for an already closed fd (-1). */
ed_status ed_net_close(int fd);

#endif /* ED_NET_H */
