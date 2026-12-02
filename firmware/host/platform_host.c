/* Platform sözleşmesinin (app/platform/platform.h) PC'deki karşılığı.
 * Kartta: app/platform/platform_stm32.c. */
#define _POSIX_C_SOURCE 200809L

#include "platform/platform.h"

#include <stdio.h>
#include <stdlib.h>
#include <sys/random.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

static uint64_t monotonic_ms(void)
{
    struct timespec ts;
    (void)clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000u + (uint64_t)ts.tv_nsec / 1000000u;
}

/* Kartta SysTick açılışta 0'dan başlar; burada program açıldığından beri. */
uint32_t platform_now_ms(void)
{
    static bool started;
    static uint64_t start_ms;
    if (!started) {
        start_ms = monotonic_ms();
        started = true;
    }
    return (uint32_t)(monotonic_ms() - start_ms);
}

/* Kartta donanım RNG'si; burada Linux'un güvenli rastgele sayı üreteci. */
bool platform_random_u32(uint32_t *out)
{
    return getrandom(out, sizeof *out, 0) == (ssize_t)sizeof *out;
}

/* Kartta yeşil LED. Burada terminalde yerinde güncellenen tek satır, yalnız
 * ışık değiştiğinde yazılır (saniyede iki kez). Çıktı bir dosyaya ya da
 * başka bir programa gidiyorsa yazılmaz: \r'li satırlar orada okunmaz. */
void platform_status_led(bool on)
{
    static int last = -1;
    if ((int)on == last) {
        return;
    }
    last = (int)on;
    if (!isatty(STDOUT_FILENO)) {
        return;
    }
    printf("\rsanal kart · çalışıyor %lu s · ışık %s  ",
           (unsigned long)(platform_now_ms() / 1000u), on ? "●" : "○");
    (void)fflush(stdout);
}

/* Kartta Faz 2.4'ün CAN hat testi (FDCAN1 → tel → FDCAN2). PC'de tel yok,
 * sınanacak bir şey yok: geçti sayılır. */
bool platform_selftest(void)
{
    return true;
}

/* Kartta Error_Handler(): kart orada takılır. Burada program çıkar. */
void platform_fatal(void)
{
    fprintf(stderr, "\nsanal kart: kurtarılamaz hata\n");
    exit(EXIT_FAILURE);
}
