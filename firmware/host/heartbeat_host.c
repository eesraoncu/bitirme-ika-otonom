/* Kalp atışı sözleşmesinin (app/rules/heartbeat/heartbeat.h) PC'deki
 * karşılığı. Kartta: app/rules/heartbeat/heartbeat.c (TIM6, 500 ms).
 *
 * GEÇİCİ (sanal kart adım 2): bağlantı hiç canlanmaz. Kartın açılış hâli
 * budur (köprü henüz kalp atışı göndermedi), kart HOLD'da kalır. Gelen
 * HEARTBEAT'e yine HEARTBEAT_ACK döner (app.c), yalnız bağlantı canlı
 * sayılmaz. Adım 4'te 500 ms kuralı PC'nin saatiyle işler. */
#include "rules/heartbeat/heartbeat.h"

void heartbeat_init(void)
{
}

void heartbeat_feed(void)
{
}

bool heartbeat_alive(void)
{
    return false;
}

bool heartbeat_take_lost(void)
{
    return false;
}
