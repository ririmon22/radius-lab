#ifndef RLAB_RESULTS_H
#define RLAB_RESULTS_H
#include <stddef.h>
typedef struct {
    int fd;
    unsigned accepted, denied, finished, unknown;
    char line[2048];
    size_t used;
    int dropping;
} Results;
int results_open(Results *r, const char *path);
int results_poll(Results *r, const char *path);
void results_line(Results *r, const char *line);
#endif
