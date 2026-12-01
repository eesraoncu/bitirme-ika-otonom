#include "app.h"

#include <string.h>

#include "channel/channel.h"
#include "guard/guard.h"
#include "links/can_link.h"
#include "links/serial_link.h"
#include "platform/platform.h"   /* saat, RNG, LED, açılış testi: kart ya da PC */
#include "proto_msgs.h"
#include "rules/heartbeat/heartbeat.h"
#include "site/site.h"
#include "timing/timing.h"
#include "vehicle_node/vehicle_node.h"

/* Faz 2.1 doğrulaması: kısa bir "nabız". Saniyede bir, 100 ms yanık.
 * LED testinin 500/500 deseninden gözle ayırt edilsin diye farklı seçildi.
 * LED bu desenle yanıp sönüyorsa HSE kristali başlamış ve PLL 170 MHz'e
 * kilitlenmiş demektir. Aksi hâlde SystemClock_Config() hata verir ve
 * program Error_Handler()'da takılırdı. Nabız sürdükçe app_loop()'un
 * takılmadığı da görülür. */
#define PULSE_PERIOD_MS 1000u
#define PULSE_ON_MS      100u

/* Açılış testi (Faz 2.4) kaldıysa: saniyede 5 yanıp sönme. Nabızdan tek
 * bakışta ayrılır. */
#define FAIL_PERIOD_MS   200u
#define FAIL_ON_MS       100u

/* ---- Uygulama ------------------------------------------------------------ */

/* HOLD'da araca 20 Hz'de sıfır hız gönderilir: araç tarafının son komutu
 * tutup tutmadığına güvenilmez (docs/RULES.md §5.2). */
#define HOLD_DRIVE_PERIOD_MS 50u

static channel_t agent_ch;
static channel_t vehicle_ch;
static guard_t guard;
static uint32_t last_hold_drive_ms;
static bool telemetry_seen;
static uint32_t last_telemetry_ms;
static bool selftest_passed;

/* Karar süresi: GOTO_CMD çerçevesinin tamamlanmasından VERDICT ve GOAL
 * kuyruğa girene kadar (K-009). Karttan salt okuma ile okunur. */
volatile timing_stats_t goto_timing;

/* Kuyruk dolduğu için CAN'e konamayan onaylı mesaj. RAM'den okunur. */
volatile uint32_t guard_can_tx_full;

/* Oturum kimliği, açılışta rastgele (docs/protocol.md §5.2; kartta donanım
 * RNG'si). Üretilemezse (saat ya da tohum hatası) kart çalışmaz: tahmin
 * edilebilir ya da önceki açılışla aynı bir kimlik, eski oturumun
 * çerçevelerini yeniden geçerli kılabilirdi. */
static uint32_t new_session_id(void)
{
    uint32_t id;
    if (!platform_random_u32(&id)) {
        platform_fatal();
    }
    return id;
}

static void guard_can_send(uint16_t can_id, const uint8_t *data, uint8_t len)
{
    can_frame_t cf = { .id = can_id, .len = len };
    memcpy(cf.data, data, len);
    if (!can_link_send(CAN_LINK_GUARD, &cf)) {
        guard_can_tx_full++;
    }
}

static void send_decision(channel_t *ch, const guard_decision_t *d)
{
    uint8_t p[PROTO_SIZE_VERDICT];
    proto_verdict_encode(&d->verdict, p);
    (void)channel_send(ch, PROTO_ID_VERDICT, p, sizeof p);
    if (d->send_goal) {
        uint8_t g[PROTO_SIZE_GOAL];
        proto_goal_encode(&d->goal, g);
        guard_can_send(PROTO_CAN_ID_GOAL, g, sizeof g);
    }
    if (d->send_halt) {
        uint8_t h[PROTO_SIZE_HALT];
        proto_halt_encode(&d->halt, h);
        guard_can_send(PROTO_CAN_ID_HALT, h, sizeof h);
    }
    if (d->send_speed_limit) {
        uint8_t l[PROTO_SIZE_SPEED_LIMIT_SET];
        proto_speed_limit_set_encode(&d->speed_limit, l);
        guard_can_send(PROTO_CAN_ID_SPEED_LIMIT_SET, l, sizeof l);
    }
}

/* K-042: HOLD'a girildiyse araca bir kez HALT(0), köprü Nav2'nin hedefini
 * iptal eder. HOLD'daki 20 Hz sıfır hız aracı durdurur; HALT, Nav2'nin eski
 * hedefe SIFIRLA'dan sonra kendiliğinden devam etmesini önler. */
static void halt_on_hold(void)
{
    if (!guard_take_halt(&guard)) {
        return;
    }
    proto_halt_t halt = { .duration_s = 0u };
    uint8_t h[PROTO_SIZE_HALT];
    proto_halt_encode(&halt, h);
    guard_can_send(PROTO_CAN_ID_HALT, h, sizeof h);
}

static void on_heartbeat(channel_t *ch, const frame_t *f)
{
    /* Uzunluk frame_decode'da denetlendi. Yine de sonuca bakılır:
     * çözülmemiş bir yük hiçbir zaman kullanılmasın. */
    proto_heartbeat_t hb;
    if (!proto_heartbeat_decode(f->payload, f->payload_len, &hb)) {
        return;
    }
    heartbeat_feed();
    proto_heartbeat_ack_t ack = {
        .echo_pc_ms = hb.echo_pc_ms,
        .state = guard.state,
        .reject_streak = guard.reject_streak,
    };
    uint8_t p[PROTO_SIZE_HEARTBEAT_ACK];
    proto_heartbeat_ack_encode(&ack, p);
    (void)channel_send(ch, PROTO_ID_HEARTBEAT_ACK, p, sizeof p);
}

static void on_agent_frame(channel_t *ch, const frame_t *f)
{
    guard_decision_t d;
    bool reply;
    /* FRESHNESS: REPLAY'den sonra, mod ve içerik kurallarından önce (RULES §4) */
    if (!guard_fresh(f->seq, f->type, platform_now_ms(), f->ts_ms, &d, &reply)) {
        ch->cnt.err_fresh++;
        if (reply) {
            send_decision(ch, &d);
        }
        return;
    }
    switch (f->type) {
    case PROTO_ID_HEARTBEAT:
        on_heartbeat(ch, f);
        break;
    case PROTO_ID_GOTO_CMD: {
        proto_goto_cmd_t cmd;
        if (!proto_goto_cmd_decode(f->payload, f->payload_len, &cmd)) {
            return;
        }
        guard_goto(&guard, &site, f->seq, heartbeat_alive(), &cmd, &d);
        send_decision(ch, &d);
        timing_record(&goto_timing, ch->frame_t0);
        break;
    }
    case PROTO_ID_SPEED_LIMIT_CMD: {
        proto_speed_limit_cmd_t cmd;
        if (!proto_speed_limit_cmd_decode(f->payload, f->payload_len, &cmd)) {
            return;
        }
        guard_speed_limit(&guard, &site, f->seq, heartbeat_alive(), &cmd, &d);
        send_decision(ch, &d);
        break;
    }
    case PROTO_ID_WAIT_CMD: {
        proto_wait_cmd_t cmd;
        if (!proto_wait_cmd_decode(f->payload, f->payload_len, &cmd)) {
            return;
        }
        guard_wait(&guard, &site, f->seq, heartbeat_alive(), &cmd, &d);
        send_decision(ch, &d);
        break;
    }
    case PROTO_ID_STOP_CMD:
        guard_stop(&guard, f->seq, &d);
        send_decision(ch, &d);
        break;
    case PROTO_ID_RESET_CMD:
        guard_reset(&guard, f->seq, heartbeat_alive(), &d);
        send_decision(ch, &d);
        break;
    case PROTO_ID_VELOCITY_CMD: {
        /* NORMAL ve RECOVERY'de kırpılıp (K-046) DRIVE olarak araca, VERDICT yok. */
        proto_velocity_cmd_t cmd;
        proto_drive_t drive;
        bool clipped = false;
        if (!proto_velocity_cmd_decode(f->payload, f->payload_len, &cmd) ||
            !guard_velocity(&guard, &cmd, &drive, &clipped)) {
            return;
        }
        if (clipped) {
            ch->cnt.clipped++;
        }
        uint8_t p[PROTO_SIZE_DRIVE];
        proto_drive_encode(&drive, p);
        guard_can_send(PROTO_CAN_ID_DRIVE, p, sizeof p);
        break;
    }
    default:
        break;
    }
}

static void on_vehicle_frame(channel_t *ch, const frame_t *f)
{
    (void)ch;
    if (f->type == PROTO_ID_TELEMETRY) {
        vehicle_node_telemetry(f);
    }
}

/* Bekçi düğümüne (FDCAN1) araç tarafından gelen: TELEMETRY. Araç konumunun
 * coğrafi sınırı ve kurtarmada varış (RULES §3.1, §5.2); kurtarma hedefi
 * çıkarsa araca GOAL olarak gider. */
static void guard_can_poll(uint32_t now)
{
    can_frame_t cf;
    while (can_link_receive(CAN_LINK_GUARD, &cf)) {
        proto_telemetry_t tel;
        if (cf.id != PROTO_CAN_ID_TELEMETRY ||
            !proto_telemetry_decode(cf.data, cf.len, &tel)) {
            continue;
        }
        telemetry_seen = true;
        last_telemetry_ms = now;
        proto_goal_t goal;
        if (guard_telemetry(&guard, &site, &tel, heartbeat_alive(), &goal)) {
            uint8_t g[PROTO_SIZE_GOAL];
            proto_goal_encode(&goal, g);
            guard_can_send(PROTO_CAN_ID_GOAL, g, sizeof g);
        }
    }
}

static uint16_t telemetry_age_ms(uint32_t now)
{
    uint32_t age = telemetry_seen ? now - last_telemetry_ms : UINT16_MAX;
    return age > UINT16_MAX ? UINT16_MAX : (uint16_t)age;
}

static void hold_drive(uint32_t now)
{
    if (guard.state != PROTO_BOARD_STATE_HOLD ||
        now - last_hold_drive_ms < HOLD_DRIVE_PERIOD_MS) {
        return;
    }
    last_hold_drive_ms = now;
    proto_drive_t zero = { .v_mm_s = 0, .w_mrad_s = 0 };
    uint8_t p[PROTO_SIZE_DRIVE];
    proto_drive_encode(&zero, p);
    guard_can_send(PROTO_CAN_ID_DRIVE, p, sizeof p);
}

void app_init(void)
{
    timing_init();
    serial_link_init();
    can_link_init();
    selftest_passed = platform_selftest();

    guard_init(&guard);
    vehicle_node_init();
    uint32_t session_id = new_session_id();
    channel_init(&agent_ch, SERIAL_LINK_AGENT, PROTO_CH_AGENT, session_id);
    channel_init(&vehicle_ch, SERIAL_LINK_VEHICLE, PROTO_CH_VEHICLE, session_id);
    heartbeat_init();
}

void app_loop(void)
{
    uint32_t now = platform_now_ms();

    if (heartbeat_take_lost()) {
        guard_heartbeat_lost(&guard);
    }
    /* Komutlar işlenmeden önce: CONSISTENCY saati ve telemetri yaşını buradan alır */
    guard_tick(&guard, now, telemetry_age_ms(now));
    channel_board_t board = {
        .state = guard.state,
        .reject_streak = guard.reject_streak,
        .telemetry_age_ms = telemetry_age_ms(now),
    };

    channel_poll(&agent_ch, now, &board, on_agent_frame);
    channel_poll(&vehicle_ch, now, &board, on_vehicle_frame);
    guard_can_poll(now);
    halt_on_hold();
    hold_drive(now);
    vehicle_node_poll(&vehicle_ch);
    channel_service(&agent_ch, now, &board);
    channel_service(&vehicle_ch, now, &board);

    uint32_t period = selftest_passed ? PULSE_PERIOD_MS : FAIL_PERIOD_MS;
    uint32_t on     = selftest_passed ? PULSE_ON_MS     : FAIL_ON_MS;
    platform_status_led(now % period < on);
}
