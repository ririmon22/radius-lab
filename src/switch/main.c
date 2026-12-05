#include "app.h"
#include "control.h"
#include "datapath.h"
#include "policy.h"
#include "observer.h"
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

typedef struct { Control *control; const char *mac; } StationQuery;

static int query_station(void *context, NasObservation *out)
{
    StationQuery *q = context;
    char command[64], data[4096];
    snprintf(command, sizeof(command), "STA %s", q->mac);
    if (control_request(q->control, command, data, sizeof(data))) return -1;
    return nas_parse(data, q->mac, out);
}

static const char *admission_name(AdmissionDecision decision)
{
    switch (decision) {
    case ADMISSION_ALLOW: return "allow";
    case ADMISSION_DENY: return "deny";
    default: return "unknown";
    }
}

static int events(Control *c, Session *s, bool *fence)
{
    for (unsigned count = 0; ; ++count) {
        int pending = wpa_ctrl_pending(c->event);
        if (!pending) return 0;
        if (pending < 0 || count == 32) return -1;
        char data[4096];
        if (control_event(c, data, sizeof(data))) return -1;
        const char *event = strchr(data, '>');
        event = event ? event + 1 : data;
        bool started = !strncmp(event, "CTRL-EVENT-EAP-STARTED", sizeof("CTRL-EVENT-EAP-STARTED") - 1);
        if (!strncmp(event, "AP-STA-DISCONNECTED ", sizeof("AP-STA-DISCONNECTED ") - 1) ||
            !strncmp(event, "CTRL-EVENT-EAP-FAILURE", sizeof("CTRL-EVENT-EAP-FAILURE") - 1) ||
            started) {
            bool idle = started && !s->accepted && s->idle_seen;
            int64_t armed = s->armed;
            session_invalidate(s);
            if (idle) {
                s->idle_seen = true;
                s->armed = armed;
            }
            *fence = true;
        } else if (!strncmp(event, "CTRL-EVENT-TERMINATING", 22)) return -1;
    }
}

static bool trusted_socket(const char *path, struct stat *info)
{
    return path[0] == '/' && lstat(path, info) == 0 && S_ISSOCK(info->st_mode) &&
        info->st_uid == 0 && !(info->st_mode & 002);
}

static bool same_socket(const struct stat *a, const struct stat *b)
{
    return a->st_dev == b->st_dev && a->st_ino == b->st_ino &&
           a->st_ctim.tv_sec == b->st_ctim.tv_sec && a->st_ctim.tv_nsec == b->st_ctim.tv_nsec;
}

static int apply(Datapath *dp, unsigned lease, unsigned macsec, uint64_t *actual)
{
    uint64_t stages[2];
    if (dp_apply_staged(dp, lease, macsec) || dp_read_staged(dp, stages) ||
        (lease ? !stages[0] || stages[0] > lease : stages[0] != 0) ||
        (macsec ? !stages[1] || stages[1] > macsec : stages[1] != 0))
        return -1;
    *actual = stages[0];
    return 0;
}

int main(int argc, char **argv)
{
    Setting cfg[] = {{"bridge",{0}}, {"port_a",{0}}, {"port_b",{0}},
                     {"mac_a",{0}}, {"mac_b",{0}}, {"control_a",{0}}, {"control_b",{0}},
                     {"radius_session_seconds",{0}}};
    bool mka_only = argc == 3 && !strcmp(argv[2], "--protected-mka-only");
    bool protected_mode = mka_only || (argc == 3 && !strcmp(argv[2], "--protected"));
    if ((argc != 2 && !protected_mode) || config_load(argv[1], cfg, 8) || strcmp(cfg[7].value, "300")) return 2;
    Port ports[2];
    for (unsigned i = 0; i < 2; i++) {
        if (!safe_name(cfg[1+i].value) || !mac_parse(cfg[3+i].value, ports[i].mac)) return 2;
        ports[i].ifindex = if_nametoindex(cfg[1+i].value);
    }
    if (!safe_name(cfg[0].value) || !ports[0].ifindex || !ports[1].ifindex ||
        ports[0].ifindex == ports[1].ifindex || !memcmp(ports[0].mac, ports[1].mac, 6))
        return 2;

    unsigned bridge = if_nametoindex(cfg[0].value);
    if (!bridge || bridge == ports[0].ifindex || bridge == ports[1].ifindex) return 2;

    Control ctrl[2] = {0};
    struct stat attached[2] = {0};
    Session auth[2] = {0};
    Observer workers[2] = {0};
    StationQuery query[2] = {{&ctrl[0], cfg[3].value}, {&ctrl[1], cfg[4].value}};
    Admission admission[2] = {0};
    Datapath dp = {0};
    Links links = {.fd = -1};
    BridgeMask mask = {.fd = -1};
    Menu menu = {0};
    bool inhibit = false;
    uint64_t actual = 0;
    int64_t recheck = 0;
    int rc = 1;
    signals_init();
    DatapathStats stats;
    if (dp_open(&dp, ports, protected_mode) || apply(&dp, 0, 0, &actual) ||
        dp_stats(&dp, ports, &stats) || links_open(&links)) goto done;
    if (protected_mode && (bridge_mask_open(&mask, cfg[0].value) ||
                           if_nametoindex(cfg[0].value) != bridge)) {
        fputs("protected bridge mask initialization failed\n", stderr);
        goto done;
    }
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
            if (fds[1].revents != POLLIN) goto done;
            int changed = links_changed(&links, ports, bridge);
            if (changed < 0) goto done;
            if (changed) {
                session_invalidate(&auth[0]);
                session_invalidate(&auth[1]);
                fence = true;
            }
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
                uint64_t stages[2];
                if (dp_read_staged(&dp, stages) || dp_stats(&dp, ports, &stats)) goto done;
                uint64_t readback = protected_mode ? stages[1] : stages[0];
                printf("accepted_a=%d accepted_b=%d generation_a=%llu generation_b=%llu "
                       "admission_a=%s admission_b=%s transfer=%s lease_ms=%llu\n", auth[0].accepted, auth[1].accepted,
                       (unsigned long long)auth[0].generation, (unsigned long long)auth[1].generation,
                       admission_name(admission[0].generation == auth[0].generation ?
                                      admission[0].decision : ADMISSION_UNKNOWN),
                       admission_name(admission[1].generation == auth[1].generation ?
                                      admission[1].decision : ADMISSION_UNKNOWN),
                       readback ? "applied" : "closed", (unsigned long long)readback);
                if (protected_mode)
                    printf("mka_lease_ms=%llu macsec_lease_ms=%llu\n",
                           (unsigned long long)stages[0], (unsigned long long)stages[1]);
                printf("chains=%u rules=%u packets_a_b=%llu packets_b_a=%llu\n",
                       stats.chains, stats.rules, (unsigned long long)stats.packets[0],
                       (unsigned long long)stats.packets[1]);
            } else if (line) puts("command=rejected");
        }

        if (if_nametoindex(cfg[0].value) != bridge ||
            (protected_mode && bridge_mask_check(&mask))) goto done;
        for (unsigned i = 0; i < 2; ++i) {
            if (if_nametoindex(cfg[1+i].value) != ports[i].ifindex) goto done;
            struct stat present;
            if (link_verified(ports[i].ifindex, bridge) || !trusted_socket(cfg[5+i].value, &present) ||
                (ctrl[i].request && !same_socket(&attached[i], &present))) {
                if (ctrl[i].request) {
                    session_invalidate(&auth[i]);
                    if (apply(&dp, 0, 0, &actual)) goto done;
                    fence = true;
                    observer_close(&workers[i]);
                    control_close(&ctrl[i]);
                }
                continue;
            }
            if (!ctrl[i].request) {
                if (control_open(&ctrl[i], cfg[5+i].value)) continue;
                if (!trusted_socket(cfg[5+i].value, &attached[i]) ||
                    !same_socket(&attached[i], &present)) goto done;
                if (observer_open(&workers[i], query_station, &query[i])) goto done;
            }
            if (fds[2+i].revents & (POLLERR|POLLHUP|POLLNVAL) ||
                events(&ctrl[i], &auth[i], &fence)) goto done;
        }
        if (fence) {
            int result = apply(&dp, 0, 0, &actual);
            trial_log("switch", "revoke-a", auth[0].generation, result);
            trial_log("switch", "revoke-b", auth[1].generation, result);
            if (result) goto done;
        }

        if (mono_ms() >= recheck || fence) {
            for (unsigned i = 0; i < 2; ++i) {
                if (!ctrl[i].request) continue;
                Observation r;
                if (observer_take(&workers[i], &r) && r.generation == auth[i].generation) {
                    if (r.value < 0) goto done;
                    if (!observation_current(&r, auth[i].generation, mono_ms()))
                        session_invalidate(&auth[i]);
                    else
                        session_observe(&auth[i], &admission[i], &r.nas, r.begun, r.finished);
                }
                observer_submit(&workers[i], auth[i].generation, mono_ms());
            }
            unsigned lease = inhibit ? 0 : policy_lease(auth, admission, mono_ms());
            if (stopping()) break;
            unsigned macsec = protected_mode && !mka_only ? lease : 0;
            if ((lease || actual) && apply(&dp, lease, macsec, &actual)) goto done;
            recheck = mono_ms() + POLL_MS;
        }
    }
    rc = 0;
done:
    if (dp.socket && apply(&dp, 0, 0, &actual)) rc = 1;
    if (bridge_mask_close(&mask)) {
        fputs("protected bridge mask restoration unverified\n", stderr);
        rc = 1;
    }
    dp_close(&dp);
    links_close(&links);
    observer_close(&workers[0]);
    observer_close(&workers[1]);
    control_close(&ctrl[0]);
    control_close(&ctrl[1]);
    if (rc) fputs("switch controller stopped; kernel lease bounded\n", stderr);
    return rc;
}
