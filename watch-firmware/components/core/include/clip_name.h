// Maps the current time / task state to audio clip paths (relative to /audio).
// Names must match watch-voice/manifest.csv: time/hHH_mMM.mp3, task/<id>_soon.mp3, task/<id>_now.mp3
#pragma once
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

// hour24: 0..23 (0 -> 12, 13 -> 1), minute: 0..59. Returns 0 on success, -1 on bad input / small buffer.
int clip_time_path(int hour24, int minute, char *buf, size_t len);

// task_id: e.g. "brush_teeth". now=false -> "_soon", now=true -> "_now". Returns 0 / -1.
int clip_task_path(const char *task_id, bool now, char *buf, size_t len);

// 12-hour display value for hour24 (0 -> 12, 13 -> 1).
int clip_hour12(int hour24);

#ifdef __cplusplus
}
#endif
