/* Run only inside a dedicated test network namespace with isolated veth ports. */
#include "datapath.h"
#include <assert.h>
#include <net/if.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

int main(int argc, char **argv)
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
    bool protected = argc == 2 && !strcmp(argv[1], "--protected");
    assert(argc == 1 || protected);
    Datapath dp = {0};
    uint64_t current;
    assert(dp_open(&dp, ports, protected) == 0);
    DatapathStats stats;
    assert(dp_stats(&dp, ports, &stats) == 0);
    if (protected) {
        uint64_t stages[2];
        assert(stats.chains == 4 && stats.rules == 8);
        assert(dp_read_staged(&dp, stages) == 0 && !stages[0] && !stages[1]);
        assert(dp_apply_staged(&dp, 0, 3000) != 0);
        assert(dp_apply_staged(&dp, 3000, 0) == 0);
        assert(dp_read_staged(&dp, stages) == 0 && stages[0] && !stages[1]);
        assert(dp_apply_staged(&dp, 3000, 2000) == 0);
        assert(dp_read_staged(&dp, stages) == 0 && stages[0] && stages[1]);
        assert(dp_apply_staged(&dp, 3000, 0) == 0);
        assert(dp_read_staged(&dp, stages) == 0 && stages[0] && !stages[1]);
        assert(dp_apply_staged(&dp, 0, 0) == 0);
        assert(dp_read_staged(&dp, stages) == 0 && !stages[0] && !stages[1]);
        dp_close(&dp);
        puts("protected staged lease: empty, MKA, MACsec, downgrade and revoke ACK/readback");
        return 0;
    }
    assert(stats.chains == 3 && stats.rules == 8);
    assert(dp_read(&dp, &current) == 0 && !current);
    assert(dp_apply(&dp, 3000) == 0);
    assert(dp_read(&dp, &current) == 0 && current > 0 && current <= 3000);
    assert(dp_apply(&dp, 3000) == 0);
    assert(dp_read(&dp, &current) == 0 && current > 0 && current <= 3000);
    assert(dp_apply(&dp, 0) == 0);
    assert(dp_read(&dp, &current) == 0 && !current);
    assert(dp_apply(&dp, 2500) == 0);
    dp_close(&dp);
    puts("RTM_GETLINK; 3 chains, 8 rules; empty, apply, refresh and revoke ACK/readback; left 2500 ms kernel lease");
    return 0;
}
