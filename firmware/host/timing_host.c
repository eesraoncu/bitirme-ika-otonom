/* Süre ölçümü sözleşmesinin (app/timing/timing.h) PC'deki karşılığı.
 * Kartta: app/timing/dwt.c (DWT çevrim sayacı, PA8 pini).
 *
 * Sayaç çevrim değil nanosaniye sayar; 32 bit olduğu için ~4,3 s'de başa
 * döner, ölçülen aralıklar bundan çok kısa. Karar süresi PC'de anlamsızdır
 * (K-075), sayaç yalnız kod aynı kalsın diye vardır. Ölçüm pini yok. */
#define _POSIX_C_SOURCE 200809L

#include "timing/timing.h"

#include <time.h>

void timing_init(void)
{
}

uint32_t timing_cycles(void)
{
    struct timespec ts;
    (void)clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)((uint64_t)ts.tv_sec * 1000000000u + (uint64_t)ts.tv_nsec);
}

void timing_pin_high(void)
{
}

void timing_pin_low(void)
{
}
