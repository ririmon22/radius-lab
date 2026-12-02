#include <stdio.h>
#include <string.h>

#include "wpa_ctrl.h"

static int request(struct wpa_ctrl *ctrl, const char *command, const char *prefix)
{
    char reply[4096];
    size_t length = sizeof(reply);
    size_t prefix_length = strlen(prefix);
    int result = wpa_ctrl_request(ctrl, command, strlen(command), reply, &length, NULL);

    if (result != 0 || length == 0 || length < prefix_length ||
        memcmp(reply, prefix, prefix_length) != 0 ||
        (length >= 4 && memcmp(reply, "FAIL", 4) == 0)) {
        fprintf(stderr, "%s failed (API return %d)\n", command, result);
        return -1;
    }
    printf("%s successful (%zu response bytes)\n", command, length);
    return 0;
}

int main(int argc, char *argv[])
{
    if (argc != 2) {
        fprintf(stderr, "usage: %s socket\n", argv[0]);
        return 2;
    }
    struct wpa_ctrl *ctrl = wpa_ctrl_open(argv[1]);
    if (ctrl == NULL) {
        perror("wpa_ctrl_open");
        return 1;
    }
    int status = request(ctrl, "PING", "PONG\n");
    if (status == 0)
        status = request(ctrl, "STATUS", "");
    if (status == 0) {
        status = wpa_ctrl_attach(ctrl);
        if (status == 0)
            status = wpa_ctrl_detach(ctrl);
        if (status == 0)
            puts("ATTACH and DETACH successful");
    }
    wpa_ctrl_close(ctrl);
    return status != 0;
}
