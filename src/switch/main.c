#include "app.h"
#include "control.h"
#include "datapath.h"
#include "policy.h"
#include <net/if.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

static bool mac_parse(const char *text, uint8_t mac[6])
{
    unsigned bytes[6];
    int end = 0;
    if (strlen(text) != 17 ||
        sscanf(text, "%2x:%2x:%2x:%2x:%2x:%2x%n", &bytes[0], &bytes[1],
               &bytes[2], &bytes[3], &bytes[4], &bytes[5], &end) != 6 || end != 17)
        return false;
    for (unsigned i = 0; i < 6; ++i) mac[i] = bytes[i];
    return !(mac[0] & 1);
}

static int snapshot(Control *c, const char *mac)
{
    char command[64], data[4096];
    snprintf(command, sizeof(command), "STA %s", mac);
    if (control_request(c, command, data, sizeof(data))) return -1;
    if (!strcmp(data, "FAIL\n")) return 0;
    if (strncmp(data, mac, 17) || data[17] != '\n') return -1;
    char *flags = strstr(data, "\nflags=");
    if (!flags) return -1;
    char *end = strchr(flags + 1, '\n');
    if (end) *end = 0;
    return strstr(flags, "[AUTHORIZED]") != NULL;
}

static bool sta_event(const char *event, const char *tag, const char *mac)
{
    size_t n = strlen(tag);
    return !strncmp(event, tag, n) && event[n] == ' ' &&
           !strncmp(event + n + 1, mac, 17) &&
           (!event[n + 18] || event[n + 18] == ' ' || event[n + 18] == '\n');
}

static int events(Control *c, Session *s, const char *mac, bool *fence)
{
    for (unsigned count = 0; ; ++count) {
        int pending = wpa_ctrl_pending(c->event);
        if (!pending) return 0;
        if (pending < 0 || count == 32) return -1;
        char data[4096];
        if (control_event(c, data, sizeof(data))) return -1;
        const char *event = strchr(data, '>');
        event = event ? event + 1 : data;
        if (sta_event(event, "CTRL-EVENT-EAP-SUCCESS2", mac)) {
            if (!s->accepted && s->idle_seen) s->success_event = true;
        } else if (!strncmp(event, "AP-STA-DISCONNECTED ", 20) ||
                   !strncmp(event, "CTRL-EVENT-EAP-FAILURE", 22) ||
                   !strncmp(event, "CTRL-EVENT-EAP-STARTED", 22)) {
            session_invalidate(s);
            *fence = true;
        } else if (!strncmp(event, "CTRL-EVENT-TERMINATING", 22)) return -1;
    }
}

static bool trusted_socket(const char *path)
{
    struct stat info;
    return path[0] == '/' && lstat(path, &info) == 0 && S_ISSOCK(info.st_mode) &&
        info.st_uid == 0 && !(info.st_mode & 002);
}

static int apply(Datapath *dp, unsigned lease, uint64_t *actual)
{
    return dp_apply(dp, lease) || dp_read(dp, actual) ||
           (lease ? !*actual || *actual > lease : *actual != 0) ? -1 : 0;
}

int main(int argc, char **argv)
{
    Setting cfg[] = {{"bridge",{0}}, {"port_a",{0}}, {"port_b",{0}},
                     {"mac_a",{0}}, {"mac_b",{0}}, {"control_a",{0}}, {"control_b",{0}},
                     {"radius_session_seconds",{0}}};
    if (argc != 2 || config_load(argv[1], cfg, 8) || strcmp(cfg[7].value, "300")) return 2;
    Port ports[2];
    for (unsigned i = 0; i < 2; i++) {
        if (!safe_name(cfg[1+i].value) || !mac_parse(cfg[3+i].value, ports[i].mac)) return 2;
        ports[i].ifindex = if_nametoindex(cfg[1+i].value);
    }
    if (!safe_name(cfg[0].value) || !ports[0].ifindex || !ports[1].ifindex ||
        ports[0].ifindex == ports[1].ifindex || !memcmp(ports[0].mac, ports[1].mac, 6))
        return 2;

    Control ctrl[2] = {0};
    Session auth[2] = {0};
    Datapath dp = {0};
    Links links = {.fd = -1};
    Menu menu = {0};
    bool inhibit = false;
    uint64_t actual = 0;
    int64_t recheck = 0;
    int rc = 1;
    signals_init();
    if (dp_open(&dp, ports) || apply(&dp, 0, &actual) || links_open(&links)) goto done;
    puts("commands: status close resync quit");
    while (!stopping()) {
        struct pollfd fds[] = {
            {STDIN_FILENO,POLLIN,0}, {links.fd,POLLIN,0},
            {ctrl[0].event ? wpa_ctrl_get_fd(ctrl[0].event) : -1,POLLIN,0},
            {ctrl[1].event ? wpa_ctrl_get_fd(ctrl[1].event) : -1,POLLIN,0},
        };
        if (poll(fds, 4, POLL_MS) < 0) { if (stopping()) break; goto done; }
        bool fence = false;
        if (fds[1].revents) {
            if (!(fds[1].revents & POLLIN) || links_changed(&links) < 0) goto done;
            session_invalidate(&auth[0]);
            session_invalidate(&auth[1]);
            fence = true;
        }
        if (fds[0].revents & (POLLIN|POLLHUP)) {
            int line = menu_next(&menu);
            if (line < 0 || (line && !strcmp(menu.data, "quit"))) break;
            if (line && (!strcmp(menu.data, "close") || !strcmp(menu.data, "resync"))) {
                inhibit = strcmp(menu.data, "close") == 0;
                session_invalidate(&auth[0]);
                session_invalidate(&auth[1]);
                fence = true;
            } else if (line && !strcmp(menu.data, "status")) {
                uint64_t readback;
                if (dp_read(&dp, &readback)) goto done;
                printf("accepted_a=%d accepted_b=%d generation_a=%llu generation_b=%llu "
                       "transfer=%s lease_ms=%llu\n", auth[0].accepted, auth[1].accepted,
                       (unsigned long long)auth[0].generation, (unsigned long long)auth[1].generation,
                       readback ? "applied" : "closed", (unsigned long long)readback);
            } else if (line) puts("command=rejected");
        }

        unsigned bridge = if_nametoindex(cfg[0].value);
        for (unsigned i = 0; i < 2; ++i) {
            if (if_nametoindex(cfg[1+i].value) != ports[i].ifindex) goto done;
            if (link_verified(ports[i].ifindex, bridge) || !trusted_socket(cfg[5+i].value)) {
                if (ctrl[i].request) {
                    session_invalidate(&auth[i]);
                    fence = true;
                    control_close(&ctrl[i]);
                }
                continue;
            }
            if (!ctrl[i].request && control_open(&ctrl[i], cfg[5+i].value)) continue;
            if (fds[2+i].revents & (POLLERR|POLLHUP|POLLNVAL) ||
                events(&ctrl[i], &auth[i], cfg[3+i].value, &fence)) goto done;
        }
        if (fence && apply(&dp, 0, &actual)) goto done;

        if (mono_ms() >= recheck || fence) {
            for (unsigned i = 0; i < 2; ++i) {
                if (!ctrl[i].request) continue;
                int64_t begun = mono_ms();
                int state = snapshot(&ctrl[i], cfg[3+i].value);
                if (state < 0) goto done;
                session_observe(&auth[i], state != 0, begun, mono_ms());
            }
            unsigned lease = inhibit ? 0 : policy_lease(auth, mono_ms());
            if (stopping()) break;
            if ((lease || actual) && apply(&dp, lease, &actual)) goto done;
            recheck = mono_ms() + POLL_MS;
        }
    }
    rc = 0;
done:
    if (dp.socket && apply(&dp, 0, &actual)) rc = 1;
    dp_close(&dp);
    links_close(&links);
    control_close(&ctrl[0]);
    control_close(&ctrl[1]);
    if (rc) fputs("switch controller stopped; kernel lease bounded\n", stderr);
    return rc;
}
