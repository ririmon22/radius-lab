#ifndef RLAB_RECHECK_H
#define RLAB_RECHECK_H

#include <stdbool.h>
#include <stdint.h>

enum recheck_kind { RECHECK_AUTH, RECHECK_EVIDENCE, RECHECK_COUNT };
enum recheck_result { RECHECK_UNKNOWN, RECHECK_PASS, RECHECK_FAIL };

struct recheck_timing {
    uint64_t period, wait, valid;
};

struct recheck_record {
    enum recheck_result result;
    uint32_t reason;
    uint64_t evaluated, expires, trial;
};

struct recheck_track {
    struct recheck_record published;
    uint64_t last_trial, pending_until, next_due;
};

struct recheck_endpoint {
    uint64_t generation;
    unsigned char credential[32];
    struct recheck_track track[RECHECK_COUNT];
};

/* Times are absolute monotonic milliseconds, except durations in timing.
 * One trusted event loop owns each endpoint. A new binding invalidates both results. */
bool recheck_bind(struct recheck_endpoint *, uint64_t generation,
                  const unsigned char credential[32]);
bool recheck_due(struct recheck_endpoint *, enum recheck_kind, uint64_t now);
bool recheck_begin(struct recheck_endpoint *, enum recheck_kind,
                   const struct recheck_timing *, uint64_t trial, uint64_t now);
bool recheck_publish(struct recheck_endpoint *, enum recheck_kind,
                     const struct recheck_timing *, uint64_t generation,
                     const unsigned char credential[32], uint64_t trial,
                     enum recheck_result, uint32_t reason, uint64_t now);
bool recheck_current(const struct recheck_endpoint *, enum recheck_kind, uint64_t now);

/* Absolute lease ceiling or zero. Policy and key deadlines must be current. */
uint64_t recheck_pair_deadline(const struct recheck_endpoint endpoints[2],
                               uint64_t policy_until, uint64_t key_until,
                               uint64_t lease_ms, uint64_t now);

#endif
