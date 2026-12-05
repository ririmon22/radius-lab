#ifndef RLAB_DATAPATH_H
#define RLAB_DATAPATH_H
#include <libmnl/libmnl.h>
#include <stdbool.h>
#include <stdint.h>

typedef struct { unsigned ifindex; uint8_t mac[6]; } Port;
typedef struct { struct mnl_socket *socket; uint32_t seq; bool protected_mode; } Datapath;
int dp_open(Datapath *dp, const Port ports[2], bool protected_mode);
/* Apply both timeout elements atomically. macsec_ms cannot exceed control_ms.
 * Readback indices are control/plain and protected data, in that order. */
int dp_apply_staged(Datapath *dp, unsigned control_ms, unsigned macsec_ms);
int dp_read_staged(Datapath *dp, uint64_t remaining_ms[2]);
int dp_apply(Datapath *dp, unsigned lease_ms);
int dp_read(Datapath *dp, uint64_t *remaining_ms);
typedef struct { uint64_t packets[2], bytes[2]; unsigned chains, rules; } DatapathStats;
int dp_stats(Datapath *dp, const Port ports[2], DatapathStats *stats);
void dp_close(Datapath *dp);

typedef struct { struct mnl_socket *events; int fd; } Links;
int links_open(Links *links);
int links_classify(const void *data, int length, const Port ports[2], unsigned bridge);
int links_changed(Links *links, const Port ports[2], unsigned bridge);
int link_verified(unsigned port, unsigned bridge);
void links_close(Links *links);

typedef struct { int fd; unsigned original, expected; bool restore; } BridgeMask;
int bridge_mask_open(BridgeMask *mask, const char *name);
int bridge_mask_check(const BridgeMask *mask);
int bridge_mask_close(BridgeMask *mask);
#endif
