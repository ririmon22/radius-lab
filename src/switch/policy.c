#include "app.h"
#include "policy.h"
#include <string.h>

void session_invalidate(Session *s)
{
    uint64_t next = s->generation + 1;
    memset(s, 0, sizeof(*s));
    s->generation = next;
}

void session_observe(Session *s, bool authorized, int64_t started, int64_t finished)
{
    if (finished - started >= FRESH_MS) { session_invalidate(s); return; }
    if (!authorized) {
        if (s->accepted) session_invalidate(s);
        else s->success_event = false;
        if (!s->idle_seen) {
            s->idle_seen = true;
            s->armed = started;
        }
        return;
    }
    if (!s->idle_seen || !s->success_event) return;
    if (!s->accepted) {
        s->deadline = s->armed + SESSION_MS;
        s->accepted = true;
    }
    s->fresh = started + FRESH_MS;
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
