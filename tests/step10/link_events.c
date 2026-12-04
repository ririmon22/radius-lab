#include "datapath.h"
#include <assert.h>
#include <linux/rtnetlink.h>
#include <stdio.h>

int main(void)
{
    const Port ports[2] = {{.ifindex = 3}, {.ifindex = 4}};
    struct {
        struct nlmsghdr header;
        struct ifinfomsg link;
    } event = {{.nlmsg_len = NLMSG_LENGTH(sizeof(struct ifinfomsg)),
                .nlmsg_type = RTM_NEWLINK}, {.ifi_index = 7}};
    assert(links_classify(&event, sizeof(event), ports, 5) == 0);
    event.link.ifi_index = 3;
    assert(links_classify(&event, sizeof(event), ports, 5) == 1);
    event.header.nlmsg_type = RTM_DELLINK;
    event.link.ifi_index = 5;
    assert(links_classify(&event, sizeof(event), ports, 5) == 1);
    assert(links_classify(&event, sizeof(event) - 1, ports, 5) == -1);
    event.header.nlmsg_type = NLMSG_OVERRUN;
    assert(links_classify(&event, sizeof(event), ports, 5) == -1);
    puts("link event scope and fail-closed parsing: pass");
}
