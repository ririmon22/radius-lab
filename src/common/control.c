#include "control.h"
#include <string.h>

int control_open(Control *ctrl, const char *path)
{
    ctrl->request = wpa_ctrl_open(path);
    ctrl->event = wpa_ctrl_open(path);
    if (!ctrl->request || !ctrl->event || wpa_ctrl_attach(ctrl->event)) {
        control_close(ctrl);
        return -1;
    }
    return 0;
}

int control_request(Control *ctrl, const char *name, char *reply, size_t capacity)
{
    size_t len = capacity - 1;
    if (!ctrl->request || wpa_ctrl_request(ctrl->request, name, strlen(name), reply, &len, NULL) ||
        !len || len >= capacity - 1) return -1;
    reply[len] = '\0';
    return 0;
}

int control_ok(Control *ctrl, const char *name)
{
    char reply[64];
    return !control_request(ctrl, name, reply, sizeof(reply)) && !strcmp(reply, "OK\n") ? 0 : -1;
}

int control_event(Control *ctrl, char *reply, size_t capacity)
{
    size_t len = capacity - 1;
    if (wpa_ctrl_recv(ctrl->event, reply, &len) || !len || len >= capacity - 1) return -1;
    reply[len] = '\0';
    return 0;
}

void control_close(Control *ctrl)
{
    if (ctrl->event) wpa_ctrl_close(ctrl->event);
    if (ctrl->request) wpa_ctrl_close(ctrl->request);
    ctrl->request = ctrl->event = NULL;
}
