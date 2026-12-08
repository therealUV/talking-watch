#include "clip_name.h"

#include <stdio.h>
#include <string.h>

int clip_hour12(int hour24)
{
    int h = hour24 % 12;
    return h == 0 ? 12 : h;
}

int clip_time_path(int hour24, int minute, char *buf, size_t len)
{
    if (!buf || hour24 < 0 || hour24 > 23 || minute < 0 || minute > 59) {
        return -1;
    }
    int n = snprintf(buf, len, "time/h%02d_m%02d.mp3", clip_hour12(hour24), minute);
    return (n > 0 && (size_t)n < len) ? 0 : -1;
}

int clip_task_path(const char *task_id, bool now, char *buf, size_t len)
{
    if (!buf || !task_id || !task_id[0]) {
        return -1;
    }
    // ids are [a-z0-9_] only; refuse anything that could escape the folder
    for (const char *p = task_id; *p; p++) {
        if (!((*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || *p == '_')) {
            return -1;
        }
    }
    int n = snprintf(buf, len, "task/%s_%s.mp3", task_id, now ? "now" : "soon");
    return (n > 0 && (size_t)n < len) ? 0 : -1;
}
