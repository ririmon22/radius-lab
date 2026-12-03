#ifndef RLAB_CONTROL_H
#define RLAB_CONTROL_H
#include <stddef.h>
#include "wpa_ctrl.h"
typedef struct { struct wpa_ctrl *request, *event; } Control;
int control_open(Control *ctrl, const char *path);
int control_request(Control *ctrl, const char *name, char *reply, size_t capacity);
int control_ok(Control *ctrl, const char *name);
int control_event(Control *ctrl, char *reply, size_t capacity);
void control_close(Control *ctrl);
#endif
