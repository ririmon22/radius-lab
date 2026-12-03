#define _GNU_SOURCE
#include "probe.h"
#include "app.h"
#include <arpa/inet.h>
#include <string.h>
#include <sys/random.h>
#include <unistd.h>

int probe_open(Probe *p, const char *interface, const char *local, const char *peer, int port)
{
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons(port)}, b = a;
    if (!safe_name(interface) || inet_pton(AF_INET, local, &a.sin_addr) != 1 ||
        inet_pton(AF_INET, peer, &b.sin_addr) != 1 || a.sin_addr.s_addr == b.sin_addr.s_addr)
        return -1;
    p->fd = socket(AF_INET, SOCK_DGRAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (p->fd < 0) return -1;
    if (setsockopt(p->fd, SOL_SOCKET, SO_BINDTODEVICE, interface, strlen(interface) + 1) ||
        bind(p->fd, (void *)&a, sizeof(a)) || connect(p->fd, (void *)&b, sizeof(b))) {
        close(p->fd);
        p->fd = -1;
        return -1;
    }
    return 0;
}

void probe_reset(Probe *p)
{
    p->deadline = 0;
    p->received = false;
    uint32_t fresh = 0;
    if (getrandom(&fresh, sizeof(fresh), GRND_NONBLOCK) != sizeof(fresh)) fresh = 0;
    p->generation = fresh;
    p->sequence = 0;
}

int probe_send(Probe *p)
{
    if (!p->generation || p->sequence == UINT32_MAX) return -1;
    uint32_t data[] = {htonl(0x524c3130), htonl(1), htonl(p->generation),
                       htonl(++p->sequence), htonl(1)};
    p->received = false;
    p->deadline = 0;
    if (send(p->fd, data, sizeof(data), 0) != sizeof(data)) return -1;
    p->deadline = mono_ms() + 2000;
    return 0;
}

void probe_read(Probe *p, bool authenticated)
{
    uint32_t data[5];
    if (recv(p->fd, data, sizeof(data), MSG_TRUNC) != sizeof(data) || !authenticated ||
        data[0] != htonl(0x524c3130) || data[1] != htonl(1) || !data[2] || !data[3]) return;
    if (data[4] == htonl(1)) {
        data[4] = htonl(2);
        (void)send(p->fd, data, sizeof(data), 0);
    } else if (data[4] == htonl(2) && p->deadline > mono_ms() &&
               data[2] == htonl(p->generation) && data[3] == htonl(p->sequence)) {
        p->received = true;
        p->deadline = 0;
    }
}
