/*
 * devfwd - TCP(loopback) -> Android abstract unix socket 转发
 *
 * 用法: devfwd <tcp_port> <abstract_socket_name> [drop_uid]
 *   例: devfwd 9222 webview_devtools_remote_20523 10187
 *
 * 第 3 个可选参数是降权目标 uid：某些 app 私有 abstract socket
 * （如 webview_devtools_remote_<pid>）只接受同 uid 或 shell 的连接。
 *
 * Android 的 abstract socket 名字以 '\0' 开头，不对应文件系统路径，
 * 所以只能用 socket API 连，没法用 socat 之类的文件式转发。
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stddef.h>
#include <unistd.h>
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>

static void relay(int a, int b) {
    struct pollfd p[2];
    char buf[65536];
    int done = 0;

    p[0].fd = a; p[0].events = POLLIN; p[0].revents = 0;
    p[1].fd = b; p[1].events = POLLIN; p[1].revents = 0;

    while (!done) {
        int r = poll(p, 2, -1);
        if (r < 0) {
            if (errno == EINTR) continue;
            break;
        }
        for (int i = 0; i < 2 && !done; i++) {
            if (p[i].revents & (POLLIN | POLLHUP | POLLERR | POLLNVAL)) {
                int from = p[i].fd, to = p[1 - i].fd;
                ssize_t n = read(from, buf, sizeof buf);
                if (n <= 0) { done = 1; break; }
                ssize_t off = 0;
                while (off < n) {
                    ssize_t w = write(to, buf + off, (size_t)(n - off));
                    if (w <= 0) { done = 1; break; }
                    off += w;
                }
            }
            p[0].revents = p[1].revents = 0;
        }
    }
}

int main(int argc, char **argv) {
    int ls, one = 1;
    struct sockaddr_in a;
    int port;
    const char *name;

    if (argc < 3) {
        fprintf(stderr, "usage: %s <tcp_port> <abstract_socket_name>\n", argv[0]);
        fprintf(stderr, "  e.g. %s 9222 webview_devtools_remote_12345\n", argv[0]);
        return 1;
    }
    port = atoi(argv[1]);
    name = argv[2];

    signal(SIGPIPE, SIG_IGN);

    ls = socket(AF_INET, SOCK_STREAM, 0);
    if (ls < 0) { perror("socket"); return 2; }
    setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);

    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    a.sin_port = htons((unsigned short)port);
    if (bind(ls, (struct sockaddr *)&a, sizeof a) < 0) { perror("bind"); return 3; }
    if (listen(ls, 16) < 0) { perror("listen"); return 4; }

    fprintf(stderr, "devfwd: 127.0.0.1:%d -> @%s\n", port, name);

    if (argc >= 4) {
        int uid = atoi(argv[3]);
        if (setgid((gid_t)uid) < 0) perror("devfwd: setgid");
        if (setuid((uid_t)uid) < 0) perror("devfwd: setuid");
        fprintf(stderr, "devfwd: dropped to uid=%d gid=%d\n", (int)getuid(), (int)getgid());
    }

    fprintf(stderr, "devfwd: ready\n");

    for (;;) {
        int cs = accept(ls, NULL, NULL);
        if (cs < 0) {
            if (errno == EINTR) continue;
            perror("accept");
            continue;
        }
        setsockopt(cs, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);

        int us = socket(AF_UNIX, SOCK_STREAM, 0);
        if (us < 0) { perror("socket unix"); close(cs); continue; }

        struct sockaddr_un ua;
        memset(&ua, 0, sizeof ua);
        ua.sun_family = AF_UNIX;
        ua.sun_path[0] = '\0';                       /* abstract namespace */
        snprintf(ua.sun_path + 1, sizeof(ua.sun_path) - 2, "%s", name);
        socklen_t ulen = (socklen_t)(offsetof(struct sockaddr_un, sun_path) + 1 + strlen(name));

        if (connect(us, (struct sockaddr *)&ua, ulen) < 0) {
            perror("connect abstract");
            close(cs); close(us);
            continue;
        }
        fprintf(stderr, "devfwd: pipe up\n");
        relay(cs, us);
        close(cs); close(us);
        fprintf(stderr, "devfwd: pipe down\n");
    }
    return 0;
}
