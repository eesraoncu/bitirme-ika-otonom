/* CAN sözleşmesinin (app/links/can_link.h) PC'deki karşılığı.
 * Kartta: app/links/can_link.c (FDCAN1 ↔ tel ↔ FDCAN2, 500 kbit/s).
 *
 * Tel yerine bellekte iki alma kuyruğu, kartınki gibi 3 yerlik. Bir düğümün
 * gönderdiği çerçeve anında karşı düğümün kuyruğuna girer; karşı düğümün
 * süzgeci kabul etmezse ya da kuyruğu doluysa atılır (kartta Rx FIFO0
 * engelleyen modda: yeni gelen atılır). Süzgeçler kartla aynı:
 *   denetleyici (FDCAN1) yalnız TELEMETRY alır,
 *   araç tarafı (FDCAN2) yalnız HALT … SPEED_LIMIT_SET aralığını alır.
 *
 * Karttan farklar: gecikme yok (kartta çerçeve başına ~0,25 ms); öncelik
 * sırası yok (kartta denetleyicinin tamponu kuyruk modunda, bekleyenlerden
 * kimliği küçük olan önce çıkar; burada gönderildiği sırayla); hat kopmaz,
 * gönderim hep kabul edilir. Kuyruk dolduğu için kaybolan çerçeveler
 * sayılır ve kapanışta yazılır. */
#include "links/can_link.h"

#include <stdio.h>
#include <stdlib.h>

#include "proto_msgs.h"   /* PROTO_CAN_ID_* */

/* 11 bitlik standart kimliğin en büyüğü (kartta da aynı sınır). */
#define STD_ID_MAX 0x7FFu

/* Kartta Rx FIFO0 3 yerlik. */
#define RX_SLOTS 3u

typedef struct {
    uint16_t accept_first;   /* süzgeç: kabul edilen kimlik aralığı */
    uint16_t accept_last;
    can_frame_t slot[RX_SLOTS];
    unsigned head;           /* en eski çerçeve */
    unsigned count;
    unsigned long lost;      /* kuyruk dolu olduğu için atılan */
} rx_queue_t;

static rx_queue_t queues[2];

static void report_lost(void)
{
    unsigned long g = queues[CAN_LINK_GUARD].lost;
    unsigned long v = queues[CAN_LINK_VEHICLE].lost;
    if (g != 0u || v != 0u) {
        fprintf(stderr, "sanal kart: CAN kuyruğu doldu, %lu çerçeve kayboldu "
                "(denetleyiciye %lu, araç tarafına %lu)\n", g + v, g, v);
    }
}

void can_link_init(void)
{
    queues[CAN_LINK_GUARD] = (rx_queue_t){
        .accept_first = PROTO_CAN_ID_TELEMETRY, .accept_last = PROTO_CAN_ID_TELEMETRY };
    queues[CAN_LINK_VEHICLE] = (rx_queue_t){
        .accept_first = PROTO_CAN_ID_HALT, .accept_last = PROTO_CAN_ID_SPEED_LIMIT_SET };
    (void)atexit(report_lost);
}

/* Kartla aynı koşul: kimlik 11 biti ya da yük 8 baytı aşarsa reddedilir. */
bool can_link_send(can_link_node_t node, const can_frame_t *f)
{
    if (f->id > STD_ID_MAX || f->len > CAN_LINK_DATA_MAX) {
        return false;
    }
    rx_queue_t *q = &queues[node == CAN_LINK_GUARD ? CAN_LINK_VEHICLE : CAN_LINK_GUARD];
    if (f->id < q->accept_first || f->id > q->accept_last) {
        return true;   /* tele çıktı, karşı düğümün süzgeci attı */
    }
    if (q->count == RX_SLOTS) {
        q->lost++;
        return true;   /* tele çıktı, karşı düğümün kuyruğu dolu */
    }
    q->slot[(q->head + q->count) % RX_SLOTS] = *f;
    q->count++;
    return true;
}

bool can_link_receive(can_link_node_t node, can_frame_t *out)
{
    rx_queue_t *q = &queues[node];
    if (q->count == 0u) {
        return false;
    }
    *out = q->slot[q->head];
    q->head = (q->head + 1u) % RX_SLOTS;
    q->count--;
    return true;
}
