#define _POSIX_C_SOURCE 200809L
#include "pair_worker.h"
#include "generation.h"

#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

struct PairGenerationJob {
    atomic_uint references;
    atomic_bool done;
    int result;
    uint64_t generation;
    char path[];
};

static void release(PairGenerationJob *job)
{
    if (atomic_fetch_sub_explicit(&job->references, 1, memory_order_acq_rel) == 1)
        free(job);
}

static void *reserve(void *argument)
{
    PairGenerationJob *job = argument;
    job->result = generation_reserve(job->path, &job->generation);
    atomic_store_explicit(&job->done, true, memory_order_release);
    release(job);
    return NULL;
}

static int start(PairWorker *worker, const char *path)
{
    size_t length = strlen(path);
    if (!length || length >= 4096)
        return -1;

    PairGenerationJob *job = malloc(sizeof(*job) + length + 1);
    if (!job)
        return -1;
    atomic_init(&job->references, 2);
    atomic_init(&job->done, false);
    memcpy(job->path, path, length + 1);

    pthread_attr_t attr;
    if (pthread_attr_init(&attr)) {
        free(job);
        return -1;
    }
    pthread_t id;
    int result = pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    if (!result)
        result = pthread_create(&id, &attr, reserve, job);
    pthread_attr_destroy(&attr);
    if (result) {
        free(job);
        return -1;
    }
    worker->job = job;
    return 0;
}

static void abort_pair(PairWorker *worker)
{
    if (worker->job) {
        release(worker->job);
        worker->job = NULL;
    }
    for (unsigned side = 0; side < 2; ++side) {
        if (worker->pair.present & (1U << side)) {
            pair_rendezvous_cancel(&worker->pair, side, worker->pair.sessions[side]);
            break;
        }
    }
}

int pair_worker_poll(PairWorker *worker, uint64_t now, PairProgress *progress)
{
    *progress = pair_rendezvous_progress(&worker->pair, now);
    PairGenerationJob *job = worker->job;
    if (!job)
        return 0;
    if (!worker->pair.present) {
        abort_pair(worker);
        return 0;
    }
    if (!atomic_load_explicit(&job->done, memory_order_acquire))
        return 0;
    if (job->result || pair_rendezvous_stage(&worker->pair, job->generation, now)) {
        abort_pair(worker);
        return -1;
    }
    release(job);
    worker->job = NULL;
    *progress = PAIR_OFFERING;
    return 0;
}

int pair_worker_join(PairWorker *worker, const char *journal, unsigned side,
                     const uint8_t session[EVIDENCE_SESSION], uint64_t now, uint64_t expires)
{
    PairProgress progress;
    if (pair_worker_poll(worker, now, &progress) ||
        pair_rendezvous_record(&worker->pair, side, session, now, expires))
        return -1;
    if (worker->pair.present != 3 || worker->job || progress != PAIR_WAITING)
        return 0;
    if (start(worker, journal)) {
        abort_pair(worker);
        return -1;
    }
    return 0;
}

void pair_worker_cancel(PairWorker *worker, unsigned side, const uint8_t session[EVIDENCE_SESSION])
{
    pair_rendezvous_cancel(&worker->pair, side, session);
    if (!worker->pair.present)
        abort_pair(worker);
}
