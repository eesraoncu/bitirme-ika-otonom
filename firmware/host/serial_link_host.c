/* Seri kanal sözleşmesinin (app/links/serial_link.h) PC'deki karşılığı.
 * Kartta: app/links/serial_link.c (LPUART1 ve USART1, DMA).
 *
 * Her kanal bir pty (pseudo-terminal, "sahte terminal"): iki uçlu bir hat.
 * Ana ucu (master) sanal kart tutar; ikincil ucu (/dev/pts/N) karşı taraf,
 * USB'deki kartın dosyasını açar gibi açar. /dev/pts/N'nin numarası her
 * açılışta değişir; karşı taraf sabit adlı kısayolu kullanır:
 *     /tmp/ika_sanal_kart/agent    ajan kanalı (kartta ST-LINK, LPUART1)
 *     /tmp/ika_sanal_kart/vehicle  araç kanalı (kartta CP2102, USART1)
 * Köprü ve araçlar bunları IKA_AGENT_PORT / IKA_VEHICLE_PORT ile kullanır
 * (shared/protocol/python/ika_protocol/link.py).
 *
 * Kartla aynı kalanlar: hiçbir fonksiyon beklemez; karşıda dinleyen yoksa
 * gönderilen baytlar kaybolur (kartta tele çıkıp kaybolur), kart takılmaz.
 * Farklar: hız sınırı yok (kartta 115200 baud, ~11 500 B/s), bayt bozulmaz.
 * Aynı anda tek sanal kart: ikincisi kısayolların üstüne yazar. */
#define _GNU_SOURCE   /* posix_openpt, ptsname, cfmakeraw, symlink */

#include "links/serial_link.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <termios.h>
#include <unistd.h>

#define PTY_DIR "/tmp/ika_sanal_kart"

typedef struct {
    const char *name;    /* kısayolun adı */
    int master;          /* sanal kartın ucu */
    int slave;           /* karşı uç, açık tutulur (aşağıda) */
    char link[64];       /* kısayolun yolu */
    char pts[64];        /* /dev/pts/N */
} pty_channel_t;

static pty_channel_t channels[2] = {
    [SERIAL_LINK_AGENT]   = { .name = "agent",   .master = -1, .slave = -1 },
    [SERIAL_LINK_VEHICLE] = { .name = "vehicle", .master = -1, .slave = -1 },
};

static void fail(const char *what)
{
    fprintf(stderr, "sanal kart: %s: %s\n", what, strerror(errno));
    exit(EXIT_FAILURE);
}

static void open_channel(pty_channel_t *c)
{
    c->master = posix_openpt(O_RDWR | O_NOCTTY);
    if (c->master < 0 || grantpt(c->master) != 0 || unlockpt(c->master) != 0) {
        fail("pty açılamadı");
    }
    const char *pts = ptsname(c->master);
    if (pts == NULL) {
        fail("pty'nin adı alınamadı");
    }
    (void)snprintf(c->pts, sizeof c->pts, "%s", pts);

    /* Karşı ucu sanal kart da açık tutar: kimse bağlı değilken ya da karşı
     * taraf bağlantıyı kapatınca Linux ana uca "hat kapandı" (EIO) verirdi. */
    c->slave = open(c->pts, O_RDWR | O_NOCTTY);
    if (c->slave < 0) {
        fail("pty'nin karşı ucu açılamadı");
    }

    /* Ham mod: pty terminal için yapıldı, varsayılanı insana göre. Yazılanı
     * geri yansıtır (kart kendi çerçevesini okurdu), satır sonunu bekler ve
     * bazı baytları komut sayar (0x03 = Ctrl-C). Çerçeveler ikili veri:
     * baytlar olduğu gibi geçmeli, UART'taki gibi. */
    struct termios t;
    if (tcgetattr(c->slave, &t) != 0) {
        fail("pty ayarı okunamadı");
    }
    cfmakeraw(&t);
    if (tcsetattr(c->slave, TCSANOW, &t) != 0) {
        fail("pty ham moda alınamadı");
    }

    /* Beklemesiz: okunacak bayt yoksa read() beklemeden döner. */
    int flags = fcntl(c->master, F_GETFL);
    if (flags < 0 || fcntl(c->master, F_SETFL, flags | O_NONBLOCK) != 0) {
        fail("pty beklemesiz yapılamadı");
    }

    (void)snprintf(c->link, sizeof c->link, "%s/%s", PTY_DIR, c->name);
    (void)unlink(c->link);   /* önceki açılıştan kalmış olabilir */
    if (symlink(c->pts, c->link) != 0) {
        fail("kısayol oluşturulamadı");
    }
}

static void remove_links(void)
{
    for (size_t i = 0; i < sizeof channels / sizeof channels[0]; i++) {
        if (channels[i].link[0] != '\0') {
            (void)unlink(channels[i].link);
        }
    }
}

void serial_link_init(void)
{
    if (mkdir(PTY_DIR, 0700) != 0 && errno != EEXIST) {
        fail(PTY_DIR " oluşturulamadı");
    }
    open_channel(&channels[SERIAL_LINK_AGENT]);
    open_channel(&channels[SERIAL_LINK_VEHICLE]);
    (void)atexit(remove_links);

    printf("ajan kanalı: %s → %s\n", channels[SERIAL_LINK_AGENT].link,
           channels[SERIAL_LINK_AGENT].pts);
    printf("araç kanalı: %s → %s\n", channels[SERIAL_LINK_VEHICLE].link,
           channels[SERIAL_LINK_VEHICLE].pts);
}

size_t serial_link_read(serial_link_port_t port, uint8_t *out, size_t max)
{
    if (max == 0u) {
        return 0u;
    }
    ssize_t n = read(channels[port].master, out, max);
    return n > 0 ? (size_t)n : 0u;   /* -1 (EAGAIN): yeni bayt yok */
}

/* Yazma anında biter; kartta önceki DMA gönderiminin bitmesi beklenir. */
bool serial_link_tx_ready(serial_link_port_t port)
{
    (void)port;
    return true;
}

/* Kartla aynı koşul: boş ya da tampondan uzun gönderim reddedilir. Karşıda
 * okuyan yoksa pty'nin tamponu dolar ve yazılamayan kısım atılır: karşı
 * taraf bağlanınca ilk ayraca kadar olanı zaten atar (link.py). */
bool serial_link_send(serial_link_port_t port, const uint8_t *data, size_t len)
{
    if (len == 0u || len > SERIAL_LINK_TX_MAX) {
        return false;
    }
    ssize_t n = write(channels[port].master, data, len);
    (void)n;
    return true;
}
