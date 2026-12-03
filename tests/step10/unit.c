#define _POSIX_C_SOURCE 200809L
#include "app.h"
#include "policy.h"
#include "results.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void config_cases(void)
{
    char path[] = "/tmp/rlab10-unit-XXXXXX";
    int fd = mkstemp(path);
    assert(fd >= 0);
    FILE *file = fdopen(fd, "w");
    assert(file != NULL);
    fputs("role=A\nport=49100\n", file);
    assert(fclose(file) == 0);
    Setting settings[] = {{"role",{0}},{"port",{0}}};
    assert(config_load(path, settings, 2) == 0 && !strcmp(settings[0].value, "A"));
    file = fopen(path, "a");
    assert(file != NULL);
    fputs("role=B\n", file);
    assert(fclose(file) == 0);
    memset(settings[0].value, 0, sizeof(settings[0].value));
    memset(settings[1].value, 0, sizeof(settings[1].value));
    assert(config_load(path, settings, 2) == -1);
    assert(unlink(path) == 0);
}

static void policy_cases(void)
{
    Session sessions[2] = {0};
    session_observe(&sessions[0], true, 10, 20);
    assert(!sessions[0].accepted);
    for (unsigned i = 0; i < 2; ++i) {
        session_observe(&sessions[i], false, 100, 110);
        session_observe(&sessions[i], true, 120, 130);
        assert(!sessions[i].accepted);
        sessions[i].success_event = true;
        session_observe(&sessions[i], true, 140, 150);
        assert(sessions[i].accepted);
    }
    assert(policy_lease(sessions, 160) == 3000);
    assert(policy_lease(sessions, 640) == 0);
    for (unsigned i = 0; i < 2; ++i)
        session_observe(&sessions[i], true, 299900, 299910);
    assert(policy_lease(sessions, 299910) == 40);
    assert(policy_lease(sessions, 300100) == 0);
    session_invalidate(&sessions[0]);
    assert(sessions[0].generation == 1 && !sessions[0].accepted);
    sessions[0].success_event = true;
    session_observe(&sessions[0], true, 300200, 300210);
    assert(!sessions[0].accepted && !policy_lease(sessions, 300220));
    session_observe(&sessions[1], true, 300200, 300800);
    assert(!sessions[1].accepted);
}

int main(void)
{
    config_cases();
    policy_cases();
    assert(field_is("eap=0\nstate=ok\n", "state=ok"));
    assert(!field_is("eap=0\nstate=ok-bad\n", "state=ok"));
    assert(number("40", 1, 100) == 40 && number("40ms", 1, 100) < 0);
    Results r = {.fd = -1};
    results_line(&r, "{\"certificate\":\"valid\",\"registration\":\"accepted\"}");
    results_line(&r, "{\"certificate\":\"valid\",\"registration\":\"rejected\"}");
    results_line(&r, "unexpected message");
    assert(r.accepted == 1 && r.denied == 1 && r.finished == 0 && r.unknown == 1);
    puts("config, parser, session freshness/expiry, restart fence and decision classification: pass");
    return 0;
}
