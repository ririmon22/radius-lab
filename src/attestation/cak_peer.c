#include "cak_peer.h"
#include "generation.h"

void cak_peer_cancel(CakPeerPending *pending)
{
    OPENSSL_cleanse(pending, sizeof(*pending));
}

bool cak_peer_live(CakPeerPending *pending, uint64_t now)
{
    if (pending->generation && now >= pending->expires)
        cak_peer_cancel(pending);
    return pending->generation != 0;
}

int cak_peer_receive(CakPeerPending *pending, const char *journal,
                     const uint8_t *offer, size_t length, const uint8_t pair[EVIDENCE_ID],
                     const uint8_t session[EVIDENCE_SESSION], uint32_t maximum_ttl,
                     uint64_t poll_sent, uint64_t now)
{
    if (cak_peer_live(pending, now) || poll_sent > now)
        return -1;

    CakPeerPending next = {0};
    uint32_t ttl = 0;
    int result = -1;
    if (!cak_wire_accept(offer, length, pair, session, 0, maximum_ttl,
                         &next.material, &next.generation, &ttl, next.ack) &&
        poll_sent <= UINT64_MAX - ttl && poll_sent + ttl > now &&
        !generation_accept(journal, next.generation)) {
        next.expires = poll_sent + ttl;
        *pending = next;
        result = 0;
    }
    cak_peer_cancel(&next);
    return result;
}
