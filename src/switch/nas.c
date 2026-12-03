#include "nas.h"
#include "app.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

static bool has_flag(const char *flags, size_t length)
{
    const char marker[] = "[AUTHORIZED]";
    for (size_t i = 0; i + sizeof(marker) - 1 <= length; ++i)
        if (!memcmp(flags + i, marker, sizeof(marker) - 1)) return true;
    return false;
}

int nas_parse(const char *reply, const char *mac, NasObservation *out)
{
    *out = (NasObservation){0};
    if (!strcmp(reply, "FAIL\n")) return 0;
    if (strlen(mac) != 17 || strncmp(reply, mac, 17) || reply[17] != '\n') return -1;
    bool flags_seen = false, evidence_seen = false;
    for (const char *p = reply + 18; *p; ) {
        const char *end = strchr(p, '\n');
        if (!end) return -1;
        size_t len = (size_t)(end - p);
        if (len >= 6 && !memcmp(p, "flags=", 6)) {
            if (flags_seen) return -1;
            flags_seen = true;
            out->authorized = has_flag(p + 6, len - 6);
        } else if (len >= 7 && !memcmp(p, "rlab10=", 7)) {
            if (evidence_seen || len < 27 || p[23] != ' ') return -1;
            evidence_seen = true;
            char cookie[17];
            memcpy(cookie, p + 7, 16);
            cookie[16] = 0;
            for (size_t i = 0; i < 16; ++i)
                if (!isxdigit((unsigned char)cookie[i])) return -1;
            out->accept_id = strtoull(cookie, NULL, 16);
            const char *separator = memchr(p + 24, ' ', (size_t)(end - (p + 24)));
            if (!separator || separator == p + 24 || separator - (p + 24) > 6) return -1;
            char remaining[7];
            memcpy(remaining, p + 24, (size_t)(separator - (p + 24)));
            remaining[separator - (p + 24)] = 0;
            for (const char *digit = remaining; *digit; ++digit)
                if (*digit < '0' || *digit > '9') return -1;
            int milliseconds = number(remaining, 0, SESSION_MS);
            if (milliseconds < 0 || !out->accept_id) return -1;
            out->remaining_ms = (unsigned)milliseconds;
            if (end - separator == 2 && separator[1] == '1') out->decision = ADMISSION_ALLOW;
            else if (end - separator == 3 && !memcmp(separator + 1, "-1", 2)) out->decision = ADMISSION_DENY;
            else if (end - separator != 2 || separator[1] != '0') return -1;
        }
        p = end + 1;
    }
    return flags_seen ? 0 : -1;
}
