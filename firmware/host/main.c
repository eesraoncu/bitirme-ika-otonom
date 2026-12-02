/* Sanal kart (SIL, software-in-the-loop): kartın yazılımı PC'de bir program
 * olarak (K-075).
 *
 * Kartta Core/Src/main.c önce donanımı hazırlar (saat, UART, CAN,
 * zamanlayıcı), sonra app_init() ve app_loop()'u çağırır. Burada hazırlanacak
 * donanım yok; aynı iki fonksiyon çağrılır. Kuralların, protokolün ve imzanın
 * kodu firmware/app/'ten değişmeden gelir.
 *
 * Döngü her turda 1 ms uyur: kartta boş dönmek bedava, PC'de bir çekirdeği
 * %100 meşgul ederdi. Saniyede ~1000 tur, en sık iş (100 ms kalp atışı,
 * 50 ms sıfır hız) için fazlasıyla yeter. Bedeli: kararlar en çok 1 ms
 * gecikir; karar süresi zaten yalnız gerçek kartta ölçülür (K-070, K-075).
 *
 * Seri kanallar pty (adım 3, serial_link_host.c): köprü ve araçlar
 * /tmp/ika_sanal_kart/agent ve vehicle'a bağlanır. CAN bellekte iki kuyruk,
 * kalp atışı PC'nin saatiyle 500 ms (adım 4). Ctrl-C kapatır. */
#define _POSIX_C_SOURCE 200809L

#include <signal.h>
#include <stdio.h>
#include <time.h>

#include "app.h"

static volatile sig_atomic_t stop_requested;

static void on_signal(int sig)
{
    (void)sig;
    stop_requested = 1;
}

int main(void)
{
    struct sigaction sa = { .sa_handler = on_signal };
    sigemptyset(&sa.sa_mask);
    (void)sigaction(SIGINT, &sa, NULL);
    (void)sigaction(SIGTERM, &sa, NULL);

    /* Çıktı bir dosyaya ya da başka programa gidince de her satır hemen
     * yazılsın (varsayılan: biriktirip kapanışta yazmak). */
    (void)setvbuf(stdout, NULL, _IOLBF, 0);

    printf("sanal kart açılıyor (Ctrl-C ile kapanır)\n");
    app_init();

    const struct timespec tick = { .tv_sec = 0, .tv_nsec = 1000000L };   /* 1 ms */
    while (!stop_requested) {
        app_loop();
        (void)nanosleep(&tick, NULL);
    }

    printf("\nsanal kart kapandı\n");
    return 0;
}
