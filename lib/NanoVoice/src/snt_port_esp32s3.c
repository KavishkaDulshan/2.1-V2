// What the nano voice needs from the chip and the system. Written for the 2.1 robot, see snt_port.h
#include "snt_port.h"

#include <esp_heap_caps.h>
#include <esp_timer.h>

// snt_matvec_esp32s3.c: rows of 48, 80 and 16 * chunks numbers
void sn_matvec_s8_c3(const int8_t* act, const int8_t* w, int32_t* out, int rows);
void sn_matvec_s8_c5(const int8_t* act, const int8_t* w, int32_t* out, int rows);
void sn_matvec_s8_g(const int8_t* act, const int8_t* w, int32_t* out, int rows, int chunks);

// The authors only let the vector instructions read internal RAM, which takes 72 KB of it for copies of the weights.
// They read PSRAM just as well when the address is a multiple of 16: the sound is the same to the last bit
int snt_weights_resident(const void* p) {
    (void)p;
    return 1;
}

void snt_matvec_s8(const int8_t* act, const int8_t* w, int32_t* out, int rows, int len) {
    if (rows <= 0) return;
    if (len > 0 && len % 16 == 0 && (((uintptr_t)act | (uintptr_t)w) & 15) == 0) {
        if (len == 48) sn_matvec_s8_c3(act, w, out, rows);
        else if (len == 80) sn_matvec_s8_c5(act, w, out, rows);
        else sn_matvec_s8_g(act, w, out, rows, len / 16);
        return;
    }
    for (int r = 0; r < rows; r++) {
        int32_t sum = 0;
        for (int i = 0; i < len; i++) sum += act[i] * w[r * len + i];
        out[r] = sum;
    }
}

int32_t snt_dot_s8(const int8_t* a, const int8_t* b, int len) {
    int32_t sum = 0;
    snt_matvec_s8(a, b, &sum, 1, len);
    return sum;
}

int32_t snt_dot_s16s8(const int16_t* a, const int8_t* b, int len) {
    int32_t sum = 0;
    for (int i = 0; i < len; i++) sum += a[i] * b[i];
    return sum;
}

void snt_matvec_s16s8(const int16_t* act, const int8_t* w, int32_t* out, int rows, int len) {
    for (int r = 0; r < rows; r++) out[r] = snt_dot_s16s8(act, w + r * len, len);
}

void* snt_port_alloc(size_t bytes) {
    return heap_caps_aligned_calloc(16, 1, bytes, MALLOC_CAP_SPIRAM);
}

// One core does all the work, the other one draws the face
void snt_par_run(snt_par_fn f, int n, void* ctx) {
    f(0, n, ctx);
}

int snt_scratch_id(void) {
    return 0;
}

int64_t snt_now_us(void) {
    return esp_timer_get_time();
}
