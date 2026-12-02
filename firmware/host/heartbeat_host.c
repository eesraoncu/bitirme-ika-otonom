/* Kalp atışı sözleşmesinin (app/rules/heartbeat/heartbeat.h) PC'deki
 * karşılığı. Kartta: app/rules/heartbeat/heartbeat.c.
 *
 * Kartta TIM6 her HEARTBEAT'te sıfırlanır, 500 ms dolunca taşar ve kesme
 * bağlantıyı öldürür: "çalar saat". Ana döngü takılsa bile çalar. Burada
 * çalar saat yok, "saate bakmak" var: her soruda son HEARTBEAT'ten bu yana
 * 500 ms geçti mi diye bakılır. app_loop her turda (~1 ms) sorduğu için kayıp
 * en çok ~1 ms geç görülür. Ayrı bir iş parçacığı kullanılmadı: aynı
 * değişkenlere iki yerden dokunmak yarış (race) doğururdu (kartta
 * __disable_irq çözüyor).
 *
 * Bedeli: sanal kart takılırsa kaybı fark edemez. Sanal kart ajanla aynı
 * bilgisayarda çalışır, bağımsızlık iddiası yalnız gerçek karta aittir
 * (K-075). */
#include "rules/heartbeat/heartbeat.h"

#include <stdint.h>

#include "platform/platform.h"

/* Kartta TIM6: 10 kHz, 5 000 sayım = 500 ms (docs/RULES.md §3.5). */
#define HEARTBEAT_TIMEOUT_MS 500u

static bool alive;
static bool lost;
static uint32_t last_feed_ms;

/* Kartın kesmesinin karşılığı: canlıyken süre dolduysa bir kez öldür. */
static void check_expiry(uint32_t now)
{
    if (alive && now - last_feed_ms >= HEARTBEAT_TIMEOUT_MS) {
        alive = false;
        lost = true;
    }
}

void heartbeat_init(void)
{
    alive = false;   /* açılışta bağlantı ölü: köprü henüz göndermedi */
    lost = false;
}

void heartbeat_feed(void)
{
    uint32_t now = platform_now_ms();
    /* Kartla aynı: süre tam bu arada dolduysa önce o işlenir, bağlantı bir
     * kez ölmüş sayılır (HOLD mandallı, RULES §5.2); sonra yeniden canlanır. */
    check_expiry(now);
    last_feed_ms = now;
    alive = true;
}

bool heartbeat_alive(void)
{
    check_expiry(platform_now_ms());
    return alive;
}

bool heartbeat_take_lost(void)
{
    check_expiry(platform_now_ms());
    bool was = lost;
    lost = false;
    return was;
}
