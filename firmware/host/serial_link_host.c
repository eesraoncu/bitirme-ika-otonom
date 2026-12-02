/* Seri kanal sözleşmesinin (app/links/serial_link.h) PC'deki karşılığı.
 * Kartta: app/links/serial_link.c (LPUART1 ve USART1, DMA).
 *
 * GEÇİCİ (sanal kart adım 2): kablosu takılmamış kart gibi. Hiç bayt
 * gelmez, gönderilen baytlar atılır. Adım 3'te sanal seri port (pty) olur. */
#include "links/serial_link.h"

void serial_link_init(void)
{
}

size_t serial_link_read(serial_link_port_t port, uint8_t *out, size_t max)
{
    (void)port;
    (void)out;
    (void)max;
    return 0u;
}

bool serial_link_tx_ready(serial_link_port_t port)
{
    (void)port;
    return true;
}

/* Kartla aynı koşul: boş ya da tampondan uzun gönderim reddedilir. */
bool serial_link_send(serial_link_port_t port, const uint8_t *data, size_t len)
{
    (void)port;
    (void)data;
    return len != 0u && len <= SERIAL_LINK_TX_MAX;
}
