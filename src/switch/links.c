#include "datapath.h"
#include <linux/if_link.h>
#include <linux/rtnetlink.h>
#include <poll.h>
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

int links_changed(Links *links)
{
    char data[8192];
    /* Treat any link event, overrun or truncated datagram as a fence. */
    return mnl_socket_recvfrom(links->events, data, sizeof(data)) > 0 ? 1 : -1;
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
