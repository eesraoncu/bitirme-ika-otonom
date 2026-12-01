/* Karar süresi ölçümü (K-009): bir çevrim sayacı ve bir ölçüm pini.
 *
 * Pin, bir çerçevenin işlenmesi boyunca 1'dir: çerçevenin son baytı (ayraç)
 * geldiği anda 1, karar çıktıları (VERDICT, CAN mesajı) kuyruğa girdiğinde
 * 0. Mantık analizörü bağlanırsa (K-009) her çerçeve bir darbe olarak görünür.
 * Sayaç aynı aralığı yazılımın içinden ölçer ve istatistiği RAM'de tutar.
 *
 * Bu dosya bir sözleşmedir (app/platform/platform.h'deki gibi): sayacın ve
 * pinin ne olduğu ortama göre değişir.
 *   - kartta (timing/dwt.c): DWT çevrim sayacı (170 MHz'de 5,9 ns) ve PA8
 *   - PC'de (firmware/host/): sistem saati; pin yok
 * timing_record() ortamdan bağımsızdır (timing/timing.c).
 *
 * v1.0-teslim'de sayaç ve pin "satır içi" (static inline) yazılmıştı; artık
 * sıradan fonksiyon. Ölçülen aralığa bir çağrının maliyeti (birkaç çevrim,
 * ~0,1 µs) eklenir. Tezdeki karar süreleri (K-070) v1.0-teslim yazılımına
 * aittir. */
#ifndef TIMING_H
#define TIMING_H

#include <stdint.h>

typedef struct {
    uint32_t count;
    uint32_t last;   /* çevrim; kartta 170 MHz'de 5,9 ns */
    uint32_t min;
    uint32_t max;
} timing_stats_t;

/* Sayacı açar ve sıfırlar. Bir kez, ölçümden önce. */
void timing_init(void);

/* Sayacın anlık değeri. 32 bit, başa döner; iki okuma arasındaki fark
 * işaretsiz çıkarmayla alınırsa bir kez başa dönmüş olması sonucu bozmaz. */
uint32_t timing_cycles(void);

/* Ölçüm pini: çerçevenin işlenmesi başlarken 1, bitince 0. */
void timing_pin_high(void);
void timing_pin_low(void);

/* t0'dan (timing_cycles()) bu yana geçen süreyi s'ye ekler. */
void timing_record(volatile timing_stats_t *s, uint32_t t0);

#endif /* TIMING_H */
