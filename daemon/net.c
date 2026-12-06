/*
 * EchoDrive - TCP helpers implementation (Darwin / iOS).
 */

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/types.h>
#include <unistd.h>

#include "ed_net.h"

static long long now_ms(void)
{
    struct timeval tv;

    gettimeofday(&tv, NULL);
    return (long long)tv.tv_sec * 1000 + (long long)(tv.tv_usec / 1000);
}

/*
 * A closed peer must never be able to raise SIGPIPE in the daemon, so every
 * socket we create gets SO_NOSIGPIPE where the platform offers it.
 */
static void tune_socket(int fd)
{
#ifdef SO_NOSIGPIPE
    int one = 1;

    (void)setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
#else
    (void)fd;
#endif
}

static ed_status addr_to_text(const struct sockaddr_storage *ss,
                             char *ip, size_t ip_sz, int *port)
{
    if (ss->ss_family == AF_INET) {
        const struct sockaddr_in *sin = (const struct sockaddr_in *)ss;

        if (ip != NULL && ip_sz > 0 &&
            inet_ntop(AF_INET, &sin->sin_addr, ip, (socklen_t)ip_sz) == NULL)
            return ED_ERR_NET;
        if (port != NULL)
            *port = (int)ntohs(sin->sin_port);
        return ED_OK;
    }

    if (ss->ss_family == AF_INET6) {
        const struct sockaddr_in6 *sin6 = (const struct sockaddr_in6 *)ss;

        if (ip != NULL && ip_sz > 0 &&
            inet_ntop(AF_INET6, &sin6->sin6_addr, ip, (socklen_t)ip_sz) == NULL)
            return ED_ERR_NET;
        if (port != NULL)
            *port = (int)ntohs(sin6->sin6_port);
        return ED_OK;
    }

    return ED_ERR_UNSUPPORTED;
}

ed_status ed_net_listen(const char *host, int port, int backlog, int *fd_out)
{
    struct addrinfo hints;
    struct addrinfo *res = NULL;
    struct addrinfo *ai;
    char portstr[16];
    int rc;

    if (fd_out == NULL || port < 0 || port > 65535 || backlog <= 0)
        return ED_ERR_INVALID;

    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags = AI_PASSIVE;

    snprintf(portstr, sizeof portstr, "%d", port);

    rc = getaddrinfo(host, portstr, &hints, &res);
    if (rc != 0)
        return ED_ERR_NET;

    for (ai = res; ai != NULL; ai = ai->ai_next) {
        int one = 1;
        int fd = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);

        if (fd < 0)
            continue;

        tune_socket(fd);
        (void)setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);

        if (bind(fd, ai->ai_addr, ai->ai_addrlen) == 0 &&
            listen(fd, backlog) == 0) {
            *fd_out = fd;
            freeaddrinfo(res);
            return ED_OK;
        }
        close(fd);
    }

    freeaddrinfo(res);
    return ED_ERR_NET;
}

ed_status ed_net_local_addr(int fd, char *ip_out, size_t ip_sz, int *port_out)
{
    struct sockaddr_storage ss;
    socklen_t slen;

    if (fd < 0)
        return ED_ERR_INVALID;

    memset(&ss, 0, sizeof ss);
    slen = (socklen_t)sizeof ss;
    if (getsockname(fd, (struct sockaddr *)&ss, &slen) != 0)
        return ED_ERR_NET;

    return addr_to_text(&ss, ip_out, ip_sz, port_out);
}

ed_status ed_net_accept(int listen_fd, int timeout_ms, int *client_fd,
                        char *peer_ip, size_t peer_sz, int *peer_port)
{
    struct sockaddr_storage ss;
    socklen_t slen;
    int fd;

    if (listen_fd < 0 || client_fd == NULL)
        return ED_ERR_INVALID;

    if (timeout_ms > 0) {
        struct pollfd pfd;
        int pr;

        pfd.fd = listen_fd;
        pfd.events = POLLIN;
        pfd.revents = 0;

        pr = poll(&pfd, 1, timeout_ms);
        if (pr == 0)
            return ED_ERR_TIMEOUT;
        if (pr < 0)
            return (errno == EINTR) ? ED_ERR_TIMEOUT : ED_ERR_NET;
    }

    memset(&ss, 0, sizeof ss);
    slen = (socklen_t)sizeof ss;
    fd = accept(listen_fd, (struct sockaddr *)&ss, &slen);
    if (fd < 0) {
        if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK)
            return ED_ERR_TIMEOUT;
        return ED_ERR_NET;
    }

    tune_socket(fd);
    if (addr_to_text(&ss, peer_ip, peer_sz, peer_port) != ED_OK &&
        peer_ip != NULL && peer_sz > 0)
        peer_ip[0] = '\0';

    *client_fd = fd;
    return ED_OK;
}

ed_status ed_net_connect(const char *host, int port, int timeout_ms, int *fd_out)
{
    struct addrinfo hints;
    struct addrinfo *res = NULL;
    struct addrinfo *ai;
    char portstr[16];
    ed_status result = ED_ERR_NET;
    int rc;

    if (host == NULL || fd_out == NULL || port <= 0 || port > 65535)
        return ED_ERR_INVALID;

    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;

    snprintf(portstr, sizeof portstr, "%d", port);

    rc = getaddrinfo(host, portstr, &hints, &res);
    if (rc != 0)
        return ED_ERR_NET;

    for (ai = res; ai != NULL; ai = ai->ai_next) {
        int fd = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);

        if (fd < 0)
            continue;

        tune_socket(fd);

        if (timeout_ms <= 0) {
            if (connect(fd, ai->ai_addr, ai->ai_addrlen) == 0) {
                *fd_out = fd;
                freeaddrinfo(res);
                return ED_OK;
            }
            close(fd);
            continue;
        }

        {
            int flags = fcntl(fd, F_GETFL, 0);
            int err = 0;
            socklen_t errlen = (socklen_t)sizeof err;

            if (flags < 0 || fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0) {
                close(fd);
                continue;
            }

            rc = connect(fd, ai->ai_addr, ai->ai_addrlen);
            if (rc == 0) {
                (void)fcntl(fd, F_SETFL, flags);
                *fd_out = fd;
                freeaddrinfo(res);
                return ED_OK;
            }

            if (errno != EINPROGRESS && errno != EWOULDBLOCK) {
                close(fd);
                continue;
            }

            {
                struct pollfd pfd;
                int pr;

                pfd.fd = fd;
                pfd.events = POLLOUT;
                pfd.revents = 0;

                pr = poll(&pfd, 1, timeout_ms);
                if (pr == 0) {
                    result = ED_ERR_TIMEOUT;
                    close(fd);
                    continue;
                }
                if (pr < 0) {
                    if (errno == EINTR)
                        result = ED_ERR_TIMEOUT;
                    close(fd);
                    continue;
                }
            }

            if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &errlen) != 0 || err != 0) {
                close(fd);
                continue;
            }

            (void)fcntl(fd, F_SETFL, flags);
            *fd_out = fd;
            freeaddrinfo(res);
            return ED_OK;
        }
    }

    freeaddrinfo(res);
    return result;
}

ed_status ed_net_send_all(int fd, const void *buf, size_t len)
{
    const char *p = (const char *)buf;
    size_t sent = 0;

    if (fd < 0 || (buf == NULL && len != 0))
        return ED_ERR_INVALID;

    while (sent < len) {
        ssize_t n = send(fd, p + sent, len - sent, 0);

        if (n < 0) {
            if (errno == EINTR)
                continue;
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                struct pollfd pfd;

                pfd.fd = fd;
                pfd.events = POLLOUT;
                pfd.revents = 0;
                if (poll(&pfd, 1, 5000) <= 0)
                    return ED_ERR_TIMEOUT;
                continue;
            }
            return ED_ERR_NET;
        }
        if (n == 0)
            return ED_ERR_NET;
        sent += (size_t)n;
    }

    return ED_OK;
}

ed_status ed_net_set_recv_timeout(int fd, int timeout_ms)
{
    struct timeval tv;

    if (fd < 0)
        return ED_ERR_INVALID;

    if (timeout_ms <= 0) {
        tv.tv_sec = 0;
        tv.tv_usec = 0;
    } else {
        tv.tv_sec = timeout_ms / 1000;
        tv.tv_usec = (timeout_ms % 1000) * 1000;
    }

    if (setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv) != 0)
        return ED_ERR_NET;
    return ED_OK;
}

ed_status ed_net_recv_some(int fd, void *buf, size_t cap, int timeout_ms,
                           size_t *got)
{
    if (fd < 0 || buf == NULL || cap == 0 || got == NULL)
        return ED_ERR_INVALID;

    *got = 0;
    (void)ed_net_set_recv_timeout(fd, timeout_ms);

    for (;;) {
        ssize_t n = recv(fd, buf, cap, 0);

        if (n > 0) {
            *got = (size_t)n;
            return ED_OK;
        }
        if (n == 0)
            return ED_OK;            /* clean EOF, *got == 0 */
        if (errno == EINTR)
            continue;
        if (errno == EAGAIN || errno == EWOULDBLOCK)
            return ED_ERR_TIMEOUT;
        return ED_ERR_NET;
    }
}

ed_status ed_net_recv_exact(int fd, void *buf, size_t len, int timeout_ms,
                            size_t *got)
{
    long long deadline = 0;
    int use_deadline;

    if (fd < 0 || buf == NULL || len == 0 || got == NULL)
        return ED_ERR_INVALID;

    *got = 0;
    use_deadline = (timeout_ms > 0);
    if (use_deadline)
        deadline = now_ms() + timeout_ms;
    else
        (void)ed_net_set_recv_timeout(fd, 0);

    while (*got < len) {
        ssize_t n;

        if (use_deadline) {
            long long remain = deadline - now_ms();

            if (remain <= 0)
                return ED_ERR_TIMEOUT;
            (void)ed_net_set_recv_timeout(fd, (int)remain);
        }

        n = recv(fd, (char *)buf + *got, len - *got, 0);
        if (n > 0) {
            *got += (size_t)n;
            continue;
        }
        if (n == 0)
            return ED_ERR_NET;       /* peer closed before len bytes */
        if (errno == EINTR)
            continue;
        if (errno == EAGAIN || errno == EWOULDBLOCK)
            return ED_ERR_TIMEOUT;
        return ED_ERR_NET;
    }

    return ED_OK;
}

ed_status ed_net_close(int fd)
{
    if (fd < 0)
        return ED_OK;
    (void)close(fd);
    return ED_OK;
}
