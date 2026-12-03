#ifndef RLAB_OBSERVER_H
#define RLAB_OBSERVER_H
#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include "nas.h"

typedef struct {
    uint64_t generation;
    int64_t begun, finished;
    int value;
    NasObservation nas;
} Observation;

typedef struct {
    pthread_mutex_t mutex;
    pthread_cond_t wake;
    pthread_t thread;
    int (*read)(void *, NasObservation *);
    void *context;
    Observation result;
    bool active, pending, full, stop;
} Observer;

int observer_open(Observer *worker, int (*read)(void *, NasObservation *), void *context);
int observer_submit(Observer *worker, uint64_t generation, int64_t begun);
bool observer_take(Observer *worker, Observation *result);
bool observation_current(const Observation *result, uint64_t generation, int64_t now);
void observer_close(Observer *worker);
#endif
