/* STEP 08 diagnostic client for the public hostap Unix control API. */
#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <poll.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "wpa_ctrl.h"

static long long milliseconds(clockid_t clock)
{
    struct timespec now;
    if (clock_gettime(clock, &now) != 0)
        return -1;
    return now.tv_sec * 1000LL + now.tv_nsec / 1000000;
}

static void observed(const char *kind, const char *value)
{
    printf("%lld %s=%s\n", milliseconds(CLOCK_REALTIME), kind, value);
    fflush(stdout);
}

static int command(struct wpa_ctrl *ctrl, const char *name, char *reply, size_t capacity)
{
    size_t length = capacity - 1;
    int rc = wpa_ctrl_request(ctrl, name, strlen(name), reply, &length, NULL);
    if (rc != 0 || length >= capacity - 1) {
        fprintf(stderr, "%s control result=%d\n", name, rc);
        return -1;
    }
    reply[length] = '\0';
    return 0;
}

static bool state_has(const char *status, const char *line)
{
    size_t n = strlen(line);
    for (const char *p = status; p; ) {
        const char *end = strchr(p, '\n');
        size_t size = end ? (size_t)(end - p) : strlen(p);
        if (size == n && memcmp(p, line, n) == 0)
            return true;
        p = end ? end + 1 : NULL;
    }
    return false;
}

static int wait_event(struct wpa_ctrl *monitor, bool success)
{
    long long deadline = milliseconds(CLOCK_MONOTONIC) + 12000;
    bool method_seen = false;

    for (;;) {
        long long remaining = deadline - milliseconds(CLOCK_MONOTONIC);
        if (remaining <= 0)
            return -1;
        struct pollfd ready = { .fd = wpa_ctrl_get_fd(monitor), .events = POLLIN };
        int rc = poll(&ready, 1, (int)remaining);
        if (rc < 0 && errno == EINTR)
            continue;
        if (rc <= 0 || !(ready.revents & POLLIN))
            return -1;

        char message[4096];
        size_t length = sizeof(message) - 1;
        if (wpa_ctrl_recv(monitor, message, &length) != 0 || length >= sizeof(message) - 1)
            return -1;
        message[length] = '\0';
        const char *event = strchr(message, '>');
        event = event ? event + 1 : message;
        size_t name_length = strcspn(event, " \n");
#define MATCH(name) (name_length == sizeof(name) - 1 && memcmp(event, name, sizeof(name) - 1) == 0)
        if (MATCH("CTRL-EVENT-EAP-METHOD")) {
            observed("event", "CTRL-EVENT-EAP-METHOD");
            method_seen = true;
        } else if (MATCH("CTRL-EVENT-EAP-TLS-CERT-ERROR")) {
            observed("event", "CTRL-EVENT-EAP-TLS-CERT-ERROR");
        } else if (MATCH("CTRL-EVENT-EAP-SUCCESS")) {
            observed("event", "CTRL-EVENT-EAP-SUCCESS");
            return success && method_seen ? 0 : -1;
        } else if (MATCH("CTRL-EVENT-EAP-FAILURE")) {
            observed("event", "CTRL-EVENT-EAP-FAILURE");
            return !success && method_seen ? 0 : -1;
        }
#undef MATCH
    }
}

static int exercise(struct wpa_ctrl *request, struct wpa_ctrl *monitor, bool success, bool logoff)
{
    char reply[4096];
    if (command(request, "STATUS", reply, sizeof(reply)) ||
        state_has(reply, "EAP state=SUCCESS") ||
        command(request, "ENABLE_NETWORK 0", reply, sizeof(reply)) ||
        strcmp(reply, "OK\n") != 0)
        return -1;
    observed("command_ack", "ENABLE_NETWORK");
    if (wait_event(monitor, success) || command(request, "STATUS", reply, sizeof(reply)))
        return -1;
    if (!success) {
        if (!state_has(reply, "EAP state=FAILURE"))
            return -1;
        observed("status", "FAILURE");
        return 0;
    }
    if (!state_has(reply, "EAP state=SUCCESS") ||
        !state_has(reply, "eap_tls_version=TLSv1.3") ||
        !state_has(reply, "EAP TLS cipher=TLS_AES_128_GCM_SHA256") ||
        !state_has(reply, "tls_session_reused=0"))
        return -1;
    observed("status", "SUCCESS/TLSv1.3/TLS_AES_128_GCM_SHA256/full");
    if (!logoff)
        return 0;
    if (command(request, "LOGOFF", reply, sizeof(reply)) || strcmp(reply, "OK\n") != 0)
        return -1;
    observed("command_ack", "LOGOFF");
    if (command(request, "STATUS", reply, sizeof(reply)))
        return -1;
    /* Internal EAP state may retain SUCCESS; the controlled port is the stop observation. */
    if (!state_has(reply, "Supplicant PAE state=LOGOFF") ||
        !state_has(reply, "suppPortStatus=Unauthorized"))
        return -1;
    observed("status", "LOGOFF/Unauthorized");
    return 0;
}

int main(int argc, char **argv)
{
    if (argc != 3 || (strcmp(argv[2], "accept") && strcmp(argv[2], "reject") &&
                      strcmp(argv[2], "accept-live"))) {
        fprintf(stderr, "usage: %s socket accept|reject|accept-live\n", argv[0]);
        return 2;
    }
    struct wpa_ctrl *request = wpa_ctrl_open(argv[1]);
    struct wpa_ctrl *monitor = wpa_ctrl_open(argv[1]);
    int result = 1;
    if (request && monitor && wpa_ctrl_attach(monitor) == 0) {
        result = exercise(request, monitor, strcmp(argv[2], "reject") != 0,
                          strcmp(argv[2], "accept-live") != 0) != 0;
        if (wpa_ctrl_detach(monitor) != 0)
            result = 1;
    }
    if (monitor)
        wpa_ctrl_close(monitor);
    if (request)
        wpa_ctrl_close(request);
    return result;
}
