#ifndef RLAB_PROBE_H
#define RLAB_PROBE_H
#include <stdbool.h>
#include <stdint.h>
typedef struct {
    int fd; uint32_t generation, sequence;
    int64_t deadline; bool received;
} Probe;
int probe_open(Probe *p, const char *interface, const char *local, const char *peer, int port);
void probe_reset(Probe *p);
int probe_send(Probe *p);
void probe_read(Probe *p, bool authenticated);
#endif
