#ifndef RLAB_APP_H
#define RLAB_APP_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

enum { POLL_MS = 200, FRESH_MS = 500, LEASE_MS = 3000, SESSION_MS = 300000 };
typedef struct { const char *key; char value[256]; } Setting;
int config_load(const char *path, Setting *settings, size_t count);
int64_t mono_ms(void);
int number(const char *input, int min, int max);
bool field_is(const char *reply, const char *line);
bool safe_name(const char *s);
void signals_init(void);
void trial_log(const char *role, const char *event, uint64_t generation, int result);
bool stopping(void);

typedef struct { pid_t pid; int output; } Child;
int child_start(Child *child, char *const argv[]);
int child_status(Child *child);
void child_stop(Child *child);

typedef struct { char data[256]; size_t used; bool dropping; } Menu;
/* 1 = whole line, 0 = partial, -1 = EOF or error. */
int menu_next(Menu *menu);
#endif
