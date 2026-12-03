#include "app.h"
#include "policy.h"
#include <string.h>

void session_invalidate(Session *s)
{
    uint64_t next = s->generation + 1;
    uint64_t retired = s->accept_id ? s->accept_id : s->retired_id;
    memset(s, 0, sizeof(*s));
    s->generation = next;
    s->retired_id = retired;
}

void session_observe(Session *s, Admission *a, const NasObservation *nas,
                     int64_t started, int64_t finished)
{
    *a = (Admission){0};
    if (finished - started >= FRESH_MS) { session_invalidate(s); return; }
    if (!nas->authorized) {
        if (s->accepted) session_invalidate(s);
        if (!s->idle_seen) {
            s->idle_seen = true;
            s->armed = started;
        }
        return;
    }
    if (!nas->accept_id || !nas->remaining_ms ||
        (s->accepted && s->accept_id != nas->accept_id)) {
        if (s->accepted) session_invalidate(s);
        return;
    }
    if (!s->idle_seen || nas->accept_id == s->retired_id) return;
    /* The NAS sampled remaining time after request submission. Using submission
     * time as its origin can only shorten the observed deadline. */
    int64_t observed_end = started + nas->remaining_ms;
    if (!s->accepted) {
        s->deadline = s->armed + SESSION_MS;
        s->accept_id = nas->accept_id;
        s->accepted = true;
    }
    if (observed_end < s->deadline) s->deadline = observed_end;
    s->fresh = started + FRESH_MS;
    *a = (Admission){nas->decision, s->generation, s->deadline};
}

unsigned policy_lease(const Session sessions[2], const Admission admission[2], int64_t now)
{
    int64_t lease = LEASE_MS;
    for (unsigned i = 0; i < 2; ++i) {
        const Session *s = &sessions[i];
        if (!s->accepted || s->fresh <= now || s->deadline <= now + 150) return 0;
        int64_t left = s->deadline - now - 150;
        const Admission *a = &admission[i];
        if (a->decision != ADMISSION_ALLOW || a->generation != s->generation ||
            a->expires <= now + 150) return 0;
        int64_t admission_left = a->expires - now - 150;
        if (left > admission_left) left = admission_left;
        if (lease > left) lease = left;
    }
    return (unsigned)lease;
}
