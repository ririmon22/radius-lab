#include "recheck.h"

#include <string.h>

static uint64_t deadline(uint64_t now, uint64_t duration)
{
    return duration > UINT64_MAX - now ? UINT64_MAX : now + duration;
}

bool recheck_bind(struct recheck_endpoint *endpoint, uint64_t generation,
                  const unsigned char credential[32])
{
    if (generation <= endpoint->generation)
        return false;
    memset(endpoint->track, 0, sizeof(endpoint->track));
    memcpy(endpoint->credential, credential, sizeof(endpoint->credential));
    endpoint->generation = generation;
    return true;
}

bool recheck_current(const struct recheck_endpoint *endpoint, enum recheck_kind kind,
                     uint64_t now)
{
    if ((unsigned)kind >= RECHECK_COUNT)
        return false;
    const struct recheck_record *result = &endpoint->track[kind].published;
    return result->result == RECHECK_PASS && result->evaluated <= now && result->expires > now;
}

bool recheck_due(struct recheck_endpoint *endpoint, enum recheck_kind kind, uint64_t now)
{
    if ((unsigned)kind >= RECHECK_COUNT || !endpoint->generation)
        return false;
    struct recheck_track *track = &endpoint->track[kind];
    if (track->pending_until && track->pending_until <= now)
        track->pending_until = 0;
    return !track->pending_until && track->next_due <= now;
}

bool recheck_begin(struct recheck_endpoint *endpoint, enum recheck_kind kind,
                   const struct recheck_timing *timing, uint64_t trial, uint64_t now)
{
    if (!timing->wait || !timing->period || !timing->valid ||
        !recheck_due(endpoint, kind, now))
        return false;
    struct recheck_track *track = &endpoint->track[kind];
    if (trial <= track->last_trial ||
        (kind == RECHECK_EVIDENCE && !recheck_current(endpoint, RECHECK_AUTH, now)))
        return false;
    track->last_trial = trial;
    track->pending_until = deadline(now, timing->wait);
    track->next_due = deadline(now, timing->period);
    return true;
}

bool recheck_publish(struct recheck_endpoint *endpoint, enum recheck_kind kind,
                     const struct recheck_timing *timing, uint64_t generation,
                     const unsigned char credential[32], uint64_t trial,
                     enum recheck_result result, uint32_t reason, uint64_t now)
{
    if ((unsigned)kind >= RECHECK_COUNT || generation != endpoint->generation ||
        memcmp(credential, endpoint->credential, sizeof(endpoint->credential)) ||
        (result != RECHECK_PASS && result != RECHECK_FAIL) || !timing->valid)
        return false;
    struct recheck_track *track = &endpoint->track[kind];
    if (trial != track->last_trial || !track->pending_until || track->pending_until <= now)
        return false;
    if (kind == RECHECK_EVIDENCE && !recheck_current(endpoint, RECHECK_AUTH, now))
        return false;
    track->pending_until = 0;
    track->published = (struct recheck_record){
        .result = result, .reason = reason, .evaluated = now, .trial = trial,
        .expires = result == RECHECK_PASS ? deadline(now, timing->valid) : now,
    };
    if (kind == RECHECK_AUTH && result == RECHECK_FAIL)
        endpoint->track[RECHECK_EVIDENCE].pending_until = 0;
    return true;
}

uint64_t recheck_pair_deadline(const struct recheck_endpoint endpoints[2],
                               uint64_t policy_until, uint64_t key_until,
                               uint64_t lease_ms, uint64_t now)
{
    uint64_t until = deadline(now, lease_ms);
    if (policy_until < until)
        until = policy_until;
    if (key_until < until)
        until = key_until;
    for (unsigned side = 0; side < 2; side++) {
        for (enum recheck_kind kind = RECHECK_AUTH; kind < RECHECK_COUNT; kind++) {
            if (!recheck_current(&endpoints[side], kind, now))
                return 0;
            uint64_t expires = endpoints[side].track[kind].published.expires;
            if (expires < until)
                until = expires;
        }
    }
    return until > now ? until : 0;
}
