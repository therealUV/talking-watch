// Weighted random sticker choice: never-earned stickers are UNSEEN_WEIGHT times more likely.
#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define STICKER_UNSEEN_WEIGHT 4u

// counts[i] = how many times sticker i was earned. rnd = any uniform 32-bit random value.
// Returns an index in [0, n) (or -1 if n <= 0).
int sticker_pick(const uint16_t *counts, int n, uint32_t rnd);

#ifdef __cplusplus
}
#endif
