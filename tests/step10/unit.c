#define _POSIX_C_SOURCE 200809L
#include "app.h"
#include "policy.h"
#include "observer.h"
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
    const char mac[] = "02:52:00:00:01:01";
    NasObservation nas;
    assert(nas_parse("FAIL\n", mac, &nas) == 0 && !nas.authorized);
    assert(nas_parse("02:52:00:00:01:01\nflags=[AUTHORIZED]\n", mac, &nas) == 0 &&
           nas.authorized && !nas.accept_id);
    Session sessions[2] = {0};
    Admission admission[2] = {0};
    session_observe(&sessions[0], &admission[0], &nas, 10, 20);
    assert(!sessions[0].accepted);
    const NasObservation idle = {0};
    assert(nas_parse("02:52:00:00:01:01\nflags=[AUTHORIZED]\nrlab10=0000000000000123 500 1\n",
                     mac, &nas) == 0 && nas.accept_id == 0x123 &&
           nas.remaining_ms == 500 && nas.decision == ADMISSION_ALLOW);
    for (unsigned i = 0; i < 2; ++i) {
        session_observe(&sessions[i], &admission[i], &idle, 100, 110);
        session_observe(&sessions[i], &admission[i], &nas, 140, 150);
        assert(sessions[i].accepted);
    }
    assert(policy_lease(sessions, admission, 160) == 330);
    admission[1].decision = ADMISSION_DENY;
    assert(policy_lease(sessions, admission, 160) == 0);
    session_observe(&sessions[1], &admission[1], &nas, 200, 210);
    assert(sessions[1].deadline == 640 && policy_lease(sessions, admission, 490) == 0);
    session_invalidate(&sessions[0]);
    session_observe(&sessions[0], &admission[0], &idle, 300, 310);
    session_observe(&sessions[0], &admission[0], &nas, 320, 325);
    assert(!sessions[0].accepted);
    ++nas.accept_id;
    session_observe(&sessions[0], &admission[0], &nas, 330, 340);
    assert(sessions[0].accepted);
    assert(nas_parse("02:52:00:00:01:01\nflags=[AUTHORIZED]\nrlab10=0000000000000123 300001 1\n",
                     mac, &nas) < 0);
}

static int read_observation(void *context, NasObservation *nas)
{
    (void)nas;
    int fd = *(const int *)context;
    char byte;
    return read(fd, &byte, 1) == 1 && byte == '1' ? 1 : -1;
}

static void process_cases(void)
{
    int fd[2];
    assert(pipe(fd) == 0);
    Observer worker = {0};
    assert(observer_open(&worker, read_observation, &fd[0]) == 0);
    assert(observer_submit(&worker, 7, mono_ms()) == 0);
    assert(observer_submit(&worker, 8, mono_ms()) == 1);
    assert(write(fd[1], "1", 1) == 1);
    observer_close(&worker);
    close(fd[0]);
    close(fd[1]);

    Child child = {.output = -1};
    char *const args[] = {"/bin/sleep", "20", NULL};
    assert(child_start(&child, args) == 0);
    assert(child_status(&child) == 1);
    child_stop(&child);
    assert(child.pid == 0 && child.output == -1);
}

int main(void)
{
    config_cases();
    policy_cases();
    process_cases();
    Observation answer = {.generation = 4, .begun = 100, .finished = 125, .value = 1};
    assert(observation_current(&answer, 4, 125));
    assert(!observation_current(&answer, 5, 125));
    assert(!observation_current(&answer, 4, 600));
    assert(field_is("eap=0\nstate=ok\n", "state=ok"));
    assert(!field_is("eap=0\nstate=ok-bad\n", "state=ok"));
    assert(number("40", 1, 100) == 40 && number("40ms", 1, 100) < 0);
    Results r = {.fd = -1};
    results_line(&r, "{\"certificate\":\"valid\",\"registration\":\"accepted\"}");
    results_line(&r, "{\"certificate\":\"valid\",\"registration\":\"rejected\"}");
    results_line(&r, "unexpected message");
    assert(r.accepted == 1 && r.denied == 1 && r.finished == 0 && r.unknown == 1);
    puts("config, parser, session freshness/expiry, restart fence, admission, worker capacity, child stop and decision classification: pass");
    return 0;
}
