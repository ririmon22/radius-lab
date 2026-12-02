#include <linux/if_link.h>
#include <linux/netfilter.h>
#include <linux/netfilter/nf_tables.h>
#include <linux/netfilter/nfnetlink.h>
#include <linux/rtnetlink.h>
#include <libmnl/libmnl.h>
#include <libnftnl/table.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>

static int check_bridge(const struct nlmsghdr *header, void *data)
{
    const struct ifinfomsg *info = mnl_nlmsg_get_payload(header);
    struct nlattr *attribute;

    mnl_attr_for_each(attribute, header, sizeof(*info)) {
        if (mnl_attr_get_type(attribute) == IFLA_IFNAME &&
            mnl_attr_validate(attribute, MNL_TYPE_NUL_STRING) == 0 &&
            strcmp(mnl_attr_get_str(attribute), "labbr") == 0) {
            printf("NETLINK_ROUTE labbr ifindex=%d\n", info->ifi_index);
            *(int *)data = 1;
        }
    }
    return MNL_CB_OK;
}

static int check_table(const struct nlmsghdr *header, void *data)
{
    struct nftnl_table *table = nftnl_table_alloc();
    if (table == NULL)
        return MNL_CB_ERROR;
    int result = nftnl_table_nlmsg_parse(header, table);
    const char *name = nftnl_table_get_str(table, NFTNL_TABLE_NAME);
    if (result == 0 && name != NULL && strcmp(name, "lab07b") == 0 &&
        nftnl_table_get_u32(table, NFTNL_TABLE_FAMILY) == NFPROTO_BRIDGE) {
        puts("NETLINK_NETFILTER bridge table lab07b");
        *(int *)data = 1;
    }
    nftnl_table_free(table);
    return result == 0 ? MNL_CB_OK : MNL_CB_ERROR;
}

static int dump(int bus, const struct nlmsghdr *request, mnl_cb_t callback)
{
    struct mnl_socket *socket = mnl_socket_open(bus);
    if (socket == NULL)
        return -1;
    int found = 0;
    int result = -1;
    char response[MNL_SOCKET_BUFFER_SIZE];
    if (mnl_socket_bind(socket, 0, MNL_SOCKET_AUTOPID) < 0 ||
        mnl_socket_sendto(socket, request, request->nlmsg_len) < 0)
        goto done;
    do {
        ssize_t length = mnl_socket_recvfrom(socket, response, sizeof(response));
        if (length < 0)
            break;
        result = mnl_cb_run(response, length, request->nlmsg_seq,
                            mnl_socket_get_portid(socket), callback, &found);
    } while (result > 0);
done:
    mnl_socket_close(socket);
    return result == 0 && found ? 0 : -1;
}

int main(void)
{
    char request[MNL_SOCKET_BUFFER_SIZE];
    struct nlmsghdr *header = mnl_nlmsg_put_header(request);
    header->nlmsg_type = RTM_GETLINK;
    header->nlmsg_flags = NLM_F_REQUEST | NLM_F_DUMP;
    header->nlmsg_seq = 1;
    struct ifinfomsg *link = mnl_nlmsg_put_extra_header(header, sizeof(*link));
    link->ifi_family = AF_UNSPEC;
    if (dump(NETLINK_ROUTE, header, check_bridge) < 0)
        return 1;
    header = nftnl_table_nlmsg_build_hdr(request, NFT_MSG_GETTABLE, NFPROTO_BRIDGE,
                                        NLM_F_DUMP, 2);
    return dump(NETLINK_NETFILTER, header, check_table) < 0;
}
