#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint32_t live, peak;   // blocks in use now, and the most ever
    uint32_t lost;         // blocks the decoder forgot, taken back by mnpool_collect()
    uint32_t twice;        // second frees that were ignored
    uint32_t outside;      // requests that did not fit in the pool
} mnpool_stats_t;

bool mnpool_init(int pool);                                 // before creating the model; also makes the calling task use this pool
void mnpool_use(int pool);                                  // the calling task uses this pool from now on
void mnpool_collect(const void *model, size_t bytes);       // after each detect(), from the same task
const mnpool_stats_t *mnpool_stats(int pool);