#define _GNU_SOURCE
#include "app.h"
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

int config_load(const char *path, Setting *settings, size_t count)
{
    FILE *file = fopen(path, "re");
    if (!file) return -1;
    char line[1024];
    unsigned total = 0;
    int result = -1;
    while (fgets(line, sizeof(line), file)) {
        size_t len = strlen(line);
        total += len;
        if (!len || line[len - 1] != '\n' || total > 65536) goto end;
        line[len - 1] = '\0';
        if (!line[0] || line[0] == '#') continue;
        char *value = strchr(line, '=');
        if (!value || !value[1]) goto end;
        *value++ = '\0';
        size_t i = 0;
        while (i < count && strcmp(settings[i].key, line)) ++i;
        if (i == count || settings[i].value[0] ||
            strlen(value) >= sizeof(settings[i].value)) goto end;
        for (const char *p = value; *p; p++)
            if (iscntrl((unsigned char)*p)) goto end;
        strcpy(settings[i].value, value);
    }
    if (ferror(file)) goto end;
    for (size_t i = 0; i < count; ++i)
        if (!settings[i].value[0]) goto end;
    result = 0;
end:
    fclose(file);
    return result;
}

int64_t mono_ms(void)
{
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) < 0) abort();
    return (int64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}

int number(const char *input, int min, int max)
{
    char *end;
    errno = 0;
    long n = strtol(input, &end, 10);
    return !errno && end != input && !*end && n >= min && n <= max ? (int)n : -1;
}

bool field_is(const char *reply, const char *line)
{
    size_t n = strlen(line);
    while (reply) {
        const char *end = strchr(reply, '\n');
        if ((end ? (size_t)(end - reply) : strlen(reply)) == n &&
            !memcmp(reply, line, n)) return true;
        reply = end ? end + 1 : NULL;
    }
    return false;
}

bool safe_name(const char *s)
{
    if (!*s || strlen(s) > 15) return false;
    for (; *s; ++s)
        if (!isalnum((unsigned char)*s) && *s != '-' && *s != '_') return false;
    return true;
}

static volatile sig_atomic_t stop;
static void request_stop(int signum) { (void)signum; stop = 1; }
void signals_init(void)
{
    struct sigaction action = { .sa_handler = request_stop };
    sigemptyset(&action.sa_mask);
    sigaction(SIGTERM, &action, NULL);
    sigaction(SIGINT, &action, NULL);
    signal(SIGPIPE, SIG_IGN);
}
bool stopping(void) { return stop != 0; }

/* Callers use fixed role/event names and scalar observations only. */
void trial_log(const char *role, const char *event, uint64_t generation, int result)
{
    const char *trial = getenv("RLAB_TRIAL_ID");
    if (!trial || !safe_name(trial)) return;
    struct timespec utc;
    if (clock_gettime(CLOCK_REALTIME, &utc) < 0) return;
    char line[256];
    int len = snprintf(line, sizeof(line),
                       "{\"trial\":\"%s\",\"role\":\"%s\",\"event\":\"%s\","
                       "\"mono_ms\":%lld,\"utc_ms\":%lld,\"generation\":%llu,\"result\":%d}\n",
                       trial, role, event, (long long)mono_ms(),
                       (long long)utc.tv_sec * 1000 + utc.tv_nsec / 1000000,
                       (unsigned long long)generation, result);
    if (len <= 0 || (size_t)len >= sizeof(line)) return;
    int fd = open("/proc/self/fd/2", O_WRONLY | O_CLOEXEC | O_NONBLOCK | O_APPEND);
    if (fd >= 0) {
        ssize_t written = write(fd, line, (size_t)len);
        (void)written;
        close(fd);
    }
}

int child_start(Child *child, char *const argv[])
{
    if (child->pid > 0 || argv[0][0] != '/') return -1;
    int pipefd[2];
    if (pipe2(pipefd, O_CLOEXEC) < 0) return -1;
    pid_t parent = getpid();
    pid_t pid = fork();
    if (pid == 0) {
        if (prctl(PR_SET_PDEATHSIG, SIGTERM) < 0 || getppid() != parent) _exit(126);
        int input = open("/dev/null", O_RDONLY);
        if (input < 0 || dup2(input, STDIN_FILENO) < 0 ||
            dup2(pipefd[1], STDOUT_FILENO) < 0 || dup2(pipefd[1], STDERR_FILENO) < 0) _exit(126);
        close(input);
        close(pipefd[0]);
        close(pipefd[1]);
        execv(argv[0], argv);
        _exit(127);
    }
    close(pipefd[1]);
    if (pid < 0) { close(pipefd[0]); return -1; }
    child->pid = pid;
    child->output = pipefd[0];
    if (fcntl(child->output, F_SETFL, O_NONBLOCK) < 0) {
        child_stop(child);
        return -1;
    }
    return 0;
}

int child_status(Child *child)
{
    if (child->pid <= 0) return 0;
    int status;
    pid_t result = waitpid(child->pid, &status, WNOHANG);
    if (result == 0 || (result < 0 && errno == EINTR)) return 1;
    close(child->output);
    child->output = -1;
    child->pid = 0;
    return 0;
}

void child_stop(Child *child)
{
    if (!child_status(child)) return;
    kill(child->pid, SIGTERM);
    int64_t end = mono_ms() + 5000;
    while (child_status(child)) {
        if (mono_ms() >= end) {
            kill(child->pid, SIGKILL);
            while (waitpid(child->pid, NULL, 0) < 0 && errno == EINTR) {}
            close(child->output);
            child->output = -1;
            child->pid = 0;
            break;
        }
        struct timespec pause = {.tv_nsec = 20000000};
        nanosleep(&pause, NULL);
    }
}

int menu_next(Menu *menu)
{
    char byte;
    ssize_t n = read(STDIN_FILENO, &byte, 1);
    if (n != 1) return n < 0 && errno == EINTR ? 0 : -1;
    if (byte == '\n') {
        menu->data[menu->dropping ? 0 : menu->used] = '\0';
        menu->used = 0;
        menu->dropping = false;
        return 1;
    }
    if (!byte || menu->used == sizeof(menu->data) - 1) menu->dropping = true;
    if (!menu->dropping) menu->data[menu->used++] = byte;
    return 0;
}
