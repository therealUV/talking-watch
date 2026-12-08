// Task catalog from /fs/data/tasks.json (shared with watch-voice: ids match the task clips).
#pragma once
#include <stdbool.h>

#define TASKDB_MAX 32

typedef struct {
    char id[24];    // clip name base, e.g. "brush_teeth"
    char icon[24];  // image name, e.g. "toothbrush"
    char he[48];    // Hebrew name for the parent page
    int default_duration_min;
} task_info_t;

bool taskdb_load(void);
int taskdb_count(void);
const task_info_t *taskdb_get(int index);  // NULL if out of range
int taskdb_find(const char *id);           // -1 if unknown
