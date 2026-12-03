#include "app.h"
#include "results.h"
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static void observe_child(Child *child, char *partial, size_t *used, bool *ready)
{
    char data[1024];
    ssize_t len = read(child->output, data, sizeof(data));
    for (ssize_t i = 0; i < len; ++i) {
        if (data[i] == '\n') {
            partial[*used] = '\0';
            const char notice[] = "Ready to process requests";
            if (*used >= sizeof(notice) - 1 &&
                !strcmp(partial + *used - (sizeof(notice) - 1), notice)) *ready = true;
            *used = 0;
        } else if (*used < 511) partial[(*used)++] = data[i];
    }
}

int main(int argc, char **argv)
{
    Setting cfg[] = {{"radiusd",{0}}, {"raddb",{0}}, {"results",{0}}};
    if (argc != 2 || config_load(argv[1], cfg, 3)) return 2;
    for (size_t i = 0; i < 3; ++i)
        if (cfg[i].value[0] != '/') return 2;
    Child child = {.output = -1};
    Results results = {.fd = -1};
    Menu menu = {0};
    bool ready = false, failed = false;
    bool readable = false;
    char partial[512];
    size_t used = 0;
    int64_t deadline = 0;
    uint64_t generation = 0;
    char *const args[] = {cfg[0].value, "-f", "-l", "stdout", "-d", cfg[1].value, NULL};
    signals_init();
    puts("commands: start stop status result quit");
    while (!stopping()) {
        struct pollfd fds[] = {{STDIN_FILENO,POLLIN,0},{child.output,POLLIN,0}};
        if (poll(fds, 2, POLL_MS) < 0) { if (stopping()) break; failed = true; break; }
        if (child.pid && fds[1].revents & POLLIN)
            observe_child(&child, partial, &used, &ready);
        if (child.pid && (!child_status(&child) || (!ready && mono_ms() >= deadline))) {
            child_stop(&child);
            ready = false;
            failed = true;
            trial_log("radius", "child-unavailable", generation, -1);
        }
        readable = results_poll(&results, cfg[2].value) == 0;
        if (fds[0].revents & (POLLIN|POLLHUP)) {
            int line = menu_next(&menu);
            if (line < 0 || (line && !strcmp(menu.data, "quit"))) break;
            if (!line) continue;
            if (!strcmp(menu.data, "start") && child.pid == 0) {
                ready = false;
                used = 0;
                deadline = mono_ms() + 10000;
                failed = child_start(&child, args) != 0;
                trial_log("radius", "child-launch", ++generation, failed ? -1 : 0);
            } else if (!strcmp(menu.data, "stop")) {
                child_stop(&child);
                ready = false;
                failed = false;
            } else if (!strcmp(menu.data, "status")) {
                printf("server=%s results=%s\n",
                       failed ? "failed" : !child.pid ? "offline" : ready ? "ready-observed" : "starting",
                       readable ? "readable" : "unverified");
            } else if (!strcmp(menu.data, "result")) {
                printf("registration_accepted=%u registration_denied=%u eap_completed=%u unknown=%u\n",
                       results.accepted, results.denied, results.finished, results.unknown);
            } else puts("command=rejected");
        }
    }
    child_stop(&child);
    if (results.fd >= 0) close(results.fd);
    return failed ? 1 : 0;
}
