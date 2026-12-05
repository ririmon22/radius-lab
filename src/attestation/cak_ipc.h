#ifndef RLAB_ATTESTATION_CAK_IPC_H
#define RLAB_ATTESTATION_CAK_IPC_H

#include "cak_peer.h"
#include <sys/types.h>

typedef struct {
    CakMaterial material;
    uint64_t generation, expires;
    uint8_t session[EVIDENCE_SESSION];
} CakIpcLease;

/* A private AF_UNIX SOCK_SEQPACKET connection is retained for the lease.
 * The receiver treats hangup as revocation. Both callers define trusted UIDs.
 * A NULL receive session delegates its selection to the authenticated publisher. */
int cak_ipc_listen(const char *path);
int cak_ipc_accept(int listener);
int cak_ipc_connect(const char *path, uid_t receiver_uid);
int cak_ipc_publish(int fd, uid_t receiver_uid, const CakPeerPending *pending,
                    const uint8_t pair[EVIDENCE_ID], const uint8_t session[EVIDENCE_SESSION],
                    uint64_t now);
int cak_ipc_receive(int fd, uid_t sender_uid, const uint8_t pair[EVIDENCE_ID],
                    const uint8_t session[EVIDENCE_SESSION], uint64_t floor, uint64_t now,
                    uint64_t maximum_lifetime, CakIpcLease *lease);
void cak_ipc_clear(CakIpcLease *lease);

#endif
