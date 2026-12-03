#ifndef RLAB_NAS_H
#define RLAB_NAS_H
#include <stdbool.h>
#include <stdint.h>
typedef enum { ADMISSION_UNKNOWN, ADMISSION_DENY, ADMISSION_ALLOW } AdmissionDecision;
typedef struct {
    bool authorized;
    uint64_t accept_id;
    unsigned remaining_ms;
    AdmissionDecision decision;
} NasObservation;

int nas_parse(const char *reply, const char *mac, NasObservation *out);
#endif
