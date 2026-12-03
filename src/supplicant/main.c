#include "app.h"
#include "control.h"
#include "probe.h"
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

typedef enum { IDLE, REQUESTED, SUCCESS, UNKNOWN } Auth;
static const char *const states[] = {"idle", "requested", "success", "unknown"};
static bool authenticated(Control *ctrl)
{
    char reply[4096];
    return !control_request(ctrl, "STATUS", reply, sizeof(reply)) &&
        field_is(reply, "EAP state=SUCCESS") && field_is(reply, "suppPortStatus=Authorized") &&
        field_is(reply, "eap_tls_version=TLSv1.3") &&
        field_is(reply, "EAP TLS cipher=TLS_AES_128_GCM_SHA256") &&
        field_is(reply, "tls_session_reused=0");
}

static bool isolate(Control *ctrl)
{
    return !control_ok(ctrl, "LOGOFF") && !control_ok(ctrl, "DISABLE_NETWORK all");
}

int main(int argc, char **argv)
{
    Setting cfg[] = {{"control",{0}}, {"interface",{0}}, {"local",{0}}, {"peer",{0}}, {"port",{0}}};
    if (argc != 2 || config_load(argv[1], cfg, 5)) return 2;
    int port = number(cfg[4].value, 1024, 65535);
    if (port < 0 || cfg[0].value[0] != '/') return 2;
    Control ctrl = {0};
    Probe probe = {.fd = -1};
    Auth auth = IDLE, logged = IDLE;
    uint64_t generation = 0;
    Menu menu = {0};
    int rc = 1;
    int64_t session_end = 0, auth_end = 0, next_status = 0;
    signals_init();
    if (control_open(&ctrl, cfg[0].value) || !isolate(&ctrl) ||
        probe_open(&probe, cfg[1].value, cfg[2].value, cfg[3].value, port)) goto done;
    puts("commands: start stop status send result quit");
    while (!stopping()) {
        struct pollfd fds[] = {{STDIN_FILENO,POLLIN,0}, {wpa_ctrl_get_fd(ctrl.event),POLLIN,0},
                              {probe.fd,POLLIN,0}};
        if (poll(fds, 3, POLL_MS) < 0) { if (stopping()) break; goto done; }
        if (fds[1].revents & (POLLERR|POLLHUP|POLLNVAL)) goto done;
        bool failed = false, success = false;
        for (unsigned count = 0; count < 32 && wpa_ctrl_pending(ctrl.event) > 0; count++) {
            char event[4096];
            if (control_event(&ctrl, event, sizeof(event))) goto done;
            const char *p = strchr(event, '>');
            p = p ? p + 1 : event;
            if (!strncmp(p, "CTRL-EVENT-EAP-SUCCESS ", sizeof("CTRL-EVENT-EAP-SUCCESS ") - 1)) success = true;
            if (!strncmp(p, "CTRL-EVENT-EAP-FAILURE ", sizeof("CTRL-EVENT-EAP-FAILURE ") - 1) ||
                !strncmp(p, "CTRL-EVENT-DISCONNECTED", sizeof("CTRL-EVENT-DISCONNECTED") - 1) ||
                !strncmp(p, "CTRL-EVENT-TERMINATING", sizeof("CTRL-EVENT-TERMINATING") - 1)) failed = true;
        }
        if (logged != auth) {
            trial_log("supplicant", "auth-state", generation, auth);
            logged = auth;
        }
        int64_t now = mono_ms();
        if (auth == REQUESTED && success && !failed && now < auth_end && authenticated(&ctrl))
            auth = SUCCESS;
        if ((auth == REQUESTED && (failed || now >= auth_end)) ||
            (auth == SUCCESS && (failed || now >= session_end ||
                                 (now >= next_status && !authenticated(&ctrl))))) {
            auth = UNKNOWN;
            probe_reset(&probe);
            if (!isolate(&ctrl)) goto done;
        }
        if (now >= next_status) next_status = now + POLL_MS;
        if (fds[2].revents & POLLIN) probe_read(&probe, auth == SUCCESS && mono_ms() < session_end);
        if (fds[0].revents & (POLLIN|POLLHUP)) {
            int line = menu_next(&menu);
            if (line < 0 || (line && !strcmp(menu.data, "quit"))) break;
            if (!line) continue;
            if (!strcmp(menu.data, "start") && auth != SUCCESS && auth != REQUESTED) {
                if (!isolate(&ctrl)) goto done;
                /* Remove prior attempt notifications before sending the new request. */
                unsigned count = 0;
                while (wpa_ctrl_pending(ctrl.event) > 0) {
                    char discard[4096];
                    if (++count > 64 || control_event(&ctrl, discard, sizeof(discard))) goto done;
                }
                probe_reset(&probe);
                now = mono_ms();
                session_end = now + SESSION_MS;
                auth_end = now + 30000;
                if (control_ok(&ctrl, "LOGON") || control_ok(&ctrl, "ENABLE_NETWORK 0")) goto done;
                ++generation;
                auth = REQUESTED;
            } else if (!strcmp(menu.data, "stop")) {
                auth = IDLE;
                probe_reset(&probe);
                if (!isolate(&ctrl)) goto done;
            } else if (!strcmp(menu.data, "status")) {
                printf("authentication=%s\n", states[auth]);
            } else if (!strcmp(menu.data, "send")) {
                puts(auth == SUCCESS && mono_ms() < session_end && !probe_send(&probe) ?
                     "probe=sent" : "probe=blocked");
            } else if (!strcmp(menu.data, "result")) {
                puts(probe.received ? "probe=received" :
                     probe.deadline > mono_ms() ? "probe=pending" : "probe=no-receipt");
            } else puts("command=rejected");
        }
    }
    rc = 0;
done:
    if (probe.fd >= 0) close(probe.fd);
    if (ctrl.request && !isolate(&ctrl)) rc = 1;
    control_close(&ctrl);
    if (rc) fputs("supplicant controller failed\n", stderr);
    return rc;
}
