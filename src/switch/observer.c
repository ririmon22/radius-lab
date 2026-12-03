#include "observer.h"
#include "app.h"

static void *run(void *context)
{
    Observer *w = context;
    pthread_mutex_lock(&w->mutex);
    while (!w->stop) {
        while (!w->pending && !w->stop) pthread_cond_wait(&w->wake, &w->mutex);
        if (w->stop) break;
        pthread_mutex_unlock(&w->mutex);
        NasObservation nas = {0};
        int value = w->read(w->context, &nas);
        int64_t finished = mono_ms();
        pthread_mutex_lock(&w->mutex);
        w->result.value = value;
        w->result.nas = nas;
        w->result.finished = finished;
        w->pending = false;
        w->full = true;
    }
    pthread_mutex_unlock(&w->mutex);
    return NULL;
}

int observer_open(Observer *w, int (*read)(void *, NasObservation *), void *context)
{
    *w = (Observer){.read = read, .context = context};
    if (pthread_mutex_init(&w->mutex, NULL)) return -1;
    if (pthread_cond_init(&w->wake, NULL)) {
        pthread_mutex_destroy(&w->mutex);
        return -1;
    }
    if (pthread_create(&w->thread, NULL, run, w)) {
        pthread_cond_destroy(&w->wake);
        pthread_mutex_destroy(&w->mutex);
        return -1;
    }
    w->active = true;
    return 0;
}

int observer_submit(Observer *w, uint64_t generation, int64_t begun)
{
    pthread_mutex_lock(&w->mutex);
    int busy = w->pending || w->full;
    if (!busy) {
        w->result = (Observation){.generation = generation, .begun = begun};
        w->pending = true;
        pthread_cond_signal(&w->wake);
    }
    pthread_mutex_unlock(&w->mutex);
    return busy;
}

bool observer_take(Observer *w, Observation *result)
{
    pthread_mutex_lock(&w->mutex);
    bool full = w->full;
    if (full) {
        *result = w->result;
        w->full = false;
    }
    pthread_mutex_unlock(&w->mutex);
    return full;
}

bool observation_current(const Observation *result, uint64_t generation, int64_t now)
{
    return result->generation == generation && result->begun <= result->finished &&
           result->finished <= now && now - result->begun < FRESH_MS;
}

void observer_close(Observer *w)
{
    if (!w->active) return;
    pthread_mutex_lock(&w->mutex);
    w->stop = true;
    pthread_cond_signal(&w->wake);
    pthread_mutex_unlock(&w->mutex);
    pthread_join(w->thread, NULL);
    pthread_cond_destroy(&w->wake);
    pthread_mutex_destroy(&w->mutex);
    w->active = false;
}
