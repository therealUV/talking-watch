#include "sticker_pick.h"

int sticker_pick(const uint16_t *counts, int n, uint32_t rnd)
{
    if (!counts || n <= 0) {
        return -1;
    }
    uint32_t total = 0;
    for (int i = 0; i < n; i++) {
        total += counts[i] ? 1u : STICKER_UNSEEN_WEIGHT;
    }
    uint32_t r = rnd % total;
    for (int i = 0; i < n; i++) {
        uint32_t w = counts[i] ? 1u : STICKER_UNSEEN_WEIGHT;
        if (r < w) {
            return i;
        }
        r -= w;
    }
    return n - 1;
}
