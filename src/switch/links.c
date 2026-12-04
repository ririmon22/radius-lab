#include "datapath.h"
#include <linux/if_link.h>
#include <linux/rtnetlink.h>
#include <poll.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/socket.h>

#define LINK_LOWER_UP 0x10000

int links_open(Links *links)
{
    links->events = mnl_socket_open2(NETLINK_ROUTE, SOCK_CLOEXEC | SOCK_NONBLOCK);
    if (!links->events || mnl_socket_bind(links->events, RTMGRP_LINK, MNL_SOCKET_AUTOPID)) {
        links_close(links);
        return -1;
    }
    links->fd = mnl_socket_get_fd(links->events);
    return 0;
}

int links_classify(const void *data, int length, const Port ports[2], unsigned bridge)
{
    if (length <= 0 || !bridge) return -1;
    int changed = 0;
    const struct nlmsghdr *h = data;
    while (mnl_nlmsg_ok(h, length)) {
        if ((h->nlmsg_type != RTM_NEWLINK && h->nlmsg_type != RTM_DELLINK) ||
            mnl_nlmsg_get_payload_len(h) < sizeof(struct ifinfomsg)) return -1;
        const struct ifinfomsg *info = mnl_nlmsg_get_payload(h);
        if (info->ifi_index <= 0) return -1;
        unsigned index = (unsigned)info->ifi_index;
        if (index == bridge || index == ports[0].ifindex || index == ports[1].ifindex)
            changed = 1;
        h = mnl_nlmsg_next(h, &length);
    }
    return length == 0 ? changed : -1;
}

int links_changed(Links *links, const Port ports[2], unsigned bridge)
{
    char data[8192] __attribute__((aligned(__alignof__(struct nlmsghdr))));
    struct sockaddr_nl sender = {0};
    struct iovec buffer = {.iov_base = data, .iov_len = sizeof(data)};
    struct msghdr msg = {.msg_name = &sender, .msg_namelen = sizeof(sender),
                         .msg_iov = &buffer, .msg_iovlen = 1};
    ssize_t length = recvmsg(links->fd, &msg, MSG_DONTWAIT);
    if (length <= 0 || (msg.msg_flags & MSG_TRUNC) ||
        msg.msg_namelen != sizeof(sender) || sender.nl_family != AF_NETLINK ||
        sender.nl_pid != 0) return -1;
    return links_classify(data, (int)length, ports, bridge);
}

int link_verified(unsigned port, unsigned bridge)
{
    if (!port || !bridge || port == bridge) return -1;
    struct mnl_socket *sock = mnl_socket_open2(NETLINK_ROUTE, SOCK_CLOEXEC);
    if (!sock) return -1;
    int result = -1;
    char buffer[8192];
    struct nlmsghdr *h = mnl_nlmsg_put_header(buffer);
    h->nlmsg_type = RTM_GETLINK;
    h->nlmsg_flags = NLM_F_REQUEST;
    h->nlmsg_seq = 1;
    struct ifinfomsg *info = mnl_nlmsg_put_extra_header(h, sizeof(*info));
    info->ifi_index = (int)port;
    if (mnl_socket_bind(sock, 0, MNL_SOCKET_AUTOPID) ||
        mnl_socket_sendto(sock, h, h->nlmsg_len) < 0) goto done;
    struct pollfd ready = {mnl_socket_get_fd(sock), POLLIN, 0};
    if (poll(&ready, 1, 80) != 1) goto done;
    ssize_t length = mnl_socket_recvfrom(sock, buffer, sizeof(buffer));
    if (length < 0 || !mnl_nlmsg_ok(h, (int)length) ||
        h->nlmsg_seq != 1 || h->nlmsg_pid != mnl_socket_get_portid(sock) ||
        h->nlmsg_type != RTM_NEWLINK || mnl_nlmsg_get_payload_len(h) < sizeof(*info)) goto done;
    info = mnl_nlmsg_get_payload(h);
    if (info->ifi_index != (int)port || !(info->ifi_flags & LINK_LOWER_UP)) goto done;
    struct nlattr *attr;
    mnl_attr_for_each(attr, h, sizeof(*info)) {
        if (mnl_attr_get_type(attr) == IFLA_MASTER &&
            !mnl_attr_validate(attr, MNL_TYPE_U32) && mnl_attr_get_u32(attr) == bridge)
            result = 0;
    }
done:
    mnl_socket_close(sock);
    return result;
}

void links_close(Links *links)
{
    if (links->events) mnl_socket_close(links->events);
    links->events = NULL;
    links->fd = -1;
}

#define MKA_FORWARD_BIT 8U

static int mask_read(int fd, unsigned *value)
{
    char buf[32], *end;
    ssize_t length = pread(fd, buf, sizeof(buf) - 1, 0);
    if (length <= 0) return -1;
    buf[length] = '\0';
    errno = 0;
    unsigned long n = strtoul(buf, &end, 0);
    if (errno || end == buf || *end != '\n' || end[1] || n > UINT16_MAX) return -1;
    *value = (unsigned)n;
    return 0;
}

static int mask_write(int fd, unsigned value)
{
    char buf[16];
    int length = snprintf(buf, sizeof(buf), "%u\n", value);
    return pwrite(fd, buf, (size_t)length, 0) == length ? 0 : -1;
}

int bridge_mask_open(BridgeMask *mask, const char *name)
{
    char path[128];
    int length = snprintf(path, sizeof(path), "/sys/class/net/%s/bridge/group_fwd_mask", name);
    if (length < 0 || (size_t)length >= sizeof(path)) return -1;
    mask->fd = open(path, O_RDWR | O_CLOEXEC | O_NOFOLLOW);
    if (mask->fd < 0 || mask_read(mask->fd, &mask->original)) return -1;
    mask->expected = mask->original | MKA_FORWARD_BIT;
    if (mask->expected != mask->original) {
        mask->restore = true;
        if (mask_write(mask->fd, mask->expected)) return -1;
    }
    return bridge_mask_check(mask);
}

int bridge_mask_check(const BridgeMask *mask)
{
    unsigned current;
    return mask_read(mask->fd, &current) || current != mask->expected ? -1 : 0;
}

int bridge_mask_close(BridgeMask *mask)
{
    if (mask->fd < 0) return 0;
    int result = 0;
    unsigned current;
    if (mask->restore) {
        if (mask_read(mask->fd, &current)) result = -1;
        else if (current == mask->expected)
            result = mask_write(mask->fd, mask->original) || mask_read(mask->fd, &current) ||
                     current != mask->original ? -1 : 0;
        else if (current != mask->original) result = -1;
    }
    close(mask->fd);
    mask->fd = -1;
    return result;
}
