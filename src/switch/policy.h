#ifndef RLAB_POLICY_H
#define RLAB_POLICY_H
#include <stdbool.h>
#include <stdint.h>
#include "nas.h"
typedef struct {
    uint64_t generation, accept_id, retired_id;
    int64_t armed, deadline, fresh;
    bool idle_seen, accepted;
} Session;
void session_invalidate(Session *s);

typedef struct {
    AdmissionDecision decision;
    uint64_t generation;
    int64_t expires;
} Admission;
void session_observe(Session *s, Admission *a, const NasObservation *nas,
                     int64_t started, int64_t finished);
unsigned policy_lease(const Session sessions[2], const Admission admission[2], int64_t now);
#endif
