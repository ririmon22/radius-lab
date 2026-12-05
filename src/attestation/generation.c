#define _POSIX_C_SOURCE 200809L
#include "generation.h"

#include <stdbool.h>
#include <fcntl.h>
#include <inttypes.h>
#include <stdio.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

static int read_generation(FILE *journal, uint64_t *value)
{
    int ch = fgetc(journal);
    if (ch < '0' || ch > '9')
        return -1;
    *value = (uint64_t)(ch - '0');
    bool zero = ch == '0';
    while ((ch = fgetc(journal)) != '\n') {
        if (zero || ch < '0' || ch > '9' || *value > (UINT64_MAX - (unsigned)(ch - '0')) / 10)
            return -1;
        *value = *value * 10 + (unsigned)(ch - '0');
    }
    return 0;
}

static int journal_advance(const char *path, uint64_t requested, uint64_t *generation)
{
    int fd = open(path, O_RDWR | O_APPEND | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0)
        return -1;

    struct stat st;
    if (fstat(fd, &st) || !S_ISREG(st.st_mode) || st.st_uid != geteuid() ||
        st.st_nlink != 1 || (st.st_mode & 077) || flock(fd, LOCK_EX | LOCK_NB)) {
        close(fd);
        return -1;
    }

    FILE *journal = fdopen(fd, "a+");
    if (!journal) {
        close(fd);
        return -1;
    }

    uint64_t current, previous = 0;
    int result = -1;
    if (fseek(journal, 0, SEEK_SET) || read_generation(journal, &current) || current)
        goto done;
    int ch;
    while ((ch = fgetc(journal)) != EOF) {
        if (ungetc(ch, journal) == EOF || read_generation(journal, &current) ||
            current <= previous)
            goto done;
        previous = current;
    }
    if (ferror(journal) || previous == UINT64_MAX)
        goto done;
    uint64_t next = requested ? requested : previous + 1;
    if (next <= previous || fprintf(journal, "%" PRIu64 "\n", next) < 0 ||
        fflush(journal) || fsync(fd))
        goto done;
    result = 0;
done:
    if (fclose(journal))
        result = -1;
    if (!result)
        *generation = next;
    return result;
}


int generation_reserve(const char *path, uint64_t *generation)
{
    return journal_advance(path, 0, generation);
}

int generation_accept(const char *path, uint64_t generation)
{
    uint64_t persisted;
    return generation ? journal_advance(path, generation, &persisted) : -1;
}
