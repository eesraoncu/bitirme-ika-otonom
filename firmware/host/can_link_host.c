/* CAN sözleşmesinin (app/links/can_link.h) PC'deki karşılığı.
 * Kartta: app/links/can_link.c (FDCAN1 ↔ FDCAN2, tel).
 *
 * GEÇİCİ (sanal kart adım 2): gönderilen çerçeve atılır, gelen çerçeve yok.
 * Adım 4'te iki düğüm arasında bellekte kuyruk olur. */
#include "links/can_link.h"

/* 11 bitlik standart kimliğin en büyüğü (kartta da aynı sınır). */
#define STD_ID_MAX 0x7FFu

void can_link_init(void)
{
}

/* Kartla aynı koşul: kimlik 11 biti ya da yük 8 baytı aşarsa reddedilir. */
bool can_link_send(can_link_node_t node, const can_frame_t *f)
{
    (void)node;
    return f->id <= STD_ID_MAX && f->len <= CAN_LINK_DATA_MAX;
}

bool can_link_receive(can_link_node_t node, can_frame_t *out)
{
    (void)node;
    (void)out;
    return false;
}
