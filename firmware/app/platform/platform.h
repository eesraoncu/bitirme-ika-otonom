/* Platform sözleşmesi: uygulamanın (app.c) karttan istediği beş iş.
 *
 * Bu dosya hangi işin yapılacağını söyler, nasıl yapılacağını söylemez:
 * içinde ST'ye ya da Linux'a özgü hiçbir şey yoktur. Her iş iki yerde
 * yerine getirilir:
 *   - kartta:  app/platform/platform_stm32.c  (HAL ve BSP ile)
 *   - PC'de:   firmware/host/                 (sanal kart, Linux ile)
 * Böylece kuralların ve karar mantığının kodu iki ortamda da değişmeden
 * derlenir.
 *
 * Seri kanallar (links/serial_link.h), CAN (links/can_link.h), kalp atışı
 * (rules/heartbeat/heartbeat.h) ve süre ölçümü (timing/timing.h) zaten kendi
 * sözleşmelerine sahip; burada yalnız app.c'nin doğrudan donanıma gittiği
 * işler toplanır. */
#ifndef PLATFORM_H
#define PLATFORM_H

#include <stdbool.h>
#include <stdint.h>

/* Açılıştan bu yana geçen süre, milisaniye. 32 bit olduğu için ~49,7 günde
 * başa döner; iki okuma arasındaki fark işaretsiz çıkarmayla alınırsa bu
 * sonucu bozmaz. Kartta SysTick (HAL_GetTick). */
uint32_t platform_now_ms(void);

/* Oturum kimliği için tahmin edilemeyen 32 bitlik sayı (docs/protocol.md
 * §5.2). Üretilemezse false döner; çağıran devam etmemelidir. Kartta donanım
 * RNG'si. */
bool platform_random_u32(uint32_t *out);

/* Kartın canlılık ışığı (yeşil LED). app_loop() desenini kendisi çizer:
 * saniyede bir kısa yanma = çalışıyor, hızlı yanıp sönme = açılış testi
 * kaldı. */
void platform_status_led(bool on);

/* Açılış testi, app_init()'te bir kez. true: geçti. Kartta Faz 2.4'ün CAN
 * hat testi (FDCAN1 → tel → FDCAN2); ayrıntısı RAM'deki can_test_result'ta. */
bool platform_selftest(void);

/* Kurtarılamaz hata: çalışma burada durur, geri dönmez. Kartta
 * Error_Handler(). */
void platform_fatal(void);

#endif /* PLATFORM_H */
