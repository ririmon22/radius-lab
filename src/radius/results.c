#define _GNU_SOURCE
#include "results.h"
#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

void results_line(Results *r, const char *line)
{
    if (!strcmp(line, "{\"certificate\":\"valid\",\"registration\":\"accepted\"}"))
        ++r->accepted;
    else if (!strcmp(line, "{\"certificate\":\"valid\",\"registration\":\"rejected\"}"))
        ++r->denied;
    else if (!strcmp(line, "{\"result\":\"accepted\",\"version\":\"TLS 1.3\","
                          "\"cipher\":\"TLS_AES_128_GCM_SHA256\",\"emsk_internal\":true}"))
        ++r->finished;
    else ++r->unknown;
}

int results_open(Results *r, const char *path)
{
    int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC | O_NOFOLLOW);
    if (fd < 0) return -1;
    struct stat info;
    if (fstat(fd, &info) || !S_ISREG(info.st_mode) || (info.st_mode & 022)) {
        close(fd);
        return -1;
    }
    r->fd = fd;
    return 0;
}

int results_poll(Results *r, const char *path)
{
    if (r->fd < 0 && results_open(r, path)) return -1;
    char chunk[512];
    struct stat current, named;
    if (fstat(r->fd, &current) < 0) return -1;
    off_t offset = lseek(r->fd, 0, SEEK_CUR);
    if (offset < 0 || current.st_size < offset) return -1;
    ssize_t amount = read(r->fd, chunk, sizeof(chunk));
    if (amount < 0) return errno == EINTR ? 0 : -1;
    if (!amount && lstat(path, &named) == 0 &&
        (current.st_ino != named.st_ino || current.st_dev != named.st_dev)) {
        close(r->fd);
        r->fd = -1;
        if (r->used || r->dropping) ++r->unknown;
        r->used = 0;
        r->dropping = 0;
        return results_open(r, path);
    }
    for (ssize_t i = 0; i < amount; ++i) {
        if (chunk[i] == '\n') {
            r->line[r->used] = 0;
            if (r->dropping) ++r->unknown;
            else results_line(r, r->line);
            r->dropping = 0;
            r->used = 0;
        } else if (!chunk[i] || r->used == sizeof(r->line) - 1) r->dropping = 1;
        else if (!r->dropping) r->line[r->used++] = chunk[i];
    }
    return 0;
}
