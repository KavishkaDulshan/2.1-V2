// Private memory for MultiNet's decoders in ESP-SR 1.9.2. lib_fix/ctc_decoder_fixed.o and lib_fix/rnnt_decoder_fixed.o
// are the library's own objects with their malloc, calloc and free renamed to the functions below.
//
// Both decoders read a search path just after freeing it (when two paths merge). In the shared heap another task can take
// that memory in between, and the robot crashes some time later. The CTC decoder also forgets about 5 KB of paths per
// minute of speech. See espressif/esp-sr issues #225 and #226.
//
// Here only the task that runs the model can reuse a freed block, freeing does not touch its contents, a second free is
// ignored, and mnpool_collect() takes back the CTC blocks that the model no longer points to.
#include "mn_pool.h"

#include <string.h>
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define POOLS 1
#define CLASSES 3
#define SLOTS (1536 + 256 + 32)
static const uint16_t SIZE[CLASSES] = {64, 256, 1024};
static const uint16_t COUNT[CLASSES] = {1536, 256, 32};
static const uint16_t FIRST[CLASSES] = {0, 1536, 1536 + 256};

enum { USED = 1, CTC = 2, MARK = 4 };
typedef struct {
    TaskHandle_t task;
    uint8_t *base[CLASSES];
    uint8_t *state;             // one byte per slot
    uint16_t next[CLASSES];
    uint32_t ctc, settled;      // CTC blocks in use now, and after the last collection
    mnpool_stats_t stats;
} pool_t;
static pool_t pools[POOLS];

const mnpool_stats_t *mnpool_stats(int pool) { return &pools[pool].stats; }

void mnpool_use(int pool) {
    TaskHandle_t me = xTaskGetCurrentTaskHandle();
    for (int i = 0; i < POOLS; i++) if (pools[i].task == me) pools[i].task = NULL;
    pools[pool].task = me;
}

bool mnpool_init(int pool) {
    pool_t *q = &pools[pool];
    for (int c = 0; c < CLASSES; c++) {
        q->base[c] = heap_caps_aligned_alloc(16, (size_t)SIZE[c] * COUNT[c], MALLOC_CAP_SPIRAM);
        if (!q->base[c]) return false;
    }
    q->state = heap_caps_calloc(SLOTS, 1, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    mnpool_use(pool);
    return q->state != NULL;
}

static void *take(size_t n, uint8_t kind) {
    TaskHandle_t me = xTaskGetCurrentTaskHandle();
    for (pool_t *q = pools; q < pools + POOLS; q++) {
        if (q->task != me) continue;
        for (int c = 0; c < CLASSES; c++) {
            if (n > SIZE[c]) continue;
            for (int k = 0; k < COUNT[c]; k++) {
                int i = (q->next[c] + k) % COUNT[c];
                if (q->state[FIRST[c] + i]) continue;
                q->state[FIRST[c] + i] = USED | kind;
                q->next[c] = (i + 1) % COUNT[c];
                if (kind == CTC) q->ctc++;
                if (++q->stats.live > q->stats.peak) q->stats.peak = q->stats.live;
                return q->base[c] + (size_t)i * SIZE[c];
            }
        }
        q->stats.outside++;
    }
    return heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
}

static int find(const pool_t *q, const void *p, int *cls) {   // slot number, or -1 if p does not start a block
    for (int c = 0; c < CLASSES; c++) {
        if (!q->base[c] || (const uint8_t *)p < q->base[c]) continue;
        size_t off = (const uint8_t *)p - q->base[c];
        if (off >= (size_t)SIZE[c] * COUNT[c]) continue;
        *cls = c;
        return off % SIZE[c] ? -1 : FIRST[c] + (int)(off / SIZE[c]);
    }
    *cls = -1;
    return -1;
}

static void drop(pool_t *q, int slot) {
    if (q->state[slot] & CTC) q->ctc--;
    q->state[slot] = 0;
    q->stats.live--;
}

void *mnpool_ctc_malloc(size_t n) { return take(n, CTC); }
void *mnpool_rnnt_malloc(size_t n, uint32_t caps) { return take(n, 0); }

void *mnpool_ctc_calloc(size_t n, size_t size) {
    void *p = take(n * size, CTC);
    return p ? memset(p, 0, n * size) : NULL;
}

void *mnpool_rnnt_calloc(size_t n, size_t size, uint32_t caps) {
    void *p = take(n * size, 0);
    return p ? memset(p, 0, n * size) : NULL;
}

void mnpool_free(void *p) {
    if (!p) return;
    for (pool_t *q = pools; q < pools + POOLS; q++) {
        int c, slot = find(q, p, &c);
        if (c < 0) continue;
        if (slot >= 0 && q->state[slot]) drop(q, slot); else q->stats.twice++;
        return;
    }
    heap_caps_free(p);
}

static void mark(pool_t *q, const uint32_t *w, size_t bytes) {
    for (size_t k = 0; k < bytes / 4; k++) {
        int c, slot = find(q, (void *)w[k], &c);
        if (slot < 0 || !q->state[slot] || (q->state[slot] & MARK)) continue;
        q->state[slot] |= MARK;
        mark(q, (const uint32_t *)w[k], SIZE[c]);
    }
}

void mnpool_collect(const void *model, size_t bytes) {
    TaskHandle_t me = xTaskGetCurrentTaskHandle();
    for (pool_t *q = pools; q < pools + POOLS; q++) {
        if (q->task != me || q->ctc == q->settled) continue;
        mark(q, model, bytes);
        for (int i = 0; i < SLOTS; i++) {
            if ((q->state[i] & CTC) && !(q->state[i] & MARK)) { drop(q, i); q->stats.lost++; }
            q->state[i] &= ~MARK;
        }
        q->settled = q->ctc;
    }
}