#ifndef RLAB_POLICY_H
#define RLAB_POLICY_H
#include <stdbool.h>
#include <stdint.h>
typedef struct {
    uint64_t generation;
    int64_t armed, deadline, fresh;
    bool idle_seen, success_event, accepted;
} Session;
void session_invalidate(Session *s);
void session_observe(Session *s, bool authorized, int64_t started, int64_t finished);
typedef enum { ADMISSION_UNKNOWN, ADMISSION_DENY, ADMISSION_ALLOW } AdmissionDecision;
typedef struct {
    AdmissionDecision decision;
    uint64_t generation;
    int64_t expires;
} Admission;
unsigned policy_lease(const Session sessions[2], const Admission admission[2], int64_t now);
#endif
