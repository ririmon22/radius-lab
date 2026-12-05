#ifndef RLAB_ATTESTATION_GENERATION_H
#define RLAB_ATTESTATION_GENERATION_H

#include <stdint.h>

/* Reserve the next global generation in an existing private journal. The
 * journal starts with "0\n"; a missing, corrupt or busy journal fails closed. */
int generation_reserve(const char *path, uint64_t *generation);

/* Commit a generation received from a trusted allocator. Skips are allowed. */
int generation_accept(const char *path, uint64_t generation);

#endif
