/* Run only inside a dedicated test network namespace with isolated veth ports. */
#include "datapath.h"
#include <assert.h>
#include <net/if.h>
#include <stdio.h>
#include <unistd.h>

int main(void)
{
    Port ports[] = {{.ifindex = 0, .mac = {2,0,0,0,0,1}},
                    {.ifindex = 0, .mac = {2,0,0,0,0,2}}};
    ports[0].ifindex = if_nametoindex("porta");
    ports[1].ifindex = if_nametoindex("portb");
    unsigned bridge = if_nametoindex("brtest");
    assert(ports[0].ifindex && ports[1].ifindex && bridge);
    Links links = {.fd = -1};
    assert(links_open(&links) == 0);
    assert(link_verified(ports[0].ifindex, bridge) == 0);
    assert(link_verified(ports[1].ifindex, bridge) == 0);
    links_close(&links);
    Datapath dp = {0};
    uint64_t current;
    assert(dp_open(&dp, ports) == 0);
    assert(dp_read(&dp, &current) == 0 && !current);
    assert(dp_apply(&dp, 3000) == 0);
    assert(dp_read(&dp, &current) == 0 && current > 0 && current <= 3000);
    assert(dp_apply(&dp, 3000) == 0);
    assert(dp_read(&dp, &current) == 0 && current > 0 && current <= 3000);
    assert(dp_apply(&dp, 0) == 0);
    assert(dp_read(&dp, &current) == 0 && !current);
    assert(dp_apply(&dp, 900) == 0);
    dp_close(&dp);
    puts("RTM_GETLINK; empty, apply, refresh and revoke ACK/readback; left 900 ms kernel lease");
    return 0;
}
